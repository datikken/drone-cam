#include "Settings.h"

Settings::Settings()
    : host("192.168.66.49"),
      port(8554),
      path("cam"),
      transport(0),
      latency(100),
      dropOnLatency(true),
      bufferMode(3),
      queueBuffers(1),
      queueBytes(0),
      queueTime(0),
      leaky(2),
      sinkFactory("autovideosink"),
      sinkEmbedded(false),
      sync(false)
{
}

std::string Settings::buildUri() const
{
    /* Strip leading slashes from the stream path. */
    std::string p = path;
    std::string::size_type pos = p.find_first_not_of('/');
    p = (pos == std::string::npos) ? std::string() : p.substr(pos);

    return "rtsp://" + host + ":" + std::to_string(port) + "/" + p;
}

std::string Settings::buildLaunchCommand() const
{
    std::string s = "gst-launch-1.0 -q rtspsrc location=" + buildUri()
        + " protocols=" + transportFlags()[transport]
        + " latency=" + std::to_string(latency)
        + " drop-on-latency=" + (dropOnLatency ? "true" : "false")
        + " buffer-mode=" + bufferModeLabels()[bufferMode];

    s += " ! rtpjpegdepay ! queue max-size-buffers=" + std::to_string(queueBuffers)
        + " max-size-bytes=" + std::to_string(queueBytes)
        + " max-size-time=" + std::to_string(queueTime)
        + " leaky=" + leakyLabels()[leaky];

    s += " ! jpegdec ! videoconvert";

    if (sinkFactory == "gtksink")
        s += " ! capsfilter caps=video/x-raw,format=BGRx";
    else if (sinkFactory == "gtkglsink")
        s += " ! glupload ! glcolorconvert";

    s += " ! " + sinkFactory + " sync=" + (sync ? "true" : "false");
    return s;
}

const std::vector<std::string> &Settings::transportFlags()
{
    static const std::vector<std::string> v = {
        "udp", "tcp", "udp-mcast", "tcp+udp", "tcp+udp-mcast+udp"
    };
    return v;
}

const std::vector<std::string> &Settings::transportLabels()
{
    static const std::vector<std::string> v = {
        "UDP (default, matches .cmd)",
        "TCP (recommended across subnets)",
        "UDP multicast",
        "TCP + UDP",
        "All (tcp+udp-mcast+udp)"
    };
    return v;
}

const std::vector<std::string> &Settings::bufferModeLabels()
{
    static const std::vector<std::string> v = { "none", "slave", "buffer", "auto" };
    return v;
}

const std::vector<std::string> &Settings::leakyLabels()
{
    static const std::vector<std::string> v = { "no", "upstream", "downstream" };
    return v;
}

const std::vector<SinkOption> &Settings::sinkOptions()
{
    static const std::vector<SinkOption> v = {
        { "gtksink",        "GtkSink (embedded, software)",        true  },
        { "gtkglsink",      "GtkGLSink (embedded, OpenGL)",        true  },
        { "autovideosink",  "Auto (external window)",              false },
        { "xvimagesink",    "Xv (external window)",                false },
        { "ximagesink",     "X11 (external window)",               false },
        { "glimagesink",    "OpenGL (external window)",            false },
        { "waylandsink",    "Wayland (external window)",           false },
        { "d3d11videosink", "Direct3D11 (external, Windows only)", false },
        { "fakesink",       "Fake (no output, for testing)",       false },
    };
    return v;
}
