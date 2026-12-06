/* library.* and game.* calls: the game list, artwork, per-game settings,
 * folders and launching. */
#include "desktop.h"
#include "online_manifest.h"
#include "support_files.h"
#include "platform.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static cJSON *m_library_list(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    HubApp *app = desktop_app();
    const HubLibrary *library = hub_library(app);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "sort", hub_settings(app)->sort == HUB_SORT_ENGINE ? "engine" : "name");
    cJSON *games = cJSON_AddArrayToObject(o, "games");
    for (size_t i = 0; i < library->count; ++i)
        cJSON_AddItemToArray(games, desktop_game_json(&library->games[i]));
    cJSON *engines = cJSON_AddArrayToObject(o, "engines");
    for (int e = 0; e < HUB_ENGINE_COUNT; ++e) {
        cJSON *engine = cJSON_CreateObject();
        cJSON_AddStringToObject(engine, "id", hub_engines[e].id);
        cJSON_AddStringToObject(engine, "label", hub_engines[e].label);
        char dir[HUB_PATH_SIZE];
        if ((size_t)snprintf(dir, sizeof(dir), "%s/%s/games", hub_root(), hub_engines[e].id) < sizeof(dir))
            cJSON_AddStringToObject(engine, "folder", dir);
        cJSON_AddItemToArray(engines, engine);
    }
    return o;
}

static cJSON *m_library_refresh(const cJSON *params, char error[256])
{
    if (!hub_refresh_library(desktop_app())) {
        snprintf(error, 256, "Could not scan the game library.");
        return NULL;
    }
    return m_library_list(params, error);
}

static cJSON *m_library_open_folder(const cJSON *params, char error[256])
{
    const char *engine = desktop_param_str(params, "engine");
    char dir[HUB_PATH_SIZE];
    if (!engine || strchr(engine, '/') || strchr(engine, '\\') ||
        (size_t)snprintf(dir, sizeof(dir), "%s/%s/games", hub_root(), engine) >= sizeof(dir)) {
        snprintf(error, 256, "Unknown engine.");
        return NULL;
    }
    char parent[HUB_PATH_SIZE];
    snprintf(parent, sizeof(parent), "%s/%s", hub_root(), engine);
    mkdir(parent, 0777);
    mkdir(dir, 0777);
    if (!desktop_open_path(dir)) {
        snprintf(error, 256, "Could not open %.200s", dir);
        return NULL;
    }
    return desktop_ok();
}

/* Same lookup order as picker_art_cover: a cover image in the game folder,
 * the catalog icon of an online install, the catalog icon matched by folder
 * name. */
static bool cover_path(const char *dir, char path[HUB_PATH_SIZE])
{
    static const char *const names[] = {"cover", "thumbnail", "folder", "poster", "banner", "icon"};
    static const char *const exts[] = {"png", "jpg", "jpeg", "webp"};
    struct stat st;
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i)
        for (size_t j = 0; j < sizeof(exts) / sizeof(*exts); ++j)
            if ((size_t)snprintf(path, HUB_PATH_SIZE, "%s/%s.%s", dir, names[i], exts[j]) < HUB_PATH_SIZE &&
                !stat(path, &st) && S_ISREG(st.st_mode))
                return true;
    char marker[HUB_PATH_SIZE];
    if ((size_t)snprintf(marker, sizeof(marker), "%s/" ONLINE_MARKER, dir) < sizeof(marker)) {
        FILE *f = fopen(marker, "rb");
        if (f) {
            char id[128];
            size_t n = fread(id, 1, sizeof(id) - 1, f);
            fclose(f);
            id[n] = 0;
            id[strcspn(id, "\r\n")] = 0;
            if (*id && desktop_catalog_art(id, path))
                return true;
        }
    }
    const char *name = strrchr(dir, '/');
    return desktop_catalog_art(name ? name + 1 : dir, path);
}

static cJSON *m_library_art(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    char dir[HUB_PATH_SIZE], path[HUB_PATH_SIZE];
    char *url = NULL;
    if (hub_game_path(hub_root(), &game, dir) && cover_path(dir, path))
        url = desktop_data_url(path, 4 << 20);
    if (!url)
        return cJSON_CreateNull();
    cJSON *result = cJSON_CreateString(url);
    free(url);
    return result;
}

static bool supports_encoding(const HubGame *game)
{
    return game->engine == HUB_XSYSTEM4 || game->engine == HUB_XSYSTEM35;
}

static cJSON *m_game_details(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    cJSON *o = desktop_game_json(&game);
    char dir[HUB_PATH_SIZE], save[HUB_PATH_SIZE];
    bool has_dir = hub_game_path(hub_root(), &game, dir);
    if (has_dir)
        cJSON_AddStringToObject(o, "gamePath", dir);
    if (hub_game_save_path(hub_root(), &game, save))
        cJSON_AddStringToObject(o, "savePath", save);

    cJSON *boot = cJSON_AddArrayToObject(o, "bootEntries");
    HubBootEntries entries = {0};
    char entry[HUB_NAME_SIZE] = "";
    if (has_dir && game.engine == HUB_XSYSTEM4 && hub_system4_boot_entries(dir, &entries)) {
        for (size_t i = 0; i < entries.count; ++i)
            cJSON_AddItemToArray(boot, cJSON_CreateString(entries.names[i]));
        hub_game_boot_get(dir, entry);
        hub_boot_entries_free(&entries);
    }
    cJSON_AddStringToObject(o, "bootEntry", entry);

    cJSON_AddBoolToObject(o, "supportsEncoding", supports_encoding(&game));
    cJSON_AddNumberToObject(o, "encoding", has_dir && supports_encoding(&game) ? hub_game_encoding_get(dir) : 0);
    cJSON *encodings = cJSON_AddArrayToObject(o, "encodings");
    for (int e = 0; e < HUB_ENCODING_COUNT; ++e)
        cJSON_AddItemToArray(encodings, cJSON_CreateString(hub_text_encoding_label((HubTextEncoding)e)));

    char manual[HUB_PATH_SIZE];
    struct stat st;
    cJSON_AddBoolToObject(o, "hasManual", has_dir &&
        (size_t)snprintf(manual, sizeof(manual), "%s/Manual/index.html", dir) < sizeof(manual) &&
        !stat(manual, &st) && S_ISREG(st.st_mode));

    cJSON *actions = cJSON_AddArrayToObject(o, "actions");
    const HubActionEntry *action;
    for (size_t i = 0; (action = hub_action_entry(desktop_app(), HUB_DETAIL_ACTION, &game, i)); ++i)
        cJSON_AddItemToArray(actions, cJSON_CreateString(action->screen_id));
    return o;
}

static cJSON *m_game_set_boot(const cJSON *params, char error[256])
{
    HubGame game;
    char dir[HUB_PATH_SIZE];
    const char *entry = desktop_param_str(params, "entry");
    if (!desktop_param_game(params, &game, error))
        return NULL;
    if (!entry || !hub_game_path(hub_root(), &game, dir) || !hub_game_boot_set(dir, entry)) {
        snprintf(error, 256, "Could not save the launch entry. Check that storage is writable.");
        return NULL;
    }
    hub_details_invalidate();
    return desktop_ok();
}

static cJSON *m_game_set_encoding(const cJSON *params, char error[256])
{
    HubGame game;
    char dir[HUB_PATH_SIZE];
    int encoding = desktop_param_int(params, "encoding", -1);
    if (!desktop_param_game(params, &game, error))
        return NULL;
    if (encoding < 0 || encoding >= HUB_ENCODING_COUNT || !supports_encoding(&game) ||
        !hub_game_path(hub_root(), &game, dir) || !hub_game_encoding_set(dir, (HubTextEncoding)encoding)) {
        snprintf(error, 256, "Could not save the text encoding. Check that storage is writable.");
        return NULL;
    }
    hub_details_invalidate();
    return desktop_ok();
}

static cJSON *m_game_open_folder(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    const char *which = desktop_param_str(params, "which");
    char path[HUB_PATH_SIZE];
    bool save = which && !strcmp(which, "save");
    bool ok = save ? hub_game_save_path(hub_root(), &game, path) : hub_game_path(hub_root(), &game, path);
    if (ok && save)
        mkdir(path, 0777);
    if (!ok || !desktop_open_path(path)) {
        snprintf(error, 256, "Could not open the folder.");
        return NULL;
    }
    return desktop_ok();
}

static bool game_running;

/* Runs without the core lock: it blocks until the game exits. */
static cJSON *m_game_launch(const cJSON *params, char error[256])
{
    HubGame game;
    desktop_lock();
    bool found = desktop_param_game(params, &game, error);
    bool busy = game_running;
    if (found && !busy)
        game_running = true;
    desktop_unlock();
    if (!found)
        return NULL;
    if (busy) {
        snprintf(error, 256, "A game is already running.");
        return NULL;
    }
    char launch_error[160] = {0};
    bool ok = hub_launch_game(desktop_app(), &game, launch_error);
    desktop_lock();
    game_running = false;
    if (!ok)
        hub_support_record_error(hub_root(), &game, *launch_error ? launch_error : "Engine launch failed.");
    desktop_unlock();
    if (!ok) {
        snprintf(error, 256, "%s", *launch_error ? launch_error : "Engine launch failed.");
        return NULL;
    }
    return desktop_ok();
}

const DesktopMethod desktop_library_methods[] = {
    {"library.list", m_library_list, false},
    {"library.refresh", m_library_refresh, false},
    {"library.openFolder", m_library_open_folder, false},
    {"library.art", m_library_art, false},
    {"game.details", m_game_details, false},
    {"game.setBoot", m_game_set_boot, false},
    {"game.setEncoding", m_game_set_encoding, false},
    {"game.openFolder", m_game_open_folder, false},
    {"game.launch", m_game_launch, true},
    {NULL, NULL, false},
};
