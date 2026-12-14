#include <gst/gst.h>
#include <gtk/gtk.h>

#include "App.h"

int main(int argc, char **argv)
{
    gst_init(&argc, &argv);
    gtk_init(&argc, &argv);

    App app;
    return app.run();
}
