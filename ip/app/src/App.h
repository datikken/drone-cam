#pragma once

#include "MainWindow.h"
#include "VideoPipeline.h"
#include "GstRecorder.h"

/*
 * Application controller. Owns the UI, the live-view pipeline and the
 * recorder, and wires the UI signals to the appropriate actions.
 */
class App {
public:
    App();

    int run();

private:
    Settings currentSettings() const;

    void onStartClicked();
    void onStopClicked();
    void onRecordClicked();
    void onSaveClicked();
    void onCopyClicked();

    /* GTK signal thunks (static members so they can reach private methods). */
    static void startClicked(GtkButton *, gpointer);
    static void stopClicked(GtkButton *, gpointer);
    static void recordClicked(GtkButton *, gpointer);
    static void saveClicked(GtkButton *, gpointer);
    static void copyClicked(GtkButton *, gpointer);
    static void onDestroy(GtkWidget *, gpointer);
    static gboolean autostart(gpointer);

    MainWindow window_;
    VideoPipeline pipeline_;
    GstRecorder recorder_;
};
