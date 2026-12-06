/* saves.* (save manager), editor.* (offline save editor) and fullcg.* calls. */
#include "desktop.h"
#include "desktop_core.h"
#include "platform.h"
#include "save_store.h"

#include <string.h>
#include <sys/stat.h>

static const char *const op_ids[HUB_SAVE_OP_COUNT] = {
    [HUB_SAVE_PREPARE] = "prepare", [HUB_SAVE_IMPORT] = "import", [HUB_SAVE_EXPORT] = "export",
    [HUB_SAVE_EXPORT_PC] = "export-pc", [HUB_SAVE_BACKUP] = "backup", [HUB_SAVE_RESTORE] = "restore",
    [HUB_SAVE_SYNC] = "sync", [HUB_SAVE_PULL] = "pull", [HUB_SAVE_PUSH] = "push",
};

static int op_from(const char *id)
{
    for (int i = 0; id && i < HUB_SAVE_OP_COUNT; ++i)
        if (!strcmp(op_ids[i], id))
            return i;
    return -1;
}

static cJSON *m_saves_info(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    cJSON *o = cJSON_CreateObject();
    char path[HUB_PATH_SIZE];
    if (hub_game_save_path(hub_root(), &game, path))
        cJSON_AddStringToObject(o, "savePath", path);
    if (hub_game_save_manager_path(hub_root(), &game, path))
        cJSON_AddStringToObject(o, "managerPath", path);
    cJSON_AddBoolToObject(o, "running", desktop_save_running());
    cJSON *ops = cJSON_AddArrayToObject(o, "ops");
    for (int i = 0; i < HUB_SAVE_OP_COUNT; ++i) {
        cJSON *op = cJSON_CreateObject();
        cJSON_AddStringToObject(op, "id", op_ids[i]);
        cJSON_AddStringToObject(op, "folder", desktop_save_op_folder((HubSaveOp)i));
        cJSON_AddBoolToObject(op, "confirm", desktop_save_op_confirm((HubSaveOp)i));
        cJSON_AddItemToArray(ops, op);
    }
    return o;
}

static cJSON *m_saves_run(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    int op = op_from(desktop_param_str(params, "op"));
    if (op < 0 || !desktop_save_start(desktop_app(), &game, (HubSaveOp)op)) {
        snprintf(error, 256, "Another save operation is running.");
        return NULL;
    }
    return desktop_ok();
}

static cJSON *m_saves_cancel(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    desktop_save_cancel();
    return desktop_ok();
}

static cJSON *m_saves_open(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    const char *folder = desktop_param_str(params, "folder");
    char base[HUB_PATH_SIZE], path[HUB_PATH_SIZE];
    bool ok = hub_game_save_manager_path(hub_root(), &game, base);
    if (ok && folder && *folder && !strchr(folder, '/') && !strchr(folder, '\\') && strcmp(folder, "..")) {
        /* The manager's folders are created on demand: Prepare makes them. */
        HubSaveResult result;
        hub_save_run(hub_root(), &game, HUB_SAVE_PREPARE, NULL, &result);
        ok = (size_t)snprintf(path, sizeof(path), "%s/%s", base, folder) < sizeof(path);
        mkdir(path, 0777);
    } else {
        snprintf(path, sizeof(path), "%s", base);
        mkdir(path, 0777);
    }
    if (!ok || !desktop_open_path(path)) {
        snprintf(error, 256, "Could not open the folder.");
        return NULL;
    }
    return desktop_ok();
}

/* ---- save editor ---------------------------------------------------------- */

/* The editor's labels, job titles and presets in the interface language. */
static cJSON *editor_state(void)
{
    cJSON *o = desktop_editor_state();
    const cJSON *job = cJSON_GetObjectItemCaseSensitive(o, "job");
    if (cJSON_IsString(job))
        cJSON_ReplaceItemInObjectCaseSensitive(o, "job", cJSON_CreateString(desktop_tr(job->valuestring)));
    cJSON *field;
    cJSON_ArrayForEach(field, cJSON_GetObjectItemCaseSensitive(o, "fields")) {
        const cJSON *label = cJSON_GetObjectItemCaseSensitive(field, "label");
        if (cJSON_IsString(label))
            cJSON_ReplaceItemInObjectCaseSensitive(field, "label", cJSON_CreateString(desktop_tr(label->valuestring)));
    }
    cJSON *presets = cJSON_GetObjectItemCaseSensitive(o, "presets");
    for (int i = 0; i < cJSON_GetArraySize(presets); ++i) {
        const cJSON *p = cJSON_GetArrayItem(presets, i);
        if (cJSON_IsString(p))
            cJSON_ReplaceItemInArray(presets, i, cJSON_CreateString(desktop_tr(p->valuestring)));
    }
    return o;
}

static cJSON *m_editor_open(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    if (!desktop_editor_open(desktop_app(), &game)) {
        snprintf(error, 256, "The save editor is busy.");
        return NULL;
    }
    return editor_state();
}

static cJSON *m_editor_state(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    return editor_state();
}

static cJSON *m_editor_select(const cJSON *params, char error[256])
{
    if (!desktop_editor_select(desktop_app(), desktop_param_int(params, "slot", -1))) {
        snprintf(error, 256, "Could not open this save.");
        return NULL;
    }
    return editor_state();
}

static cJSON *m_editor_apply(const cJSON *params, char error[256])
{
    char message[160] = "";
    const cJSON *changes = cJSON_GetObjectItemCaseSensitive(params, "changes");
    int preset = desktop_param_int(params, "preset", -1);
    bool ok = preset >= 0 ? desktop_editor_apply_preset(desktop_app(), (size_t)preset, message)
                          : desktop_editor_apply(desktop_app(), changes, message);
    if (!ok) {
        snprintf(error, 256, "%s", message);
        return NULL;
    }
    return editor_state();
}

static cJSON *m_editor_job(const cJSON *params, char error[256])
{
    const char *job = desktop_param_str(params, "job");
    if (!job || !desktop_editor_job(desktop_app(), job)) {
        snprintf(error, 256, "The save editor cannot do that now.");
        return NULL;
    }
    return editor_state();
}

/* ---- full-CG -------------------------------------------------------------- */

static cJSON *m_fullcg_info(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "builtin", desktop_fullcg_builtin(&game));
    cJSON_AddBoolToObject(o, "galleryOn", desktop_fullcg_gallery_on(&game));
    char path[HUB_PATH_SIZE];
    if (hub_game_save_manager_path(hub_root(), &game, path))
        cJSON_AddStringToObject(o, "importPath", path);
    return o;
}

static cJSON *m_fullcg_search(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    if (!desktop_fullcg_search(&game, desktop_param_bool(params, "japanese", false))) {
        snprintf(error, 256, "Could not open the browser.");
        return NULL;
    }
    return desktop_ok();
}

static cJSON *m_fullcg_open_import(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    char path[HUB_PATH_SIZE];
    if (!desktop_fullcg_import_folder(&game, path)) {
        snprintf(error, 256, "Could not create the import folder. Check that storage is writable.");
        return NULL;
    }
    if (!desktop_open_path(path)) {
        snprintf(error, 256, "Could not open %.200s", path);
        return NULL;
    }
    return cJSON_CreateString(path);
}

static cJSON *m_fullcg_gallery(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    if (!desktop_fullcg_gallery_set(&game, desktop_param_bool(params, "on", false))) {
        snprintf(error, 256, "Start the game once so its save folder exists, then try again.");
        return NULL;
    }
    return cJSON_CreateBool(desktop_fullcg_gallery_on(&game));
}

/* Finished save jobs, reported as page events. */
void desktop_saves_tick(void)
{
    DesktopSaveResult save;
    if (desktop_save_collect(&save)) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "kind", "saves");
        cJSON_AddStringToObject(o, "op", op_ids[save.op]);
        cJSON_AddStringToObject(o, "instance", save.game.instance_id);
        cJSON_AddBoolToObject(o, "ok", save.ok);
        cJSON_AddStringToObject(o, "detail", desktop_tr(save.detail));
        desktop_emit("job", o);
    }
    const char *notice = desktop_editor_collect();
    if (notice) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "kind", "editor");
        cJSON_AddBoolToObject(o, "ok", true);
        cJSON_AddStringToObject(o, "detail", desktop_tr(notice));
        desktop_emit("job", o);
    }
}

const DesktopMethod desktop_saves_methods[] = {
    {"saves.info", m_saves_info, false},
    {"saves.run", m_saves_run, false},
    {"saves.cancel", m_saves_cancel, false},
    {"saves.open", m_saves_open, false},
    {"editor.open", m_editor_open, false},
    {"editor.state", m_editor_state, false},
    {"editor.select", m_editor_select, false},
    {"editor.apply", m_editor_apply, false},
    {"editor.job", m_editor_job, false},
    {"fullcg.info", m_fullcg_info, false},
    {"fullcg.search", m_fullcg_search, false},
    {"fullcg.openImport", m_fullcg_open_import, false},
    {"fullcg.gallery", m_fullcg_gallery, false},
    {NULL, NULL, false},
};
