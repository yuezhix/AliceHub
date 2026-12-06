/* settings.*, update.*, storage.* and support.* calls. */
#include "desktop.h"
#include "desktop_core.h"
#include "platform.h"
#include "support_files.h"

#include <dirent.h>
#include <strings.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static cJSON *settings_json(void)
{
    HubApp *app = desktop_app();
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "sort", hub_settings(app)->sort == HUB_SORT_ENGINE ? "engine" : "name");
#ifdef ALICEHUB_DESKTOP_UI
    cJSON_AddStringToObject(o, "language", hub_ui_language() == HUB_UI_LANG_ZH ? "zh" : "en");
    cJSON_AddNumberToObject(o, "fontMode", hub_game_font_mode());
#endif
    cJSON_AddBoolToObject(o, "online", desktop_online_consent());
    bool update_on = false;
    const char *tag = desktop_update_state(app, &update_on);
    cJSON_AddBoolToObject(o, "updateCheck", update_on);
    cJSON_AddStringToObject(o, "updateTag", tag);
    cJSON_AddBoolToObject(o, "fullscreen", desktop_window_fullscreen());
    cJSON_AddStringToObject(o, "root", hub_root());
    return o;
}

static cJSON *m_settings_get(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    return settings_json();
}

static cJSON *m_settings_set(const cJSON *params, char error[256])
{
    HubApp *app = desktop_app();
    const char *sort = desktop_param_str(params, "sort");
    if (sort) {
        HubSettings next = *hub_settings(app);
        next.sort = !strcmp(sort, "engine") ? HUB_SORT_ENGINE : HUB_SORT_NAME;
        if (!hub_apply_settings(app, &next))
            goto fail;
    }
#ifdef ALICEHUB_DESKTOP_UI
    const char *language = desktop_param_str(params, "language");
    if (language && !hub_ui_set_language(!strcmp(language, "zh") ? HUB_UI_LANG_ZH : HUB_UI_LANG_EN))
        goto fail;
    int font = desktop_param_int(params, "fontMode", -1);
    if (font >= 0 && !hub_set_game_font_mode(font ? 1 : 0))
        goto fail;
#endif
    const cJSON *update = cJSON_GetObjectItemCaseSensitive(params, "updateCheck");
    if (cJSON_IsBool(update) && !desktop_update_set_enabled(cJSON_IsTrue(update)))
        goto fail;
#ifdef ALICEHUB_DESKTOP_UI
    if (language)
        desktop_emit("library", NULL); /* titles follow the language */
#endif
    return settings_json();
fail:
    snprintf(error, 256, "Could not save settings. Check that the AliceHub-data folder is writable.");
    return NULL;
}

/* ---- storage -------------------------------------------------------------- */

/* Unlocked: walking the data folder can take a while. */
static cJSON *m_storage(const cJSON *params, char error[256])
{
    (void)error;
    bool clear = desktop_param_bool(params, "clear", false);
    bool cleared = !clear || hub_support_clear_cache(hub_root());
    HubStorage s = hub_support_storage(hub_root());
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "games", (double)s.games);
    cJSON_AddNumberToObject(o, "saves", (double)s.saves);
    cJSON_AddNumberToObject(o, "cache", (double)s.cache);
    cJSON_AddNumberToObject(o, "free", (double)s.free);
    cJSON_AddNumberToObject(o, "capacity", (double)s.capacity);
    cJSON_AddBoolToObject(o, "sizesOk", s.sizes_ok);
    cJSON_AddBoolToObject(o, "volumeOk", s.volume_ok);
    cJSON_AddBoolToObject(o, "cleared", cleared);
    return o;
}

/* ---- support -------------------------------------------------------------- */

static char *read_text(const char *path, size_t limit)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    char *text = malloc(limit + 1);
    size_t n = text ? fread(text, 1, limit, f) : 0;
    fclose(f);
    if (text)
        text[n] = 0;
    return text;
}

/* ---- page preferences ------------------------------------------------------ */

/* Small page-only preferences (theme, library view), kept next to the other
 * settings because the page's own storage does not survive on every host. */
#define PREFS_FILE "desktop-ui.json"

static cJSON *load_prefs(void)
{
    char path[HUB_PATH_SIZE];
    snprintf(path, sizeof(path), "%s/" PREFS_FILE, hub_root());
    char *text = read_text(path, 16 * 1024);
    cJSON *prefs = text ? cJSON_Parse(text) : NULL;
    free(text);
    if (!cJSON_IsObject(prefs)) {
        cJSON_Delete(prefs);
        prefs = cJSON_CreateObject();
    }
    return prefs;
}

static cJSON *m_prefs_get(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    return load_prefs();
}

static cJSON *m_prefs_set(const cJSON *params, char error[256])
{
    const char *key = desktop_param_str(params, "key");
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(params, "value");
    if (!key || !*key || strlen(key) > 64 || !cJSON_IsString(value) || strlen(value->valuestring) > 256) {
        snprintf(error, 256, "Could not save settings. Check that the AliceHub-data folder is writable.");
        return NULL;
    }
    cJSON *prefs = load_prefs();
    cJSON_DeleteItemFromObjectCaseSensitive(prefs, key);
    cJSON_AddStringToObject(prefs, key, value->valuestring);
    char *text = cJSON_Print(prefs);
    char path[HUB_PATH_SIZE], temp[HUB_PATH_SIZE + 8];
    snprintf(path, sizeof(path), "%s/" PREFS_FILE, hub_root());
    snprintf(temp, sizeof(temp), "%s.tmp", path);
    FILE *f = text ? fopen(temp, "wb") : NULL;
    bool ok = f && fputs(text, f) >= 0;
    if (f)
        ok = !fclose(f) && ok;
    if (ok && rename(temp, path)) { /* Windows will not rename over a file */
        remove(path);
        ok = !rename(temp, path);
    }
    cJSON_free(text);
    if (!ok) {
        remove(temp);
        cJSON_Delete(prefs);
        snprintf(error, 256, "Could not save settings. Check that the AliceHub-data folder is writable.");
        return NULL;
    }
    return prefs;
}

static cJSON *m_support_log(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    char path[HUB_PATH_SIZE];
    snprintf(path, sizeof(path), "%s/" HUB_SUPPORT_LOG, hub_root());
    char *text = read_text(path, 64 * 1024);
    cJSON *result = text && *text ? cJSON_CreateString(text) : cJSON_CreateNull();
    free(text);
    return result;
}

static cJSON *m_support_export(const cJSON *params, char error[256])
{
    (void)params;
    char path[HUB_PATH_SIZE];
    snprintf(path, sizeof(path), "%s/" HUB_SUPPORT_REPORT, hub_root());
    if (!hub_support_export_error(hub_root())) {
        snprintf(error, 256, "Could not export the report.");
        return NULL;
    }
    return cJSON_CreateString(path);
}

static int compare_names(const void *a, const void *b)
{
    return strcasecmp(*(char *const *)a, *(char *const *)b);
}

static cJSON *m_support_licenses(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    cJSON *list = cJSON_CreateArray();
    char dir[HUB_PATH_SIZE];
    if (!hub_asset_path(dir, "support"))
        return list;
    DIR *d = opendir(dir);
    char *names[256];
    size_t n = 0;
    for (struct dirent *e; d && n < 256 && (e = readdir(d));) {
        const char *ext = strrchr(e->d_name, '.');
        if (e->d_name[0] != '.' && ext && !strcasecmp(ext, ".txt"))
            names[n++] = strdup(e->d_name);
    }
    if (d)
        closedir(d);
    qsort(names, n, sizeof(*names), compare_names);
    for (size_t i = 0; i < n; ++i) {
        if (names[i])
            cJSON_AddItemToArray(list, cJSON_CreateString(names[i]));
        free(names[i]);
    }
    return list;
}

static cJSON *m_support_license(const cJSON *params, char error[256])
{
    const char *name = desktop_param_str(params, "name");
    char rel[HUB_PATH_SIZE], path[HUB_PATH_SIZE];
    if (!name || strchr(name, '/') || strchr(name, '\\') || strstr(name, "..") ||
        (size_t)snprintf(rel, sizeof(rel), "support/%s", name) >= sizeof(rel) || !hub_asset_path(path, rel)) {
        snprintf(error, 256, "Unknown license file.");
        return NULL;
    }
    char *text = read_text(path, 512 * 1024);
    if (!text) {
        snprintf(error, 256, "Could not read the file.");
        return NULL;
    }
    cJSON *result = cJSON_CreateString(text);
    free(text);
    return result;
}

static cJSON *m_support_manual(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    char dir[HUB_PATH_SIZE], path[HUB_PATH_SIZE];
    struct stat st;
    if (!hub_game_path(hub_root(), &game, dir) ||
        (size_t)snprintf(path, sizeof(path), "%s/Manual/index.html", dir) >= sizeof(path) ||
        stat(path, &st) || !S_ISREG(st.st_mode)) {
        snprintf(error, 256, "This game has no manual.");
        return NULL;
    }
    if (!desktop_open_path(path)) {
        snprintf(error, 256, "Could not open %.200s", path);
        return NULL;
    }
    return desktop_ok();
}

const DesktopMethod desktop_settings_methods[] = {
    {"settings.get", m_settings_get, false},
    {"settings.set", m_settings_set, false},
    {"storage.info", m_storage, true},
    {"prefs.get", m_prefs_get, false},
    {"prefs.set", m_prefs_set, false},
    {"support.log", m_support_log, false},
    {"support.export", m_support_export, false},
    {"support.licenses", m_support_licenses, true},
    {"support.license", m_support_license, true},
    {"support.manual", m_support_manual, false},
    {NULL, NULL, false},
};
