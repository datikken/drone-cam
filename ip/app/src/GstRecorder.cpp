#include "GstRecorder.h"

#include <gst/gstutils.h>
#include <glib/gstdio.h>

#include "Settings.h"
#include "FileUtils.h"
#include "gst_helpers.h"

GstRecorder::~GstRecorder()
{
    cleanup(true);
}

void GstRecorder::discardFile()
{
    if (!tmp_path_.empty()) {
        g_remove(tmp_path_.c_str());
        tmp_path_.clear();
    }
}

void GstRecorder::cleanup(bool discard)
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

    if (discard)
        discardFile();

    recording_ = false;
}

void GstRecorder::discard()
{
    cleanup(true);
}

gboolean GstRecorder::busCallback(GstBus *bus, GstMessage *msg, gpointer data)
{
    (void) bus;
    GstRecorder *self = static_cast<GstRecorder *>(data);

    if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
        GError *err = NULL;
        gst_message_parse_error(msg, &err, NULL);
        if (self->onStatus)
            self->onStatus(std::string("Recording error: ") + (err ? err->message : "unknown"));
        if (err) g_error_free(err);
        self->recording_ = false;
        self->cleanup(true);
    }
    return TRUE;
}

void GstRecorder::stop(bool discard)
{
    if (!recording_)
        return;

    recording_ = false;

    /* Send EOS so avimux writes the AVI index, then wait for it to drain. */
    if (bus_watch_id_) {
        g_source_remove(bus_watch_id_);
        bus_watch_id_ = 0;
    }

    GstBus *bus = gst_pipeline_get_bus(GST_PIPELINE(pipeline_));
    gst_element_send_event(pipeline_, gst_event_new_eos());

    GstMessage *msg = gst_bus_timed_pop_filtered(
        bus, 3 * GST_SECOND, (GstMessageType)(GST_MESSAGE_EOS | GST_MESSAGE_ERROR));
    if (msg) {
        if (GST_MESSAGE_TYPE(msg) == GST_MESSAGE_ERROR) {
            GError *err = NULL;
            gst_message_parse_error(msg, &err, NULL);
            if (onStatus)
                onStatus(std::string("Recording error: ") + (err ? err->message : "unknown"));
            if (err) g_error_free(err);
            discard = true;
        }
        gst_message_unref(msg);
    }
    gst_object_unref(bus);

    cleanup(discard);
}

bool GstRecorder::start(const Settings &s)
{
    if (recording_)
        return true;

    /* Drop any previous recording that was never saved. */
    discardFile();

    const std::string uri = s.buildUri();
    const std::string &transport = Settings::transportFlags()[s.transport];

    std::string tmpl = std::string(g_get_tmp_dir()) + G_DIR_SEPARATOR + "drone-cam-XXXXXX.avi";
    int fd = g_mkstemp(&tmpl[0]);
    if (fd < 0) {
        if (onStatus) onStatus("Failed to create temporary recording file.");
        return false;
    }
    g_close(fd, NULL);

    GstElement *pipeline = gst_pipeline_new("recording");
    GstElement *rtspsrc  = gst_element_factory_make("rtspsrc", "recsrc");
    GstElement *depay    = gst_element_factory_make("rtpjpegdepay", "recdepay");
    GstElement *queue    = gst_element_factory_make("queue", "recqueue");
    GstElement *mux      = gst_element_factory_make("avimux", "recmux");
    GstElement *filesink = gst_element_factory_make("filesink", "recfilesink");

    if (!pipeline || !rtspsrc || !depay || !queue || !mux || !filesink) {
        if (onStatus) onStatus("Failed to create recording pipeline (gst-plugins-good missing?).");
        g_remove(tmpl.c_str());
        if (pipeline) gst_object_unref(pipeline);
        if (rtspsrc) gst_object_unref(rtspsrc);
        if (depay) gst_object_unref(depay);
        if (queue) gst_object_unref(queue);
        if (mux) gst_object_unref(mux);
        if (filesink) gst_object_unref(filesink);
        return false;
    }

    g_object_set(filesink, "location", tmpl.c_str(), NULL);

    gst_bin_add_many(GST_BIN(pipeline), rtspsrc, depay, queue, mux, filesink, NULL);
    g_signal_connect(rtspsrc, "pad-added", G_CALLBACK(link_rtp_pad), depay);

    if (!gst_element_link_many(depay, queue, mux, filesink, NULL)) {
        if (onStatus) onStatus("Failed to link recording pipeline.");
        g_remove(tmpl.c_str());
        gst_object_unref(pipeline);
        return false;
    }

    g_object_set(rtspsrc,
        "location", uri.c_str(),
        "latency", (guint) s.latency,
        "drop-on-latency", s.dropOnLatency ? TRUE : FALSE,
        "buffer-mode", s.bufferMode,
        NULL);
    gst_util_set_object_arg(G_OBJECT(rtspsrc), "protocols", transport.c_str());
    g_object_set(queue,
        "max-size-buffers", 0,
        "max-size-bytes", 0,
        "max-size-time", (guint64) 0,
        NULL);

    tmp_path_ = tmpl;
    pipeline_ = pipeline;

    GstBus *bus = gst_pipeline_get_bus(GST_PIPELINE(pipeline));
    bus_watch_id_ = gst_bus_add_watch(bus, GstRecorder::busCallback, this);
    gst_object_unref(bus);

    if (gst_element_set_state(pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        if (onStatus) onStatus("Failed to start recording.");
        cleanup(true);
        return false;
    }

    recording_ = true;
    if (onStatus) onStatus("Recording (click Save to keep the file).");
    return true;
}

bool GstRecorder::save(const std::string &dest)
{
    if (recording_)
        stop(false); /* finalize and keep the temp file */

    if (tmp_path_.empty())
        return false;

    if (!copy_file(tmp_path_, dest))
        return false;

    discardFile();
    return true;
}
