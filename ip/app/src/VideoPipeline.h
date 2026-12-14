#pragma once

#include <gst/gst.h>
#include <gtk/gtk.h>
#include <functional>
#include <string>

class Settings;

/*
 * Owns the live-view pipeline:
 *   rtspsrc -> rtpjpegdepay -> queue -> jpegdec -> videoconvert -> [sink]
 * Embedded sinks (gtksink/gtkglsink) render into the provided Gtk container.
 */
class VideoPipeline {
public:
    VideoPipeline() = default;
    ~VideoPipeline();

    bool start(const Settings &s, GtkWidget *videoBox, GtkWidget *placeholder);
    void stop();

    bool isPlaying() const { return pipeline_ != nullptr; }

    /* Invoked with human-readable status/error messages. */
    std::function<void(const std::string &)> onStatus;

private:
    static gboolean busCallback(GstBus *bus, GstMessage *msg, gpointer data);

    GstElement *pipeline_ = nullptr;
    GtkWidget *sink_widget_ = nullptr;
    GtkWidget *video_box_ = nullptr;
    GtkWidget *placeholder_ = nullptr;
    guint bus_watch_id_ = 0;
};
