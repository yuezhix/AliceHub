/* Calls into the Hub's screen modules for the WebView desktop front end
 * (cmake/desktop). Only compiled with ALICEHUB_DESKTOP_APP: the SDL Hub on
 * Switch, Linux and Windows does not use them. Each block lives next to the
 * screen whose state it shares, so both front ends run the same jobs. */
#ifndef ALICEHUB_HUB_DESKTOP_CORE_H
#define ALICEHUB_HUB_DESKTOP_CORE_H

#include "hub.h"
#include "online_install.h"
#include "save_store.h"
#include "mods.h"

/* ---- online.c ------------------------------------------------------------ */

typedef struct {
    const char *id, *title, *title_zh, *title_ja;
    const char *lang; /* text language before patches: ja, zh, zh-jp, en */
    bool cn_patch;    /* a Chinese patch is offered in Mods */
} DesktopOnlineGame;

typedef struct {
    bool ready, okay;
    OnlinePlan plan;
    char error[160];
} DesktopOnlinePreview;

typedef struct {
    const char *id;    /* catalog id of the install task, or "" */
    const char *state; /* idle, active, paused, failed, completed, canceled */
    bool clearing, can_retry;
} DesktopOnlineTask;

size_t desktop_online_count(void);
bool desktop_online_game(size_t index, DesktopOnlineGame *out);
bool desktop_online_consent(void);
bool desktop_online_recovery_ok(void);
bool desktop_online_set_consent(bool enabled);
void desktop_online_collect(HubApp *app);
bool desktop_online_inspect(HubApp *app, const char *id);
bool desktop_online_preview(HubApp *app, const char *id, DesktopOnlinePreview *out);
bool desktop_online_install(HubApp *app, const char *id);
void desktop_online_task(HubApp *app, DesktopOnlineTask *out);
bool desktop_online_task_action(HubApp *app, const char *action);

/* ---- import_screen.c ------------------------------------------------------- */

typedef struct {
    bool ok, canceled, recovery;
    HubGame game;
    char error[160];
} DesktopImportResult;

bool desktop_import_start(HubApp *app, const char *path);
bool desktop_import_running(void);
void desktop_import_cancel(void);
/* True once, when a finished import has been collected into *out. */
bool desktop_import_collect(HubApp *app, DesktopImportResult *out);

/* ---- save_manager.c -------------------------------------------------------- */

typedef struct {
    HubSaveOp op;
    HubGame game;
    bool ok;
    char detail[160];
} DesktopSaveResult;

const char *desktop_save_op_folder(HubSaveOp op);
bool desktop_save_op_confirm(HubSaveOp op);
bool desktop_save_running(void);
bool desktop_save_start(HubApp *app, const HubGame *game, HubSaveOp op);
void desktop_save_cancel(void);
bool desktop_save_collect(DesktopSaveResult *out);

/* ---- mods_screen.c --------------------------------------------------------- */

typedef struct {
    int kind; /* ModsKind */
    bool state_ok, installed;
    const char *version;
    int file_id;
} DesktopModsCategory;

typedef struct {
    const char *operation; /* browse, install, local, remove */
    int kind;
    HubGame game;
    bool ok, canceled, recovery;
    char error[160];
} DesktopModsResult;

const char *desktop_mods_kind_label(int kind);
size_t desktop_mods_state(const HubGame *game, DesktopModsCategory out[2]);
bool desktop_mods_running(void);
bool desktop_mods_browse(HubApp *app, const HubGame *game, int kind);
const ModsCatalog *desktop_mods_catalog(int kind);
bool desktop_mods_install(HubApp *app, const HubGame *game, int kind, size_t index, char error[160]);
bool desktop_mods_local(HubApp *app, const HubGame *game, int kind, const char *archive, char error[160]);
bool desktop_mods_remove(HubApp *app, const HubGame *game, int kind);
void desktop_mods_cancel(void);
bool desktop_mods_collect(HubApp *app, DesktopModsResult *out);

/* ---- fullcg.c --------------------------------------------------------------- */

const char *desktop_fullcg_builtin(const HubGame *game);
bool desktop_fullcg_gallery_on(const HubGame *game);
bool desktop_fullcg_gallery_set(const HubGame *game, bool on);
bool desktop_fullcg_search(const HubGame *game, bool japanese);
bool desktop_fullcg_import_folder(const HubGame *game, char path[HUB_PATH_SIZE]);

/* ---- instance_actions.c ---------------------------------------------------- */

typedef struct {
    bool ok, copy;
    HubGame game;
    char name[HUB_NAME_SIZE];
    char detail[160];
} DesktopInstanceResult;

bool desktop_instance_suggest(const HubGame *game, char name[HUB_NAME_SIZE]);
bool desktop_instance_start(HubApp *app, const HubGame *game, int kind, const char *name);
bool desktop_instance_collect(HubApp *app, DesktopInstanceResult *out);

/* ---- save_editor.c ---------------------------------------------------------- */

#include "cJSON.h"
bool desktop_editor_busy(void);
const char *desktop_editor_collect(void);
bool desktop_editor_open(HubApp *app, const HubGame *game);
cJSON *desktop_editor_state(void);
bool desktop_editor_select(HubApp *app, int slot);
bool desktop_editor_apply(HubApp *app, const cJSON *changes, char error[160]);
bool desktop_editor_apply_preset(HubApp *app, size_t index, char error[160]);
bool desktop_editor_job(HubApp *app, const char *job);

/* ---- update_screen.c -------------------------------------------------------- */

const char *desktop_update_state(HubApp *app, bool *enabled);
bool desktop_update_set_enabled(bool on);

#endif
