/*
 * drone-cam-viewer
 *
 * A GTK3 + GStreamer viewer for the MediaMTX / MS2106E IP camera stream.
 *
 * The default values mirror the GStreamer pipeline in
 *   start_ms2106e_windows.cmd:
 *
 *   rtspsrc location=rtsp://192.168.66.49:8554/cam \
 *     protocols=udp latency=100 drop-on-latency=true buffer-mode=auto \
 *   ! rtpjpegdepay \
 *   ! queue max-size-buffers=1 max-size-bytes=0 max-size-time=0 leaky=downstream \
 *   ! jpegdec ! videoconvert ! d3d11videosink sync=false
 *
 * d3d11videosink is Windows-only, so on Linux the default is the embedded
 * GtkSink widget; you can switch to GtkGLSink, autovideosink, Xv, Wayland,
 * OpenGL, etc. from the "Video sink" drop-down.
 *
 * Build:  make
 * Run:    ./drone-cam-viewer
 */

#include <gtk/gtk.h>
#include <gst/gst.h>
#include <gst/gstutils.h>
#include <glib.h>
#include <string.h>
#include <stdio.h>

/* ---------------------------------------------------------------------------
 * Settings model. Every field maps to one knob in the UI and one property on
 * the GStreamer pipeline. The initial values are the .cmd file defaults.
 * ------------------------------------------------------------------------- */

typedef struct {
    GtkWidget *window;
    GtkWidget *video_box;          /* container that hosts the embedded sink widget */
    GtkWidget *video_placeholder;  /* shown when the sink opens its own window */

    GtkWidget *host_entry;
    GtkWidget *port_spin;
    GtkWidget *path_entry;
    GtkWidget *transport_combo;
    GtkWidget *latency_spin;
    GtkWidget *drop_on_latency_check;
    GtkWidget *buffer_mode_combo;
    GtkWidget *queue_buffers_spin;
    GtkWidget *queue_bytes_spin;
    GtkWidget *queue_time_spin;
    GtkWidget *leaky_combo;
    GtkWidget *sink_combo;
    GtkWidget *sync_check;

    GtkWidget *start_button;
    GtkWidget *stop_button;
    GtkWidget *status_label;

    GPtrArray *sink_factories;      /* factory name for each sink_combo index */
    gboolean   sink_embedded;       /* whether the selected sink is a GtkWidget */

    GstElement *pipeline;
    GtkWidget  *sink_widget;        /* embedded widget returned by gtksink/gtkglsink */
    guint       bus_watch_id;
} App;

/* rtspsrc transport options. Combo index -> flags string passed to
 * g_object_set("protocols", ...). The .cmd file uses "udp". */
static const char *TRANSPORT_FLAGS[] = {
    "udp",
    "tcp",
    "udp-mcast",
    "tcp+udp",
    "tcp+udp-mcast+udp",
    NULL
};
static const char *TRANSPORT_LABELS[] = {
    "UDP (default, matches .cmd)",
    "TCP (recommended across subnets)",
    "UDP multicast",
    "TCP + UDP",
    "All (tcp+udp-mcast+udp)",
    NULL
};

/* rtspsrc buffer-mode enum. Combo index == enum value. */
static const char *BUFFER_MODE_LABELS[] = {
    "none", "slave", "buffer", "auto", NULL
};

/* queue leaky enum. Combo index == enum value. */
static const char *LEAKY_LABELS[] = {
    "no", "upstream", "downstream", NULL
};

/* Sinks we offer. Embedded sinks render into the Gtk window; the others open
 * their own window (or produce no output in the case of fakesink). Only the
 * factories that are actually installed are added to the drop-down. */
typedef struct {
    const char *factory;
    const char *label;
    gboolean embedded;
} SinkOption;

static const SinkOption SINK_OPTIONS[] = {
    { "gtksink",        "GtkSink (embedded, software)",       TRUE  },
    { "gtkglsink",      "GtkGLSink (embedded, OpenGL)",       TRUE  },
    { "autovideosink",  "Auto (external window)",             FALSE },
    { "xvimagesink",    "Xv (external window)",               FALSE },
    { "ximagesink",     "X11 (external window)",              FALSE },
    { "glimagesink",    "OpenGL (external window)",           FALSE },
    { "waylandsink",    "Wayland (external window)",          FALSE },
    { "d3d11videosink", "Direct3D11 (external, Windows only)",FALSE },
    { "fakesink",       "Fake (no output, for testing)",      FALSE },
    { NULL, NULL, FALSE }
};

/* ---------------------------------------------------------------------------
 * Small helpers
 * ------------------------------------------------------------------------- */

static void
set_bool_property_if_exists (GstElement *element,
                             const char *prop,
                             gboolean     value)
{
    if (g_object_class_find_property (G_OBJECT_GET_CLASS (element), prop))
        g_object_set (element, prop, value, NULL);
}

static void
set_status (App *app, const gchar *text)
{
    gtk_label_set_text (GTK_LABEL (app->status_label), text ? text : "");
}

static void copy_command (GtkButton *button, gpointer data);

static void
update_buttons (App *app)
{
    gboolean playing = (app->pipeline != NULL);
    gtk_widget_set_sensitive (app->start_button, !playing);
    gtk_widget_set_sensitive (app->stop_button, playing);
}

/* ---------------------------------------------------------------------------
 * Sink discovery
 * ------------------------------------------------------------------------- */

static gboolean
factory_available (const char *factory)
{
    GstElementFactory *f = gst_element_factory_find (factory);
    if (f) {
        gst_object_unref (f);
        return TRUE;
    }
    return FALSE;
}

static void
populate_sink_combo (App *app)
{
    app->sink_factories = g_ptr_array_new_with_free_func (g_free);
    int default_index = -1;
    int idx = 0;

    for (int i = 0; SINK_OPTIONS[i].factory; i++) {
        if (!factory_available (SINK_OPTIONS[i].factory))
            continue;

        gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (app->sink_combo),
                                        SINK_OPTIONS[i].label);
        g_ptr_array_add (app->sink_factories, g_strdup (SINK_OPTIONS[i].factory));

        /* Prefer the software embedded sink as the default on Linux. */
        if (default_index < 0 && g_strcmp0 (SINK_OPTIONS[i].factory, "gtksink") == 0)
            default_index = idx;
        if (default_index < 0 && g_strcmp0 (SINK_OPTIONS[i].factory, "gtkglsink") == 0)
            default_index = idx;
        idx++;
    }

    if (default_index < 0 && idx > 0)
        default_index = 0;

    gtk_combo_box_set_active (GTK_COMBO_BOX (app->sink_combo), default_index);
}

static const char *
selected_sink_factory (App *app)
{
    gint i = gtk_combo_box_get_active (GTK_COMBO_BOX (app->sink_combo));
    if (i < 0 || i >= (gint) app->sink_factories->len)
        return NULL;
    return (const char *) g_ptr_array_index (app->sink_factories, i);
}

static gboolean
selected_sink_is_embedded (App *app)
{
    const char *factory = selected_sink_factory (app);
    if (!factory)
        return FALSE;
    for (int i = 0; SINK_OPTIONS[i].factory; i++)
        if (g_strcmp0 (SINK_OPTIONS[i].factory, factory) == 0)
            return SINK_OPTIONS[i].embedded;
    return FALSE;
}

/* ---------------------------------------------------------------------------
 * Pipeline construction / teardown
 * ------------------------------------------------------------------------- */

static gchar *
build_uri (App *app)
{
    const gchar *host = gtk_entry_get_text (GTK_ENTRY (app->host_entry));
    gint port = gtk_spin_button_get_value_as_int (GTK_SPIN_BUTTON (app->port_spin));
    const gchar *path = gtk_entry_get_text (GTK_ENTRY (app->path_entry));

    gchar *trimmed = g_strdup (path ? path : "");
    g_strstrip (trimmed);
    gchar *p = trimmed;
    while (*p == '/')
        p++;

    gchar *uri = g_strdup_printf ("rtsp://%s:%d/%s", host, port, p);
    g_free (trimmed);
    return uri;
}

static gchar *
build_launch_command (App *app)
{
    gchar *uri = build_uri (app);

    const gchar *transport = TRANSPORT_FLAGS[
        gtk_combo_box_get_active (GTK_COMBO_BOX (app->transport_combo))];
    gint latency = gtk_spin_button_get_value_as_int (GTK_SPIN_BUTTON (app->latency_spin));
    gboolean drop = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (app->drop_on_latency_check));
    gint buffer_mode = gtk_combo_box_get_active (GTK_COMBO_BOX (app->buffer_mode_combo));

    guint qb  = (guint) gtk_spin_button_get_value (GTK_SPIN_BUTTON (app->queue_buffers_spin));
    guint qby = (guint) gtk_spin_button_get_value (GTK_SPIN_BUTTON (app->queue_bytes_spin));
    guint64 qt = (guint64) gtk_spin_button_get_value (GTK_SPIN_BUTTON (app->queue_time_spin));
    gint leaky = gtk_combo_box_get_active (GTK_COMBO_BOX (app->leaky_combo));

    gboolean sync = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (app->sync_check));
    const char *sink = selected_sink_factory (app);
    if (!sink)
        sink = "autovideosink";

    GString *s = g_string_new (NULL);
    g_string_append_printf (s,
        "gst-launch-1.0 -q rtspsrc location=%s protocols=%s latency=%d "
        "drop-on-latency=%s buffer-mode=%s",
        uri, transport, latency,
        drop ? "true" : "false",
        BUFFER_MODE_LABELS[buffer_mode]);
    g_string_append_printf (s,
        " ! rtpjpegdepay ! queue max-size-buffers=%u max-size-bytes=%u "
        "max-size-time=%" G_GUINT64_FORMAT " leaky=%s",
        qb, qby, qt, LEAKY_LABELS[leaky]);
    g_string_append (s, " ! jpegdec ! videoconvert");
    if (g_strcmp0 (sink, "gtksink") == 0)
        g_string_append (s, " ! capsfilter caps=video/x-raw,format=BGRx");
    else if (g_strcmp0 (sink, "gtkglsink") == 0)
        g_string_append (s, " ! glupload ! glcolorconvert");
    g_string_append_printf (s, " ! %s sync=%s", sink, sync ? "true" : "false");

    g_free (uri);
    return g_string_free (s, FALSE);
}

/* rtspsrc exposes a dynamic source pad once the stream is described. Link it
 * to the RTP/JPEG depayloader when it appears. */
static void
on_pad_added (GstElement *rtspsrc, GstPad *pad, gpointer user_data)
{
    (void) rtspsrc;
    GstElement *depay = GST_ELEMENT (user_data);
    GstPad *sinkpad = gst_element_get_static_pad (depay, "sink");
    if (!sinkpad)
        return;

    if (gst_pad_is_linked (sinkpad)) {
        gst_object_unref (sinkpad);
        return;
    }

    GstCaps *caps = gst_pad_get_current_caps (pad);
    if (!caps)
        caps = gst_pad_query_caps (pad, NULL);

    if (caps) {
        GstStructure *st = gst_caps_get_structure (caps, 0);
        const gchar *name = gst_structure_get_name (st);
        if (name && g_str_has_prefix (name, "application/x-rtp")) {
            GstPadLinkReturn ret = gst_pad_link (pad, sinkpad);
            if (ret != GST_PAD_LINK_OK)
                g_printerr ("Failed to link rtspsrc -> rtpjpegdepay (%d)\n", ret);
        }
        gst_caps_unref (caps);
    }

    gst_object_unref (sinkpad);
}

static void
stop_pipeline (App *app)
{
    if (app->bus_watch_id) {
        g_source_remove (app->bus_watch_id);
        app->bus_watch_id = 0;
    }

    if (app->pipeline) {
        gst_element_set_state (app->pipeline, GST_STATE_NULL);
        gst_object_unref (app->pipeline);
        app->pipeline = NULL;
    }

    if (app->sink_widget) {
        gtk_container_remove (GTK_CONTAINER (app->video_box), app->sink_widget);
        g_object_unref (app->sink_widget);
        app->sink_widget = NULL;
    }

    gtk_widget_show (app->video_placeholder);
    update_buttons (app);
}

static gboolean
bus_callback (GstBus *bus, GstMessage *msg, gpointer data)
{
    (void) bus;
    App *app = data;

    switch (GST_MESSAGE_TYPE (msg)) {
    case GST_MESSAGE_ERROR: {
        GError *err = NULL;
        gchar *dbg = NULL;
        gst_message_parse_error (msg, &err, &dbg);
        gchar *txt = g_strdup_printf ("Error: %s", err ? err->message : "unknown");
        set_status (app, txt);
        g_printerr ("GStreamer error: %s\n%s\n", txt, dbg ? dbg : "");
        g_free (txt);
        if (err) g_error_free (err);
        g_free (dbg);
        stop_pipeline (app);
        break;
    }
    case GST_MESSAGE_EOS:
        set_status (app, "End of stream.");
        stop_pipeline (app);
        break;
    case GST_MESSAGE_WARNING: {
        GError *warn = NULL;
        gchar *dbg = NULL;
        gst_message_parse_warning (msg, &warn, &dbg);
        gchar *txt = g_strdup_printf ("Warning: %s", warn ? warn->message : "unknown");
        set_status (app, txt);
        g_free (txt);
        if (warn) g_error_free (warn);
        g_free (dbg);
        break;
    }
    default:
        break;
    }
    return TRUE;
}

static gboolean
start_pipeline (App *app)
{
    stop_pipeline (app);

    gchar *uri = build_uri (app);
    const gchar *transport = TRANSPORT_FLAGS[
        gtk_combo_box_get_active (GTK_COMBO_BOX (app->transport_combo))];
    gint latency = gtk_spin_button_get_value_as_int (GTK_SPIN_BUTTON (app->latency_spin));
    gboolean drop = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (app->drop_on_latency_check));
    gint buffer_mode = gtk_combo_box_get_active (GTK_COMBO_BOX (app->buffer_mode_combo));

    guint qb  = (guint) gtk_spin_button_get_value (GTK_SPIN_BUTTON (app->queue_buffers_spin));
    guint qby = (guint) gtk_spin_button_get_value (GTK_SPIN_BUTTON (app->queue_bytes_spin));
    guint64 qt = (guint64) gtk_spin_button_get_value (GTK_SPIN_BUTTON (app->queue_time_spin));
    gint leaky = gtk_combo_box_get_active (GTK_COMBO_BOX (app->leaky_combo));

    gboolean sync = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (app->sync_check));
    const char *sink_factory = selected_sink_factory (app);
    if (!sink_factory) {
        set_status (app, "No video sink selected.");
        g_free (uri);
        return FALSE;
    }

    GstElement *pipeline = gst_pipeline_new ("pipeline");
    GstElement *rtspsrc  = gst_element_factory_make ("rtspsrc", "src");
    GstElement *depay    = gst_element_factory_make ("rtpjpegdepay", "depay");
    GstElement *queue    = gst_element_factory_make ("queue", "queue");
    GstElement *dec      = gst_element_factory_make ("jpegdec", "dec");
    GstElement *conv     = gst_element_factory_make ("videoconvert", "conv");
    GstElement *sink     = gst_element_factory_make (sink_factory, "sink");

    if (!pipeline || !rtspsrc || !depay || !queue || !dec || !conv || !sink) {
        set_status (app, "Failed to create pipeline elements.");
        if (pipeline) gst_object_unref (pipeline);
        if (rtspsrc) gst_object_unref (rtspsrc);
        if (depay) gst_object_unref (depay);
        if (queue) gst_object_unref (queue);
        if (dec) gst_object_unref (dec);
        if (conv) gst_object_unref (conv);
        if (sink) gst_object_unref (sink);
        g_free (uri);
        return FALSE;
    }

    gst_bin_add_many (GST_BIN (pipeline), rtspsrc, depay, queue, dec, conv, NULL);

    g_signal_connect (rtspsrc, "pad-added", G_CALLBACK (on_pad_added), depay);

    if (!gst_element_link_many (depay, queue, dec, conv, NULL)) {
        set_status (app, "Failed to link decode chain.");
        gst_object_unref (pipeline);
        g_free (uri);
        return FALSE;
    }

    /* Optional downstream elements depending on the selected sink. */
    gboolean embedded = selected_sink_is_embedded (app);
    if (g_strcmp0 (sink_factory, "gtksink") == 0) {
        GstElement *capsfilter = gst_element_factory_make ("capsfilter", "capsfilter");
        GstCaps *caps = gst_caps_from_string ("video/x-raw,format=BGRx");
        g_object_set (capsfilter, "caps", caps, NULL);
        gst_caps_unref (caps);
        gst_bin_add (GST_BIN (pipeline), capsfilter);
        gst_bin_add (GST_BIN (pipeline), sink);
        if (!gst_element_link_many (conv, capsfilter, sink, NULL)) {
            set_status (app, "Failed to link GtkSink.");
            gst_object_unref (pipeline);
            g_free (uri);
            return FALSE;
        }
    } else if (g_strcmp0 (sink_factory, "gtkglsink") == 0) {
        GstElement *glupload = gst_element_factory_make ("glupload", "glupload");
        GstElement *glcc = gst_element_factory_make ("glcolorconvert", "glcolorconvert");
        if (!glupload || !glcc) {
            set_status (app, "GL elements (glupload/glcolorconvert) are missing.");
            if (glupload) gst_object_unref (glupload);
            if (glcc) gst_object_unref (glcc);
            gst_object_unref (pipeline);
            g_free (uri);
            return FALSE;
        }
        gst_bin_add (GST_BIN (pipeline), glupload);
        gst_bin_add (GST_BIN (pipeline), glcc);
        gst_bin_add (GST_BIN (pipeline), sink);
        if (!gst_element_link_many (conv, glupload, glcc, sink, NULL)) {
            set_status (app, "Failed to link GtkGLSink.");
            gst_object_unref (pipeline);
            g_free (uri);
            return FALSE;
        }
    } else {
        gst_bin_add (GST_BIN (pipeline), sink);
        if (!gst_element_link (conv, sink)) {
            set_status (app, "Failed to link video sink.");
            gst_object_unref (pipeline);
            g_free (uri);
            return FALSE;
        }
    }

    /* Properties from the .cmd file. */
    g_object_set (rtspsrc,
        "location", uri,
        "latency", (guint) latency,
        "drop-on-latency", drop,
        "buffer-mode", buffer_mode,
        NULL);
    /* "protocols" is a flags property; parse the string form ("udp",
     * "tcp+udp", ...) instead of passing a raw pointer as the flags value. */
    gst_util_set_object_arg (G_OBJECT (rtspsrc), "protocols", transport);
    g_object_set (queue,
        "max-size-buffers", qb,
        "max-size-bytes", qby,
        "max-size-time", qt,
        "leaky", leaky,
        NULL);
    set_bool_property_if_exists (sink, "sync", sync);

    /* For embedded sinks, pull the GtkWidget out and drop it into our window. */
    if (embedded) {
        GtkWidget *w = NULL;
        g_object_get (sink, "widget", &w, NULL);
        if (w) {
            app->sink_widget = w;
            gtk_widget_set_hexpand (w, TRUE);
            gtk_widget_set_vexpand (w, TRUE);
            gtk_box_pack_start (GTK_BOX (app->video_box), w, TRUE, TRUE, 0);
            gtk_widget_show (w);
            gtk_widget_hide (app->video_placeholder);
        }
    }

    app->pipeline = pipeline;

    GstBus *bus = gst_pipeline_get_bus (GST_PIPELINE (pipeline));
    app->bus_watch_id = gst_bus_add_watch (bus, bus_callback, app);
    gst_object_unref (bus);

    if (gst_element_set_state (pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        set_status (app, "Failed to start playback.");
        stop_pipeline (app);
        g_free (uri);
        return FALSE;
    }

    gchar *status = g_strdup_printf ("Playing %s (sink: %s)", uri, sink_factory);
    set_status (app, status);
    g_free (status);
    g_free (uri);

    update_buttons (app);
    return TRUE;
}

/* ---------------------------------------------------------------------------
 * UI construction
 * ------------------------------------------------------------------------- */

/* GTK signal callbacks receive the emitting widget as the first argument and
 * the user data as the second. Wrap the pipeline helpers so the App pointer
 * ends up in the right place. */
static void
on_start_clicked (GtkButton *button, gpointer data)
{
    (void) button;
    start_pipeline (data);
}

static void
on_stop_clicked (GtkButton *button, gpointer data)
{
    (void) button;
    stop_pipeline (data);
}

static void
add_row (GtkGrid *grid, int row, const char *label, GtkWidget *widget)
{
    GtkWidget *l = gtk_label_new (label);
    gtk_widget_set_halign (l, GTK_ALIGN_START);
    gtk_widget_set_hexpand (widget, TRUE);
    gtk_grid_attach (grid, l, 0, row, 1, 1);
    gtk_grid_attach (grid, widget, 1, row, 1, 1);
}

static GtkWidget *
build_settings_panel (App *app)
{
    GtkWidget *panel = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_size_request (panel, 360, -1);

    GtkWidget *heading = gtk_label_new ("Stream settings");
    gtk_widget_set_halign (heading, GTK_ALIGN_START);
    PangoAttrList *attrs = pango_attr_list_new ();
    pango_attr_list_insert (attrs, pango_attr_weight_new (PANGO_WEIGHT_BOLD));
    gtk_label_set_attributes (GTK_LABEL (heading), attrs);
    pango_attr_list_unref (attrs);
    gtk_box_pack_start (GTK_BOX (panel), heading, FALSE, FALSE, 0);

    GtkWidget *grid = gtk_grid_new ();
    gtk_grid_set_row_spacing (GTK_GRID (grid), 6);
    gtk_grid_set_column_spacing (GTK_GRID (grid), 8);
    gtk_box_pack_start (GTK_BOX (panel), grid, FALSE, FALSE, 0);

    int row = 0;

    app->host_entry = gtk_entry_new ();
    gtk_entry_set_text (GTK_ENTRY (app->host_entry), "192.168.66.49");
    add_row (GTK_GRID (grid), row++, "Host (PI_IP)", app->host_entry);

    app->port_spin = gtk_spin_button_new_with_range (1, 65535, 1);
    gtk_spin_button_set_value (GTK_SPIN_BUTTON (app->port_spin), 8554);
    add_row (GTK_GRID (grid), row++, "Port", app->port_spin);

    app->path_entry = gtk_entry_new ();
    gtk_entry_set_text (GTK_ENTRY (app->path_entry), "cam");
    add_row (GTK_GRID (grid), row++, "Stream path", app->path_entry);

    app->transport_combo = gtk_combo_box_text_new ();
    for (int i = 0; TRANSPORT_LABELS[i]; i++)
        gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (app->transport_combo),
                                        TRANSPORT_LABELS[i]);
    gtk_combo_box_set_active (GTK_COMBO_BOX (app->transport_combo), 0); /* udp */
    add_row (GTK_GRID (grid), row++, "RTSP transport", app->transport_combo);

    app->latency_spin = gtk_spin_button_new_with_range (0, 10000, 1);
    gtk_spin_button_set_value (GTK_SPIN_BUTTON (app->latency_spin), 100);
    add_row (GTK_GRID (grid), row++, "Latency (ms)", app->latency_spin);

    app->drop_on_latency_check = gtk_check_button_new_with_label ("Drop on latency");
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (app->drop_on_latency_check), TRUE);
    add_row (GTK_GRID (grid), row++, "", app->drop_on_latency_check);

    app->buffer_mode_combo = gtk_combo_box_text_new ();
    for (int i = 0; BUFFER_MODE_LABELS[i]; i++)
        gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (app->buffer_mode_combo),
                                        BUFFER_MODE_LABELS[i]);
    gtk_combo_box_set_active (GTK_COMBO_BOX (app->buffer_mode_combo), 3); /* auto */
    add_row (GTK_GRID (grid), row++, "Buffer mode", app->buffer_mode_combo);

    GtkWidget *queue_heading = gtk_label_new ("Queue (low-latency)");
    gtk_widget_set_halign (queue_heading, GTK_ALIGN_START);
    PangoAttrList *qattrs = pango_attr_list_new ();
    pango_attr_list_insert (qattrs, pango_attr_weight_new (PANGO_WEIGHT_BOLD));
    gtk_label_set_attributes (GTK_LABEL (queue_heading), qattrs);
    pango_attr_list_unref (qattrs);
    gtk_grid_attach (GTK_GRID (grid), queue_heading, 0, row++, 2, 1);

    app->queue_buffers_spin = gtk_spin_button_new_with_range (0, 100000, 1);
    gtk_spin_button_set_value (GTK_SPIN_BUTTON (app->queue_buffers_spin), 1);
    add_row (GTK_GRID (grid), row++, "max-size-buffers", app->queue_buffers_spin);

    app->queue_bytes_spin = gtk_spin_button_new_with_range (0, 1000000000, 1);
    gtk_spin_button_set_value (GTK_SPIN_BUTTON (app->queue_bytes_spin), 0);
    add_row (GTK_GRID (grid), row++, "max-size-bytes", app->queue_bytes_spin);

    app->queue_time_spin = gtk_spin_button_new_with_range (0, 100000000000.0, 1);
    gtk_spin_button_set_value (GTK_SPIN_BUTTON (app->queue_time_spin), 0);
    add_row (GTK_GRID (grid), row++, "max-size-time (ns)", app->queue_time_spin);

    app->leaky_combo = gtk_combo_box_text_new ();
    for (int i = 0; LEAKY_LABELS[i]; i++)
        gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (app->leaky_combo),
                                        LEAKY_LABELS[i]);
    gtk_combo_box_set_active (GTK_COMBO_BOX (app->leaky_combo), 2); /* downstream */
    add_row (GTK_GRID (grid), row++, "leaky", app->leaky_combo);

    GtkWidget *sink_heading = gtk_label_new ("Output");
    gtk_widget_set_halign (sink_heading, GTK_ALIGN_START);
    PangoAttrList *sattrs = pango_attr_list_new ();
    pango_attr_list_insert (sattrs, pango_attr_weight_new (PANGO_WEIGHT_BOLD));
    gtk_label_set_attributes (GTK_LABEL (sink_heading), sattrs);
    pango_attr_list_unref (sattrs);
    gtk_grid_attach (GTK_GRID (grid), sink_heading, 0, row++, 2, 1);

    app->sink_combo = gtk_combo_box_text_new ();
    populate_sink_combo (app);
    add_row (GTK_GRID (grid), row++, "Video sink", app->sink_combo);

    app->sync_check = gtk_check_button_new_with_label ("Sync to clock (disable for low latency)");
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (app->sync_check), FALSE);
    add_row (GTK_GRID (grid), row++, "", app->sync_check);

    gtk_box_pack_start (GTK_BOX (panel), gtk_separator_new (GTK_ORIENTATION_HORIZONTAL),
                        FALSE, FALSE, 4);

    GtkWidget *button_box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
    app->start_button = gtk_button_new_with_label ("Start");
    app->stop_button = gtk_button_new_with_label ("Stop");
    gtk_box_pack_start (GTK_BOX (button_box), app->start_button, TRUE, TRUE, 0);
    gtk_box_pack_start (GTK_BOX (button_box), app->stop_button, TRUE, TRUE, 0);
    gtk_box_pack_start (GTK_BOX (panel), button_box, FALSE, FALSE, 0);

    GtkWidget *copy_button = gtk_button_new_with_label ("Copy gst-launch command");
    gtk_box_pack_start (GTK_BOX (panel), copy_button, FALSE, FALSE, 0);

    g_signal_connect (app->start_button, "clicked", G_CALLBACK (on_start_clicked), app);
    g_signal_connect (app->stop_button, "clicked", G_CALLBACK (on_stop_clicked), app);
    g_signal_connect (copy_button, "clicked", G_CALLBACK (copy_command), app);

    gtk_widget_set_sensitive (app->stop_button, FALSE);

    return panel;
}

static void
copy_command (GtkButton *button, gpointer data)
{
    (void) button;
    App *app = data;
    gchar *cmd = build_launch_command (app);
    GtkClipboard *clip = gtk_clipboard_get (GDK_SELECTION_CLIPBOARD);
    gtk_clipboard_set_text (clip, cmd, -1);
    set_status (app, "Command copied to clipboard.");
    g_free (cmd);
}

static GtkWidget *
build_video_area (App *app)
{
    GtkWidget *frame = gtk_frame_new ("Video");
    app->video_box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request (app->video_box, 640, 480);
    gtk_container_add (GTK_CONTAINER (frame), app->video_box);

    app->video_placeholder = gtk_label_new ("Press Start to connect.\n"
                                            "External sinks open in their own window.");
    gtk_widget_set_halign (app->video_placeholder, GTK_ALIGN_CENTER);
    gtk_widget_set_valign (app->video_placeholder, GTK_ALIGN_CENTER);
    gtk_box_pack_start (GTK_BOX (app->video_box), app->video_placeholder, TRUE, TRUE, 0);
    gtk_widget_show (app->video_placeholder);

    return frame;
}

static void
on_destroy (GtkWidget *widget, gpointer data)
{
    (void) widget;
    App *app = data;
    stop_pipeline (app);
    if (app->sink_factories)
        g_ptr_array_unref (app->sink_factories);
    gtk_main_quit ();
}

static gboolean
autostart_cb (gpointer data)
{
    start_pipeline (data);
    return G_SOURCE_REMOVE;
}

int
main (int argc, char **argv)
{
    gst_init (&argc, &argv);
    gtk_init (&argc, &argv);

    App app;
    memset (&app, 0, sizeof (app));

    app.window = gtk_window_new (GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title (GTK_WINDOW (app.window), "Drone Cam Viewer (GStreamer)");
    gtk_window_set_default_size (GTK_WINDOW (app.window), 1040, 620);

    GtkWidget *main_box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);

    GtkWidget *video_area = build_video_area (&app);
    gtk_widget_set_hexpand (video_area, TRUE);
    gtk_widget_set_vexpand (video_area, TRUE);
    gtk_box_pack_start (GTK_BOX (main_box), video_area, TRUE, TRUE, 0);

    GtkWidget *settings = build_settings_panel (&app);
    gtk_box_pack_start (GTK_BOX (main_box), settings, FALSE, FALSE, 0);

    app.status_label = gtk_label_new ("Ready.");
    gtk_widget_set_halign (app.status_label, GTK_ALIGN_START);
    gtk_label_set_ellipsize (GTK_LABEL (app.status_label), PANGO_ELLIPSIZE_MIDDLE);

    GtkWidget *status_bar = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start (GTK_BOX (status_bar), app.status_label, TRUE, TRUE, 0);

    GtkWidget *outer = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start (GTK_BOX (outer), main_box, TRUE, TRUE, 0);
    gtk_box_pack_start (GTK_BOX (outer), status_bar, FALSE, FALSE, 0);
    gtk_container_add (GTK_CONTAINER (app.window), outer);

    g_signal_connect (app.window, "destroy", G_CALLBACK (on_destroy), &app);

    gtk_widget_show_all (app.window);
    update_buttons (&app);

    if (g_getenv ("DCV_AUTOSTART"))
        g_timeout_add (800, autostart_cb, &app);

    gtk_main ();
    return 0;
}
