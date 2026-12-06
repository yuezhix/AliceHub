#include "hub.h"
#include "install_transaction.h"
#include "instances.h"
#include "platform.h"
#include "support_files.h"
#include "update_screen.h"
#include "../picker_art.h"
#ifdef ALICEHUB_DESKTOP_UI
#define PICKER_TRANSLATE(text) hub_ui_tr(text)
#endif
#ifdef ALICEHUB_WINDOWS
bool hub_preferred_ui_font(char out[HUB_PATH_SIZE]);
#define PICKER_PREFERRED_FONT(out) hub_preferred_ui_font(out)
#endif
#include "../picker_renderer.h"

#include <curl/curl.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    const HubScreen *screen;
    size_t focus;
    HubGame game;
    bool has_game;
#ifdef ALICEHUB_DESKTOP_UI
    size_t scroll, seen_focus;   /* first visible row, focus at the last draw */
#endif
} Frame;

enum { ARTWORK_CACHE_SLOTS = 24 };
#ifdef ALICEHUB_DESKTOP_UI
enum {
    DESK_COLS = 6, DESK_ROWS = 2, DESK_CARD = 182, DESK_GAP = 12,
    DESK_ART_W = 166, DESK_ART_H = 124,
    DESK_ROW_H = 50, DESK_ROW_STEP = 54, DESK_LIST_ROWS = 7,
};
#endif

typedef struct {
    char key[HUB_PATH_SIZE];
    u16 *image;
    uint64_t last_used;
    bool cover;
    bool used;
} ArtworkSlot;

#ifdef ALICEHUB_LINUX
typedef enum {
    HIT_NONE,
    HIT_ONLINE_BANNER,
    HIT_GRID_CARD,
    HIT_LIST_ROW,
    HIT_HINT,
    HIT_DIALOG_DISMISS,
    HIT_NAV_TAB,
    HIT_SETTINGS_CATEGORY,
    HIT_SETTINGS_ITEM,
    HIT_MENU_ITEM,
    HIT_MENU_BACKDROP,
    HIT_SCROLLBAR,
    HIT_SEARCH_BOX,
    HIT_SEARCH_CLEAR,
    HIT_FILTER_CHIP
} HitKind;

typedef struct {
    int x, y, w, h;
    HitKind kind;
    size_t index;
    HubInput input;
#ifdef ALICEHUB_DESKTOP_UI
    char tip[160];
#endif
} HitRect;

enum { MAX_HITS = 64, MAX_CONTROLLERS = 8 };
#ifdef ALICEHUB_DESKTOP_UI
typedef struct { const char *label; int kind; const char *screen_id; } MenuItem;
#endif

enum {
    PAD_UP        = 1u << 0,
    PAD_DOWN      = 1u << 1,
    PAD_LEFT      = 1u << 2,
    PAD_RIGHT     = 1u << 3,
    PAD_CONFIRM   = 1u << 4,
    PAD_BACK      = 1u << 5,
    PAD_ACTION    = 1u << 6,
    PAD_SECONDARY = 1u << 7,
    PAD_PREV      = 1u << 8,
    PAD_NEXT      = 1u << 9,
};
#endif

struct HubApp {
    Picker picker;
    u16 *logo;
    ArtworkSlot artwork[ARTWORK_CACHE_SLOTS];
    uint64_t artwork_clock;
    bool loaded_artwork;
    bool artwork_pending;
    bool dirty;
    HubLibrary library;
    HubSettings settings;
    HubHandoff returned;
    const HubScreen *screens[64];
    const HubActionEntry *actions[HUB_ACTION_GROUPS][32];
    Frame stack[12];
    size_t screen_count, action_count[HUB_ACTION_GROUPS], depth;
    u64 blocked;
    bool latch_release, running;
    char dialog_title[128], dialog_detail[512], toast[256];
    unsigned toast_frames;
#ifdef ALICEHUB_LINUX
    HitRect hits[MAX_HITS];
    size_t hit_count;
    SDL_GameController *controllers[MAX_CONTROLLERS];
    u64 prev_pad;
    u64 repeat_dir;
    unsigned repeat_timer;
#endif
#ifdef ALICEHUB_DESKTOP_UI
    int mouse_x, mouse_y;
    bool mouse_inside;
    HitRect hover;
    bool hover_valid;
    SDL_Cursor *cursor_arrow, *cursor_hand;
    SDL_Rect normal_rect;
    Uint32 hover_since;
    bool tip_drawn;
    /* Scrollable region of the last frame (rows), for the mouse wheel. */
    size_t scroll_rows, scroll_visible;
    /* Context menu */
    bool menu_open;
    int menu_x, menu_y;
    size_t menu_count, menu_focus;
    MenuItem menu_items[16];
    HubGame menu_game;
    bool scroll_drag;
    int scroll_track_y, scroll_track_h;
    /* Inline search field registered by the screen drawn last. */
    char *live_buf;
    size_t live_cap;
    SDL_Rect live_rect;
    char live_comp[128];
    unsigned live_tick;
    size_t *chip_target;
    HubItemBadge list_badge;
#endif
};

static bool https_ready;

bool hub_https_ready(void) { return https_ready; }

#ifdef ALICEHUB_LINUX
static void add_hit(HubApp *app, int x, int y, int w, int h, HitKind kind, size_t index, HubInput input)
{
    if (app->hit_count < MAX_HITS)
        app->hits[app->hit_count++] = (HitRect){x, y, w, h, kind, index, input};
}

#ifdef ALICEHUB_DESKTOP_UI
static void add_hit_tip(HubApp *app, int x, int y, int w, int h, HitKind kind, size_t index,
                        HubInput input, const char *title, const char *detail)
{
    if (app->hit_count >= MAX_HITS)
        return;
    HitRect *hit = &app->hits[app->hit_count++];
    *hit = (HitRect){x, y, w, h, kind, index, input, {0}};
    if (title && detail && *detail)
        snprintf(hit->tip, sizeof(hit->tip), "%s  ·  %s", title, detail);
    else if (title)
        snprintf(hit->tip, sizeof(hit->tip), "%s", title);
}
#endif

static const HitRect *find_hit(const HubApp *app, int x, int y)
{
    for (size_t i = app->hit_count; i-- > 0; ) {
        const HitRect *h = &app->hits[i];
        if (x >= h->x && x < h->x + h->w && y >= h->y && y < h->y + h->h)
            return h;
    }
    return NULL;
}

static void open_controller_device(HubApp *app, int device_index)
{
    if (!SDL_IsGameController(device_index))
        return;
    SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(device_index);
    for (size_t i = 0; i < MAX_CONTROLLERS; ++i) {
        if (app->controllers[i]) {
            SDL_Joystick *joy = SDL_GameControllerGetJoystick(app->controllers[i]);
            if (joy && SDL_JoystickInstanceID(joy) == id)
                return;
        }
    }
    for (size_t i = 0; i < MAX_CONTROLLERS; ++i) {
        if (!app->controllers[i]) {
            app->controllers[i] = SDL_GameControllerOpen(device_index);
            return;
        }
    }
}

static void close_controller_id(HubApp *app, SDL_JoystickID id)
{
    for (size_t i = 0; i < MAX_CONTROLLERS; ++i) {
        if (!app->controllers[i])
            continue;
        SDL_Joystick *joy = SDL_GameControllerGetJoystick(app->controllers[i]);
        if (joy && SDL_JoystickInstanceID(joy) == id) {
            SDL_GameControllerClose(app->controllers[i]);
            app->controllers[i] = NULL;
        }
    }
}

static void open_all_controllers(HubApp *app)
{
    int count = SDL_NumJoysticks();
    for (int i = 0; i < count; ++i)
        open_controller_device(app, i);
}

static void close_all_controllers(HubApp *app)
{
    for (size_t i = 0; i < MAX_CONTROLLERS; ++i) {
        if (app->controllers[i]) {
            SDL_GameControllerClose(app->controllers[i]);
            app->controllers[i] = NULL;
        }
    }
}

static u64 poll_controllers_mask(const HubApp *app)
{
    u64 mask = 0;
    const int deadzone = 16384;
    for (size_t i = 0; i < MAX_CONTROLLERS; ++i) {
        SDL_GameController *c = app->controllers[i];
        if (!c || !SDL_GameControllerGetAttached(c))
            continue;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP) ||
            SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY) < -deadzone)
            mask |= PAD_UP;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN) ||
            SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY) > deadzone)
            mask |= PAD_DOWN;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT) ||
            SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX) < -deadzone)
            mask |= PAD_LEFT;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) ||
            SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX) > deadzone)
            mask |= PAD_RIGHT;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_A))
            mask |= PAD_CONFIRM;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_B) ||
            SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_START))
            mask |= PAD_BACK;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_X))
            mask |= PAD_ACTION;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_Y))
            mask |= PAD_SECONDARY;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_LEFTSHOULDER))
            mask |= PAD_PREV;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))
            mask |= PAD_NEXT;
    }
    return mask;
}

static void toggle_fullscreen(HubApp *app)
{
    if (!app->picker.window)
        return;
    app->picker.fullscreen = !app->picker.fullscreen;
    SDL_SetWindowFullscreen(app->picker.window,
                            app->picker.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    app->dirty = true;
}

void hub_app_suspend_for_child(HubApp *app)
{
    close_all_controllers(app);
    if (app->picker.window) {
        SDL_HideWindow(app->picker.window);
        SDL_PumpEvents();
    }
}

void hub_app_resume_from_child(HubApp *app)
{
    if (app->picker.window) {
        SDL_ShowWindow(app->picker.window);
        SDL_RaiseWindow(app->picker.window);
    }
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    open_all_controllers(app);
    app->prev_pad = poll_controllers_mask(app);
    app->repeat_dir = 0;
    app->repeat_timer = 0;
    app->dirty = true;
    hub_wait_for_release(app);
}
#endif

#ifdef ALICEHUB_DESKTOP_UI
void hub_add_hit_custom(HubApp *app, int x, int y, int w, int h, HubHitKind kind, size_t index)
{
    HitKind k = kind == HUB_HIT_SETTINGS_CATEGORY ? HIT_SETTINGS_CATEGORY : HIT_SETTINGS_ITEM;
    add_hit(app, x, y, w, h, k, index, HUB_CONFIRM);
}

static bool hub_mouse_over_any(const HubApp *app, int x, int y, int w, int h)
{
    return app->mouse_inside &&
           app->mouse_x >= x && app->mouse_x < x + w && app->mouse_y >= y && app->mouse_y < y + h;
}

bool hub_mouse_over(const HubApp *app, int x, int y, int w, int h)
{
    return !*app->dialog_title && !app->menu_open && hub_mouse_over_any(app, x, y, w, h);
}

void hub_toggle_fullscreen(HubApp *app) { toggle_fullscreen(app); }

void hub_search_box(HubApp *app, int x, int y, int w, int h, char *buf, size_t cap, const char *placeholder)
{
    Picker *p = &app->picker;
    bool filled = *buf || app->live_comp[0];
    bool hot = hub_mouse_over(app, x, y, w, h);
    picker_panel(p, x, y, w, h, h / 2, filled || hot ? PRIMARY : OUTLINE);
    picker_panel(p, x + 2, y + 2, w - 4, h - 4, h / 2 - 2, SURFACE);
    /* Magnifier glyph drawn from panels: ring plus handle. */
    int cx = x + 22, cy = y + h / 2 - 3;
    picker_panel(p, cx - 9, cy - 9, 18, 18, 9, MUTED);
    picker_panel(p, cx - 6, cy - 6, 12, 12, 6, SURFACE);
    for (int i = 0; i < 6; ++i)
        picker_panel(p, cx + 5 + i, cy + 5 + i, 3, 3, 1, MUTED);
    int text_x = x + 44, right = x + w - (*buf ? 46 : 18);
    int baseline = y + h / 2 + 8;
    if (!filled) {
        picker_label(p, text_x, baseline, right, 19, MUTED, placeholder);
    } else {
        char display[512];
        const char *cursor = (app->live_tick++ / 30) & 1 ? " " : "|";
        if (app->live_comp[0])
            snprintf(display, sizeof(display), "%s[%s]%s", buf, app->live_comp, cursor);
        else
            snprintf(display, sizeof(display), "%s%s", buf, cursor);
        picker_label(p, text_x, baseline, right, 20, INK, display);
    }
    add_hit_tip(app, x, y, w, h, HIT_SEARCH_BOX, 0, HUB_CONFIRM, NULL, NULL);
    if (*buf) {
        int bx = x + w - 40, by = y + (h - 32) / 2;
        bool over = hub_mouse_over(app, bx, by, 32, 32);
        picker_panel(p, bx, by, 32, 32, 16, over ? SURFACE_VARIANT : CHIP);
        picker_label(p, bx + 10, by + 23, bx + 30, 18, INK, "x");
        add_hit_tip(app, bx, by, 32, 32, HIT_SEARCH_CLEAR, 0, HUB_CONFIRM, "Clear search", NULL);
    }
    app->live_buf = buf;
    app->live_cap = cap;
    app->live_rect = (SDL_Rect){x, y, w, h};
}

void hub_list_badges(HubApp *app, HubItemBadge badge) { app->list_badge = badge; }

static void live_changed(HubApp *app);
static int text_width(const char *text, int ascii, int wide);

void hub_filter_chips(HubApp *app, int x, int y, const char *const *labels, size_t count, size_t *selected)
{
    Picker *p = &app->picker;
    for (size_t i = 0; i < count; ++i) {
        int w = text_width(labels[i], 9, 17) + 32, h = 36;
        bool on = i == *selected, hot = hub_mouse_over(app, x, y, w, h);
        if (on) {
            picker_panel(p, x, y, w, h, h / 2, PRIMARY);
        } else {
            picker_panel(p, x, y, w, h, h / 2, hot ? 0x59617A : OUTLINE);
            picker_panel(p, x + 1, y + 1, w - 2, h - 2, h / 2 - 1, hot ? CHIP : SURFACE);
        }
        picker_label(p, x + 16, y + 25, x + w - 6, 17, on ? ON_PRIMARY : INK, labels[i]);
        add_hit_tip(app, x, y, w, h, HIT_FILTER_CHIP, i, HUB_CONFIRM, NULL, NULL);
        x += w + 8;
    }
    app->chip_target = selected;
}

static void live_changed(HubApp *app)
{
    app->dirty = true;
    app->live_tick = 0;
    if (app->depth)
        app->stack[app->depth - 1].focus = 0;
}

static bool live_append(HubApp *app, const char *text);
static void live_backspace(char *buf);

/* Keys for the inline search field; false lets the normal bindings run. */
static bool live_key(HubApp *app, SDL_Keycode sym, SDL_Keymod mod)
{
    if (!app->live_buf || *app->dialog_title || app->menu_open)
        return false;
    if (app->live_comp[0])
        return true;
    bool ctrl = (mod & KMOD_CTRL) != 0, alt = (mod & KMOD_ALT) != 0;
    char *buf = app->live_buf;
    if (ctrl && sym == SDLK_v) {
        char *clip = SDL_GetClipboardText();
        if (clip) {
            for (char *c = clip; *c; ++c)
                if (*c == '\r' || *c == '\n' || *c == '\t')
                    *c = ' ';
            live_append(app, clip);
            SDL_free(clip);
        }
        return true;
    }
    if (ctrl && (sym == SDLK_u || (sym == SDLK_BACKSPACE && *buf))) {
        *buf = '\0';
        live_changed(app);
        return true;
    }
    if (ctrl || alt)
        return false;
    if (sym == SDLK_BACKSPACE || sym == SDLK_ESCAPE) {
        if (!*buf)
            return false;
        if (sym == SDLK_ESCAPE)
            *buf = '\0';
        else
            live_backspace(buf);
        live_changed(app);
        return true;
    }
    /* Printable keys arrive as SDL_TEXTINPUT. */
    return sym >= SDLK_SPACE && sym <= SDLK_z;
}
void hub_draw_panel(HubApp *app, int x, int y, int w, int h, int radius, unsigned color)
{
    picker_panel(&app->picker, x, y, w, h, radius, color);
}
void hub_draw_label(HubApp *app, int x, int baseline, int right, int size, unsigned color, const char *text)
{
    picker_label(&app->picker, x, baseline, right, size, color, text);
}
bool hub_is_fullscreen(const HubApp *app) { return app->picker.fullscreen; }

enum { NAV_LIBRARY, NAV_ONLINE, NAV_IMPORT, NAV_SETTINGS, NAV_COUNT };
static const char *const nav_labels[NAV_COUNT] = {"Library", "Online", "Import", "Settings"};
static const char *const nav_screens[NAV_COUNT] = {NULL, "online.catalog", "local-import.files", "settings"};

static int nav_current(const HubApp *app)
{
    if (app->depth < 2)
        return NAV_LIBRARY;
    const char *id = app->stack[1].screen->id;
    if (!strncmp(id, "online", 6))
        return NAV_ONLINE;
    if (!strncmp(id, "local-import", 12))
        return NAV_IMPORT;
    if (!strcmp(id, "settings"))
        return NAV_SETTINGS;
    return NAV_LIBRARY;
}

static void draw_nav(HubApp *app)
{
    Picker *p = &app->picker;
    int current = nav_current(app);
    for (int i = 0; i < NAV_COUNT; ++i) {
        int x = 576 + i * 160, y = 30, w = 148, h = 46;
        bool active = i == current;
        bool hot = hub_mouse_over(app, x, y, w, h);
        if (active)
            picker_panel(p, x, y, w, h, 23, PRIMARY);
        else if (hot)
            picker_panel(p, x, y, w, h, 23, SURFACE_VARIANT);
        picker_label(p, x + 28, y + 30, x + w - 8, 20, active ? ON_PRIMARY : (hot ? INK : MUTED), nav_labels[i]);
        add_hit(app, x, y, w, h, HIT_NAV_TAB, (size_t)i, HUB_CONFIRM);
    }
}

static int text_width(const char *text, int ascii, int wide)
{
    int w = 0;
    for (const unsigned char *p = (const unsigned char *)hub_ui_tr(text); *p; ++p)
        if (*p < 0x80)
            w += ascii;
        else if ((*p & 0xc0) == 0xc0)
            w += wide;
    return w;
}

static int hint_width(const char *key, const char *label)
{
    (void)key;
    int w = text_width(label, 11, 20) + 48;
    return w < 112 ? 112 : (w > 340 ? 340 : w);
}

/* Desktop action button. The keyboard shortcut is shown as a hover tip. */
static void hint_button(HubApp *app, int x, int w, const char *key, const char *label,
                        bool accent, HubInput input)
{
    Picker *p = &app->picker;
    const int y = 650, h = 42;
    bool hot = hub_mouse_over(app, x, y, w, h);
    if (accent) {
        picker_panel(p, x, y, w, h, 10, hot ? 0xC6CEFF : PRIMARY);
    } else {
        picker_panel(p, x, y, w, h, 10, hot ? 0x59617A : OUTLINE);
        picker_panel(p, x + 1, y + 1, w - 2, h - 2, 9, hot ? CHIP : SURFACE_VARIANT);
    }
    int tw = text_width(label, 11, 20);
    int tx = x + (w - tw) / 2;
    picker_label(p, tx < x + 12 ? x + 12 : tx, y + 28, x + w - 10, 19, accent ? ON_PRIMARY : INK, label);
    char tip[64];
    snprintf(tip, sizeof(tip), "Shortcut: %s", key);
    add_hit_tip(app, x, y, w, h, HIT_HINT, 0, input, tip, NULL);
}
#endif

static bool screen_is_static(const char *id)
{
    if (!id)
        return false;
    return !strcmp(id, "library") ||
           !strcmp(id, "details") ||
           !strcmp(id, "details.boot") ||
           !strcmp(id, "details.encoding") ||
           !strcmp(id, "settings") ||
           !strcmp(id, "support.licenses") ||
           !strcmp(id, "support.links") ||
           !strcmp(id, "support.logs") ||
           !strcmp(id, "support.manual") ||
           !strcmp(id, "update-check");
}

static void clear_artwork(HubApp *app)
{
    for (size_t i = 0; i < sizeof(app->artwork) / sizeof(*app->artwork); ++i) {
        free(app->artwork[i].image);
        app->artwork[i] = (ArtworkSlot){0};
    }
    app->artwork_clock = 0;
    app->artwork_pending = false;
}

static const u16 *visible_artwork(HubApp *app, size_t index, HubArtworkKey lookup,
                                  const void *data, bool cover)
{
    char key[HUB_PATH_SIZE];
    if (!lookup || !lookup(data, index, key))
        return NULL;
    size_t victim = 0;
    uint64_t oldest = UINT64_MAX;
    for (size_t i = 0; i < ARTWORK_CACHE_SLOTS; ++i) {
        ArtworkSlot *s = &app->artwork[i];
        if (s->used && s->cover == cover && !strcmp(s->key, key)) {
            s->last_used = ++app->artwork_clock;
            return s->image;
        }
        if (!s->used) {
            victim = i;
            oldest = 0;
        } else if (oldest != 0 && s->last_used < oldest) {
            oldest = s->last_used;
            victim = i;
        }
    }
    if (app->loaded_artwork) {
        app->artwork_pending = true;
        return NULL;
    }
    app->loaded_artwork = true;
    ArtworkSlot *cached = &app->artwork[victim];
    free(cached->image);
    snprintf(cached->key, sizeof(cached->key), "%s", key);
    cached->cover = cover;
    cached->used = true;
    cached->last_used = ++app->artwork_clock;
#ifdef ALICEHUB_DESKTOP_UI
    cached->image = cover ? picker_art_cover(key, DESK_ART_W, DESK_ART_H) : picker_art_catalog(key, 40, 40);
#else
    cached->image = cover ? picker_art_cover(key, ART_WIDTH, ART_HEIGHT) : picker_art_catalog(key, 48, 48);
#endif
    return cached->image;
}

bool hub_register_screen(HubApp *app, const HubScreen *screen)
{
    if (!screen || !screen->id || !*screen->id || !screen->draw)
        return false;
    if (app->screen_count == sizeof(app->screens) / sizeof(*app->screens)) {
        fprintf(stderr, "Hub screen registry full: %s\n", screen->id);
        return false;
    }
    for (size_t i = 0; i < app->screen_count; ++i)
        if (!strcmp(app->screens[i]->id, screen->id))
            return false;
    app->screens[app->screen_count++] = screen;
    return true;
}

bool hub_register_action(HubApp *app, HubActionGroup group, const HubActionEntry *entry)
{
    if ((unsigned)group >= HUB_ACTION_GROUPS || !entry || !entry->label || !entry->screen_id ||
        app->action_count[group] == sizeof(app->actions[group]) / sizeof(*app->actions[group]))
        return false;
    for (size_t i = 0; i < app->action_count[group]; ++i)
        if (!strcmp(app->actions[group][i]->screen_id, entry->screen_id))
            return false;
    app->actions[group][app->action_count[group]++] = entry;
    return true;
}

const HubActionEntry *hub_action_entry(const HubApp *app, HubActionGroup group,
                                      const HubGame *game, size_t index)
{
    if ((unsigned)group >= HUB_ACTION_GROUPS)
        return NULL;
    for (size_t i = 0; i < app->action_count[group]; ++i) {
        const HubActionEntry *entry = app->actions[group][i];
        if ((!entry->available || entry->available(game)) && !index--)
            return entry;
    }
    return NULL;
}

bool hub_push(HubApp *app, const char *id, const HubGame *game)
{
    if (app->depth == sizeof(app->stack) / sizeof(*app->stack))
        return false;
    for (size_t i = 0; i < app->screen_count; ++i) {
        if (!strcmp(app->screens[i]->id, id)) {
            Frame *frame = &app->stack[app->depth++];
            *frame = (Frame){.screen = app->screens[i], .focus = (size_t)-1};
            if (game) {
                frame->game = *game;
                frame->has_game = true;
            }
            hub_wait_for_release(app);
            app->dirty = true;
            return true;
        }
    }
    return false;
}

bool hub_pop(HubApp *app)
{
    if (app->depth <= 1)
        return false;
    --app->depth;
    hub_wait_for_release(app);
    app->dirty = true;
    return true;
}

void hub_wait_for_release(HubApp *app) { app->latch_release = true; }
void hub_request_quit(HubApp *app) { app->running = false; }
const HubLibrary *hub_library(const HubApp *app) { return &app->library; }
bool hub_refresh_library(HubApp *app)
{
    if (!hub_library_scan(&app->library, hub_root()))
        return false;
    size_t count = 0;
    for (size_t i = 0; i < app->library.count; ++i)
        if (!hub_install_pending(hub_root(), &app->library.games[i]))
            app->library.games[count++] = app->library.games[i];
    app->library.count = count;
    hub_library_sort(&app->library, app->settings.sort);
    clear_artwork(app);
    hub_details_invalidate();
    app->dirty = true;
    return true;
}

HubSettings *hub_settings(HubApp *app) { return &app->settings; }
bool hub_apply_settings(HubApp *app, const HubSettings *settings)
{
    if (!hub_settings_save(hub_root(), settings))
        return false;
    app->settings = *settings;
    hub_library_sort(&app->library, settings->sort);
    app->dirty = true;
    return true;
}
const char *hub_returned_instance(const HubApp *app) { return app->returned.game.instance_id; }

void hub_dialog(HubApp *app, const char *title, const char *detail)
{
    snprintf(app->dialog_title, sizeof(app->dialog_title), "%s", title);
    snprintf(app->dialog_detail, sizeof(app->dialog_detail), "%s", detail);
    app->dirty = true;
    hub_wait_for_release(app);
}

void hub_toast(HubApp *app, const char *message)
{
    snprintf(app->toast, sizeof(app->toast), "%s", message);
    app->toast_frames = 150;
    app->dirty = true;
}

static void launch_error(HubApp *app, const HubGame *game, const char *title, const char *detail)
{
    hub_support_record_error(hub_root(), game, detail);
    hub_dialog(app, title, detail);
}

void hub_launch(HubApp *app, const HubGame *game)
{
    char error[160] = {0};
    if (!hub_launch_game(app, game, error)) {
        launch_error(app, game, "Cannot start game",
                     *error ? error : "Engine launch failed.");
    }
}

bool hub_move_focus(size_t *focus, size_t count, size_t columns, size_t page, HubInput event)
{
    if (!count || !columns || !page)
        return false;
    if (*focus >= count)
        *focus = 0;
    size_t step;
    switch (event) {
    case HUB_LEFT: case HUB_RIGHT: step = 1; break;
    case HUB_UP: case HUB_DOWN: step = columns; break;
    case HUB_PREV_PAGE: case HUB_NEXT_PAGE: step = page; break;
    default: return false;
    }
    if (event == HUB_LEFT || event == HUB_UP || event == HUB_PREV_PAGE)
        *focus = step > *focus ? 0 : *focus - step;
    else
        *focus += step < count - *focus ? step : count - *focus - 1;
    return true;
}

void hub_heading(HubApp *app, const char *title, const char *subtitle)
{
    picker_label(&app->picker, 64, 149, 1216, 18, PRIMARY, subtitle);
    picker_label(&app->picker, 64, 205, 1216, 45, INK, title);
}

void hub_library_heading(HubApp *app, const char *subtitle, bool online_focused)
{
    Picker *p = &app->picker;
    picker_panel(p, 64, 122, 1152, 58, 14, online_focused ? PRIMARY : OUTLINE);
    picker_panel(p, 66, 124, 1148, 54, 12, online_focused ? CHIP : SURFACE);
    picker_label(p, 88, 160, 850, 28, INK, "Online Download");
    picker_label(p, 948, 159, 1192, 20, PRIMARY, "Browse the catalog  >");
    picker_label(p, 64, 226, 370, 36, INK, "Your games");
    picker_label(p, 375, 223, 1030, 18, PRIMARY, subtitle);
#ifdef ALICEHUB_LINUX
    add_hit(app, 64, 122, 1152, 58, HIT_ONLINE_BANNER, 0, HUB_CONFIRM);
#endif
}

void hub_link_card(HubApp *app, const char *detail, const char *url)
{
    Picker *p = &app->picker;
    picker_panel(p, 64, 242, 1152, 148, 18, SURFACE);
    picker_label(p, 96, 298, 1184, 25, INK, detail);
    picker_label(p, 96, 353, 1184, 22, PRIMARY, url);
}

void hub_hints(HubApp *app, const char *confirm, const char *back, const char *action)
{
    hub_hints_extra(app, confirm, back, action, NULL, true);
}

void hub_hints_extra(HubApp *app, const char *confirm, const char *back, const char *action,
                     const char *secondary, bool paging)
{
    Picker *p = &app->picker;
    picker_panel(p, 0, 628, PICKER_WIDTH, 1, 0, OUTLINE);
    picker_panel(p, 0, 629, PICKER_WIDTH, 91, 0, SURFACE);
#ifdef ALICEHUB_DESKTOP_UI
    /* Paging is done with the wheel, scrollbar or PgUp/PgDn on the desktop. */
    (void)paging;
    const struct { const char *key, *label; bool accent; HubInput input; } right[] = {
        {"Esc", back, false, HUB_BACK},
        {"Enter", confirm, true, HUB_CONFIRM},
        {"Ctrl+F", action, false, HUB_ACTION},
        {"Tab", secondary, false, HUB_SECONDARY},
    };
    int edge = 1216;
    for (size_t i = 0; i < sizeof(right) / sizeof(*right); ++i) {
        if (!right[i].label)
            continue;
        if (right[i].input == HUB_BACK && app->depth <= 1 && !strcmp(right[i].label, "Exit"))
            continue;
        int w = hint_width(right[i].key, right[i].label);
        edge -= w;
        hint_button(app, edge, w, right[i].key, right[i].label, right[i].accent, right[i].input);
        edge -= 12;
    }
    return;
#endif
    if (paging) {
        picker_hint(p, 64, "L", "Previous page", false);
        picker_hint(p, 296, "R", "Next page", false);
    }
    if (secondary)
        picker_hint(p, 506, "Y", secondary, false);
    if (action)
        picker_hint(p, 692, "X", action, false);
    if (confirm)
        picker_hint(p, 900, "A", confirm, true);
    if (back)
        picker_hint(p, 1094, "B", back, false);
#ifdef ALICEHUB_LINUX
    if (paging) {
        add_hit(app, 64, 646, 220, 48, HIT_HINT, 0, HUB_PREV_PAGE);
        add_hit(app, 296, 646, 200, 48, HIT_HINT, 0, HUB_NEXT_PAGE);
    }
    if (secondary)
        add_hit(app, 506, 646, 180, 48, HIT_HINT, 0, HUB_SECONDARY);
    if (action)
        add_hit(app, 692, 646, 200, 48, HIT_HINT, 0, HUB_ACTION);
    if (confirm)
        add_hit(app, 900, 646, 188, 48, HIT_HINT, 0, HUB_CONFIRM);
    if (back)
        add_hit(app, 1094, 646, 160, 48, HIT_HINT, 0, HUB_BACK);
#endif
}

void hub_empty(HubApp *app, const char *title, const char *detail)
{
    Picker *p = &app->picker;
    picker_panel(p, 64, 242, 1152, 334, 22, SURFACE);
    picker_label(p, 322, 377, 1070, 35, INK, title);
    picker_label(p, 322, 426, 1070, 22, MUTED, detail);
}

#ifdef ALICEHUB_DESKTOP_UI
/* Keep the focused row visible, but let the wheel scroll freely otherwise. */
static size_t desk_first_row(HubApp *app, size_t focus_row, bool has_focus, size_t rows, size_t visible)
{
    Frame *top = &app->stack[app->depth - 1];
    size_t first = top->scroll;
    if (has_focus && top->seen_focus != focus_row) {
        if (focus_row < first)
            first = focus_row;
        else if (focus_row >= first + visible)
            first = focus_row - visible + 1;
    }
    top->seen_focus = has_focus ? focus_row : (size_t)-1;
    if (rows <= visible)
        first = 0;
    else if (first > rows - visible)
        first = rows - visible;
    top->scroll = first;
    app->scroll_rows = rows;
    app->scroll_visible = visible;
    return first;
}

static void desk_scrollbar(HubApp *app, int x, int y, int h, size_t first, size_t rows, size_t visible)
{
    if (rows <= visible)
        return;
    Picker *p = &app->picker;
    picker_panel(p, x, y, 8, h, 4, SURFACE_VARIANT);
    int thumb = (int)((size_t)h * visible / rows);
    if (thumb < 28)
        thumb = 28;
    int ty = y + (int)((size_t)(h - thumb) * first / (rows - visible));
    picker_panel(p, x, ty, 8, thumb, 4, hub_mouse_over(app, x - 6, y, 20, h) ? PRIMARY : MUTED);
    add_hit(app, x - 6, y, 20, h, HIT_SCROLLBAR, (size_t)h, HUB_CONFIRM);
}

static void desk_monogram(Picker *p, int x, int y, int w, int h, const char *name)
{
    picker_panel(p, x, y, w, h, 10, SURFACE_VARIANT);
    char mono[8] = {0};
    if (name && *name) {
        u32 cp;
        ssize_t n = decode_utf8(&cp, (const u8 *)name);
        if (n > 0 && n < (ssize_t)sizeof(mono))
            memcpy(mono, name, (size_t)n);
        if (n == 1)
            mono[0] = (char)toupper((unsigned char)mono[0]);
    }
    picker_label(p, x + w / 2 - 18, y + h / 2 + 20, x + w, 48, MUTED, mono);
}

static void desk_grid(HubApp *app, size_t count, size_t focus, HubItems items, HubArtworkKey artwork, const void *data)
{
    Picker *p = &app->picker;
    size_t rows = (count + DESK_COLS - 1) / DESK_COLS;
    size_t first = desk_first_row(app, focus < count ? focus / DESK_COLS : 0, focus < count, rows, DESK_ROWS);
    for (size_t i = first * DESK_COLS; i < count && i < (first + DESK_ROWS) * DESK_COLS; ++i) {
        int x = 64 + (int)(i % DESK_COLS) * (DESK_CARD + DESK_GAP);
        int y = 242 + (int)(i / DESK_COLS - first) * (DESK_CARD + DESK_GAP);
        bool active = i == focus, hot = hub_mouse_over(app, x, y, DESK_CARD, DESK_CARD);
        HubItem item = items(data, i);
        picker_panel(p, x, y, DESK_CARD, DESK_CARD, 14, active ? PRIMARY : hot ? 0x59617A : OUTLINE);
        picker_panel(p, x + 2, y + 2, DESK_CARD - 4, DESK_CARD - 4, 12,
                     active ? CHIP : hot ? SURFACE_VARIANT : SURFACE);
        const u16 *image = visible_artwork(app, i, artwork, data, true);
        if (image)
            picker_image(p, x + 8, y + 8, DESK_ART_W, DESK_ART_H, 10, image);
        else
            desk_monogram(p, x + 8, y + 8, DESK_ART_W, DESK_ART_H, item.title);
        picker_label(p, x + 10, y + 156, x + DESK_CARD - 8, 17, INK, item.title);
        if (item.subtitle)
            picker_label(p, x + 10, y + 175, x + DESK_CARD - 8, 13, MUTED, item.subtitle);
        add_hit_tip(app, x, y, DESK_CARD, DESK_CARD, HIT_GRID_CARD, i, HUB_CONFIRM, item.title, item.subtitle);
    }
    desk_scrollbar(app, 1226, 242, DESK_ROWS * DESK_CARD + DESK_GAP, first, rows, DESK_ROWS);
    char position[52];
    if (focus < count)
        snprintf(position, sizeof(position), "%zu of %zu", focus + 1, count);
    else
        snprintf(position, sizeof(position), "%zu games", count);
    picker_label(p, 1070, 223, 1216, 21, MUTED, position);
}

static void desk_list(HubApp *app, size_t count, size_t focus, HubItems items, HubArtworkKey artwork, const void *data)
{
    Picker *p = &app->picker;
    size_t first = desk_first_row(app, focus, focus < count, count, DESK_LIST_ROWS);
    for (size_t i = first; i < count && i < first + DESK_LIST_ROWS; ++i) {
        int y = 239 + (int)(i - first) * DESK_ROW_STEP;
        HubItem item = items(data, i);
        bool active = i == focus, hot = hub_mouse_over(app, 64, y, 1152, DESK_ROW_H);
        if (active) {
            picker_panel(p, 64, y, 1152, DESK_ROW_H, 10, PRIMARY);
            picker_panel(p, 66, y + 2, 1148, DESK_ROW_H - 4, 8, CHIP);
        } else {
            picker_panel(p, 64, y, 1152, DESK_ROW_H, 10, hot ? SURFACE_VARIANT : SURFACE);
        }
        const u16 *image = visible_artwork(app, i, artwork, data, false);
        if (image)
            picker_image(p, 74, y + 5, 40, 40, 6, image);
        int title_right = 850, tone = 0;
        const char *badge = app->list_badge ? app->list_badge(data, i, &tone) : NULL;
        if (badge) {
            static const unsigned bg[] = {0x313849, 0x1E4D3A, 0x4D3F1E};
            static const unsigned fg[] = {0xC4C6D0, 0x9EE6B8, 0xF0D08A};
            tone = tone >= 0 && tone <= 2 ? tone : 0;
            int bw = text_width(badge, 9, 16) + 24;
            int bx = 850 - bw;
            picker_panel(p, bx, y + 13, bw, 24, 12, bg[tone]);
            picker_label(p, bx + 12, y + 30, bx + bw - 6, 15, fg[tone], badge);
            title_right = bx - 12;
        }
        picker_label(p, artwork ? 128 : 84, y + 33, title_right, 21, INK, item.title);
        if (item.subtitle)
            picker_label(p, 870, y + 32, 1196, 17, MUTED, item.subtitle);
        add_hit_tip(app, 64, y, 1152, DESK_ROW_H, HIT_LIST_ROW, i, HUB_CONFIRM,
                    strlen(item.title) > 60 ? item.title : NULL, NULL);
    }
    desk_scrollbar(app, 1226, 239, DESK_LIST_ROWS * DESK_ROW_STEP - 4, first, count, DESK_LIST_ROWS);
    app->list_badge = NULL;
}
#endif

void hub_grid_art(HubApp *app, size_t count, size_t focus, HubItems items, HubArtworkKey artwork, const void *data)
{
#ifdef ALICEHUB_DESKTOP_UI
    if (count) {
        desk_grid(app, count, focus, items, artwork, data);
        return;
    }
#endif
    Picker *p = &app->picker;
    if (!count) {
        char empty_detail[160];
        snprintf(empty_detail, sizeof(empty_detail),
                 "Add a game to its engine's games folder (%s).", hub_storage_label());
        hub_empty(app, "No games to show", empty_detail);
        return;
    }
    size_t first = focus < count ? focus / CARD_COUNT * CARD_COUNT : 0;
    for (size_t i = first; i < count && i < first + CARD_COUNT; ++i) {
        int x = 64 + (int)(i - first) * 292;
        bool active = i == focus;
        HubItem item = items(data, i);
        picker_panel(p, x, 242, CARD_WIDTH, 334, 22, active ? PRIMARY : OUTLINE);
        picker_panel(p, x + 3, 245, CARD_WIDTH - 6, 328, 19, active ? CHIP : SURFACE);
        const u16 *image = visible_artwork(app, i, artwork, data, true);
        if (image)
            picker_image(p, x + 12, 254, ART_WIDTH, ART_HEIGHT, 16, image);
        else
            picker_placeholder(p, x + 12, 254, item.title);
        picker_label(p, x + 17, 494, x + CARD_WIDTH - 17, 24, INK, item.title);
        if (item.subtitle)
            picker_label(p, x + 17, 550, x + CARD_WIDTH - 17, 18, MUTED, item.subtitle);
#ifdef ALICEHUB_LINUX
        add_hit(app, x, 242, CARD_WIDTH, 334, HIT_GRID_CARD, i, HUB_CONFIRM);
#endif
    }
    char position[52];
    if (focus < count)
        snprintf(position, sizeof(position), "%zu of %zu", focus + 1, count);
    else
        snprintf(position, sizeof(position), "%zu games", count);
    picker_label(p, 1070, 223, 1216, 21, MUTED, position);
}

void hub_list_art(HubApp *app, size_t count, size_t focus, HubItems items, HubArtworkKey artwork, const void *data)
{
#ifdef ALICEHUB_DESKTOP_UI
    desk_list(app, count, focus, items, artwork, data);
    return;
#endif
    Picker *p = &app->picker;
    const size_t page = 5;
    size_t first = focus < count ? focus / page * page : 0;
    for (size_t i = first; i < count && i < first + page; ++i) {
        int y = 239 + (int)(i - first) * 70;
        HubItem item = items(data, i);
        picker_panel(p, 64, y, 1152, 60, 14, i == focus ? CHIP : SURFACE);
        const u16 *image = visible_artwork(app, i, artwork, data, false);
        if (image)
            picker_image(p, 74, y + 6, 48, 48, 7, image);
        picker_label(p, artwork ? 138 : 88, y + 38, 850, 26, INK, item.title);
        if (item.subtitle)
            picker_label(p, 870, y + 38, 1190, 21, MUTED, item.subtitle);
#ifdef ALICEHUB_LINUX
        add_hit(app, 64, y, 1152, 60, HIT_LIST_ROW, i, HUB_CONFIRM);
#endif
    }
}

void hub_list(HubApp *app, size_t count, size_t focus, HubItems items, const void *data)
{
    hub_list_art(app, count, focus, items, NULL, data);
}

#ifdef ALICEHUB_DESKTOP_UI
enum { MENU_LAUNCH, MENU_DETAILS, MENU_SCREEN };
enum { MENU_W = 280, MENU_ITEM_H = 40 };

static void menu_close(HubApp *app)
{
    app->menu_open = false;
    app->dirty = true;
}

static void menu_open_for_game(HubApp *app, const HubGame *game, int x, int y)
{
    if (!game)
        return;
    app->menu_game = *game;
    app->menu_count = 0;
    app->menu_items[app->menu_count++] = (MenuItem){"Start game", MENU_LAUNCH, NULL};
    app->menu_items[app->menu_count++] = (MenuItem){"Details", MENU_DETAILS, NULL};
    const HubActionEntry *entry;
    for (size_t i = 0; app->menu_count < sizeof(app->menu_items) / sizeof(*app->menu_items) &&
                       (entry = hub_action_entry(app, HUB_DETAIL_ACTION, &app->menu_game, i)); ++i)
        if (entry->label && *entry->label)
            app->menu_items[app->menu_count++] =
                (MenuItem){entry->label, MENU_SCREEN, entry->screen_id};
    int h = (int)app->menu_count * MENU_ITEM_H + 12;
    if (x + MENU_W > PICKER_WIDTH - 8)
        x = PICKER_WIDTH - 8 - MENU_W;
    if (y + h > PICKER_HEIGHT - 8)
        y = PICKER_HEIGHT - 8 - h;
    app->menu_x = x < 8 ? 8 : x;
    app->menu_y = y < 8 ? 8 : y;
    app->menu_focus = 0;
    app->menu_open = true;
    app->dirty = true;
}

static void menu_run(HubApp *app, size_t index)
{
    if (index >= app->menu_count)
        return;
    HubGame game = app->menu_game;
    int kind = app->menu_items[index].kind;
    const char *screen = app->menu_items[index].screen_id;
    menu_close(app);
    if (kind == MENU_LAUNCH)
        hub_launch(app, &game);
    else if (kind == MENU_DETAILS)
        hub_push(app, "details", &game);
    else if (screen)
        hub_push(app, screen, &game);
}

static void draw_menu(HubApp *app)
{
    Picker *p = &app->picker;
    add_hit(app, 0, 0, PICKER_WIDTH, PICKER_HEIGHT, HIT_MENU_BACKDROP, 0, HUB_BACK);
    int h = (int)app->menu_count * MENU_ITEM_H + 12;
    picker_panel(p, app->menu_x + 4, app->menu_y + 6, MENU_W, h, 12, 0x08090C);
    picker_panel(p, app->menu_x, app->menu_y, MENU_W, h, 12, OUTLINE);
    picker_panel(p, app->menu_x + 1, app->menu_y + 1, MENU_W - 2, h - 2, 11, SURFACE_VARIANT);
    for (size_t i = 0; i < app->menu_count; ++i) {
        int y = app->menu_y + 6 + (int)i * MENU_ITEM_H;
        bool hot = hub_mouse_over_any(app, app->menu_x + 6, y, MENU_W - 12, MENU_ITEM_H);
        if (hot || i == app->menu_focus)
            picker_panel(p, app->menu_x + 6, y, MENU_W - 12, MENU_ITEM_H, 8, hot ? CHIP : 0x313849);
        picker_label(p, app->menu_x + 22, y + 27, app->menu_x + MENU_W - 12, 18,
                     i == 0 ? PRIMARY : INK, app->menu_items[i].label);
        add_hit(app, app->menu_x + 6, y, MENU_W - 12, MENU_ITEM_H, HIT_MENU_ITEM, i, HUB_CONFIRM);
    }
}

static void draw_tooltip(HubApp *app)
{
    if (!app->hover_valid || !app->hover.tip[0] || app->menu_open || *app->dialog_title ||
        SDL_GetTicks() - app->hover_since < 550)
        return;
    Picker *p = &app->picker;
    const char *tip = hub_ui_tr(app->hover.tip);
    int w = text_width(tip, 10, 18) + 28;
    if (w > 760)
        w = 760;
    int x = app->mouse_x + 14, y = app->mouse_y + 22;
    if (x + w > PICKER_WIDTH - 8)
        x = PICKER_WIDTH - 8 - w;
    if (y + 36 > PICKER_HEIGHT - 8)
        y = app->mouse_y - 44;
    picker_panel(p, x, y, w, 36, 8, OUTLINE);
    picker_panel(p, x + 1, y + 1, w - 2, 34, 7, 0x10131A);
    picker_label(p, x + 14, y + 24, x + w - 10, 16, INK, tip);
    app->tip_drawn = true;
}
#endif

static void draw_frame_contents(HubApp *app)
{
    app->loaded_artwork = false;
#ifdef ALICEHUB_LINUX
    app->hit_count = 0;
#endif
#ifdef ALICEHUB_DESKTOP_UI
    app->scroll_rows = app->scroll_visible = 0;
    app->live_buf = NULL;
    app->chip_target = NULL;
    app->list_badge = NULL;
#endif
    Picker *p = &app->picker;
    picker_begin(p, false);
    for (int y = 0; y < PICKER_HEIGHT; ++y)
        picker_panel(p, 0, y, PICKER_WIDTH, 1, 0, picker_mix(0x171C2E, 0x0E1014, y * 255 / PICKER_HEIGHT));
    picker_panel(p, 0, 0, PICKER_WIDTH, 106, 0, SURFACE);
    if (app->logo)
        picker_image(p, 64, 24, 58, 58, 16, app->logo);
    picker_label(p, 141, 69, 800, 40, INK, "AliceHub");
#ifdef ALICEHUB_DESKTOP_UI
    draw_nav(app);
#else
    picker_panel(p, 1028, 32, 188, 42, 21, CHIP);
    picker_label(p, 1055, 60, 1196, 21, PRIMARY, hub_platform_badge());
#endif
    Frame *top = &app->stack[app->depth - 1];
    top->screen->draw(app, &top->focus, top->has_game ? &top->game : NULL);
    if (app->toast_frames) {
        --app->toast_frames;
        if (!app->toast_frames)
            app->dirty = true;
        picker_panel(p, 362, 558, 556, 56, 16, CHIP);
        picker_label(p, 385, 595, 896, 22, INK, app->toast);
    }
    if (*app->dialog_title) {
        for (int y = 107; y < 628; ++y)
            for (int x = 0; x < PICKER_WIDTH; ++x) {
                u16 *pixel = p->pixels + y * p->stride + x;
                *pixel = (*pixel & 0xf7de) >> 1;
            }
        picker_panel(p, 222, 242, 836, 240, 22, OUTLINE);
        picker_panel(p, 224, 244, 832, 236, 20, SURFACE_VARIANT);
        picker_label(p, 260, 308, 1020, 32, WARN, app->dialog_title);
        picker_label(p, 260, 365, 1020, 22, INK, app->dialog_detail);
        picker_panel(p, 260, 401, 164, 45, 16, PRIMARY);
#ifdef ALICEHUB_DESKTOP_UI
        picker_label(p, 318, 431, 415, 20, ON_PRIMARY, "OK");
#else
        picker_label(p, 278, 431, 415, 20, ON_PRIMARY, "A   Dismiss");
#endif
#ifdef ALICEHUB_LINUX
        add_hit(app, 222, 242, 836, 240, HIT_DIALOG_DISMISS, 0, HUB_CONFIRM);
#endif
    }
#ifdef ALICEHUB_DESKTOP_UI
    if (app->menu_open && !*app->dialog_title)
        draw_menu(app);
    app->tip_drawn = false;
    draw_tooltip(app);
#endif
}

#ifdef ALICEHUB_DESKTOP_UI
static void sync_text_input(HubApp *app)
{
    bool want = app->live_buf && !*app->dialog_title && !app->menu_open;
    if (want) {
        SDL_SetTextInputRect(&app->live_rect);
        if (!SDL_IsTextInputActive())
            SDL_StartTextInput();
    } else if (SDL_IsTextInputActive()) {
        SDL_StopTextInput();
        app->live_comp[0] = '\0';
    }
}
#endif

static void draw_frame(HubApp *app)
{
    draw_frame_contents(app);
    picker_present(&app->picker);
#ifdef ALICEHUB_DESKTOP_UI
    sync_text_input(app);
#endif
}

#ifdef ALICEHUB_LINUX
static bool modal_append_utf8(char *buf, size_t cap, const char *text, bool numeric)
{
    if (!text || !*text)
        return false;
    size_t len = strlen(buf);
    if (numeric) {
        const unsigned char *start = (const unsigned char *)text;
        while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n')
            ++start;
        const unsigned char *end = start + strlen((const char *)start);
        while (end > start &&
               (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n'))
            --end;
        size_t chunk_len = (size_t)(end - start);
        if (!chunk_len || len + chunk_len >= cap)
            return false;
        for (const unsigned char *p = start; p < end; ++p) {
            if (!((*p >= '0' && *p <= '9') || *p == '.' || *p == '-'))
                return false;
        }
        memcpy(buf + len, start, chunk_len);
        buf[len + chunk_len] = '\0';
        return true;
    }
    bool changed = false;
    for (const unsigned char *p = (const unsigned char *)text; *p; ) {
        if (*p == '\r' || *p == '\n') {
            ++p;
            continue;
        }
        if (*p < 0x20 || *p == 0x7f) {
            ++p;
            continue;
        }
        u32 cp = 0;
        ssize_t n = decode_utf8(&cp, p);
        if (n <= 0) {
            ++p;
            continue;
        }
        if (len + (size_t)n < cap) {
            memcpy(buf + len, p, (size_t)n);
            len += (size_t)n;
            buf[len] = '\0';
            changed = true;
        }
        p += n;
    }
    return changed;
}

static void modal_backspace_utf8(char *buf)
{
    size_t len = strlen(buf);
    if (!len)
        return;
    --len;
    while (len > 0 && ((unsigned char)buf[len] & 0xc0u) == 0x80u)
        --len;
    buf[len] = '\0';
}

#ifdef ALICEHUB_DESKTOP_UI
static bool live_append(HubApp *app, const char *text)
{
    if (!app->live_buf || !modal_append_utf8(app->live_buf, app->live_cap, text, false))
        return false;
    live_changed(app);
    return true;
}

static void live_backspace(char *buf) { modal_backspace_utf8(buf); }
#endif

bool hub_app_text_prompt_modal(HubApp *app, const char *header, const char *guide,
                               const char *initial, bool numeric, char *out, size_t cap)
{
    if (!app || !out || cap < 2)
        return false;
    char *buf = calloc(cap, 1);
    if (!buf)
        return false;
    if (initial && *initial)
        snprintf(buf, cap, "%s", initial);

    char composition[128] = {0};
    SDL_Rect input_rect = {246, 314, 788, 56};
    SDL_SetTextInputRect(&input_rect);
    SDL_StartTextInput();

    bool accepted = false;
    bool active = true;
    u64 prev_pad = poll_controllers_mask(app);
    unsigned tick = 0;

    while (active && app->running && !hub_platform_quit_requested()) {
        Uint32 frame_start = SDL_GetTicks();
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
            case SDL_QUIT:
                app->running = false;
                active = false;
                break;
            case SDL_CONTROLLERDEVICEADDED:
                open_controller_device(app, ev.cdevice.which);
                break;
            case SDL_CONTROLLERDEVICEREMOVED:
                close_controller_id(app, ev.cdevice.which);
                break;
            case SDL_TEXTINPUT:
                composition[0] = '\0';
                modal_append_utf8(buf, cap, ev.text.text, numeric);
                break;
            case SDL_TEXTEDITING:
                snprintf(composition, sizeof(composition), "%s", ev.edit.text);
                break;
            case SDL_KEYDOWN: {
                SDL_Keycode sym = ev.key.keysym.sym;
                SDL_Keymod mod = (SDL_Keymod)ev.key.keysym.mod;
                bool ctrl = (mod & KMOD_CTRL) != 0;
                if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) {
                    if (!composition[0]) {
                        accepted = true;
                        active = false;
                    }
                } else if (sym == SDLK_ESCAPE) {
                    active = false;
                } else if (sym == SDLK_BACKSPACE) {
                    if (!composition[0]) {
                        if (ctrl)
                            buf[0] = '\0';
                        else
                            modal_backspace_utf8(buf);
                    }
                } else if (ctrl && sym == SDLK_v) {
                    char *clip = SDL_GetClipboardText();
                    if (clip) {
                        composition[0] = '\0';
                        modal_append_utf8(buf, cap, clip, numeric);
                        SDL_free(clip);
                    }
                } else if (ctrl && sym == SDLK_u) {
                    composition[0] = '\0';
                    buf[0] = '\0';
                } else if (ctrl && sym == SDLK_q) {
                    app->running = false;
                    active = false;
                }
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
                if (ev.button.button == SDL_BUTTON_RIGHT) {
                    active = false;
                } else if (ev.button.button == SDL_BUTTON_LEFT) {
                    int mx = ev.button.x, my = ev.button.y;
                    /* Confirm button: {246, 412, 184, 46} */
                    if (mx >= 246 && mx < 430 && my >= 412 && my < 458) {
                        accepted = true;
                        active = false;
                    /* Cancel button: {450, 412, 168, 46} */
                    } else if (mx >= 450 && mx < 618 && my >= 412 && my < 458) {
                        active = false;
                    }
                }
                break;
            default:
                break;
            }
        }

        u64 pad = poll_controllers_mask(app);
        u64 edge = pad & ~prev_pad;
        prev_pad = pad;
        if (edge & PAD_CONFIRM) {
            accepted = true;
            active = false;
        } else if (edge & PAD_BACK) {
            active = false;
        }

        if (!active)
            break;

        draw_frame_contents(app);
        Picker *p = &app->picker;
        for (int y = 0; y < PICKER_HEIGHT; ++y)
            for (int x = 0; x < PICKER_WIDTH; ++x) {
                u16 *pixel = p->pixels + y * p->stride + x;
                *pixel = (*pixel & 0xf7de) >> 1;
            }
        picker_panel(p, 210, 198, 860, 294, 22, OUTLINE);
        picker_panel(p, 212, 200, 856, 290, 20, SURFACE_VARIANT);
        picker_label(p, 246, 250, 1034, 30, INK, header && *header ? header : "Enter text");
        if (guide && *guide)
            picker_label(p, 246, 286, 1034, 19, MUTED, guide);
        picker_panel(p, 244, 312, 792, 60, 14, PRIMARY);
        picker_panel(p, 246, 314, 788, 56, 12, SURFACE);

        char display[1024];
        const char *cursor = ((tick / 30) & 1) ? "" : "|";
        if (composition[0])
            snprintf(display, sizeof(display), "%s[%s]%s", buf, composition, cursor);
        else
            snprintf(display, sizeof(display), "%s%s", buf, cursor);
        picker_label(p, 264, 351, 1018, 24, INK, display);

        picker_panel(p, 246, 412, 184, 46, 16, PRIMARY);
        picker_label(p, 266, 442, 418, 20, ON_PRIMARY, "Enter  Confirm");
        picker_panel(p, 450, 412, 168, 46, 16, CHIP);
        picker_label(p, 474, 442, 608, 20, INK, "Esc  Cancel");
        picker_label(p, 646, 442, 1034, 17, MUTED, "Ctrl+V Paste   Ctrl+U Clear");
        picker_present(p);

        ++tick;
        Uint32 elapsed = SDL_GetTicks() - frame_start;
        if (elapsed < 16)
            SDL_Delay(16 - elapsed);
    }

    SDL_StopTextInput();
    if (accepted)
        snprintf(out, cap, "%s", buf);
    free(buf);
    app->prev_pad = poll_controllers_mask(app);
    app->dirty = true;
    hub_wait_for_release(app);
    return accepted;
}
#endif

static void dispatch(HubApp *app, HubInput input)
{
    app->dirty = true;
#ifdef ALICEHUB_DESKTOP_UI
    if (app->menu_open && !*app->dialog_title) {
        if (input == HUB_UP && app->menu_focus > 0)
            --app->menu_focus;
        else if (input == HUB_DOWN && app->menu_focus + 1 < app->menu_count)
            ++app->menu_focus;
        else if (input == HUB_CONFIRM)
            menu_run(app, app->menu_focus);
        else if (input == HUB_BACK || input == HUB_LEFT)
            menu_close(app);
        return;
    }
#endif
    if (*app->dialog_title) {
        if (input == HUB_CONFIRM || input == HUB_BACK) {
            *app->dialog_title = 0;
            hub_wait_for_release(app);
        }
        return;
    }
    Frame *top = &app->stack[app->depth - 1];
    if (top->screen->input &&
        top->screen->input(app, &top->focus, top->has_game ? &top->game : NULL, input))
        return;
#ifdef ALICEHUB_DESKTOP_UI
    /* Closing the window quits on the desktop; Esc on the library does not. */
    if (input == HUB_BACK)
        hub_pop(app);
#else
    if (input == HUB_BACK && !hub_pop(app))
        app->running = false;
#endif
}

#ifdef ALICEHUB_DESKTOP_UI
static void nav_to(HubApp *app, int target)
{
    if (*app->dialog_title || target < 0 || target >= NAV_COUNT)
        return;
    size_t home_depth = nav_screens[target] ? 2 : 1;
    if (nav_current(app) == target && app->depth == home_depth)
        return;
    /* Leave through each screen's own Back handling so it can clean up. */
    for (int guard = 0; app->depth > 1 && guard < 64; ++guard) {
        dispatch(app, HUB_BACK);
        if (*app->dialog_title || !app->running)
            return;
    }
    while (app->depth > 1)
        hub_pop(app);
    if (nav_screens[target])
        hub_push(app, nav_screens[target], NULL);
    app->dirty = true;
}

static bool same_hit(const HitRect *a, const HitRect *b)
{
    return a->x == b->x && a->y == b->y && a->kind == b->kind && a->index == b->index &&
           a->input == b->input;
}

static void update_hover(HubApp *app)
{
    const HitRect *hit = app->mouse_inside ? find_hit(app, app->mouse_x, app->mouse_y) : NULL;
    bool valid = hit != NULL;
    if (valid != app->hover_valid || (valid && !same_hit(hit, &app->hover))) {
        app->hover_valid = valid;
        if (valid)
            app->hover = *hit;
        app->hover_since = SDL_GetTicks();
        app->dirty = true;
        bool hand = valid && hit->kind != HIT_MENU_BACKDROP;
        SDL_Cursor *cursor = hand ? app->cursor_hand : app->cursor_arrow;
        if (cursor)
            SDL_SetCursor(cursor);
    }
}


/* ---- Desktop mouse and keyboard ---------------------------------------- */
static bool top_is(const HubApp *app, const char *prefix)
{
    return app->depth > 0 && !strncmp(app->stack[app->depth - 1].screen->id, prefix, strlen(prefix));
}

static void scroll_to_pointer(HubApp *app, int y)
{
    if (app->scroll_rows <= app->scroll_visible || app->scroll_track_h <= 0)
        return;
    Frame *top = &app->stack[app->depth - 1];
    int rel = y - app->scroll_track_y;
    if (rel < 0)
        rel = 0;
    if (rel > app->scroll_track_h)
        rel = app->scroll_track_h;
    size_t range = app->scroll_rows - app->scroll_visible;
    size_t target = (size_t)rel * range / (size_t)app->scroll_track_h;
    if (target != top->scroll) {
        top->scroll = target;
        app->dirty = true;
    }
}

static void open_menu_for_card(HubApp *app, size_t index, int x, int y)
{
    if (!top_is(app, "library"))
        return;
    const HubGame *game = hub_library_game(app, index);
    if (!game)
        return;
    app->stack[app->depth - 1].focus = 1 + index;
    menu_open_for_game(app, game, x, y);
}

static bool desktop_key(HubApp *app, SDL_Keycode sym, SDL_Keymod mod, bool rep)
{
    bool ctrl = (mod & KMOD_CTRL) != 0, alt = (mod & KMOD_ALT) != 0, shift = (mod & KMOD_SHIFT) != 0;
    if (rep && (sym == SDLK_F5 || sym == SDLK_APPLICATION || sym == SDLK_F10))
        return true;
    if (sym == SDLK_F5) {
        if (!app->menu_open && !*app->dialog_title)
            hub_toast(app, hub_refresh_library(app) ? "Game library refreshed" : "Could not scan the game library");
        return true;
    }
    if (alt && sym == SDLK_LEFT) {
        dispatch(app, HUB_BACK);
        return true;
    }
    if (sym == SDLK_APPLICATION || (shift && sym == SDLK_F10)) {
        if (app->menu_open) {
            menu_close(app);
        } else if (top_is(app, "library")) {
            size_t focus = app->stack[app->depth - 1].focus;
            for (size_t i = 0; focus >= 1 && focus != (size_t)-1 && i < app->hit_count; ++i) {
                const HitRect *h = &app->hits[i];
                if (h->kind == HIT_GRID_CARD && h->index == focus - 1) {
                    open_menu_for_card(app, h->index, h->x + h->w / 2, h->y + h->h / 2);
                    break;
                }
            }
        }
        return true;
    }
    /* Gamepad-style letter bindings are not used on the desktop. */
    if (!ctrl && !alt && (sym == SDLK_w || sym == SDLK_a || sym == SDLK_s || sym == SDLK_d ||
                          sym == SDLK_q || sym == SDLK_e || sym == SDLK_y))
        return true;
    return false;
}

static void desktop_motion(HubApp *app, const SDL_MouseMotionEvent *m)
{
    app->mouse_x = m->x;
    app->mouse_y = m->y;
    app->mouse_inside = true;
    if (app->scroll_drag) {
        if (m->state & SDL_BUTTON_LMASK)
            scroll_to_pointer(app, m->y);
        else
            app->scroll_drag = false;
    }
    update_hover(app);
    if (*app->dialog_title || app->menu_open || app->depth == 0)
        return;
    const HitRect *hit = find_hit(app, m->x, m->y);
    if (hit && hit->kind == HIT_SETTINGS_ITEM) {
        Frame *top = &app->stack[app->depth - 1];
        hub_settings_pick_item(app, &top->focus, hit->index, false);
    }
}

static void desktop_mouse_down(HubApp *app, const SDL_MouseButtonEvent *b)
{
    if (*app->dialog_title) {
        if (b->button == SDL_BUTTON_LEFT || b->button == SDL_BUTTON_RIGHT)
            dispatch(app, HUB_CONFIRM);
        return;
    }
    const HitRect *hit = find_hit(app, b->x, b->y);
    if (app->menu_open) {
        if (b->button == SDL_BUTTON_LEFT && hit && hit->kind == HIT_MENU_ITEM)
            menu_run(app, hit->index);
        else
            menu_close(app);
        return;
    }
    if (app->depth == 0)
        return;
    Frame *top = &app->stack[app->depth - 1];
    if (b->button == SDL_BUTTON_X1) {
        dispatch(app, HUB_BACK);
        return;
    }
    if (b->button == SDL_BUTTON_RIGHT) {
        if (hit && hit->kind == HIT_GRID_CARD && top_is(app, "library"))
            open_menu_for_card(app, hit->index, b->x, b->y);
        else
            dispatch(app, HUB_BACK);
        return;
    }
    if (b->button != SDL_BUTTON_LEFT || !hit)
        return;
    bool twice = b->clicks >= 2;
    switch (hit->kind) {
    case HIT_ONLINE_BANNER:
        top->focus = 0;
        dispatch(app, HUB_CONFIRM);
        break;
    case HIT_GRID_CARD: {
        bool library = top_is(app, "library");
        top->focus = (library ? 1 : 0) + hit->index;
        app->dirty = true;
        if (twice) {
            const HubGame *game = library ? hub_library_game(app, hit->index) : NULL;
            if (game) {
                HubGame copy = *game;
                hub_launch(app, &copy);
            } else {
                dispatch(app, HUB_CONFIRM);
            }
        }
        break;
    }
    case HIT_LIST_ROW:
        top->focus = hit->index;
        app->dirty = true;
        /* File browsing: click selects, double-click opens. Menus act on one click. */
        if (!top_is(app, "local-import") || twice)
            dispatch(app, HUB_CONFIRM);
        break;
    case HIT_SEARCH_BOX:
        app->dirty = true;
        break;
    case HIT_FILTER_CHIP:
        if (app->chip_target && *app->chip_target != hit->index) {
            *app->chip_target = hit->index;
            live_changed(app);
        }
        break;
    case HIT_SEARCH_CLEAR:
        if (app->live_buf) {
            *app->live_buf = '\0';
            live_changed(app);
        }
        break;
    case HIT_SCROLLBAR:
        app->scroll_track_y = hit->y;
        app->scroll_track_h = hit->h;
        app->scroll_drag = true;
        scroll_to_pointer(app, b->y);
        break;
    case HIT_HINT:
        dispatch(app, hit->input);
        break;
    case HIT_DIALOG_DISMISS:
        dispatch(app, HUB_CONFIRM);
        break;
    case HIT_NAV_TAB:
        nav_to(app, (int)hit->index);
        break;
    case HIT_SETTINGS_CATEGORY:
        hub_settings_pick_category(app, &top->focus, hit->index);
        app->dirty = true;
        break;
    case HIT_SETTINGS_ITEM:
        hub_settings_pick_item(app, &top->focus, hit->index, true);
        app->dirty = true;
        break;
    default:
        break;
    }
}

static void desktop_wheel(HubApp *app, int dy)
{
    if (!dy || app->menu_open || *app->dialog_title || app->depth == 0)
        return;
    if (app->scroll_rows > app->scroll_visible) {
        Frame *top = &app->stack[app->depth - 1];
        size_t max = app->scroll_rows - app->scroll_visible;
        size_t next = top->scroll;
        if (dy > 0)
            next = next > 0 ? next - 1 : 0;
        else
            next = next < max ? next + 1 : max;
        if (next != top->scroll) {
            top->scroll = next;
            app->dirty = true;
        }
    } else {
        dispatch(app, dy > 0 ? HUB_UP : HUB_DOWN);
    }
}

static void remember_normal_rect(HubApp *app)
{
    SDL_Window *w = app->picker.window;
    if (!w || app->picker.fullscreen ||
        (SDL_GetWindowFlags(w) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)))
        return;
    SDL_GetWindowPosition(w, &app->normal_rect.x, &app->normal_rect.y);
    SDL_GetWindowSize(w, &app->normal_rect.w, &app->normal_rect.h);
}

static void window_state_path(char path[HUB_PATH_SIZE])
{
    snprintf(path, HUB_PATH_SIZE, "%s/window-state.txt", hub_root());
}

static void window_state_load(HubApp *app)
{
    SDL_Window *w = app->picker.window;
    if (!w)
        return;
    SDL_SetWindowMinimumSize(w, 960, 540);
    app->cursor_arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
    app->cursor_hand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);
    app->mouse_x = app->mouse_y = -1;
    char path[HUB_PATH_SIZE];
    window_state_path(path);
    FILE *f = fopen(path, "r");
    int x, y, ww, hh, max, fs;
    if (f && fscanf(f, "%d %d %d %d %d %d", &x, &y, &ww, &hh, &max, &fs) == 6 &&
        ww >= 960 && hh >= 540 && ww <= 16384 && hh <= 16384) {
        SDL_Rect want = {x, y, ww, hh};
        bool visible = false;
        for (int i = 0; i < SDL_GetNumVideoDisplays(); ++i) {
            SDL_Rect bounds, overlap;
            if (!SDL_GetDisplayUsableBounds(i, &bounds) &&
                SDL_IntersectRect(&want, &bounds, &overlap) && overlap.w >= 200 && overlap.h >= 100)
                visible = true;
        }
        SDL_SetWindowSize(w, ww, hh);
        if (visible)
            SDL_SetWindowPosition(w, x, y);
        else
            SDL_SetWindowPosition(w, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        remember_normal_rect(app);
        if (max)
            SDL_MaximizeWindow(w);
        if (fs && !app->picker.fullscreen)
            toggle_fullscreen(app);
    } else {
        remember_normal_rect(app);
    }
    if (f)
        fclose(f);
}

static void window_state_save(HubApp *app)
{
    SDL_Window *w = app->picker.window;
    if (!w || app->normal_rect.w <= 0 || app->normal_rect.h <= 0)
        return;
    char path[HUB_PATH_SIZE];
    window_state_path(path);
    FILE *f = fopen(path, "w");
    if (!f)
        return;
    bool max = (SDL_GetWindowFlags(w) & SDL_WINDOW_MAXIMIZED) != 0;
    fprintf(f, "%d %d %d %d %d %d\n", app->normal_rect.x, app->normal_rect.y,
            app->normal_rect.w, app->normal_rect.h, max ? 1 : 0, app->picker.fullscreen ? 1 : 0);
    fclose(f);
}

/* Headless UI snapshot used by CI and local checks:
 * ALICEHUB_UI_SNAPSHOT=out.bmp [ALICEHUB_UI_SNAPSHOT_PAGE=0..3] [ALICEHUB_UI_SNAPSHOT_MOUSE=x,y]
 * [ALICEHUB_UI_SNAPSHOT_SCREEN=<screen id>, opened for the first library game]
 * [ALICEHUB_UI_SNAPSHOT_TYPE=<text typed into the page's search field>] */
static bool ui_snapshot(HubApp *app)
{
    const char *out = getenv("ALICEHUB_UI_SNAPSHOT");
    if (!out || !*out)
        return false;
    const char *page = getenv("ALICEHUB_UI_SNAPSHOT_PAGE");
    if (page && *page)
        nav_to(app, atoi(page));
    const char *screen = getenv("ALICEHUB_UI_SNAPSHOT_SCREEN");
    if (screen && *screen) {
        const HubLibrary *library = hub_library(app);
        hub_push(app, screen, library->count ? &library->games[0] : NULL);
    }
    *app->dialog_title = 0;
    app->toast_frames = 0;
    draw_frame_contents(app);
    const char *typed = getenv("ALICEHUB_UI_SNAPSHOT_TYPE");
    if (typed && *typed && live_append(app, typed))
        draw_frame_contents(app);
    const char *mouse = getenv("ALICEHUB_UI_SNAPSHOT_MOUSE");
    if (mouse && sscanf(mouse, "%d,%d", &app->mouse_x, &app->mouse_y) == 2) {
        app->mouse_inside = true;
        const HitRect *hit = find_hit(app, app->mouse_x, app->mouse_y);
        Frame *top = &app->stack[app->depth - 1];
        if (hit && hit->kind == HIT_SETTINGS_ITEM)
            hub_settings_pick_item(app, &top->focus, hit->index, false);
        else if (hit && hit->kind == HIT_GRID_CARD && getenv("ALICEHUB_UI_SNAPSHOT_MENU"))
            open_menu_for_card(app, hit->index, app->mouse_x, app->mouse_y);
        draw_frame_contents(app);
        update_hover(app);
        app->hover_since = SDL_GetTicks() - 1000;
        draw_frame_contents(app);
    }
    FILE *f = fopen(out, "wb");
    if (!f)
        return true;
    const int w = PICKER_WIDTH, h = PICKER_HEIGHT, row = w * 3;
    unsigned char header[54] = {'B', 'M'};
    unsigned size = 54u + (unsigned)(row * h);
    for (int i = 0; i < 4; ++i) {
        header[2 + i] = (unsigned char)(size >> (8 * i));
        header[18 + i] = (unsigned char)((unsigned)w >> (8 * i));
        header[22 + i] = (unsigned char)((unsigned)h >> (8 * i));
    }
    header[10] = 54; header[14] = 40; header[26] = 1; header[28] = 24;
    fwrite(header, 1, sizeof(header), f);
    unsigned char *line = malloc((size_t)row);
    for (int y = h - 1; line && y >= 0; --y) {
        const u16 *src = app->picker.pixels + (size_t)y * app->picker.stride;
        for (int x = 0; x < w; ++x) {
            u16 px = src[x];
            line[x * 3 + 0] = (unsigned char)((px & 0x1f) << 3);
            line[x * 3 + 1] = (unsigned char)(((px >> 5) & 0x3f) << 2);
            line[x * 3 + 2] = (unsigned char)(((px >> 11) & 0x1f) << 3);
        }
        fwrite(line, 1, (size_t)row, f);
    }
    free(line);
    fclose(f);
    return true;
}
#endif

int main(int argc, char **argv)
{
#ifndef ALICEHUB_LINUX
    if (R_FAILED(romfsInit()))
        return 1;
#else
    hub_platform_install_signals();
#endif
#ifdef ALICEHUB_DESKTOP_UI
    hub_ui_language_load();
#endif
    static HubApp app;
    int status = 1;
    if (!picker_open(&app.picker))
        goto finish;
    https_ready = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    if (https_ready)
        atexit(curl_global_cleanup);
    char logo_path[HUB_PATH_SIZE];
    app.logo = hub_asset_path(logo_path, "alicehub.png") ? picker_art_load(logo_path, 58, 58) : NULL;
    hub_register_features(&app);
    if (!hub_push(&app, "library", NULL))
        goto finish;
    if (!hub_settings_load(hub_root(), &app.settings))
        hub_toast(&app, "Unsupported or damaged settings; using defaults");
    bool root_ok = !mkdir(hub_root(), 0777) || errno == EEXIST;
#ifdef ALICEHUB_DESKTOP_UI
    window_state_load(&app);
#endif
#ifndef ALICEHUB_LINUX
    if (root_ok)
        (void)hub_sync_shared_switch_assets();
#endif
    bool recovered = false;
    if (root_ok) {
        bool installs_ok = hub_install_recover(hub_root());
        bool copies_ok = hub_instance_recover(HUB_ROOT);
        recovered = installs_ok && copies_ok;
    }
    if (!root_ok || !hub_refresh_library(&app)) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Could not scan the %s library", hub_storage_label());
        hub_toast(&app, msg);
    } else if (!recovered) {
        hub_toast(&app, "Some interrupted installs could not be recovered.");
    }
    if (argc == 2 && !strcmp(argv[1], HUB_RETURN_ARG)) {
        if (!hub_handoff_take(hub_root(), true, &app.returned))
            hub_toast(&app, "Could not read the engine result");
        else if (*app.returned.error)
            launch_error(&app, &app.returned.game, hub_game_title(&app.returned.game), app.returned.error);
    } else {
        hub_start_update_check();
#ifndef ALICEHUB_LINUX
        AppletType applet_type = appletGetAppletType();
        if (applet_type != AppletType_Application && applet_type != AppletType_SystemApplication) {
            hub_dialog(&app, "Applet Mode (Low RAM)",
                       "Hold R when opening any game for Full RAM (~3 GB).");
        }
#endif
    }

    app.running = true;
    app.dirty = true;
#ifdef ALICEHUB_DESKTOP_UI
    if (ui_snapshot(&app))
        app.running = false;
#endif
#ifdef ALICEHUB_LINUX
#ifdef ALICEHUB_WINDOWS
    /* Show the window first, then start gamepad discovery (slow on Windows). */
    if (app.running) {
        app.dirty = false;
        draw_frame(&app);
        SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
    }
#endif
    open_all_controllers(&app);
    const u64 directions = PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT;
    const struct { u64 button; HubInput event; } pad_inputs[] = {
        {PAD_BACK, HUB_BACK}, {PAD_CONFIRM, HUB_CONFIRM},
        {PAD_ACTION, HUB_ACTION}, {PAD_SECONDARY, HUB_SECONDARY},
        {PAD_PREV, HUB_PREV_PAGE}, {PAD_NEXT, HUB_NEXT_PAGE},
        {PAD_UP, HUB_UP}, {PAD_DOWN, HUB_DOWN},
        {PAD_LEFT, HUB_LEFT}, {PAD_RIGHT, HUB_RIGHT},
    };
    while (app.running && !hub_platform_quit_requested()) {
        Uint32 frame_start = SDL_GetTicks();
        SDL_Event ev;
        while (app.running && SDL_PollEvent(&ev)) {
            switch (ev.type) {
            case SDL_QUIT:
                app.running = false;
                break;
            case SDL_WINDOWEVENT:
                switch (ev.window.event) {
                case SDL_WINDOWEVENT_EXPOSED:
                case SDL_WINDOWEVENT_RESIZED:
                case SDL_WINDOWEVENT_SIZE_CHANGED:
                case SDL_WINDOWEVENT_RESTORED:
                case SDL_WINDOWEVENT_SHOWN:
                case SDL_WINDOWEVENT_FOCUS_GAINED:
                    app.dirty = true;
#ifdef ALICEHUB_DESKTOP_UI
                    remember_normal_rect(&app);
#endif
                    break;
#ifdef ALICEHUB_DESKTOP_UI
                case SDL_WINDOWEVENT_MOVED:
                    remember_normal_rect(&app);
                    break;
                case SDL_WINDOWEVENT_LEAVE:
                    app.mouse_inside = false;
                    update_hover(&app);
                    break;
#endif
                default:
                    break;
                }
                break;
            case SDL_CONTROLLERDEVICEADDED:
                open_controller_device(&app, ev.cdevice.which);
                break;
            case SDL_CONTROLLERDEVICEREMOVED:
                close_controller_id(&app, ev.cdevice.which);
                break;
#ifdef ALICEHUB_DESKTOP_UI
            case SDL_TEXTINPUT:
                app.live_comp[0] = '\0';
                if (app.live_buf && !*app.dialog_title && !app.menu_open)
                    live_append(&app, ev.text.text);
                app.dirty = true;
                break;
            case SDL_TEXTEDITING:
                snprintf(app.live_comp, sizeof(app.live_comp), "%s", ev.edit.text);
                app.dirty = true;
                break;
#endif
            case SDL_KEYDOWN: {
                SDL_Keycode sym = ev.key.keysym.sym;
                SDL_Keymod mod = (SDL_Keymod)ev.key.keysym.mod;
                bool ctrl = (mod & KMOD_CTRL) != 0;
                bool alt = (mod & KMOD_ALT) != 0;
                bool rep = ev.key.repeat != 0;
#ifdef ALICEHUB_DESKTOP_UI
                if (live_key(&app, sym, mod)) {
                    app.dirty = true;
                    break;
                }
#endif
                if ((sym == SDLK_F11 && !rep) || (alt && (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) && !rep)) {
                    toggle_fullscreen(&app);
                } else if (ctrl && sym == SDLK_q && !rep) {
                    app.running = false;
                } else if (ctrl && sym == SDLK_f && !rep) {
                    dispatch(&app, HUB_ACTION);
#ifdef ALICEHUB_DESKTOP_UI
                } else if (desktop_key(&app, sym, mod, rep)) {
                    /* handled */
                } else if (ctrl && !rep && sym >= SDLK_1 && sym <= SDLK_4) {
                    nav_to(&app, (int)(sym - SDLK_1));
                } else if (ctrl && !rep && sym == SDLK_COMMA) {
                    nav_to(&app, NAV_SETTINGS);
#endif
                } else if (!ctrl && !alt) {
                    switch (sym) {
                    case SDLK_UP: case SDLK_w: dispatch(&app, HUB_UP); break;
                    case SDLK_DOWN: case SDLK_s: dispatch(&app, HUB_DOWN); break;
                    case SDLK_LEFT: case SDLK_a: dispatch(&app, HUB_LEFT); break;
                    case SDLK_RIGHT: case SDLK_d: dispatch(&app, HUB_RIGHT); break;
                    case SDLK_PAGEUP: case SDLK_q: dispatch(&app, HUB_PREV_PAGE); break;
                    case SDLK_PAGEDOWN: case SDLK_e: dispatch(&app, HUB_NEXT_PAGE); break;
                    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
                        if (!rep) dispatch(&app, HUB_CONFIRM);
                        break;
                    case SDLK_ESCAPE: case SDLK_BACKSPACE:
                        if (!rep) dispatch(&app, HUB_BACK);
                        break;
                    case SDLK_x:
                        if (!rep) dispatch(&app, HUB_ACTION);
                        break;
                    case SDLK_y: case SDLK_TAB:
                        if (!rep) dispatch(&app, HUB_SECONDARY);
                        break;
                    default:
                        break;
                    }
                }
                break;
            }
            case SDL_MOUSEMOTION: {
#ifdef ALICEHUB_DESKTOP_UI
                desktop_motion(&app, &ev.motion);
                break;
#endif
                if (*app.dialog_title || app.depth == 0)
                    break;
                const HitRect *hit = find_hit(&app, ev.motion.x, ev.motion.y);
                if (!hit)
                    break;
                Frame *top = &app.stack[app.depth - 1];
                size_t next_focus = top->focus;
                if (hit->kind == HIT_ONLINE_BANNER) {
                    next_focus = 0;
                } else if (hit->kind == HIT_GRID_CARD) {
                    size_t offset = !strcmp(top->screen->id, "library") ? 1 : 0;
                    next_focus = offset + hit->index;
                } else if (hit->kind == HIT_LIST_ROW) {
                    next_focus = hit->index;
                }
#ifdef ALICEHUB_DESKTOP_UI
                if (hit->kind == HIT_SETTINGS_ITEM) {
                    hub_settings_pick_item(&app, &top->focus, hit->index, false);
                    break;
                }
#endif
                if (next_focus != top->focus) {
                    top->focus = next_focus;
                    app.dirty = true;
                }
                break;
            }
            case SDL_MOUSEBUTTONDOWN: {
#ifdef ALICEHUB_DESKTOP_UI
                desktop_mouse_down(&app, &ev.button);
                break;
#endif
                if (ev.button.button == SDL_BUTTON_RIGHT) {
                    dispatch(&app, HUB_BACK);
                    break;
                }
#ifdef ALICEHUB_DESKTOP_UI
                if (ev.button.button == SDL_BUTTON_X1) {
                    dispatch(&app, HUB_BACK);
                    break;
                }
#endif
                if (ev.button.button != SDL_BUTTON_LEFT)
                    break;
                if (*app.dialog_title) {
                    dispatch(&app, HUB_CONFIRM);
                    break;
                }
                const HitRect *hit = find_hit(&app, ev.button.x, ev.button.y);
                if (!hit || app.depth == 0)
                    break;
                Frame *top = &app.stack[app.depth - 1];
                if (hit->kind == HIT_ONLINE_BANNER) {
                    top->focus = 0;
                    dispatch(&app, HUB_CONFIRM);
                } else if (hit->kind == HIT_GRID_CARD) {
                    size_t offset = !strcmp(top->screen->id, "library") ? 1 : 0;
                    top->focus = offset + hit->index;
                    dispatch(&app, HUB_CONFIRM);
                } else if (hit->kind == HIT_LIST_ROW) {
                    top->focus = hit->index;
                    dispatch(&app, HUB_CONFIRM);
                } else if (hit->kind == HIT_HINT) {
                    dispatch(&app, hit->input);
                } else if (hit->kind == HIT_DIALOG_DISMISS) {
                    dispatch(&app, HUB_CONFIRM);
                }
#ifdef ALICEHUB_DESKTOP_UI
                else if (hit->kind == HIT_NAV_TAB) {
                    nav_to(&app, (int)hit->index);
                } else if (hit->kind == HIT_SETTINGS_CATEGORY) {
                    hub_settings_pick_category(&app, &top->focus, hit->index);
                    app.dirty = true;
                } else if (hit->kind == HIT_SETTINGS_ITEM) {
                    hub_settings_pick_item(&app, &top->focus, hit->index, true);
                    app.dirty = true;
                }
#endif
                break;
            }
#ifdef ALICEHUB_DESKTOP_UI
            case SDL_MOUSEBUTTONUP:
                app.scroll_drag = false;
                break;
            case SDL_MOUSEWHEEL:
                desktop_wheel(&app, ev.wheel.y);
                break;
#else
            case SDL_MOUSEWHEEL:
                if (ev.wheel.y > 0)
                    dispatch(&app, HUB_UP);
                else if (ev.wheel.y < 0)
                    dispatch(&app, HUB_DOWN);
                break;
#endif
            default:
                break;
            }
        }
        if (app.running) {
            u64 held = poll_controllers_mask(&app);
            if (app.latch_release) {
                app.blocked = held;
                app.latch_release = false;
            }
            app.blocked &= held;
            u64 down = (held & ~app.prev_pad) & ~app.blocked;
            app.prev_pad = held;
            u64 dir = held & directions & ~app.blocked;
            u64 repeated = 0;
            if (dir && dir == app.repeat_dir) {
                if (app.repeat_timer > 0) {
                    --app.repeat_timer;
                } else {
                    repeated = dir;
                    app.repeat_timer = 6;
                }
            } else {
                app.repeat_dir = dir;
                app.repeat_timer = 18;
            }
            u64 keys = down | repeated;
            for (size_t i = 0; i < sizeof(pad_inputs) / sizeof(*pad_inputs); ++i) {
                if (keys & pad_inputs[i].button) {
                    dispatch(&app, pad_inputs[i].event);
                    break;
                }
            }
        }
#ifdef ALICEHUB_DESKTOP_UI
        if (app.hover_valid && app.hover.tip[0] && !app.tip_drawn && !app.menu_open &&
            SDL_GetTicks() - app.hover_since >= 550)
            app.dirty = true;
#endif
        if (app.running) {
            hub_poll_update_check(&app);
            bool static_screen = app.depth > 0 && screen_is_static(app.stack[app.depth - 1].screen->id);
            if (app.dirty || app.toast_frames > 0 || app.artwork_pending || !static_screen) {
                app.dirty = false;
                app.artwork_pending = false;
                draw_frame(&app);
            }
        }
        Uint32 elapsed = SDL_GetTicks() - frame_start;
        if (elapsed < 16)
            SDL_Delay(16 - elapsed);
    }
    hub_lifecycle_notify_exit();
#ifdef ALICEHUB_DESKTOP_UI
    window_state_save(&app);
#endif
    close_all_controllers(&app);
#else
    const u64 directions = HidNpadButton_Up | HidNpadButton_Down | HidNpadButton_Left | HidNpadButton_Right;
    const struct { u64 button; HubInput event; } inputs[] = {
        {HidNpadButton_B | HidNpadButton_Plus, HUB_BACK}, {HidNpadButton_A, HUB_CONFIRM},
        {HidNpadButton_X, HUB_ACTION}, {HidNpadButton_Y, HUB_SECONDARY},
        {HidNpadButton_L, HUB_PREV_PAGE}, {HidNpadButton_R, HUB_NEXT_PAGE},
        {HidNpadButton_Up, HUB_UP}, {HidNpadButton_Down, HUB_DOWN},
        {HidNpadButton_Left, HUB_LEFT}, {HidNpadButton_Right, HUB_RIGHT},
    };
    PadState pad;
    PadRepeater repeat;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    padRepeaterInitialize(&repeat, 18, 6);
    while (app.running && appletMainLoop()) {
        padUpdate(&pad);
        u64 held = padGetButtons(&pad);
        if (app.latch_release) {
            app.blocked = held;
            app.latch_release = false;
        }
        app.blocked &= held;
        padRepeaterUpdate(&repeat, held & directions & ~app.blocked);
        u64 keys = (padGetButtonsDown(&pad) | padRepeaterGetButtons(&repeat)) & ~app.blocked;
        for (size_t i = 0; i < sizeof(inputs) / sizeof(*inputs); ++i)
            if (keys & inputs[i].button) {
                dispatch(&app, inputs[i].event);
                break;
            }
        if (app.running) {
            hub_poll_update_check(&app);
            bool static_screen = app.depth > 0 && screen_is_static(app.stack[app.depth - 1].screen->id);
            if (app.dirty || app.toast_frames > 0 || app.artwork_pending || !static_screen) {
                app.dirty = false;
                app.artwork_pending = false;
                draw_frame(&app);
            }
        }
        svcSleepThread(16000000);
    }
#endif
    status = 0;
finish:
    hub_stop_update_check();
    hub_details_invalidate();
    clear_artwork(&app);
    free(app.logo);
    hub_library_free(&app.library);
    picker_close(&app.picker);
#ifndef ALICEHUB_LINUX
    romfsExit();
#endif
    return status;
}
