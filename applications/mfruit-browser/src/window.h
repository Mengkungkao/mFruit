// The browser's window, in one of three forms after its size: like a phone's
// (the address at the bottom), slim (a small screen on its side) and wide.
#pragma once

#include <adwaita.h>
#include <webkit/webkit.h>

#include "library.h"

#define BROWSER_TYPE_WINDOW (browser_window_get_type())
G_DECLARE_FINAL_TYPE(BrowserWindow, browser_window, BROWSER, WINDOW, AdwApplicationWindow)

GtkWidget *browser_window_new(AdwApplication *app, Library *library, WebKitNetworkSession *session);

// Opens the address in a tab of its own, or in the one there is when that
// shows the start page. NULL: a new start page.
void browser_window_open(BrowserWindow *self, const char *uri);
// The tabs that were open last time; the start page if there were none.
void browser_window_open_again(BrowserWindow *self);
