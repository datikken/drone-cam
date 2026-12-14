#include "MainWindow.h"

#include <gst/gst.h>
#include <cstring>

namespace {

gboolean factory_available(const char *factory)
{
    GstElementFactory *f = gst_element_factory_find(factory);
    if (f) {
        gst_object_unref(f);
        return TRUE;
    }
    return FALSE;
}

GtkWidget *bold_label(const char *text)
{
    GtkWidget *l = gtk_label_new(text);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    PangoAttrList *attrs = pango_attr_list_new();
    pango_attr_list_insert(attrs, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
    gtk_label_set_attributes(GTK_LABEL(l), attrs);
    pango_attr_list_unref(attrs);
    return l;
}

void add_row(GtkGrid *grid, int row, const char *label, GtkWidget *widget)
{
    GtkWidget *l = gtk_label_new(label);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    gtk_widget_set_hexpand(widget, TRUE);
    gtk_grid_attach(grid, l, 0, row, 1, 1);
    gtk_grid_attach(grid, widget, 1, row, 1, 1);
}

} // namespace

MainWindow::MainWindow()
{
    window_ = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window_), "Drone Cam Viewer (GStreamer)");
    gtk_window_set_default_size(GTK_WINDOW(window_), 1040, 620);

    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);

    GtkWidget *video_frame = buildVideoArea();
    gtk_widget_set_hexpand(video_frame, TRUE);
    gtk_widget_set_vexpand(video_frame, TRUE);
    gtk_box_pack_start(GTK_BOX(main_box), video_frame, TRUE, TRUE, 0);

    GtkWidget *settings = buildSettingsPanel();
    gtk_box_pack_start(GTK_BOX(main_box), settings, FALSE, FALSE, 0);

    status_label_ = gtk_label_new("Ready.");
    gtk_widget_set_halign(status_label_, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(status_label_), PANGO_ELLIPSIZE_MIDDLE);

    GtkWidget *status_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(status_bar), status_label_, TRUE, TRUE, 0);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start(GTK_BOX(outer), main_box, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(outer), status_bar, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(window_), outer);
}

GtkWidget *MainWindow::buildVideoArea()
{
    GtkWidget *frame = gtk_frame_new("Video");
    video_box_ = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(video_box_, 640, 480);
    gtk_container_add(GTK_CONTAINER(frame), video_box_);

    video_placeholder_ = gtk_label_new("Press Start to connect.\n"
                                       "External sinks open in their own window.");
    gtk_widget_set_halign(video_placeholder_, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(video_placeholder_, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(video_box_), video_placeholder_, TRUE, TRUE, 0);
    gtk_widget_show(video_placeholder_);

    return frame;
}

void MainWindow::populateSinkCombo()
{
    const std::vector<SinkOption> &opts = Settings::sinkOptions();
    int default_index = -1;
    int idx = 0;

    for (const SinkOption &o : opts) {
        if (!factory_available(o.factory))
            continue;

        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(sink_combo_), o.label);
        sink_factories_.push_back(o.factory);
        sink_embedded_.push_back(o.embedded);

        if (default_index < 0 && std::strcmp(o.factory, "gtksink") == 0)
            default_index = idx;
        if (default_index < 0 && std::strcmp(o.factory, "gtkglsink") == 0)
            default_index = idx;
        idx++;
    }

    if (default_index < 0 && idx > 0)
        default_index = 0;

    gtk_combo_box_set_active(GTK_COMBO_BOX(sink_combo_), default_index);
}

GtkWidget *MainWindow::buildSettingsPanel()
{
    GtkWidget *panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_size_request(panel, 360, -1);

    gtk_box_pack_start(GTK_BOX(panel), bold_label("Stream settings"), FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_box_pack_start(GTK_BOX(panel), grid, FALSE, FALSE, 0);

    int row = 0;

    host_entry_ = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(host_entry_), "192.168.66.49");
    add_row(GTK_GRID(grid), row++, "Host (PI_IP)", host_entry_);

    port_spin_ = gtk_spin_button_new_with_range(1, 65535, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(port_spin_), 8554);
    add_row(GTK_GRID(grid), row++, "Port", port_spin_);

    path_entry_ = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(path_entry_), "cam");
    add_row(GTK_GRID(grid), row++, "Stream path", path_entry_);

    transport_combo_ = gtk_combo_box_text_new();
    for (const std::string &label : Settings::transportLabels())
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(transport_combo_), label.c_str());
    gtk_combo_box_set_active(GTK_COMBO_BOX(transport_combo_), 0); /* udp */
    add_row(GTK_GRID(grid), row++, "RTSP transport", transport_combo_);

    latency_spin_ = gtk_spin_button_new_with_range(0, 10000, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(latency_spin_), 100);
    add_row(GTK_GRID(grid), row++, "Latency (ms)", latency_spin_);

    drop_on_latency_check_ = gtk_check_button_new_with_label("Drop on latency");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(drop_on_latency_check_), TRUE);
    add_row(GTK_GRID(grid), row++, "", drop_on_latency_check_);

    buffer_mode_combo_ = gtk_combo_box_text_new();
    for (const std::string &label : Settings::bufferModeLabels())
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(buffer_mode_combo_), label.c_str());
    gtk_combo_box_set_active(GTK_COMBO_BOX(buffer_mode_combo_), 3); /* auto */
    add_row(GTK_GRID(grid), row++, "Buffer mode", buffer_mode_combo_);

    gtk_grid_attach(GTK_GRID(grid), bold_label("Queue (low-latency)"), 0, row++, 2, 1);

    queue_buffers_spin_ = gtk_spin_button_new_with_range(0, 100000, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(queue_buffers_spin_), 1);
    add_row(GTK_GRID(grid), row++, "max-size-buffers", queue_buffers_spin_);

    queue_bytes_spin_ = gtk_spin_button_new_with_range(0, 1000000000, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(queue_bytes_spin_), 0);
    add_row(GTK_GRID(grid), row++, "max-size-bytes", queue_bytes_spin_);

    queue_time_spin_ = gtk_spin_button_new_with_range(0, 100000000000.0, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(queue_time_spin_), 0);
    add_row(GTK_GRID(grid), row++, "max-size-time (ns)", queue_time_spin_);

    leaky_combo_ = gtk_combo_box_text_new();
    for (const std::string &label : Settings::leakyLabels())
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(leaky_combo_), label.c_str());
    gtk_combo_box_set_active(GTK_COMBO_BOX(leaky_combo_), 2); /* downstream */
    add_row(GTK_GRID(grid), row++, "leaky", leaky_combo_);

    gtk_grid_attach(GTK_GRID(grid), bold_label("Output"), 0, row++, 2, 1);

    sink_combo_ = gtk_combo_box_text_new();
    populateSinkCombo();
    add_row(GTK_GRID(grid), row++, "Video sink", sink_combo_);

    sync_check_ = gtk_check_button_new_with_label("Sync to clock (disable for low latency)");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(sync_check_), FALSE);
    add_row(GTK_GRID(grid), row++, "", sync_check_);

    gtk_box_pack_start(GTK_BOX(panel), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),
                       FALSE, FALSE, 4);

    GtkWidget *button_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    start_button_ = gtk_button_new_with_label("Start");
    stop_button_ = gtk_button_new_with_label("Stop");
    gtk_box_pack_start(GTK_BOX(button_box), start_button_, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(button_box), stop_button_, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(panel), button_box, FALSE, FALSE, 0);

    GtkWidget *record_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    record_button_ = gtk_button_new_with_label("Record");
    save_button_ = gtk_button_new_with_label("Save...");
    gtk_box_pack_start(GTK_BOX(record_box), record_button_, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(record_box), save_button_, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(panel), record_box, FALSE, FALSE, 0);

    copy_button_ = gtk_button_new_with_label("Copy gst-launch command");
    gtk_box_pack_start(GTK_BOX(panel), copy_button_, FALSE, FALSE, 0);

    gtk_widget_set_sensitive(stop_button_, FALSE);
    gtk_widget_set_sensitive(save_button_, FALSE);

    return panel;
}

Settings MainWindow::settings() const
{
    Settings s;
    s.host = gtk_entry_get_text(GTK_ENTRY(host_entry_));
    s.port = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(port_spin_));
    s.path = gtk_entry_get_text(GTK_ENTRY(path_entry_));
    s.transport = gtk_combo_box_get_active(GTK_COMBO_BOX(transport_combo_));
    s.latency = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(latency_spin_));
    s.dropOnLatency = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(drop_on_latency_check_));
    s.bufferMode = gtk_combo_box_get_active(GTK_COMBO_BOX(buffer_mode_combo_));
    s.queueBuffers = (unsigned int) gtk_spin_button_get_value(GTK_SPIN_BUTTON(queue_buffers_spin_));
    s.queueBytes = (unsigned int) gtk_spin_button_get_value(GTK_SPIN_BUTTON(queue_bytes_spin_));
    s.queueTime = (unsigned long long) gtk_spin_button_get_value(GTK_SPIN_BUTTON(queue_time_spin_));
    s.leaky = gtk_combo_box_get_active(GTK_COMBO_BOX(leaky_combo_));
    s.sync = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(sync_check_));

    gint i = gtk_combo_box_get_active(GTK_COMBO_BOX(sink_combo_));
    if (i >= 0 && i < (gint) sink_factories_.size()) {
        s.sinkFactory = sink_factories_[i];
        s.sinkEmbedded = sink_embedded_[i];
    }
    return s;
}

void MainWindow::setStatus(const std::string &text)
{
    gtk_label_set_text(GTK_LABEL(status_label_), text.c_str());
}

void MainWindow::setPlaying(bool playing)
{
    gtk_widget_set_sensitive(start_button_, !playing);
    gtk_widget_set_sensitive(stop_button_, playing);
}

void MainWindow::setRecording(bool recording, bool hasRecording)
{
    gtk_button_set_label(GTK_BUTTON(record_button_),
                         recording ? "Stop recording" : "Record");
    gtk_widget_set_sensitive(save_button_, hasRecording);
}

std::string MainWindow::promptSaveFilename()
{
    GtkWidget *dialog = gtk_file_chooser_dialog_new("Save recording",
        GTK_WINDOW(window_),
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Save", GTK_RESPONSE_ACCEPT,
        NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "drone-cam-recording.avi");

    std::string result;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        gchar *dest = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        if (dest) {
            result = dest;
            g_free(dest);
        }
    }

    gtk_widget_destroy(dialog);
    return result;
}
