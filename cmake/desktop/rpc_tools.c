/* import.*, mods.*, instance.* and controller.* calls. */
#include "controller_profile.h"
#include "desktop.h"
#include "desktop_core.h"
#include "platform.h"

#include <string.h>

/* ---- import --------------------------------------------------------------- */

static cJSON *m_import_start(const cJSON *params, char error[256])
{
    const char *path = desktop_param_str(params, "path");
    if (!path || !*path) {
        snprintf(error, 256, "Choose a game folder or archive.");
        return NULL;
    }
    if (!desktop_import_start(desktop_app(), path)) {
        snprintf(error, 256, "Another import is running.");
        return NULL;
    }
    return desktop_ok();
}

static cJSON *m_import_cancel(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    desktop_import_cancel();
    return desktop_ok();
}

/* ---- mods ----------------------------------------------------------------- */

static const char *const kind_ids[] = {"archive", "translation", "uncensored"};

static int kind_from(const char *id)
{
    for (int i = 0; id && i < 3; ++i)
        if (!strcmp(kind_ids[i], id))
            return i;
    return -1;
}

static cJSON *m_mods_state(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "running", desktop_mods_running());
    cJSON_AddBoolToObject(o, "online", hub_online_access_enabled());
    cJSON *list = cJSON_AddArrayToObject(o, "categories");
    DesktopModsCategory cats[2];
    size_t n = desktop_mods_running() ? 0 : desktop_mods_state(&game, cats);
    for (size_t i = 0; i < n; ++i) {
        cJSON *c = cJSON_CreateObject();
        cJSON_AddStringToObject(c, "kind", kind_ids[cats[i].kind]);
        cJSON_AddStringToObject(c, "label", desktop_tr(desktop_mods_kind_label(cats[i].kind)));
        cJSON_AddBoolToObject(c, "stateOk", cats[i].state_ok);
        cJSON_AddBoolToObject(c, "installed", cats[i].installed);
        cJSON_AddStringToObject(c, "version", cats[i].version ? cats[i].version : "");
        cJSON_AddNumberToObject(c, "fileId", cats[i].file_id);
        cJSON_AddItemToArray(list, c);
    }
    return o;
}

static cJSON *m_mods_browse(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    int kind = kind_from(desktop_param_str(params, "kind"));
    if (kind < 0 || !desktop_mods_browse(desktop_app(), &game, kind)) {
        snprintf(error, 256, "Enable online access, or wait for the other download to finish.");
        return NULL;
    }
    return desktop_ok();
}

static cJSON *m_mods_releases(const cJSON *params, char error[256])
{
    (void)error;
    int kind = kind_from(desktop_param_str(params, "kind"));
    const ModsCatalog *catalog = kind >= 0 ? desktop_mods_catalog(kind) : NULL;
    cJSON *list = cJSON_CreateArray();
    for (size_t i = 0; catalog && i < catalog->count; ++i) {
        const ModsRelease *r = &catalog->rows[i];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "index", (double)i);
        cJSON_AddStringToObject(o, "version", r->version);
        cJSON_AddStringToObject(o, "group", r->group);
        cJSON_AddStringToObject(o, "name", r->name);
        cJSON_AddNumberToObject(o, "size", (double)r->size);
        cJSON_AddBoolToObject(o, "patch", r->patch);
        cJSON_AddNumberToObject(o, "fileId", r->file_id);
        cJSON_AddItemToArray(list, o);
    }
    return list;
}

static cJSON *m_mods_install(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    char message[160] = "";
    int kind = kind_from(desktop_param_str(params, "kind"));
    const char *archive = desktop_param_str(params, "archive");
    int index = desktop_param_int(params, "index", -1);
    bool ok = kind >= 0 && (archive ? desktop_mods_local(desktop_app(), &game, kind, archive, message)
                                    : index >= 0 && desktop_mods_install(desktop_app(), &game, kind,
                                                                         (size_t)index, message));
    if (!ok) {
        snprintf(error, 256, "%s", *message ? message : "Could not start the install.");
        return NULL;
    }
    return desktop_ok();
}

static cJSON *m_mods_remove(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    int kind = kind_from(desktop_param_str(params, "kind"));
    if (kind < 0 || !desktop_mods_remove(desktop_app(), &game, kind)) {
        snprintf(error, 256, "Nothing to remove, or another overlay operation is running.");
        return NULL;
    }
    return desktop_ok();
}

static cJSON *m_mods_cancel(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    desktop_mods_cancel();
    return desktop_ok();
}

/* ---- copies and removal --------------------------------------------------- */

static cJSON *m_instance_suggest(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    char name[HUB_NAME_SIZE];
    if (!desktop_instance_suggest(&game, name)) {
        snprintf(error, 256, "Could not find a free folder name.");
        return NULL;
    }
    return cJSON_CreateString(name);
}

static cJSON *m_instance_copy(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    const char *name = desktop_param_str(params, "name");
    if (!name || !*name || strlen(name) > 80 || !desktop_instance_start(desktop_app(), &game, 0, name)) {
        snprintf(error, 256, "Could not start the copy. Wait for other installs to finish.");
        return NULL;
    }
    return desktop_ok();
}

static cJSON *m_instance_delete(const cJSON *params, char error[256])
{
    HubGame game;
    if (!desktop_param_game(params, &game, error))
        return NULL;
    int kind = desktop_param_bool(params, "saves", false) ? 2 : 1;
    if (!desktop_instance_start(desktop_app(), &game, kind, NULL)) {
        snprintf(error, 256, "Could not start. Wait for other installs to finish.");
        return NULL;
    }
    return desktop_ok();
}

/* ---- controller ------------------------------------------------------------ */

static cJSON *controller_json(const HubGame *game)
{
    ControllerProfile profile;
    ControllerProfileScope scope = controller_profile_load(hub_root(), game, &profile);
    static const char *const scopes[] = {"defaults", "global", "game", "unreadable"};
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "scope", scopes[scope <= CP_UNREADABLE ? scope : 0]);
    cJSON *names = cJSON_AddArrayToObject(o, "buttons");
    for (int i = 0; i < CP_BUTTONS; ++i)
        cJSON_AddItemToArray(names, cJSON_CreateString(controller_button_names[i]));
    cJSON *binding = cJSON_AddArrayToObject(o, "binding");
    for (int i = 0; i < CP_BUTTONS; ++i)
        cJSON_AddItemToArray(binding, cJSON_CreateNumber(profile.binding[i]));
    return o;
}

static bool optional_game(const cJSON *params, HubGame *game, char error[256])
{
    return !desktop_param_str(params, "instance") || desktop_param_game(params, game, error);
}

static cJSON *m_controller_get(const cJSON *params, char error[256])
{
    HubGame game;
    if (!optional_game(params, &game, error))
        return NULL;
    return controller_json(desktop_param_str(params, "instance") ? &game : NULL);
}

static cJSON *m_controller_set(const cJSON *params, char error[256])
{
    HubGame game;
    if (!optional_game(params, &game, error))
        return NULL;
    const HubGame *target = desktop_param_str(params, "instance") ? &game : NULL;
    int button = desktop_param_int(params, "button", -1), to = desktop_param_int(params, "to", -1);
    ControllerProfile profile;
    controller_profile_load(hub_root(), target, &profile);
    if (button < 0 || button >= CP_BUTTONS || to < 0 || to > CP_BUTTONS) {
        snprintf(error, 256, "Unknown button.");
        return NULL;
    }
    profile.binding[button] = (uint8_t)to;
    if (!controller_profile_save(hub_root(), target, &profile)) {
        snprintf(error, 256, "Could not save controls. Check that storage is writable.");
        return NULL;
    }
    return controller_json(target);
}

static cJSON *m_controller_reset(const cJSON *params, char error[256])
{
    HubGame game;
    if (!optional_game(params, &game, error))
        return NULL;
    const HubGame *target = desktop_param_str(params, "instance") ? &game : NULL;
    if (!controller_profile_reset(hub_root(), target)) {
        snprintf(error, 256, "Could not reset controls. Check that storage is writable.");
        return NULL;
    }
    return controller_json(target);
}

/* Finished import, overlay and copy jobs, reported as page events. */
void desktop_tools_tick(void)
{
    HubApp *app = desktop_app();
    DesktopImportResult imported;
    if (desktop_import_collect(app, &imported)) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "kind", "import");
        cJSON_AddBoolToObject(o, "ok", imported.ok);
        cJSON_AddBoolToObject(o, "canceled", imported.canceled);
        cJSON_AddBoolToObject(o, "recovery", imported.recovery);
        if (imported.ok)
            cJSON_AddItemToObject(o, "game", desktop_game_json(&imported.game));
        cJSON_AddStringToObject(o, "detail", desktop_tr(imported.error));
        desktop_emit("job", o);
    }
    DesktopModsResult mods;
    if (desktop_mods_collect(app, &mods)) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "kind", "mods");
        cJSON_AddStringToObject(o, "op", mods.operation);
        cJSON_AddStringToObject(o, "modKind", kind_ids[mods.kind]);
        cJSON_AddStringToObject(o, "instance", mods.game.instance_id);
        cJSON_AddBoolToObject(o, "ok", mods.ok);
        cJSON_AddBoolToObject(o, "canceled", mods.canceled);
        cJSON_AddBoolToObject(o, "recovery", mods.recovery);
        cJSON_AddStringToObject(o, "detail", desktop_tr(mods.error));
        desktop_emit("job", o);
    }
    DesktopInstanceResult copy;
    if (desktop_instance_collect(app, &copy)) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "kind", copy.copy ? "copy" : "delete");
        cJSON_AddStringToObject(o, "instance", copy.game.instance_id);
        cJSON_AddBoolToObject(o, "ok", copy.ok);
        cJSON_AddStringToObject(o, "detail", desktop_tr(copy.detail));
        desktop_emit("job", o);
    }
}

const DesktopMethod desktop_tools_methods[] = {
    {"import.start", m_import_start, false},
    {"import.cancel", m_import_cancel, false},
    {"mods.state", m_mods_state, false},
    {"mods.browse", m_mods_browse, false},
    {"mods.releases", m_mods_releases, false},
    {"mods.install", m_mods_install, false},
    {"mods.remove", m_mods_remove, false},
    {"mods.cancel", m_mods_cancel, false},
    {"instance.suggest", m_instance_suggest, false},
    {"instance.copy", m_instance_copy, false},
    {"instance.delete", m_instance_delete, false},
    {"controller.get", m_controller_get, false},
    {"controller.set", m_controller_set, false},
    {"controller.reset", m_controller_reset, false},
    {NULL, NULL, false},
};
