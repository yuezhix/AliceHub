/* Stand-in for the SDL Hub's app.c in the desktop (WebView) build.
 *
 * The core modules call a small HubApp API: the screen and action registry,
 * the game library, settings, toasts and dialogs. Here the registry is kept
 * (desktop_rpc asks which detail actions a game offers), toasts and dialogs
 * become page events, and the SDL drawing helpers do nothing: the old
 * screens are linked but never drawn. */
#include "desktop.h"
#include "install_transaction.h"
#include "instances.h"
#include "platform.h"
#include "support_files.h"
#include "update_screen.h"

#include <curl/curl.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

struct HubApp {
    HubLibrary library;
    HubSettings settings;
    HubHandoff returned;
    const HubScreen *screens[64];
    const HubActionEntry *actions[HUB_ACTION_GROUPS][32];
    size_t screen_count, action_count[HUB_ACTION_GROUPS];
};

static HubApp app;
static bool https_ready;
static pthread_mutex_t core_lock;

HubApp *desktop_app(void) { return &app; }
void desktop_lock(void) { pthread_mutex_lock(&core_lock); }
void desktop_unlock(void) { pthread_mutex_unlock(&core_lock); }
bool hub_https_ready(void) { return https_ready; }

bool desktop_core_init(void)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&core_lock, &attr);
    pthread_mutexattr_destroy(&attr);
#ifdef ALICEHUB_DESKTOP_UI
    hub_ui_language_load();
#endif
    https_ready = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    bool root_ok = !mkdir(hub_root(), 0777) || errno == EEXIST;
    hub_register_features(&app);
    if (!hub_settings_load(hub_root(), &app.settings))
        hub_toast(&app, "Unsupported or damaged settings; using defaults");
    bool recovered = false;
    if (root_ok)
        recovered = hub_install_recover(hub_root()) & hub_instance_recover(HUB_ROOT);
    if (!root_ok || !hub_refresh_library(&app))
        hub_toast(&app, "Could not scan the game library");
    else if (!recovered)
        hub_toast(&app, "Some interrupted installs could not be recovered.");
    hub_start_update_check();
    return root_ok;
}

void desktop_core_shutdown(void)
{
    hub_lifecycle_notify_exit();
    hub_library_free(&app.library);
    if (https_ready)
        curl_global_cleanup();
}

/* ---- registry ----------------------------------------------------------- */

bool hub_register_screen(HubApp *a, const HubScreen *screen)
{
    if (!screen || !screen->id || a->screen_count == sizeof(a->screens) / sizeof(*a->screens))
        return false;
    a->screens[a->screen_count++] = screen;
    return true;
}

bool hub_register_action(HubApp *a, HubActionGroup group, const HubActionEntry *entry)
{
    if ((unsigned)group >= HUB_ACTION_GROUPS || !entry || !entry->label || !entry->screen_id ||
        a->action_count[group] == sizeof(a->actions[group]) / sizeof(*a->actions[group]))
        return false;
    for (size_t i = 0; i < a->action_count[group]; ++i)
        if (!strcmp(a->actions[group][i]->screen_id, entry->screen_id))
            return false;
    a->actions[group][a->action_count[group]++] = entry;
    return true;
}

const HubActionEntry *hub_action_entry(const HubApp *a, HubActionGroup group,
                                      const HubGame *game, size_t index)
{
    if ((unsigned)group >= HUB_ACTION_GROUPS)
        return NULL;
    for (size_t i = 0; i < a->action_count[group]; ++i) {
        const HubActionEntry *entry = a->actions[group][i];
        if ((!entry->available || entry->available(game)) && !index--)
            return entry;
    }
    return NULL;
}

/* Screens are never shown; a push only tells the page which one was asked
 * for, so a core module that opens a follow-up screen is visible. */
bool hub_push(HubApp *a, const char *id, const HubGame *game)
{
    (void)a;
    (void)game;
    cJSON *data = cJSON_CreateObject();
    cJSON_AddStringToObject(data, "screen", id ? id : "");
    desktop_emit("screen", data);
    return true;
}
bool hub_pop(HubApp *a) { (void)a; return true; }
void hub_wait_for_release(HubApp *a) { (void)a; }
void hub_request_quit(HubApp *a) { (void)a; }

/* ---- library and settings ---------------------------------------------- */

const HubLibrary *hub_library(const HubApp *a) { return &a->library; }

bool hub_refresh_library(HubApp *a)
{
    if (!hub_library_scan(&a->library, hub_root()))
        return false;
    size_t count = 0;
    for (size_t i = 0; i < a->library.count; ++i)
        if (!hub_install_pending(hub_root(), &a->library.games[i]))
            a->library.games[count++] = a->library.games[i];
    a->library.count = count;
    hub_library_sort(&a->library, a->settings.sort);
    hub_details_invalidate();
    desktop_emit("library", NULL);
    return true;
}

HubSettings *hub_settings(HubApp *a) { return &a->settings; }

bool hub_apply_settings(HubApp *a, const HubSettings *settings)
{
    if (!hub_settings_save(hub_root(), settings))
        return false;
    a->settings = *settings;
    hub_library_sort(&a->library, settings->sort);
    desktop_emit("library", NULL);
    return true;
}

const char *hub_returned_instance(const HubApp *a) { return a->returned.game.instance_id; }

/* ---- feedback ----------------------------------------------------------- */

void hub_dialog(HubApp *a, const char *title, const char *detail)
{
    (void)a;
    cJSON *data = cJSON_CreateObject();
    desktop_lock();
    cJSON_AddStringToObject(data, "title", desktop_tr(title));
    cJSON_AddStringToObject(data, "detail", desktop_tr(detail));
    desktop_unlock();
    desktop_emit("dialog", data);
}

void hub_toast(HubApp *a, const char *message)
{
    (void)a;
    cJSON *data = cJSON_CreateObject();
    desktop_lock();
    cJSON_AddStringToObject(data, "message", desktop_tr(message));
    desktop_unlock();
    desktop_emit("toast", data);
}

void hub_launch(HubApp *a, const HubGame *game)
{
    char error[160] = {0};
    if (!hub_launch_game(a, game, error)) {
        hub_support_record_error(hub_root(), game, *error ? error : "Engine launch failed.");
        hub_dialog(a, "Cannot start game", *error ? error : "Engine launch failed.");
    }
}

#ifdef ALICEHUB_LINUX
void hub_app_suspend_for_child(HubApp *a)
{
    (void)a;
    desktop_window_hide_for_game(true);
}

void hub_app_resume_from_child(HubApp *a)
{
    (void)a;
    desktop_window_hide_for_game(false);
}

/* Text prompts belong to the old screens; the page has its own fields. */
bool hub_app_text_prompt_modal(HubApp *a, const char *header, const char *guide,
                               const char *initial, bool numeric, char *out, size_t cap)
{
    (void)a; (void)header; (void)guide; (void)initial; (void)numeric; (void)out; (void)cap;
    return false;
}
#endif

/* ---- drawing helpers of the old screens: never called on screen -------- */

bool hub_move_focus(size_t *focus, size_t count, size_t columns, size_t page, HubInput event)
{
    (void)focus; (void)count; (void)columns; (void)page; (void)event;
    return false;
}
void hub_heading(HubApp *a, const char *t, const char *s) { (void)a; (void)t; (void)s; }
void hub_library_heading(HubApp *a, const char *s, bool f) { (void)a; (void)s; (void)f; }
void hub_link_card(HubApp *a, const char *d, const char *u) { (void)a; (void)d; (void)u; }
void hub_hints(HubApp *a, const char *c, const char *b, const char *x) { (void)a; (void)c; (void)b; (void)x; }
void hub_hints_extra(HubApp *a, const char *c, const char *b, const char *x, const char *s, bool p)
{
    (void)a; (void)c; (void)b; (void)x; (void)s; (void)p;
}
void hub_empty(HubApp *a, const char *t, const char *d) { (void)a; (void)t; (void)d; }
void hub_grid_art(HubApp *a, size_t n, size_t f, HubItems i, HubArtworkKey k, const void *d)
{
    (void)a; (void)n; (void)f; (void)i; (void)k; (void)d;
}
void hub_list_art(HubApp *a, size_t n, size_t f, HubItems i, HubArtworkKey k, const void *d)
{
    (void)a; (void)n; (void)f; (void)i; (void)k; (void)d;
}
void hub_list(HubApp *a, size_t n, size_t f, HubItems i, const void *d) { (void)a; (void)n; (void)f; (void)i; (void)d; }

#ifdef ALICEHUB_DESKTOP_UI
void hub_add_hit_custom(HubApp *a, int x, int y, int w, int h, HubHitKind k, size_t i)
{
    (void)a; (void)x; (void)y; (void)w; (void)h; (void)k; (void)i;
}
bool hub_mouse_over(const HubApp *a, int x, int y, int w, int h) { (void)a; (void)x; (void)y; (void)w; (void)h; return false; }
void hub_toggle_fullscreen(HubApp *a) { (void)a; desktop_window_set_fullscreen(!desktop_window_fullscreen()); }
bool hub_is_fullscreen(const HubApp *a) { (void)a; return desktop_window_fullscreen(); }
void hub_draw_panel(HubApp *a, int x, int y, int w, int h, int r, unsigned c)
{
    (void)a; (void)x; (void)y; (void)w; (void)h; (void)r; (void)c;
}
void hub_draw_label(HubApp *a, int x, int b, int r, int s, unsigned c, const char *t)
{
    (void)a; (void)x; (void)b; (void)r; (void)s; (void)c; (void)t;
}
void hub_search_box(HubApp *a, int x, int y, int w, int h, char *b, size_t c, const char *p)
{
    (void)a; (void)x; (void)y; (void)w; (void)h; (void)b; (void)c; (void)p;
}
void hub_list_badges(HubApp *a, HubItemBadge b) { (void)a; (void)b; }
void hub_filter_chips(HubApp *a, int x, int y, const char *const *l, size_t n, size_t *s)
{
    (void)a; (void)x; (void)y; (void)l; (void)n; (void)s;
}
#endif
