#include "TestHarness.h"
#include "Settings.h"

void registerSettingsTests(TestRegistry &r)
{
    r.add("settings: defaults", []() {
        Settings s;
        ASSERT_EQ(s.host, "192.168.66.49");
        ASSERT_EQ(s.port, 8554);
        ASSERT_EQ(s.path, "cam");
        ASSERT_EQ(s.transport, 0);
        ASSERT_EQ(s.latency, 100);
        ASSERT_TRUE(s.dropOnLatency);
        ASSERT_EQ(s.bufferMode, 3);
        ASSERT_EQ(s.queueBuffers, 1u);
        ASSERT_EQ(s.queueBytes, 0u);
        ASSERT_EQ(s.queueTime, 0ull);
        ASSERT_EQ(s.leaky, 2);
        ASSERT_EQ(s.sinkFactory, "autovideosink");
        ASSERT_FALSE(s.sinkEmbedded);
        ASSERT_FALSE(s.sync);
    });

    r.add("settings: buildUri with plain path", []() {
        Settings s;
        s.path = "cam";
        ASSERT_EQ(s.buildUri(), "rtsp://192.168.66.49:8554/cam");
    });

    r.add("settings: buildUri strips leading slashes", []() {
        Settings s;
        s.path = "///cam";
        ASSERT_EQ(s.buildUri(), "rtsp://192.168.66.49:8554/cam");
    });

    r.add("settings: buildUri with empty path", []() {
        Settings s;
        s.path = "";
        ASSERT_EQ(s.buildUri(), "rtsp://192.168.66.49:8554/");
    });

    r.add("settings: buildUri with custom host/port/nested path", []() {
        Settings s;
        s.host = "10.0.0.5";
        s.port = 9999;
        s.path = "stream/sub/cam";
        ASSERT_EQ(s.buildUri(), "rtsp://10.0.0.5:9999/stream/sub/cam");
    });

    r.add("settings: launch command uses udp defaults", []() {
        Settings s;
        const std::string cmd = s.buildLaunchCommand();
        ASSERT_CONTAINS(cmd, "rtspsrc location=rtsp://192.168.66.49:8554/cam");
        ASSERT_CONTAINS(cmd, "protocols=udp");
        ASSERT_CONTAINS(cmd, "latency=100");
        ASSERT_CONTAINS(cmd, "drop-on-latency=true");
        ASSERT_CONTAINS(cmd, "buffer-mode=auto");
        ASSERT_CONTAINS(cmd, "leaky=downstream");
        ASSERT_CONTAINS(cmd, "sync=false");
    });

    r.add("settings: launch command gtksink adds capsfilter", []() {
        Settings s;
        s.sinkFactory = "gtksink";
        ASSERT_CONTAINS(s.buildLaunchCommand(),
                        "capsfilter caps=video/x-raw,format=BGRx");
    });

    r.add("settings: launch command gtkglsink adds glupload", []() {
        Settings s;
        s.sinkFactory = "gtkglsink";
        ASSERT_CONTAINS(s.buildLaunchCommand(), "glupload ! glcolorconvert");
    });

    r.add("settings: launch command external sink has no capsfilter", []() {
        Settings s;
        s.sinkFactory = "xvimagesink";
        const std::string cmd = s.buildLaunchCommand();
        ASSERT_TRUE(cmd.find("capsfilter") == std::string::npos);
        ASSERT_CONTAINS(cmd, "xvimagesink sync=false");
    });

    r.add("settings: transport tables", []() {
        const auto &flags = Settings::transportFlags();
        const auto &labels = Settings::transportLabels();
        ASSERT_EQ(flags.size(), 5u);
        ASSERT_EQ(flags[0], "udp");
        ASSERT_EQ(flags[1], "tcp");
        ASSERT_EQ(flags[4], "tcp+udp-mcast+udp");
        ASSERT_EQ(labels.size(), flags.size());
    });

    r.add("settings: buffer mode and leaky tables", []() {
        const auto &buf = Settings::bufferModeLabels();
        ASSERT_EQ(buf.size(), 4u);
        ASSERT_EQ(buf[3], "auto");
        const auto &leaky = Settings::leakyLabels();
        ASSERT_EQ(leaky.size(), 3u);
        ASSERT_EQ(leaky[2], "downstream");
    });

    r.add("settings: sink options table", []() {
        const auto &opts = Settings::sinkOptions();
        ASSERT_TRUE(!opts.empty());

        bool found_gtk = false;
        bool found_d3d = false;
        for (const auto &o : opts) {
            if (std::string(o.factory) == "gtksink") {
                found_gtk = true;
                ASSERT_TRUE(o.embedded);
            }
            if (std::string(o.factory) == "d3d11videosink") {
                found_d3d = true;
                ASSERT_FALSE(o.embedded);
            }
        }
        ASSERT_TRUE(found_gtk);
        ASSERT_TRUE(found_d3d);
    });
}
