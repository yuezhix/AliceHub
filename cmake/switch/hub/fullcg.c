/* Full-CG save helper for the desktop (Windows) Hub.
 * No full-CG saves are bundled or linked: there is no stable source for them.
 * The screen searches the web for one, opens the save manager's Import folder
 * for the downloaded files, and merges them into the active saves (existing
 * saves are backed up first). Games with a built-in unlock are pointed to it.
 * Only built with ALICEHUB_DESKTOP_UI. */
#ifdef ALICEHUB_DESKTOP_UI
#include "hub.h"
#include "platform.h"
#include "save_store.h"
#include "save_storage.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#define FULLCG_SCREEN "fullcg"

void hub_save_manager_request(HubApp *app, const HubGame *game, HubSaveOp op);

enum { SEARCH_ZH, SEARCH_JA, OPEN_IMPORT, RUN_IMPORT, BUILTIN, ROW_COUNT };
typedef enum { BUILTIN_NONE, BUILTIN_EDITOR, BUILTIN_INGAME } Builtin;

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

static Builtin builtin_kind(const HubGame *game)
{
    char dir[HUB_PATH_SIZE];
    if (game->engine != HUB_XSYSTEM4)
        return BUILTIN_NONE;
    if (hub_game_path(hub_root(), game, dir) && hub_save_supported(dir))
        return BUILTIN_EDITOR;
    static const char *const ingame[] = {
        "sengokurance", "sengoku rance", "sengoku_rance", "戦国ランス", "战国兰斯",
        "rance02", "rance 02", "rance_02", "ランス02", "ランス０２", "兰斯02", "兰斯０２",
    };
    return name_has(game->name, ingame, sizeof(ingame) / sizeof(*ingame)) ? BUILTIN_INGAME : BUILTIN_NONE;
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
    return url_append(url, sizeof(url), game->name) &&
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
        return builtin_kind(game) == BUILTIN_EDITOR
            ? (HubItem){"Built-in full unlock", "Save editor > Install full unlock"}
            : (HubItem){"Built-in CG unlock", "In-game menu > Unlock All CG"};
    }
}

static void draw(HubApp *app, size_t *focus, const HubGame *game)
{
    if (!game)
        return;
    size_t count = row_count(game);
    if (*focus >= count)
        *focus = 0;
    hub_heading(app, "Full-CG save", game->name);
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
        if (builtin_kind(game) == BUILTIN_EDITOR)
            hub_push(app, "save-editor.menu", game);
        else
            hub_dialog(app, "Built-in CG unlock",
                       "Start the game, open the in-game menu and choose Unlock All CG.");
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
#endif
