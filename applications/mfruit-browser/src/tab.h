// One tab: the start page, a web page, or why there is none. It asks the
// window for what is not its own:
//   "changed"        something that the bars show
//   "progress"       more of the page is there, which is often
//   "scrolled" (gboolean down)
//   "new-tab"        a page opens another: the window gives back its tab
#pragma once

#include <adwaita.h>
#include <webkit/webkit.h>

#include "library.h"

#define BROWSER_TYPE_TAB (browser_tab_get_type())
G_DECLARE_FINAL_TYPE(BrowserTab, browser_tab, BROWSER, TAB, AdwBin)

// start is the widget for the start page, which the tab takes over. from is
// the tab that opened this one, or NULL.
BrowserTab *browser_tab_new(Library *library, WebKitNetworkSession *session, GtkWidget *start, BrowserTab *from);

void browser_tab_open(BrowserTab *self, const char *uri);
// Remembers the address and loads it once the tab is shown.
void browser_tab_open_when_shown(BrowserTab *self, const char *uri, const char *title);
void browser_tab_shown(BrowserTab *self);
void browser_tab_reload(BrowserTab *self);
void browser_tab_back(BrowserTab *self);
gboolean browser_tab_can_go_back(BrowserTab *self);

WebKitWebView *browser_tab_view(BrowserTab *self);
// "" for the start page.
const char *browser_tab_uri(BrowserTab *self);
const char *browser_tab_title(BrowserTab *self);
