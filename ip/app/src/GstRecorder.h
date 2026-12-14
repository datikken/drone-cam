#pragma once

#include <gst/gst.h>
#include <functional>
#include <string>

class Settings;

/*
 * Records the stream with an independent pipeline that writes MJPEG straight
 * to AVI (no re-encoding):
 *   rtspsrc -> rtpjpegdepay -> queue -> avimux -> filesink
 * Frames are captured to a temporary file and copied out on save().
 */
class GstRecorder {
public:
    GstRecorder() = default;
    ~GstRecorder();

    bool start(const Settings &s);
    void stop(bool discard);
    bool save(const std::string &dest);
    void discard();

    bool isRecording() const { return recording_; }
    bool hasRecording() const { return !tmp_path_.empty(); }

    /* Invoked with human-readable status/error messages. */
    std::function<void(const std::string &)> onStatus;

private:
    static gboolean busCallback(GstBus *bus, GstMessage *msg, gpointer data);
    void cleanup(bool discard);
    void discardFile();

    GstElement *pipeline_ = nullptr;
    guint bus_watch_id_ = 0;
    std::string tmp_path_;
    bool recording_ = false;
};
