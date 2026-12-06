/* Full-CG save helper for the desktop (Windows) Hub.
 * No full-CG saves are bundled or linked: there is no stable source for them.
 * The screen searches the web for one, opens the save manager's Import folder
 * for the downloaded files, and merges them into the active saves (existing
 * saves are backed up first). Games with a built-in unlock are pointed to it;
 * that includes any title whose .ain has the generic unlock the engine runs.
 * Only built with ALICEHUB_DESKTOP_UI. */
#ifdef ALICEHUB_DESKTOP_UI
#include "hub.h"
#include "platform.h"
#include "save_store.h"
#include "save_storage.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "system4/ain.h"
#include "system4/string.h"
#include "gallery_register.h"

#define FULLCG_SCREEN "fullcg"

void hub_save_manager_request(HubApp *app, const HubGame *game, HubSaveOp op);

enum { SEARCH_ZH, SEARCH_JA, OPEN_IMPORT, RUN_IMPORT, BUILTIN, ROW_COUNT };
typedef enum { BUILTIN_NONE, BUILTIN_EDITOR, BUILTIN_INGAME, BUILTIN_MENU, BUILTIN_GALLERY } Builtin;

static bool contains_icase(const char *text, const char *needle)
{
    size_t n = strlen(needle);
    for (; *text; ++text)
        if (!strncasecmp(text, needle, n))
            return true;
    return false;
}

static bool name_has(const char *name, const char *const *needles, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if (contains_icase(name, needles[i]))
            return true;
    return false;
}

#define GALLERY_MARKER ".alicehub-gallery-unlock" /* read by xsystem4's PassRegister */

/* Mirrors what the engine can do for this .ain:
 * BUILTIN_MENU    - the game ships its own "set every CG flag" method on a global
 *                   manager, or keeps EV_MEMORY flags in EvSaveData
 *                   (xsystem4/src/modifier_cgunlock.inc runs either from F1);
 * BUILTIN_GALLERY - its gallery is kept in PassRegister files (AFCGMode.asd,
 *                   ＣＧモード.asd, ...), which the engine can show in full. */
static Builtin ain_unlock_kind(const char *path)
{
    int error = 0;
    struct ain *ain = ain_open(path, &error);
    if (!ain)
        return BUILTIN_NONE;
    Builtin kind = BUILTIN_NONE;
    int st = ain_get_struct(ain, "tagGlobalDataManager");
    for (int i = 0; st >= 0 && i < ain->nr_globals; ++i) {
        const struct ain_type *t = &ain->globals[i].type;
        if ((t->data == AIN_STRUCT || t->data == AIN_REF_STRUCT) && t->struc == st &&
            (ain_get_function(ain, "tagGlobalDataManager@setAllCgFlag") >= 0 ||
             ain_get_function(ain, "tagGlobalDataManager@setAllKaisoFlag") >= 0)) {
            kind = BUILTIN_MENU;
            break;
        }
    }
    if (kind == BUILTIN_NONE && ain_get_struct(ain, "EvSaveData") >= 0 &&
        ain_get_function(ain, "EvSaveData@SetCgFlag") >= 0) {
        static const char *const savers[] = {"SaveSystemData", "SaveFlag", "SaveSysData", "SaveSystem"};
        for (size_t i = 0; i < sizeof(savers) / sizeof(*savers) && kind == BUILTIN_NONE; ++i) {
            int fno = ain_get_function(ain, (char *)savers[i]);
            if (fno >= 0 && ain->functions[fno].nr_args == 0)
                kind = BUILTIN_MENU;
        }
    }
    bool pass_register = false;
    for (int i = 0; kind == BUILTIN_NONE && i < ain->nr_libraries; ++i)
        pass_register |= ain->libraries[i].name && !strcmp(ain->libraries[i].name, "PassRegister");
    for (int i = 0; pass_register && kind == BUILTIN_NONE && i < ain->nr_strings; ++i)
        if (ain->strings[i] && gallery_register_name(ain->strings[i]->text))
            kind = BUILTIN_GALLERY;
    ain_free(ain);
    return kind;
}

static Builtin game_ain_kind(const char *dir)
{
    static char cached_dir[HUB_PATH_SIZE];
    static Builtin cached;
    if (!strcmp(cached_dir, dir))
        return cached;
    char script[HUB_PATH_SIZE];
    cached = hub_system4_active_script(dir, script) ? ain_unlock_kind(script) : BUILTIN_NONE;
    snprintf(cached_dir, sizeof(cached_dir), "%s", dir);
    return cached;
}

static bool gallery_marker_path(const HubGame *game, char path[HUB_PATH_SIZE])
{
    char dir[HUB_PATH_SIZE];
    return hub_game_save_path(hub_root(), game, dir) &&
           (size_t)snprintf(path, HUB_PATH_SIZE, "%s/" GALLERY_MARKER, dir) < HUB_PATH_SIZE;
}

static bool gallery_on(const HubGame *game)
{
    char path[HUB_PATH_SIZE];
    FILE *f = gallery_marker_path(game, path) ? fopen(path, "rb") : NULL;
    if (f)
        fclose(f);
    return f != NULL;
}

static bool gallery_set(const HubGame *game, bool on)
{
    char path[HUB_PATH_SIZE];
    if (!gallery_marker_path(game, path))
        return false;
    if (!on)
        return remove(path) == 0 || !gallery_on(game);
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    bool ok = fputs("Created by AliceHub: all gallery entries are shown. Delete to undo.\n", f) >= 0;
    return !fclose(f) && ok;
}

static Builtin builtin_kind(const HubGame *game)
{
    char dir[HUB_PATH_SIZE];
    if (game->engine == HUB_XSYSTEM35) {
        /* Profiles in xsystem35/src/escalayer_modifier.c (s35g_profiles). */
        static const char *const s39[] = {
            "nightdemon", "夢鬼", "梦鬼", "recross", "リ・クルス", "cielclaire", "シエル", "tsumamigui",
            "妻みぐい", "rance5d", "rance 5d", "ランス5D", "ランス５Ｄ", "兰斯5D", "daiakuji", "大悪司", "大恶司",
        };
        return name_has(game->name, s39, sizeof(s39) / sizeof(*s39)) ? BUILTIN_MENU : BUILTIN_NONE;
    }
    if (game->engine != HUB_XSYSTEM4 || !hub_game_path(hub_root(), game, dir))
        return BUILTIN_NONE;
    if (hub_save_supported(dir))
        return BUILTIN_EDITOR;
    static const char *const ingame[] = {
        "sengokurance", "sengoku rance", "sengoku_rance", "戦国ランス", "战国兰斯",
        "rance02", "rance 02", "rance_02", "ランス02", "ランス０２", "兰斯02", "兰斯０２",
    };
    if (name_has(game->name, ingame, sizeof(ingame) / sizeof(*ingame)))
        return BUILTIN_INGAME;
    return game_ain_kind(dir);
}

static size_t row_count(const HubGame *game)
{
    return builtin_kind(game) != BUILTIN_NONE ? ROW_COUNT : BUILTIN;
}

static bool url_append(char *out, size_t cap, const char *text)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t len = strlen(out);
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        bool plain = (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
                     (*p >= '0' && *p <= '9') || strchr("-_.~", *p);
        if (len + (plain ? 1 : 3) >= cap)
            return false;
        if (plain) {
            out[len++] = (char)*p;
        } else if (*p == ' ') {
            out[len++] = '+';
        } else {
            out[len++] = '%';
            out[len++] = hex[*p >> 4];
            out[len++] = hex[*p & 15];
        }
    }
    out[len] = 0;
    return true;
}

static bool search(const HubGame *game, bool japanese)
{
    char url[2048] = "https://www.bing.com/search?q=";
    return url_append(url, sizeof(url), japanese ? game->name : hub_game_title(game)) &&
           url_append(url, sizeof(url), japanese ? " 全CG セーブデータ" : " 全CG存档") &&
           hub_open_url(url);
}

static bool import_path(const HubGame *game, char path[HUB_PATH_SIZE])
{
    char dir[HUB_PATH_SIZE];
    return hub_game_save_manager_path(hub_root(), game, dir) &&
           (size_t)snprintf(path, HUB_PATH_SIZE, "%s/Import", dir) < HUB_PATH_SIZE;
}

static HubItem item(const void *data, size_t index)
{
    const HubGame *game = data;
    switch (index) {
    case SEARCH_ZH: return (HubItem){"Search the web for a full-CG save", "Opens your browser (Chinese keywords)"};
    case SEARCH_JA: return (HubItem){"Search Japanese sites", "Opens your browser (Japanese keywords)"};
    case OPEN_IMPORT: return (HubItem){"Open import folder", "Extract the downloaded save here"};
    case RUN_IMPORT: return (HubItem){"Install full-CG save", "Merges into this game's saves; backs up first"};
    default:
        switch (builtin_kind(game)) {
        case BUILTIN_EDITOR: return (HubItem){"Built-in full unlock", "Save editor > Install full unlock"};
        case BUILTIN_MENU: return (HubItem){"Built-in CG unlock", "In game: F1 > Unlock all CG & replays"};
        case BUILTIN_GALLERY:
            return gallery_on(game)
                ? (HubItem){"Show all CG & replays: On", "Gallery shows everything; your saves are untouched"}
                : (HubItem){"Show all CG & replays: Off", "Select to unlock the whole gallery (undo any time)"};
        default: return (HubItem){"Built-in CG unlock", "In game: F1 > Live modifiers > Unlock All CG"};
        }
    }
}

static void draw(HubApp *app, size_t *focus, const HubGame *game)
{
    if (!game)
        return;
    size_t count = row_count(game);
    if (*focus >= count)
        *focus = 0;
    hub_heading(app, "Full-CG save", hub_game_title(game));
    hub_list(app, count, *focus, item, game);
    hub_hints(app, "Open", "Back", NULL);
}

static bool input(HubApp *app, size_t *focus, const HubGame *game, HubInput event)
{
    if (!game)
        return false;
    if (event != HUB_CONFIRM)
        return hub_move_focus(focus, row_count(game), 1, 5, event);
    switch (*focus) {
    case SEARCH_ZH:
    case SEARCH_JA:
        if (!search(game, *focus == SEARCH_JA))
            hub_dialog(app, "Could not open the browser", "Search for the game's full-CG save manually.");
        break;
    case OPEN_IMPORT: {
        char path[HUB_PATH_SIZE];
        HubSaveResult result;
        if (!import_path(game, path) || !hub_save_run(hub_root(), game, HUB_SAVE_PREPARE, NULL, &result))
            hub_dialog(app, "Could not create the import folder", "Check that storage is writable.");
        else if (!hub_open_url(path))
            hub_dialog(app, "Import folder", path);
        break;
    }
    case RUN_IMPORT:
        hub_save_manager_request(app, game, HUB_SAVE_IMPORT);
        break;
    case BUILTIN:
        switch (builtin_kind(game)) {
        case BUILTIN_EDITOR:
            hub_push(app, "save-editor.menu", game);
            break;
        case BUILTIN_GALLERY:
            if (!gallery_set(game, !gallery_on(game)))
                hub_dialog(app, "Could not change the gallery setting",
                           "Start the game once so its save folder exists, then try again.");
            break;
        case BUILTIN_MENU:
            hub_dialog(app, "Built-in CG unlock",
                       "Load any save, press F1, choose Unlock all CG & replays, then save the game once.");
            break;
        default:
            hub_dialog(app, "Built-in CG unlock",
                       "Start the game, press F1, open Live modifiers and choose Unlock All CG.");
            break;
        }
        break;
    }
    hub_wait_for_release(app);
    return true;
}

void hub_register_fullcg(HubApp *app)
{
    static const HubScreen screen = {FULLCG_SCREEN, draw, input};
    static const HubActionEntry entry = {"Full-CG save", FULLCG_SCREEN, NULL};
    hub_register_screen(app, &screen);
    hub_register_action(app, HUB_DETAIL_ACTION, &entry);
}
#ifdef ALICEHUB_DESKTOP_APP
#include "desktop_core.h"

/* builtin: none, editor (save editor full unlock), ingame (F1 > Live
 * modifiers), menu (F1 > Unlock all CG & replays), gallery (marker file). */
const char *desktop_fullcg_builtin(const HubGame *game)
{
    static const char *const names[] = {"none", "editor", "ingame", "menu", "gallery"};
    Builtin kind = builtin_kind(game);
    return names[kind <= BUILTIN_GALLERY ? kind : 0];
}

bool desktop_fullcg_gallery_on(const HubGame *game) { return gallery_on(game); }
bool desktop_fullcg_gallery_set(const HubGame *game, bool on) { return gallery_set(game, on); }
bool desktop_fullcg_search(const HubGame *game, bool japanese) { return search(game, japanese); }

bool desktop_fullcg_import_folder(const HubGame *game, char path[HUB_PATH_SIZE])
{
    HubSaveResult result;
    return import_path(game, path) && hub_save_run(hub_root(), game, HUB_SAVE_PREPARE, NULL, &result);
}
#endif
#endif
