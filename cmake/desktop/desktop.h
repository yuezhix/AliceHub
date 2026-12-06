/* AliceHub desktop front end (Windows, macOS, Linux).
 *
 * The window is a system WebView (WebView2 on Windows, WKWebView on macOS,
 * WebKitGTK on Linux) that shows the HTML/CSS/JS user interface in web/.
 * The page talks to the existing Hub core (model.c, online_install.c,
 * save_store.c, mods_install.c, ...) through one JSON call:
 *
 *     hub(method, params) -> Promise<result>
 *
 * host.cc owns the window and runs each call on a worker thread; rpc*.c
 * implement the methods; shim.c stands in for the SDL Hub's HubApp so the
 * core modules link unchanged. Long jobs publish HubProgress records, which
 * the host forwards to the page as "progress" events. */
#ifndef ALICEHUB_DESKTOP_H
#define ALICEHUB_DESKTOP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

#include "hub.h"

/* ---- implemented by host.cc ------------------------------------------- */

/* Send an event to the page: window.hubEvent(name, data). Thread-safe;
 * takes ownership of data (may be NULL). */
void desktop_emit(const char *name, cJSON *data);
/* Native dialogs. kind: 0 folder, 1 file (archives / disc images), 2 any file. */
bool desktop_pick_path(int kind, const char *title, char *out, size_t cap);
/* Reveal a folder or file in Explorer / Finder / the file manager. */
bool desktop_open_path(const char *path);
void desktop_window_hide_for_game(bool hide);
void desktop_window_set_fullscreen(bool on);
bool desktop_window_fullscreen(void);
/* Family name of the system UI font (the font registered as Microsoft YaHei
 * on Windows, which may have been replaced by the user). Empty if unknown. */
const char *desktop_ui_font_family(void);
/* Whether the interface language is Chinese (rpc.c). */
bool desktop_ui_language_zh(void);
const char *desktop_platform_id(void); /* "windows", "macos" or "linux" */

/* ---- implemented by shim.c -------------------------------------------- */

HubApp *desktop_app(void);
bool desktop_core_init(void);
void desktop_core_shutdown(void);
/* The core is not thread-safe: every call that touches it holds this lock. */
void desktop_lock(void);
void desktop_unlock(void);

/* ---- implemented by rpc.c --------------------------------------------- */

/* Run one call. Returns a JSON text the caller frees, and sets *ok. */
char *desktop_rpc(const char *method, const char *params_json, bool *ok);
/* Called by the host after a progress record changed. */
void desktop_progress_changed(void);
/* Called by the host every 200 ms: finishes background jobs whose worker
 * ended and reports them to the page. */
void desktop_tick(void);
void desktop_online_tick(void);
void desktop_saves_tick(void);
void desktop_tools_tick(void);

/* ---- helpers shared by rpc*.c ----------------------------------------- */

typedef struct {
    const char *name;
    /* Return a result (owned by the caller) or NULL with *error set. The
     * core lock is held unless the method is marked unlocked. */
    cJSON *(*run)(const cJSON *params, char error[256]);
    bool unlocked;
} DesktopMethod;

const char *desktop_param_str(const cJSON *params, const char *key);
int desktop_param_int(const cJSON *params, const char *key, int fallback);
bool desktop_param_bool(const cJSON *params, const char *key, bool fallback);
/* Look up the library game named by params.instance; NULL with error set. */
bool desktop_param_game(const cJSON *params, HubGame *game, char error[256]);
cJSON *desktop_game_json(const HubGame *game);
cJSON *desktop_ok(void);
/* The interface-language text for a core message (ui_text.c's dictionary).
 * Hold the core lock: the result lives in a small ring buffer. */
const char *desktop_tr(const char *text);
/* data: URL of an image file (at most max_bytes), or NULL. */
char *desktop_data_url(const char *path, size_t max_bytes);
/* Bundled catalog artwork for a folder name or catalog id, or false. */
bool desktop_catalog_art(const char *name, char path[HUB_PATH_SIZE]);
/* Start a detached worker thread; false if it could not start. */
bool desktop_spawn(void *(*fn)(void *), void *arg);

extern const DesktopMethod desktop_library_methods[];
extern const DesktopMethod desktop_online_methods[];
extern const DesktopMethod desktop_saves_methods[];
extern const DesktopMethod desktop_tools_methods[];
extern const DesktopMethod desktop_settings_methods[];

#ifdef __cplusplus
}
#endif

#endif
