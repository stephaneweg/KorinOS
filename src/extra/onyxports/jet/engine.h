//
// web/engine.h -- what the browser's window (main.cpp, the "chrome") asks of the page engine. Two
// implementations: engine_webkit.cpp (WebKit2 through its C API and the Onyx view: the real browser,
// built by tools/webkit/build-web.sh with the POSIX toolchain) and engine_mock.cpp (a picture for a
// page: the desktop simulator, tools/tests/desktop_sim, where the window is tried and photographed).
//
// The engine draws into the window's canvas (0x00RRGGBB) and calls the chrome back through
// EngineClient. Everything happens on the window's thread: the chrome calls engine_cycle () from
// its loop (Root::onTick) and the engine runs its own work there.
//
// MIT License -- Copyright (c) 2026 Stéphane Wegener and the Onyx contributors (see LICENSE).
//
#ifndef _web_engine_h
#define _web_engine_h

#include <string>

// Korin (src/extra/onyxports/jet): tabs. Each tab is a page of its own, with its own WebKit context (a
// WKContext: its own web process, never shared with another tab; the network process is shared). One tab
// is shown (engine_tab_show): the painting, the input and the calls without a tab id go to it; the calls
// back with a tab id say which tab changed.
//
// What the page tells the window.
struct EngineClient
{
	void (*needsDisplay) (int x, int y, int w, int h);	// the shown tab's pixels changed: engine_paint them
	void (*titleChanged) (int tab, const char *title);	// UTF-8 ("" none)
	void (*urlChanged) (int tab, const char *url);		// the address to show
	void (*loadingChanged) (int tab, bool loading, double progress);	// progress 0..1
	void (*historyChanged) (int tab, bool canBack, bool canForward);
	void (*statusText) (const char *text);			// the link under the pointer in the shown tab ("" none)
	// target=_blank, window.open, a link clicked with the middle button or Ctrl: a new tab after tab
	// (background: a middle or Ctrl click, the tab stays behind)
	void (*openWindow) (int tab, const char *url, bool background);
	void (*loadFailed) (int tab, const char *url, const char *why);
	// The tab's web process ended (a crash, killed, out of memory): the tab is dead (engine_tab_close it;
	// never from inside this call -- it comes from engine_cycle).
	void (*processEnded) (int tab);
	void (*alert) (const char *text);			// window.alert
	bool (*confirm) (const char *text);			// window.confirm
	void (*keyNotHandled) (long key, unsigned mods);	// a key the page did not use: the window's shortcuts
	// A <select>'s list: its items (flags: ENGINE_ITEM_*), the one selected (-1 none), the box
	// (page coordinates). The window answers later with engine_popup_select.
	void (*showPopup) (const char *const *items, const unsigned char *flags, int count, int selected,
			   int x, int y, int w, int h);
	void (*hidePopup) ();
	void (*findResult) (int matches);			// after engine_find: the matches (0: none)
	// A download: ENGINE_DL_* events, its id, its file (path; for FAILED: why), the bytes.
	void (*download) (int id, int event, const char *text, long long done, long long total);
	// A message of the page's console: its level (ENGINE_CONSOLE_*), its text (UTF-8, may hold line
	// ends), its place ("file:line:column", "" none). ENGINE_CONSOLE_CLEAR: a new page starts
	// loading, the console starts again.
	void (*console) (int level, const char *text, const char *where);
	// An <input type=file> asks for a file (26/11/2026): the window's dialog; patterns « *.png;*.jpg » ("" any).
	// -> true and its path in path (size bytes), false: none chosen
	bool (*chooseFile) (char *path, unsigned long size, const char *patterns);
};

enum { ENGINE_CONSOLE_CLEAR = -1, ENGINE_CONSOLE_LOG = 0, ENGINE_CONSOLE_WARNING, ENGINE_CONSOLE_ERROR,
       ENGINE_CONSOLE_DEBUG, ENGINE_CONSOLE_INFO };

enum { ENGINE_ITEM_ENABLED = 1, ENGINE_ITEM_SEPARATOR = 2, ENGINE_ITEM_LABEL = 4 };
enum { ENGINE_DL_STARTED, ENGINE_DL_PROGRESS, ENGINE_DL_FINISHED, ENGINE_DL_FAILED, ENGINE_DL_CANCELLED };

// The program's own role (one program, three roles: docs/08-WEBKIT-PORT.md): true when this run is
// one of WebKit's auxiliary processes; then engine_auxiliary_main () is the whole program.
bool engine_is_auxiliary (int argc, char **argv);
int  engine_auxiliary_main (int argc, char **argv);

// Before engine_init: the page composited by the GPU (its layers in tiles, assembled by the V3D through
// user/Libs/gpucomp: scrolling paints nothing again) instead of painted into one bitmap. The
// browser's window asks for it by default (main.cpp: --nogpu, /etc/web-nogpu); Mail's view does not.
void engine_set_compositing (bool enabled);
// Before engine_init : this run is a web app (webapp.cpp) : the protected contents (EME with a module) are granted,
// a download the user did not start is refused (E58 of the security plan ; the browser asks)
void engine_set_webapp (bool on);
// Who shows the compositor's picture without a copy: its shared buffer (buffer, pitch in bytes, the
// picture at offset), what changed; buffer -1: compositing left. Answers 0 if it cannot: the picture is
// painted (engine_paint).
void engine_set_frame_client (int (*show) (int buffer, int pitch, long offset, int x, int y, int w, int h));
bool engine_init (const EngineClient *client, int w, int h);	// the page area's size (no tab yet)
// The tabs: a new one loading url (shown by nothing until engine_tab_show) -> its id (> 0), 0: failed;
// shown; closed (its page and its web process end). engine_tab_pid: its web process (0: none yet).
int  engine_tab_new (const char *url);
void engine_tab_show (int id);
void engine_tab_close (int id);
int  engine_tab_shown ();
int  engine_tab_pid (int id);
void engine_new_window (const char *url);			// this program started again on url
// Korin: the sites' data (cookies, localStorage, IndexedDB, service workers, the caches) is kept for the next
// runs, shared by all the tabs (one data store, one network process): HOME:/jet/webkit (engine_init).
// engine_clear_site_data: all of it removed; done () when WebKit has finished (from engine_cycle).
void engine_clear_site_data (void (*done) ());
// Protected content (EME Widevine, docs/etude/WIDEVINE.md): this WebKit has EME and Jet its CDM host and updater
// (/apps/jet.app/libexec) -> the settings may offer to install Google's module
bool engine_protected_content ();
void engine_cycle ();						// the engine's work (from the window's loop)
void engine_resize (int w, int h);
void engine_paint (unsigned *px, int stride, int x, int y, int w, int h);	// into the canvas
void engine_set_active (bool active);				// the window is in front

void engine_load (const char *url);				// a URL, or what the user typed
// What engine_load does with typed text that is not an address: a search, this URL with the words
// (encoded) at its end ("https://www.google.com/search?q="). engine_typed_url: the URL it would load.
void engine_set_search (const char *prefix);
std::string engine_typed_url (const char *typed);
void engine_back ();
void engine_forward ();
void engine_reload ();
void engine_stop ();
void engine_zoom (double factor);				// 1 = 100 %
double engine_zoom_factor ();
void engine_command (const char *name);				// "Copy", "Cut", "Paste", "SelectAll"
void engine_popup_select (int index);				// the <select> list's answer (-1: none)
void engine_find (const char *text, bool backwards);		// highlights and goes to the next match
void engine_find_done ();
// What was under the pointer last (a link's, an image's address; "" none): the right click's menu.
void engine_hit (char *link, int linkCap, char *image, int imageCap);
void engine_hit_urls (std::string &link, std::string &image);	// (the same, whole: a data: URL may be long)
void engine_download_url (const char *url, const char *path);	// path "": HOME/downloads/<its name>
// The bytes of a resource the shown tab's page has loaded (url "": the page itself, its HTML), from WebKit's memory,
// not fetched again: done (ctx, data, size) later, from engine_cycle; data null: not there (a frame's own resource, a
// data: or blob: URL, gone from the cache). Korin (08/12/2026): the right click's menu, « Copier l'image »,
// « Enregistrer ... sous ».
void engine_resource (const char *url, void (*done) (void *ctx, const unsigned char *data, unsigned long size), void *ctx);
// An image's bytes (PNG, JPEG, WebP) -> its pixels, 0xAARRGGBB, w x h (malloc: free them); nullptr: not one of those
unsigned *engine_decode_image (const unsigned char *data, unsigned long size, int *w, int *h);
void engine_download_cancel (int id);
// The system clipboard, the window's calls (appkit.h): copies leave the page, other programs' come in.
void engine_set_clipboard (void (*write) (const char *, unsigned long), unsigned long (*read) (char *, unsigned long),
			   unsigned (*serial) ());
// The embedded web view (webview.cpp: Mail's HTML messages): given HTML (baseUrl may be ""),
// JavaScript on or off (before the first load), and the links: with a handler set, a click on a link
// (or a form sent) is not followed but given to it.
void engine_load_html (const char *html, const char *baseUrl);
void engine_set_scripts (bool enabled);
void engine_set_link_handler (void (*clicked) (const char *url));
// Korin: a web app on this engine (webapp.cpp: `main --app=<name> URL`, the Spotify app's web player). Before
// engine_init: its sites' data in HOME/<name>/webkit and HOME/<name>/cache instead of HOME/jet (its own session).
void engine_set_data_name (const char *name);
// Before engine_tab_new: the program WebKit starts for the tabs' web and network processes (this one by default). A web
// app gives its launcher (/apps/<name>.app/main), which becomes this program again under the app's name: the panel
// counts those processes as the app's, not as Jet's.
void engine_set_helper_path (const char *path);
// Korin: before engine_tab_new, a style sheet of the embedder added to the main frame of every page, before the page's
// own (a web app's /apps/<name>.app/user.css, webapp.cpp). TF1+: « body { pointer-events: auto !important } » -- the
// site sets pointer-events: none on <body> while scrolling, and each switch restyles its 13 000 elements (≈ 350 ms,
// docs/agents/JET-TF1-ETAPES-RESULTATS.md).
void engine_set_user_css (const char *css);
// A script run in the shown tab's main frame; done (ctx, its value when it is a string, else "") is called later,
// from engine_cycle (never when there is no tab).
void engine_run_script (const char *js, void (*done) (void *ctx, const char *result), void *ctx);
// Files given to the shown page (26/11/2026; WebKit here has no drag and drop, and its pasteboard only text): drop
// true, dropped on the element at (x, y) (page coordinates: dragenter, dragover, drop, or an <input type=file> there);
// false, pasted where the focus is (a paste event). count files: name, MIME type, bytes. -> false: too big, nothing
// given (ENGINE_GIVE_MAX bytes in all)
#define ENGINE_GIVE_MAX (32L << 20)
bool engine_give_files (int count, const char *const *names, const char *const *types, const unsigned char *const *data,
			const unsigned long *sizes, int x, int y, bool drop);
// Helper processes started from this program (the downloads' window): argv[1] the role.
int  engine_spawn_self (const char *role, int *toChild, int *fromChild);	// -> pid (0: failed)

// Input, in the page area's coordinates. buttons: bit 0 left, 1 right, 2 middle (held after the
// event); changed: the button pressed or released (0 a move). mods: MOD_* (appkit.h).
void engine_mouse (int x, int y, int buttons, int changed, unsigned mods);
void engine_wheel (int x, int y, int notches, unsigned mods);	// + towards the top
void engine_key (long key, unsigned mods);			// a uikit / kapi key code (KEY_*, or the character)
void engine_mouse_leave ();
// The pointer's shape the page asks for: kapi's KAPI_CURSOR_* values (kern/kapi_abi.h), named here for
// the engine's side, which does not see kapi's header.
enum { ENGINE_CUR_ARROW = 0, ENGINE_CUR_HAND = 1, ENGINE_CUR_TEXT = 2, ENGINE_CUR_MOVE = 3, ENGINE_CUR_SIZE_H = 4,
       ENGINE_CUR_SIZE_V = 5, ENGINE_CUR_SIZE_NWSE = 6, ENGINE_CUR_SIZE_NESW = 7, ENGINE_CUR_CROSSHAIR = 9,
       ENGINE_CUR_WAIT = 10, ENGINE_CUR_NO = 11 };
int  engine_cursor ();

#endif
