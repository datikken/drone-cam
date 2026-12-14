#pragma once

#include <gtk/gtk.h>
#include <string>
#include <vector>

#include "Settings.h"

class MainWindow {
public:
    MainWindow();

    GtkWidget *window() const { return window_; }
    GtkWidget *videoBox() const { return video_box_; }
    GtkWidget *videoPlaceholder() const { return video_placeholder_; }

    /* Read the current UI values into a Settings model. */
    Settings settings() const;

    void setStatus(const std::string &text);
    void setPlaying(bool playing);
    void setRecording(bool recording, bool hasRecording);

    /* Buttons, exposed so the App can connect their signals. */
    GtkWidget *startButton() const { return start_button_; }
    GtkWidget *stopButton() const { return stop_button_; }
    GtkWidget *recordButton() const { return record_button_; }
    GtkWidget *saveButton() const { return save_button_; }
    GtkWidget *copyButton() const { return copy_button_; }

    /* File-chooser dialog for saving a recording; empty string on cancel. */
    std::string promptSaveFilename();

private:
    GtkWidget *buildVideoArea();
    GtkWidget *buildSettingsPanel();
    void populateSinkCombo();

    GtkWidget *window_;
    GtkWidget *video_box_;
    GtkWidget *video_placeholder_;

    GtkWidget *host_entry_;
    GtkWidget *port_spin_;
    GtkWidget *path_entry_;
    GtkWidget *transport_combo_;
    GtkWidget *latency_spin_;
    GtkWidget *drop_on_latency_check_;
    GtkWidget *buffer_mode_combo_;
    GtkWidget *queue_buffers_spin_;
    GtkWidget *queue_bytes_spin_;
    GtkWidget *queue_time_spin_;
    GtkWidget *leaky_combo_;
    GtkWidget *sink_combo_;
    GtkWidget *sync_check_;

    GtkWidget *start_button_;
    GtkWidget *stop_button_;
    GtkWidget *record_button_;
    GtkWidget *save_button_;
    GtkWidget *copy_button_;
    GtkWidget *status_label_;

    std::vector<std::string> sink_factories_;   /* factory per combo index */
    std::vector<bool> sink_embedded_;           /* embedded flag per combo index */
};
