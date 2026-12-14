#pragma once

#include <gst/gst.h>

/* Set a gboolean property only if the element actually has it. */
inline void set_bool_property_if_exists(GstElement *element,
                                        const char *prop,
                                        gboolean value)
{
    if (g_object_class_find_property(G_OBJECT_GET_CLASS(element), prop))
        g_object_set(element, prop, value, NULL);
}

/*
 * rtspsrc exposes a dynamic source pad once the stream is described. Link it
 * to the RTP/JPEG depayloader passed as user_data. Shared by both the live
 * view pipeline and the recording pipeline.
 */
inline void link_rtp_pad(GstElement *rtspsrc, GstPad *pad, gpointer depay_ptr)
{
    (void) rtspsrc;
    GstElement *depay = GST_ELEMENT(depay_ptr);
    GstPad *sinkpad = gst_element_get_static_pad(depay, "sink");
    if (!sinkpad)
        return;

    if (gst_pad_is_linked(sinkpad)) {
        gst_object_unref(sinkpad);
        return;
    }

    GstCaps *caps = gst_pad_get_current_caps(pad);
    if (!caps)
        caps = gst_pad_query_caps(pad, NULL);

    if (caps) {
        GstStructure *st = gst_caps_get_structure(caps, 0);
        const gchar *name = gst_structure_get_name(st);
        if (name && g_str_has_prefix(name, "application/x-rtp")) {
            GstPadLinkReturn ret = gst_pad_link(pad, sinkpad);
            if (ret != GST_PAD_LINK_OK)
                g_printerr("Failed to link rtspsrc -> rtpjpegdepay (%d)\n", ret);
        }
        gst_caps_unref(caps);
    }

    gst_object_unref(sinkpad);
}
