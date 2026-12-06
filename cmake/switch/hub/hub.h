#ifndef ALICEHUB_HUB_H
#define ALICEHUB_HUB_H

#include "model.h"

typedef struct HubApp HubApp;
typedef enum {
    HUB_UP, HUB_DOWN, HUB_LEFT, HUB_RIGHT, HUB_CONFIRM, HUB_BACK,
    HUB_ACTION, HUB_PREV_PAGE, HUB_NEXT_PAGE, HUB_SECONDARY
} HubInput;

typedef struct {
    const char *id;
    void (*draw)(HubApp *, size_t *focus, const HubGame *game);
    bool (*input)(HubApp *, size_t *focus, const HubGame *game, HubInput);
} HubScreen;

typedef enum { HUB_DETAIL_ACTION, HUB_SETTING_ENTRY, HUB_ACTION_GROUPS } HubActionGroup;
typedef struct {
    const char *label;
    const char *screen_id;
    bool (*available)(const HubGame *game);
} HubActionEntry;

bool hub_register_screen(HubApp *, const HubScreen *);
bool hub_register_action(HubApp *, HubActionGroup, const HubActionEntry *);
const HubActionEntry *hub_action_entry(const HubApp *, HubActionGroup, const HubGame *, size_t);
bool hub_push(HubApp *, const char *id, const HubGame *);
bool hub_pop(HubApp *);
void hub_wait_for_release(HubApp *);
void hub_dialog(HubApp *, const char *title, const char *detail);
void hub_toast(HubApp *, const char *message);
const HubLibrary *hub_library(const HubApp *);
bool hub_refresh_library(HubApp *);
HubSettings *hub_settings(HubApp *);
bool hub_apply_settings(HubApp *, const HubSettings *);
const char *hub_returned_instance(const HubApp *);
void hub_launch(HubApp *, const HubGame *);
void hub_request_quit(HubApp *);
#ifdef ALICEHUB_LINUX
bool hub_app_text_prompt_modal(HubApp *app, const char *header, const char *guide,
                               const char *initial, bool numeric, char *out, size_t cap);
void hub_app_suspend_for_child(HubApp *app);
void hub_app_resume_from_child(HubApp *app);
#endif
#ifdef ALICEHUB_DESKTOP_UI
/* Desktop (mouse + keyboard) helpers used only by the Windows build. */
typedef enum { HUB_HIT_SETTINGS_CATEGORY, HUB_HIT_SETTINGS_ITEM } HubHitKind;
void hub_add_hit_custom(HubApp *, int x, int y, int w, int h, HubHitKind, size_t index);
bool hub_mouse_over(const HubApp *, int x, int y, int w, int h);
void hub_toggle_fullscreen(HubApp *);
bool hub_is_fullscreen(const HubApp *);
void hub_settings_pick_category(HubApp *, size_t *focus, size_t index);
void hub_settings_pick_item(HubApp *, size_t *focus, size_t index, bool activate);
enum {
    HUB_INK = 0xECEEF4, HUB_MUTED = 0xA4AAB8, HUB_PRIMARY = 0xA9B6FF,
    HUB_SURFACE = 0x181B21, HUB_SURFACE_VARIANT = 0x242832, HUB_CHIP = 0x2B3568,
};
void hub_draw_panel(HubApp *, int x, int y, int w, int h, int radius, unsigned color);
void hub_draw_label(HubApp *, int x, int baseline, int right, int size, unsigned color, const char *text);
/* Always-active text field; typing filters live. Desktop only. */
void hub_search_box(HubApp *, int x, int y, int w, int h, char *buf, size_t cap, const char *placeholder);
/* Row badges for the next hub_list_art call (tone 0 neutral, 1 good, 2 note). Desktop only. */
typedef const char *(*HubItemBadge)(const void *data, size_t index, int *tone);
void hub_list_badges(HubApp *, HubItemBadge);
/* Segmented filter chips; a click stores the index in *selected. Desktop only. */
void hub_filter_chips(HubApp *, int x, int y, const char *const *labels, size_t count, size_t *selected);
enum { HUB_UI_LANG_EN = 0, HUB_UI_LANG_ZH = 2 };
int hub_ui_language(void);
void hub_ui_language_load(void);
bool hub_ui_set_language(int language);
const char *hub_ui_tr(const char *text);
int hub_game_font_mode(void);
const HubGame *hub_library_game(HubApp *, size_t index);
bool hub_set_game_font_mode(int mode);
#endif
/* Name shown for a library game: its Chinese catalog title on the desktop Hub
 * in Chinese, otherwise the folder name. */
const char *hub_game_title(const HubGame *game);
bool hub_game_title_matches(const HubGame *game, const char *query);

typedef struct { const char *title, *subtitle; } HubItem;
typedef HubItem (*HubItems)(const void *, size_t);
typedef bool (*HubArtworkKey)(const void *, size_t, char key[HUB_PATH_SIZE]);
bool hub_move_focus(size_t *, size_t count, size_t columns, size_t page, HubInput);
void hub_grid_art(HubApp *, size_t count, size_t focus, HubItems, HubArtworkKey, const void *);
void hub_list(HubApp *, size_t count, size_t focus, HubItems, const void *);
void hub_list_art(HubApp *, size_t count, size_t focus, HubItems, HubArtworkKey, const void *);
void hub_heading(HubApp *, const char *title, const char *subtitle);
void hub_library_heading(HubApp *, const char *subtitle, bool online_focused);
void hub_link_card(HubApp *, const char *detail, const char *url);
void hub_hints(HubApp *, const char *confirm, const char *back, const char *action);
void hub_hints_extra(HubApp *, const char *confirm, const char *back, const char *action,
                     const char *secondary, bool paging);
void hub_empty(HubApp *, const char *title, const char *detail);

typedef enum { HUB_PROGRESS_ACTIVE, HUB_PROGRESS_DONE, HUB_PROGRESS_FAILED } HubProgressState;
typedef struct {
    char id[48], title[96], detail[160];
    unsigned permille;
    HubProgressState state;
} HubProgress;

bool hub_progress_publish(const HubProgress *);
size_t hub_progress_snapshot(HubProgress *, size_t capacity);
void hub_progress_remove(const char *id);

void hub_register_features(HubApp *);
bool hub_https_ready(void);
bool hub_socket_acquire(void);
void hub_socket_release(void);
bool hub_register_library_screen(HubApp *);
bool hub_register_details_screen(HubApp *);
void hub_details_invalidate(void);
bool hub_register_settings_screen(HubApp *);

#endif
