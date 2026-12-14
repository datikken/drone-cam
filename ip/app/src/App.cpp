#include "App.h"

#include <gst/gst.h>

App::App()
{
    pipeline_.onStatus = [this](const std::string &text) { window_.setStatus(text); };
    recorder_.onStatus = [this](const std::string &text) { window_.setStatus(text); };

    g_signal_connect(window_.window(), "destroy", G_CALLBACK(App::onDestroy), this);
    g_signal_connect(window_.startButton(), "clicked", G_CALLBACK(App::startClicked), this);
    g_signal_connect(window_.stopButton(), "clicked", G_CALLBACK(App::stopClicked), this);
    g_signal_connect(window_.recordButton(), "clicked", G_CALLBACK(App::recordClicked), this);
    g_signal_connect(window_.saveButton(), "clicked", G_CALLBACK(App::saveClicked), this);
    g_signal_connect(window_.copyButton(), "clicked", G_CALLBACK(App::copyClicked), this);
}

int App::run()
{
    gtk_widget_show_all(window_.window());
    window_.setPlaying(false);
    window_.setRecording(false, false);

    if (g_getenv("DCV_AUTOSTART"))
        g_timeout_add(800, App::autostart, this);

    gtk_main();
    return 0;
}

Settings App::currentSettings() const
{
    return window_.settings();
}

void App::onStartClicked()
{
    pipeline_.start(currentSettings(), window_.videoBox(), window_.videoPlaceholder());
    window_.setPlaying(pipeline_.isPlaying());
}

void App::onStopClicked()
{
    pipeline_.stop();
    window_.setPlaying(false);
}

void App::onRecordClicked()
{
    if (recorder_.isRecording())
        recorder_.stop(false);
    else
        recorder_.start(currentSettings());

    window_.setRecording(recorder_.isRecording(), recorder_.hasRecording());
}

void App::onSaveClicked()
{
    if (recorder_.isRecording())
        recorder_.stop(false);

    if (!recorder_.hasRecording()) {
        window_.setStatus("Nothing recorded yet.");
        return;
    }

    const std::string dest = window_.promptSaveFilename();
    if (dest.empty())
        return; /* cancelled; keep the temp file for a later attempt */

    if (recorder_.save(dest))
        window_.setStatus("Saved recording to " + dest);
    else
        window_.setStatus("Failed to save recording to " + dest);

    window_.setRecording(false, recorder_.hasRecording());
}

void App::onCopyClicked()
{
    const std::string cmd = currentSettings().buildLaunchCommand();
    GtkClipboard *clip = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    gtk_clipboard_set_text(clip, cmd.c_str(), -1);
    window_.setStatus("Command copied to clipboard.");
}

void App::startClicked(GtkButton *, gpointer data)
{
    static_cast<App *>(data)->onStartClicked();
}

void App::stopClicked(GtkButton *, gpointer data)
{
    static_cast<App *>(data)->onStopClicked();
}

void App::recordClicked(GtkButton *, gpointer data)
{
    static_cast<App *>(data)->onRecordClicked();
}

void App::saveClicked(GtkButton *, gpointer data)
{
    static_cast<App *>(data)->onSaveClicked();
}

void App::copyClicked(GtkButton *, gpointer data)
{
    static_cast<App *>(data)->onCopyClicked();
}

void App::onDestroy(GtkWidget *, gpointer data)
{
    App *self = static_cast<App *>(data);
    self->pipeline_.stop();
    self->recorder_.discard();
    gtk_main_quit();
}

gboolean App::autostart(gpointer data)
{
    static_cast<App *>(data)->onStartClicked();
    return G_SOURCE_REMOVE;
}
