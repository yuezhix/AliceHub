/* Chinese display names for library games on the desktop (Windows) Hub.
 * A library folder is matched to a catalog game by its default folder name
 * (ignoring case, punctuation and a "-2" style copy suffix) or by the
 * catalog's launcher .ain inside it. Other builds show the folder name. */
#include "hub.h"
#include "model.h"
#include "platform.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef ALICEHUB_DESKTOP_UI
typedef struct { const char *dir, *ain, *title_zh; } GameTitle;
#include "game_titles.inc"

/* Lowercase alphanumerics only, so "Rance 10" and "rance10" compare equal. */
static void fold(const char *in, char *out, size_t size)
{
    size_t n = 0;
    for (; *in && n + 1 < size; ++in)
        if (isalnum((unsigned char)*in))
            out[n++] = (char)tolower((unsigned char)*in);
        else if ((unsigned char)*in >= 0x80)
            out[n++] = *in;
    out[n] = '\0';
}

static const GameTitle *by_folder(const char *name, const char **suffix)
{
    char key[HUB_NAME_SIZE], folded[HUB_NAME_SIZE];
    snprintf(key, sizeof(key), "%s", name);
    *suffix = "";
    /* Copies made by the Hub are named like "Rance10-2". */
    char *dash = strrchr(key, '-');
    for (int pass = 0; pass < 2; ++pass) {
        fold(key, folded, sizeof(folded));
        for (size_t i = 0; i < sizeof(game_titles) / sizeof(*game_titles); ++i) {
            char dir[HUB_NAME_SIZE];
            fold(game_titles[i].dir, dir, sizeof(dir));
            if (*folded && !strcmp(folded, dir))
                return &game_titles[i];
        }
        if (pass || !dash || !dash[1] || strspn(dash + 1, "0123456789") != strlen(dash + 1))
            break;
        *suffix = name + (dash - key);
        *dash = '\0';
    }
    *suffix = "";
    return NULL;
}

static const GameTitle *by_ain(const HubGame *game)
{
    char dir[HUB_PATH_SIZE], path[HUB_PATH_SIZE];
    if (!hub_game_path(hub_root(), game, dir))
        return NULL;
    for (size_t i = 0; i < sizeof(game_titles) / sizeof(*game_titles); ++i) {
        struct stat st;
        if (game_titles[i].ain &&
            (size_t)snprintf(path, sizeof(path), "%s/%s", dir, game_titles[i].ain) < sizeof(path) &&
            !stat(path, &st) && S_ISREG(st.st_mode))
            return &game_titles[i];
    }
    return NULL;
}

enum { CACHE = 256 };
static struct {
    int engine;
    char name[HUB_NAME_SIZE];
    char title[HUB_NAME_SIZE + 96];
} cache[CACHE];
static size_t cached;

const char *hub_game_title(const HubGame *game)
{
    if (!game || hub_ui_language() != HUB_UI_LANG_ZH)
        return game ? game->name : "";
    for (size_t i = 0; i < cached; ++i)
        if (cache[i].engine == (int)game->engine && !strcmp(cache[i].name, game->name))
            return *cache[i].title ? cache[i].title : game->name;
    const char *suffix = "";
    const GameTitle *hit = by_folder(game->name, &suffix);
    if (!hit)
        hit = by_ain(game);
    size_t slot = cached < CACHE ? cached++ : (size_t)(rand() % CACHE);
    cache[slot].engine = (int)game->engine;
    snprintf(cache[slot].name, sizeof(cache[slot].name), "%s", game->name);
    cache[slot].title[0] = '\0';
    if (hit)
        snprintf(cache[slot].title, sizeof(cache[slot].title), *suffix ? "%s（%s）" : "%s",
                 hit->title_zh, *suffix ? suffix + 1 : "");
    return *cache[slot].title ? cache[slot].title : game->name;
}

bool hub_game_title_matches(const HubGame *game, const char *query)
{
    return hub_game_matches(game, query) || (*query && strstr(hub_game_title(game), query));
}

#else
const char *hub_game_title(const HubGame *game)
{
    return game ? game->name : "";
}

bool hub_game_title_matches(const HubGame *game, const char *query)
{
    return hub_game_matches(game, query);
}

#endif
