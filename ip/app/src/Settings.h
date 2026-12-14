#pragma once

#include <string>
#include <vector>

/* One sink option offered in the video-sink drop-down. */
struct SinkOption {
    const char *factory;
    const char *label;
    bool embedded;
};

/*
 * Settings model. Every field maps to one knob in the UI and one property on
 * the GStreamer pipeline. The initial values mirror start_ms2106e_windows.cmd.
 */
class Settings {
public:
    Settings();

    /* Build the rtsp:// URI from host/port/path. */
    std::string buildUri() const;

    /* Build the equivalent gst-launch-1.0 command (used by the copy button). */
    std::string buildLaunchCommand() const;

    /* Static lookup tables shared with the UI. */
    static const std::vector<std::string> &transportFlags();
    static const std::vector<std::string> &transportLabels();
    static const std::vector<std::string> &bufferModeLabels();
    static const std::vector<std::string> &leakyLabels();
    static const std::vector<SinkOption> &sinkOptions();

    std::string host;
    int port;
    std::string path;
    int transport;              /* index into transportFlags() */
    int latency;                /* ms */
    bool dropOnLatency;
    int bufferMode;             /* index into bufferModeLabels() */
    unsigned int queueBuffers;
    unsigned int queueBytes;
    unsigned long long queueTime;   /* ns */
    int leaky;                  /* index into leakyLabels() */
    std::string sinkFactory;
    bool sinkEmbedded;
    bool sync;
};
