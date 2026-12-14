#include "VideoPipeline.h"

#include <gst/gstutils.h>

#include "Settings.h"
#include "gst_helpers.h"

VideoPipeline::~VideoPipeline()
{
    stop();
}

void VideoPipeline::stop()
{
    if (bus_watch_id_) {
        g_source_remove(bus_watch_id_);
        bus_watch_id_ = 0;
    }

    if (pipeline_) {
        gst_element_set_state(pipeline_, GST_STATE_NULL);
        gst_object_unref(pipeline_);
        pipeline_ = nullptr;
    }

    if (sink_widget_) {
        gtk_container_remove(GTK_CONTAINER(video_box_), sink_widget_);
        g_object_unref(sink_widget_);
        sink_widget_ = nullptr;
    }

    if (placeholder_)
        gtk_widget_show(placeholder_);
}

gboolean VideoPipeline::busCallback(GstBus *bus, GstMessage *msg, gpointer data)
{
    (void) bus;
    VideoPipeline *self = static_cast<VideoPipeline *>(data);

    switch (GST_MESSAGE_TYPE(msg)) {
    case GST_MESSAGE_ERROR: {
        GError *err = NULL;
        gchar *dbg = NULL;
        gst_message_parse_error(msg, &err, &dbg);
        if (self->onStatus)
            self->onStatus(std::string("Error: ") + (err ? err->message : "unknown"));
        g_printerr("GStreamer error: %s\n%s\n",
                   err ? err->message : "unknown", dbg ? dbg : "");
        if (err) g_error_free(err);
        g_free(dbg);
        self->stop();
        break;
    }
    case GST_MESSAGE_EOS:
        if (self->onStatus)
            self->onStatus("End of stream.");
        self->stop();
        break;
    case GST_MESSAGE_WARNING: {
        GError *warn = NULL;
        gchar *dbg = NULL;
        gst_message_parse_warning(msg, &warn, &dbg);
        if (self->onStatus)
            self->onStatus(std::string("Warning: ") + (warn ? warn->message : "unknown"));
        if (warn) g_error_free(warn);
        g_free(dbg);
        break;
    }
    default:
        break;
    }
    return TRUE;
}

bool VideoPipeline::start(const Settings &s, GtkWidget *videoBox, GtkWidget *placeholder)
{
    stop();

    video_box_ = videoBox;
    placeholder_ = placeholder;

    const std::string uri = s.buildUri();
    const std::string &transport = Settings::transportFlags()[s.transport];
    const std::string &sink_factory = s.sinkFactory;

    GstElement *pipeline = gst_pipeline_new("pipeline");
    GstElement *rtspsrc  = gst_element_factory_make("rtspsrc", "src");
    GstElement *depay    = gst_element_factory_make("rtpjpegdepay", "depay");
    GstElement *queue    = gst_element_factory_make("queue", "queue");
    GstElement *dec      = gst_element_factory_make("jpegdec", "dec");
    GstElement *conv     = gst_element_factory_make("videoconvert", "conv");
    GstElement *sink     = gst_element_factory_make(sink_factory.c_str(), "sink");

    if (!pipeline || !rtspsrc || !depay || !queue || !dec || !conv || !sink) {
        if (onStatus) onStatus("Failed to create pipeline elements.");
        if (pipeline) gst_object_unref(pipeline);
        if (rtspsrc) gst_object_unref(rtspsrc);
        if (depay) gst_object_unref(depay);
        if (queue) gst_object_unref(queue);
        if (dec) gst_object_unref(dec);
        if (conv) gst_object_unref(conv);
        if (sink) gst_object_unref(sink);
        return false;
    }

    gst_bin_add_many(GST_BIN(pipeline), rtspsrc, depay, queue, dec, conv, NULL);
    g_signal_connect(rtspsrc, "pad-added", G_CALLBACK(link_rtp_pad), depay);

    if (!gst_element_link_many(depay, queue, dec, conv, NULL)) {
        if (onStatus) onStatus("Failed to link decode chain.");
        gst_object_unref(pipeline);
        return false;
    }

    /* Optional downstream elements depending on the selected sink. */
    if (sink_factory == "gtksink") {
        GstElement *capsfilter = gst_element_factory_make("capsfilter", "capsfilter");
        GstCaps *caps = gst_caps_from_string("video/x-raw,format=BGRx");
        g_object_set(capsfilter, "caps", caps, NULL);
        gst_caps_unref(caps);
        gst_bin_add(GST_BIN(pipeline), capsfilter);
        gst_bin_add(GST_BIN(pipeline), sink);
        if (!gst_element_link_many(conv, capsfilter, sink, NULL)) {
            if (onStatus) onStatus("Failed to link GtkSink.");
            gst_object_unref(pipeline);
            return false;
        }
    } else if (sink_factory == "gtkglsink") {
        GstElement *glupload = gst_element_factory_make("glupload", "glupload");
        GstElement *glcc = gst_element_factory_make("glcolorconvert", "glcolorconvert");
        if (!glupload || !glcc) {
            if (onStatus) onStatus("GL elements (glupload/glcolorconvert) are missing.");
            if (glupload) gst_object_unref(glupload);
            if (glcc) gst_object_unref(glcc);
            gst_object_unref(pipeline);
            return false;
        }
        gst_bin_add(GST_BIN(pipeline), glupload);
        gst_bin_add(GST_BIN(pipeline), glcc);
        gst_bin_add(GST_BIN(pipeline), sink);
        if (!gst_element_link_many(conv, glupload, glcc, sink, NULL)) {
            if (onStatus) onStatus("Failed to link GtkGLSink.");
            gst_object_unref(pipeline);
            return false;
        }
    } else {
        gst_bin_add(GST_BIN(pipeline), sink);
        if (!gst_element_link(conv, sink)) {
            if (onStatus) onStatus("Failed to link video sink.");
            gst_object_unref(pipeline);
            return false;
        }
    }

    /* Properties from the .cmd file. */
    g_object_set(rtspsrc,
        "location", uri.c_str(),
        "latency", (guint) s.latency,
        "drop-on-latency", s.dropOnLatency ? TRUE : FALSE,
        "buffer-mode", s.bufferMode,
        NULL);
    /* "protocols" is a flags property; parse the string form. */
    gst_util_set_object_arg(G_OBJECT(rtspsrc), "protocols", transport.c_str());
    g_object_set(queue,
        "max-size-buffers", s.queueBuffers,
        "max-size-bytes", s.queueBytes,
        "max-size-time", (guint64) s.queueTime,
        "leaky", s.leaky,
        NULL);
    set_bool_property_if_exists(sink, "sync", s.sync ? TRUE : FALSE);

    /* For embedded sinks, pull the GtkWidget out and drop it into our window. */
    if (s.sinkEmbedded) {
        GtkWidget *w = NULL;
        g_object_get(sink, "widget", &w, NULL);
        if (w) {
            sink_widget_ = w;
            gtk_widget_set_hexpand(w, TRUE);
            gtk_widget_set_vexpand(w, TRUE);
            gtk_box_pack_start(GTK_BOX(video_box_), w, TRUE, TRUE, 0);
            gtk_widget_show(w);
            gtk_widget_hide(placeholder_);
        }
    }

    pipeline_ = pipeline;

    GstBus *bus = gst_pipeline_get_bus(GST_PIPELINE(pipeline));
    bus_watch_id_ = gst_bus_add_watch(bus, VideoPipeline::busCallback, this);
    gst_object_unref(bus);

    if (gst_element_set_state(pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        if (onStatus) onStatus("Failed to start playback.");
        stop();
        return false;
    }

    if (onStatus)
        onStatus("Playing " + uri + " (sink: " + sink_factory + ")");
    return true;
}
