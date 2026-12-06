#include "hub.h"
#include "platform.h"

#ifndef ALICEHUB_DESKTOP_UI
enum { SORT, RESCAN, SETTING_ENTRIES };

static HubItem item(const void *data, size_t index)
{
    HubApp *app = *(HubApp *const *)data;
    if (index == SORT)
        return (HubItem){"Library sort order", hub_settings(app)->sort == HUB_SORT_ENGINE ? "By engine" : "By name"};
    if (index == RESCAN)
        return (HubItem){"Rescan game folders", hub_storage_label()};
    const HubActionEntry *entry = hub_action_entry(app, HUB_SETTING_ENTRY, NULL, index - SETTING_ENTRIES);
    return (HubItem){entry->label, NULL};
}

static size_t count_entries(HubApp *app)
{
    size_t n = 0;
    while (hub_action_entry(app, HUB_SETTING_ENTRY, NULL, n))
        ++n;
    return n + SETTING_ENTRIES;
}

static void draw(HubApp *app, size_t *focus, const HubGame *unused)
{
    (void)unused;
    size_t count = count_entries(app);
    if (*focus >= count)
        *focus = 0;
    hub_heading(app, "Settings", "GLOBAL  /  ALICEHUB");
    hub_list(app, count, *focus, item, &app);
    hub_hints_extra(app, *focus == SORT ? "Change" : "Select", "Back", NULL, NULL, count > 5);
}

static bool input(HubApp *app, size_t *focus, const HubGame *unused, HubInput event)
{
    (void)unused;
    if (event != HUB_CONFIRM)
        return hub_move_focus(focus, count_entries(app), 1, 5, event);
    if (*focus == SORT) {
        HubSettings next = *hub_settings(app);
        next.sort = next.sort == HUB_SORT_ENGINE ? HUB_SORT_NAME : HUB_SORT_ENGINE;
        if (!hub_apply_settings(app, &next))
            hub_dialog(app, "Could not save settings", "Check that storage is writable.");
    } else if (*focus == RESCAN) {
        hub_toast(app, hub_refresh_library(app) ? "Game library refreshed" : "Could not scan the game library");
    } else {
        const HubActionEntry *entry = hub_action_entry(app, HUB_SETTING_ENTRY, NULL, *focus - SETTING_ENTRIES);
        if (entry)
            hub_push(app, entry->screen_id, NULL);
    }
    return true;
}

#endif

#ifdef ALICEHUB_DESKTOP_UI
/* Windows desktop settings: categories on the left, the selected
 * category's options on the right. Mouse, keyboard and pads all work. */
#include <stdio.h>
#include <string.h>

typedef enum { ITEM_LANG, ITEM_FONT, ITEM_WINDOW, ITEM_SORT, ITEM_RESCAN, ITEM_ENTRY } ItemKind;
typedef struct { ItemKind kind; const HubActionEntry *entry; } SettingItem;
enum { CAT_GENERAL, CAT_GAMES, CAT_ONLINE, CAT_STORAGE, CAT_HELP, CAT_COUNT, MAX_ITEMS = 16 };
static const char *const cat_names[CAT_COUNT] = {
    "General", "Games & input", "Online", "Storage & saves", "Help & about"};
static const char *const cat_notes[CAT_COUNT] = {
    "Window, library order and game folders",
    "Add games from disk and set up controllers",
    "Catalog, downloads, access and updates",
    "Saves, backups and disk usage",
    "Manual, logs, licenses and links"};

static size_t category;
static bool in_items;

static int entry_category(const char *id)
{
    if (!strncmp(id, "online", 6) || !strncmp(id, "update", 6))
        return CAT_ONLINE;
    if (strstr(id, "save") || !strcmp(id, "support.storage"))
        return CAT_STORAGE;
    if (!strncmp(id, "support.", 8))
        return CAT_HELP;
    if (!strncmp(id, "local-import", 12) || strstr(id, "controller") || strstr(id, "profile"))
        return CAT_GAMES;
    return CAT_GENERAL;
}

static size_t collect(HubApp *app, size_t cat, SettingItem items[MAX_ITEMS])
{
    size_t n = 0;
    if (cat == CAT_GENERAL) {
        items[n++] = (SettingItem){ITEM_LANG, NULL};
        items[n++] = (SettingItem){ITEM_FONT, NULL};
        items[n++] = (SettingItem){ITEM_WINDOW, NULL};
        items[n++] = (SettingItem){ITEM_SORT, NULL};
        items[n++] = (SettingItem){ITEM_RESCAN, NULL};
    }
    const HubActionEntry *entry;
    for (size_t i = 0; n < MAX_ITEMS && (entry = hub_action_entry(app, HUB_SETTING_ENTRY, NULL, i)); ++i)
        if ((size_t)entry_category(entry->screen_id) == cat)
            items[n++] = (SettingItem){ITEM_ENTRY, entry};
    return n;
}

static void describe(HubApp *app, const SettingItem *item, const char **title, const char **value)
{
    switch (item->kind) {
    case ITEM_LANG:
        *title = "Interface language";
        *value = hub_ui_language() == HUB_UI_LANG_ZH ? "简体中文" : "English";
        break;
    case ITEM_FONT:
        *title = "Font";
        *value = hub_game_font_mode() == 1 ? "Bundled fonts" : "System font (Microsoft YaHei)";
        break;
    case ITEM_WINDOW:
        *title = "Window mode";
        *value = hub_is_fullscreen(app) ? "Fullscreen  (F11)" : "Windowed  (F11)";
        break;
    case ITEM_SORT:
        *title = "Library sort order";
        *value = hub_settings(app)->sort == HUB_SORT_ENGINE ? "By engine" : "By name";
        break;
    case ITEM_RESCAN:
        *title = "Rescan game folders";
        *value = "Scan now";
        break;
    default:
        *title = item->entry->label ? item->entry->label : item->entry->screen_id;
        *value = "Open  >";
        break;
    }
}

static void activate(HubApp *app, const SettingItem *item)
{
    if (item->kind == ITEM_LANG) {
        int next = hub_ui_language() == HUB_UI_LANG_ZH ? HUB_UI_LANG_EN : HUB_UI_LANG_ZH;
        if (!hub_ui_set_language(next))
            hub_dialog(app, "Could not save settings", "Check that the AliceHub-data folder is writable.");
        else
            hub_toast(app, next == HUB_UI_LANG_ZH ? "界面已切换为中文，部分页面重启后生效"
                                                  : "Language changed. Some pages update after a restart.");
    } else if (item->kind == ITEM_FONT) {
        if (!hub_set_game_font_mode(hub_game_font_mode() == 1 ? 0 : 1))
            hub_dialog(app, "Could not save settings", "Check that the AliceHub-data folder is writable.");
        else
            hub_toast(app, "Font changed. Games use it next launch; restart AliceHub for the menus.");
    } else if (item->kind == ITEM_WINDOW) {
        hub_toggle_fullscreen(app);
    } else if (item->kind == ITEM_SORT) {
        HubSettings next = *hub_settings(app);
        next.sort = next.sort == HUB_SORT_ENGINE ? HUB_SORT_NAME : HUB_SORT_ENGINE;
        if (!hub_apply_settings(app, &next))
            hub_dialog(app, "Could not save settings", "Check that the AliceHub-data folder is writable.");
    } else if (item->kind == ITEM_RESCAN) {
        hub_toast(app, hub_refresh_library(app) ? "Game library refreshed" : "Could not scan the game library");
    } else if (item->entry) {
        hub_push(app, item->entry->screen_id, NULL);
    }
}

static void win_draw(HubApp *app, size_t *focus, const HubGame *unused)
{
    (void)unused;
    if (*focus == (size_t)-1) {
        category = CAT_GENERAL;
        in_items = false;
        *focus = 0;
    }
    SettingItem items[MAX_ITEMS];
    size_t count = collect(app, category, items);
    if (*focus >= count)
        *focus = 0;
    hub_heading(app, "Settings", "ALICEHUB  /  WINDOWS");

    hub_draw_panel(app, 64, 236, 280, 384, 18, HUB_SURFACE);
    for (size_t i = 0; i < CAT_COUNT; ++i) {
        int x = 76, y = 248 + (int)i * 60, w = 256, h = 50;
        bool selected = i == category;
        bool hot = hub_mouse_over(app, x, y, w, h);
        if (selected && !in_items) {
            hub_draw_panel(app, x, y, w, h, 14, HUB_PRIMARY);
            hub_draw_panel(app, x + 2, y + 2, w - 4, h - 4, 12, HUB_CHIP);
        } else if (selected) {
            hub_draw_panel(app, x, y, w, h, 14, HUB_CHIP);
        } else if (hot) {
            hub_draw_panel(app, x, y, w, h, 14, HUB_SURFACE_VARIANT);
        }
        hub_draw_label(app, x + 20, y + 32, x + w - 10, 20, selected || hot ? HUB_INK : HUB_MUTED, cat_names[i]);
        hub_add_hit_custom(app, x, y, w, h, HUB_HIT_SETTINGS_CATEGORY, i);
    }

    hub_draw_label(app, 372, 266, 1216, 26, HUB_INK, cat_names[category]);
    hub_draw_label(app, 372, 292, 1216, 18, HUB_MUTED, cat_notes[category]);
    const size_t page = 5;
    size_t first = *focus / page * page;
    for (size_t i = first; i < count && i < first + page; ++i) {
        int x = 364, y = 310 + (int)(i - first) * 62, w = 852, h = 54;
        bool focused = in_items && i == *focus;
        bool hot = hub_mouse_over(app, x, y, w, h);
        const char *title, *value;
        describe(app, &items[i], &title, &value);
        if (focused) {
            hub_draw_panel(app, x, y, w, h, 16, HUB_PRIMARY);
            hub_draw_panel(app, x + 2, y + 2, w - 4, h - 4, 14, HUB_CHIP);
        } else {
            hub_draw_panel(app, x, y, w, h, 16, hot ? HUB_SURFACE_VARIANT : HUB_SURFACE);
        }
        hub_draw_label(app, x + 24, y + 36, x + 520, 22, HUB_INK, title);
        hub_draw_label(app, x + 560, y + 35, x + w - 20, 18,
                     items[i].kind == ITEM_ENTRY ? HUB_MUTED : HUB_PRIMARY, value);
        hub_add_hit_custom(app, x, y, w, h, HUB_HIT_SETTINGS_ITEM, i);
    }
    if (count > page) {
        char pos[48];
        snprintf(pos, sizeof(pos), "%zu / %zu", first / page + 1, (count + page - 1) / page);
        hub_draw_label(app, 1120, 292, 1216, 16, HUB_MUTED, pos);
    }
    const char *confirm = "Open";
    if (!in_items)
        confirm = "Select";
    else if (count && items[*focus].kind != ITEM_ENTRY)
        confirm = items[*focus].kind == ITEM_RESCAN ? "Scan" : "Change";
    hub_hints_extra(app, confirm, "Back", NULL, NULL, false);
}

static bool win_input(HubApp *app, size_t *focus, const HubGame *unused, HubInput event)
{
    (void)unused;
    SettingItem items[MAX_ITEMS];
    size_t count = collect(app, category, items);
    switch (event) {
    case HUB_BACK:
        return false;
    case HUB_PREV_PAGE:
    case HUB_NEXT_PAGE:
        hub_settings_pick_category(app, focus,
            event == HUB_PREV_PAGE ? (category ? category - 1 : 0)
                                   : (category + 1 < CAT_COUNT ? category + 1 : category));
        return true;
    case HUB_UP:
    case HUB_DOWN:
        if (!in_items) {
            if (event == HUB_UP && category > 0)
                hub_settings_pick_category(app, focus, category - 1);
            else if (event == HUB_DOWN && category + 1 < CAT_COUNT)
                hub_settings_pick_category(app, focus, category + 1);
        } else if (count) {
            if (event == HUB_UP && *focus > 0)
                --*focus;
            else if (event == HUB_DOWN && *focus + 1 < count)
                ++*focus;
        }
        return true;
    case HUB_LEFT:
        in_items = false;
        return true;
    case HUB_RIGHT:
        if (count)
            in_items = true;
        return true;
    case HUB_CONFIRM:
        if (!in_items) {
            if (count) {
                in_items = true;
                *focus = 0;
            }
        } else if (*focus < count) {
            activate(app, &items[*focus]);
        }
        return true;
    default:
        return true;
    }
}

void hub_settings_pick_category(HubApp *app, size_t *focus, size_t index)
{
    (void)app;
    if (index >= CAT_COUNT)
        return;
    if (index != category)
        *focus = 0;
    category = index;
    in_items = false;
}

void hub_settings_pick_item(HubApp *app, size_t *focus, size_t index, bool do_activate)
{
    SettingItem items[MAX_ITEMS];
    size_t count = collect(app, category, items);
    if (index >= count)
        return;
    in_items = true;
    *focus = index;
    if (do_activate)
        activate(app, &items[index]);
}
#endif

bool hub_register_settings_screen(HubApp *app)
{
#ifdef ALICEHUB_DESKTOP_UI
    static const HubScreen win_screen = {"settings", win_draw, win_input};
    return hub_register_screen(app, &win_screen);
#else
    static const HubScreen screen = {"settings", draw, input};
    return hub_register_screen(app, &screen);
#endif
}
