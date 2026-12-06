/* Dispatch of the page's hub(method, params) calls, shared JSON helpers and
 * the app-level methods (app.*, progress.*). */
#include "desktop.h"
#include "platform.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifndef ALICEHUB_APP_VERSION
#define ALICEHUB_APP_VERSION "dev"
#endif

const char *desktop_param_str(const cJSON *params, const char *key)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(params, key);
    return cJSON_IsString(item) && item->valuestring ? item->valuestring : NULL;
}

int desktop_param_int(const cJSON *params, const char *key, int fallback)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(params, key);
    return cJSON_IsNumber(item) ? item->valueint : fallback;
}

bool desktop_param_bool(const cJSON *params, const char *key, bool fallback)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(params, key);
    return cJSON_IsBool(item) ? cJSON_IsTrue(item) : fallback;
}

bool desktop_param_game(const cJSON *params, HubGame *game, char error[256])
{
    const char *id = desktop_param_str(params, "instance");
    const HubLibrary *library = hub_library(desktop_app());
    for (size_t i = 0; id && i < library->count; ++i)
        if (!strcmp(library->games[i].instance_id, id)) {
            *game = library->games[i];
            return true;
        }
    snprintf(error, 256, "This game is no longer in the library. Rescan and try again.");
    return false;
}

cJSON *desktop_game_json(const HubGame *game)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "instance", game->instance_id);
    cJSON_AddStringToObject(o, "gameId", game->game_id);
    cJSON_AddStringToObject(o, "name", game->name);
    cJSON_AddStringToObject(o, "title", hub_game_title(game));
    cJSON_AddStringToObject(o, "engine", hub_engines[game->engine].id);
    cJSON_AddStringToObject(o, "engineLabel", hub_engines[game->engine].label);
    return o;
}

const char *desktop_tr(const char *text)
{
    return text ? hub_ui_tr(text) : "";
}

cJSON *desktop_ok(void)
{
    return cJSON_CreateTrue();
}

char *desktop_data_url(const char *path, size_t max_bytes)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const char *ext = strrchr(path, '.');
    const char *mime = !ext ? NULL : !strcasecmp(ext, ".png") ? "image/png" :
                       (!strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg")) ? "image/jpeg" :
                       !strcasecmp(ext, ".webp") ? "image/webp" : NULL;
    FILE *f = mime ? fopen(path, "rb") : NULL;
    if (!f)
        return NULL;
    unsigned char *data = malloc(max_bytes + 1);
    size_t n = data ? fread(data, 1, max_bytes + 1, f) : 0;
    fclose(f);
    if (!n || n > max_bytes) {
        free(data);
        return NULL;
    }
    size_t head = strlen(mime) + 14;
    char *out = malloc(head + (n + 2) / 3 * 4 + 1);
    if (!out) {
        free(data);
        return NULL;
    }
    char *p = out + sprintf(out, "data:%s;base64,", mime);
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = data[i] << 16 | (i + 1 < n ? data[i + 1] << 8 : 0) | (i + 2 < n ? data[i + 2] : 0);
        *p++ = digits[v >> 18 & 63];
        *p++ = digits[v >> 12 & 63];
        *p++ = i + 1 < n ? digits[v >> 6 & 63] : '=';
        *p++ = i + 2 < n ? digits[v & 63] : '=';
    }
    *p = 0;
    free(data);
    return out;
}

#ifdef ALICEHUB_BUNDLED_ARTWORK
typedef struct { const char *alias, *icon; } ArtAlias;
static const ArtAlias art_aliases[] = {
#include "artwork_index.inc"
};

static int compare_alias(const void *key, const void *entry)
{
    return strcmp(key, ((const ArtAlias *)entry)->alias);
}
#endif

bool desktop_catalog_art(const char *name, char path[HUB_PATH_SIZE])
{
#ifdef ALICEHUB_BUNDLED_ARTWORK
    char key[128];
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p; ++p) {
        if (n + 1 >= sizeof(key))
            return false;
        if (*p >= 'A' && *p <= 'Z')
            key[n++] = *p - 'A' + 'a';
        else if (*p >= 0x80 || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9'))
            key[n++] = *p;
    }
    key[n] = 0;
    const ArtAlias *alias = bsearch(key, art_aliases, sizeof(art_aliases) / sizeof(*art_aliases),
                                    sizeof(*art_aliases), compare_alias);
    if (!alias)
        return false;
    char rel[192];
    /* Full-size icons ship for the desktop; the 200x156 thumbnails are the fallback. */
    snprintf(rel, sizeof(rel), "artwork-hd/%s.webp", alias->icon);
    if (hub_asset_path(path, rel)) {
        FILE *f = fopen(path, "rb");
        if (f) {
            fclose(f);
            return true;
        }
    }
    snprintf(rel, sizeof(rel), "artwork/%s.jpg", alias->icon);
    return hub_asset_path(path, rel);
#else
    (void)name;
    (void)path;
    return false;
#endif
}

bool desktop_spawn(void *(*fn)(void *), void *arg)
{
    pthread_t thread;
    pthread_attr_t attr;
    if (pthread_attr_init(&attr))
        return false;
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&attr, 1024 * 1024);
    bool ok = pthread_create(&thread, &attr, fn, arg) == 0;
    pthread_attr_destroy(&attr);
    return ok;
}

/* ---- progress ------------------------------------------------------------ */

static cJSON *progress_json(void)
{
    HubProgress items[16];
    size_t n = hub_progress_snapshot(items, 16);
    static const char *const states[] = {"active", "done", "failed"};
    cJSON *list = cJSON_CreateArray();
    for (size_t i = 0; i < n; ++i) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "id", items[i].id);
        cJSON_AddStringToObject(o, "title", desktop_tr(items[i].title));
        cJSON_AddStringToObject(o, "detail", desktop_tr(items[i].detail));
        cJSON_AddNumberToObject(o, "permille", items[i].permille);
        cJSON_AddStringToObject(o, "state", states[items[i].state <= HUB_PROGRESS_FAILED ? items[i].state : 0]);
        cJSON_AddItemToArray(list, o);
    }
    return list;
}

void desktop_progress_changed(void)
{
    desktop_lock();
    cJSON *list = progress_json();
    desktop_unlock();
    desktop_emit("progress", list);
}

void desktop_tick(void)
{
    desktop_lock();
    desktop_online_tick();
    desktop_saves_tick();
    desktop_tools_tick();
    desktop_unlock();
}

static cJSON *m_progress_list(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    desktop_lock();
    cJSON *list = progress_json();
    desktop_unlock();
    return list;
}

static cJSON *m_progress_dismiss(const cJSON *params, char error[256])
{
    const char *id = desktop_param_str(params, "id");
    HubProgress items[16];
    size_t n = hub_progress_snapshot(items, 16);
    for (size_t i = 0; id && i < n; ++i)
        if (!strcmp(items[i].id, id)) {
            if (items[i].state == HUB_PROGRESS_ACTIVE) {
                snprintf(error, 256, "This task is still running.");
                return NULL;
            }
            hub_progress_remove(id);
        }
    return desktop_ok();
}

/* ---- app ----------------------------------------------------------------- */

bool desktop_ui_language_zh(void)
{
#ifdef ALICEHUB_DESKTOP_UI
    return hub_ui_language() == HUB_UI_LANG_ZH;
#else
    return false;
#endif
}

static cJSON *m_app_info(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "version", ALICEHUB_APP_VERSION);
    cJSON_AddStringToObject(o, "platform", desktop_platform_id());
#ifdef ALICEHUB_DESKTOP_UI
    cJSON_AddStringToObject(o, "language", hub_ui_language() == HUB_UI_LANG_ZH ? "zh" : "en");
#else
    cJSON_AddStringToObject(o, "language", "en");
#endif
    cJSON_AddStringToObject(o, "fontFamily", desktop_ui_font_family());
    cJSON_AddStringToObject(o, "root", hub_root());
    cJSON_AddBoolToObject(o, "fullscreen", desktop_window_fullscreen());
    return o;
}

static cJSON *m_app_open_url(const cJSON *params, char error[256])
{
    const char *url = desktop_param_str(params, "url");
    if (!url || (strncmp(url, "https://", 8) && strncmp(url, "http://", 7)) || !hub_open_url(url)) {
        snprintf(error, 256, "Could not open the link.");
        return NULL;
    }
    return desktop_ok();
}

static cJSON *m_app_open_data(const cJSON *params, char error[256])
{
    (void)params;
    if (!desktop_open_path(hub_root())) {
        snprintf(error, 256, "Could not open %.200s", hub_root());
        return NULL;
    }
    return desktop_ok();
}

static cJSON *m_app_fullscreen(const cJSON *params, char error[256])
{
    (void)error;
    desktop_window_set_fullscreen(desktop_param_bool(params, "on", !desktop_window_fullscreen()));
    return cJSON_CreateBool(desktop_window_fullscreen());
}

static cJSON *m_app_pick(const cJSON *params, char error[256])
{
    (void)error;
    char path[HUB_PATH_SIZE];
    const char *title = desktop_param_str(params, "title");
    if (!desktop_pick_path(desktop_param_int(params, "kind", 0), title ? title : "", path, sizeof(path)))
        return cJSON_CreateNull();
    return cJSON_CreateString(path);
}

static const DesktopMethod app_methods[] = {
    {"app.info", m_app_info, true},
    {"app.openUrl", m_app_open_url, true},
    {"app.openData", m_app_open_data, true},
    {"app.fullscreen", m_app_fullscreen, true},
    {"app.pick", m_app_pick, true},
    {"progress.list", m_progress_list, true},
    {"progress.dismiss", m_progress_dismiss, true},
    {NULL, NULL, false},
};

static const DesktopMethod *const tables[] = {
    app_methods, desktop_library_methods, desktop_online_methods, desktop_saves_methods,
    desktop_tools_methods, desktop_settings_methods,
};

char *desktop_rpc(const char *method, const char *params_json, bool *ok)
{
    const DesktopMethod *found = NULL;
    for (size_t t = 0; !found && t < sizeof(tables) / sizeof(*tables); ++t)
        for (const DesktopMethod *m = tables[t]; m->name; ++m)
            if (!strcmp(m->name, method)) {
                found = m;
                break;
            }
    char error[256] = {0};
    cJSON *result = NULL;
    if (!found) {
        snprintf(error, sizeof(error), "Unknown call: %s", method);
    } else {
        cJSON *params = cJSON_Parse(params_json ? params_json : "{}");
        if (!found->unlocked)
            desktop_lock();
        result = found->run(params, error);
        if (!found->unlocked)
            desktop_unlock();
        cJSON_Delete(params);
    }
    *ok = result != NULL;
    if (!result) {
        desktop_lock();
        result = cJSON_CreateString(desktop_tr(*error ? error : "Operation failed."));
        desktop_unlock();
    }
    char *text = cJSON_PrintUnformatted(result);
    cJSON_Delete(result);
    return text;
}
