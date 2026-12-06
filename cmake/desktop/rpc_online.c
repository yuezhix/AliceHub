/* online.* calls: the CDN catalog, the terms consent, install previews and
 * the install task (state shared with online.c). */
#include "desktop.h"
#include "desktop_core.h"
#include "online_manifest.h"
#include "platform.h"

#include <stdlib.h>
#include <string.h>

static bool installed_ids(char ids[][64], size_t cap, size_t *count)
{
    const HubLibrary *library = hub_library(desktop_app());
    *count = 0;
    for (size_t i = 0; i < library->count && *count < cap; ++i) {
        char dir[HUB_PATH_SIZE], marker[HUB_PATH_SIZE];
        if (!hub_game_path(hub_root(), &library->games[i], dir) ||
            (size_t)snprintf(marker, sizeof(marker), "%s/" ONLINE_MARKER, dir) >= sizeof(marker))
            continue;
        FILE *f = fopen(marker, "rb");
        if (!f)
            continue;
        size_t n = fread(ids[*count], 1, 63, f);
        fclose(f);
        ids[*count][n] = 0;
        ids[*count][strcspn(ids[*count], "\r\n")] = 0;
        if (*ids[*count])
            ++*count;
    }
    return true;
}

static cJSON *m_catalog(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    static char ids[256][64];
    size_t installed = 0;
    installed_ids(ids, 256, &installed);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "consent", desktop_online_consent());
    cJSON_AddBoolToObject(o, "recoveryOk", desktop_online_recovery_ok());
    cJSON *games = cJSON_AddArrayToObject(o, "games");
    DesktopOnlineGame game;
    for (size_t i = 0; desktop_online_game(i, &game); ++i) {
        cJSON *g = cJSON_CreateObject();
        cJSON_AddStringToObject(g, "id", game.id);
        cJSON_AddStringToObject(g, "title", game.title ? game.title : game.id);
        cJSON_AddStringToObject(g, "titleZh", game.title_zh ? game.title_zh : "");
        cJSON_AddStringToObject(g, "titleJa", game.title_ja ? game.title_ja : "");
        cJSON_AddStringToObject(g, "lang", game.lang);
        cJSON_AddBoolToObject(g, "cnPatch", game.cn_patch);
        bool is_installed = false;
        for (size_t k = 0; k < installed && !is_installed; ++k)
            is_installed = !strcmp(ids[k], game.id);
        cJSON_AddBoolToObject(g, "installed", is_installed);
        cJSON_AddItemToArray(games, g);
    }
    return o;
}

static cJSON *m_art(const cJSON *params, char error[256])
{
    (void)error;
    const char *id = desktop_param_str(params, "id");
    char path[HUB_PATH_SIZE];
    char *url = id && desktop_catalog_art(id, path) ? desktop_data_url(path, 1 << 20) : NULL;
    if (!url)
        return cJSON_CreateNull();
    cJSON *result = cJSON_CreateString(url);
    free(url);
    return result;
}

static cJSON *m_set_consent(const cJSON *params, char error[256])
{
    if (!desktop_online_set_consent(desktop_param_bool(params, "enabled", false))) {
        snprintf(error, 256, "Could not save the online access setting.");
        return NULL;
    }
    return cJSON_CreateBool(desktop_online_consent());
}

static cJSON *preview_json(const char *id)
{
    DesktopOnlinePreview p;
    cJSON *o = cJSON_CreateObject();
    bool known = desktop_online_preview(desktop_app(), id, &p);
    cJSON_AddBoolToObject(o, "ready", known && p.ready);
    cJSON_AddBoolToObject(o, "okay", known && p.okay);
    cJSON_AddStringToObject(o, "error", known ? p.error : "");
    if (known && p.ready && p.okay) {
        cJSON *plan = cJSON_AddObjectToObject(o, "plan");
        cJSON_AddStringToObject(plan, "folder", p.plan.game.name);
        cJSON_AddStringToObject(plan, "engineLabel", hub_engines[p.plan.game.engine].label);
        cJSON_AddStringToObject(plan, "instance", p.plan.game.instance_id);
        cJSON_AddNumberToObject(plan, "downloadBytes", (double)p.plan.download_bytes);
        cJSON_AddNumberToObject(plan, "stageBytes", (double)p.plan.stage_bytes);
        cJSON_AddNumberToObject(plan, "availableBytes", (double)p.plan.available_bytes);
        cJSON_AddBoolToObject(plan, "installed", p.plan.installed);
        cJSON_AddBoolToObject(plan, "conflict", p.plan.conflict);
        cJSON_AddBoolToObject(plan, "archives", p.plan.archives);
    }
    return o;
}

static cJSON *m_inspect(const cJSON *params, char error[256])
{
    const char *id = desktop_param_str(params, "id");
    if (!desktop_online_consent()) {
        snprintf(error, 256, "Online access is off.");
        return NULL;
    }
    if (!desktop_online_inspect(desktop_app(), id)) {
        snprintf(error, 256, "Another online operation is running. Try again when it finishes.");
        return NULL;
    }
    return preview_json(id);
}

static cJSON *m_preview(const cJSON *params, char error[256])
{
    (void)error;
    return preview_json(desktop_param_str(params, "id"));
}

static cJSON *m_install(const cJSON *params, char error[256])
{
    if (!desktop_online_install(desktop_app(), desktop_param_str(params, "id"))) {
        snprintf(error, 256, "The install could not start. Another download may be running.");
        return NULL;
    }
    return desktop_ok();
}

static cJSON *task_json(void)
{
    DesktopOnlineTask t;
    desktop_online_task(desktop_app(), &t);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "id", t.id);
    cJSON_AddStringToObject(o, "state", t.state);
    cJSON_AddBoolToObject(o, "clearing", t.clearing);
    cJSON_AddBoolToObject(o, "canRetry", t.can_retry);
    return o;
}

static cJSON *m_task(const cJSON *params, char error[256])
{
    (void)params;
    (void)error;
    return task_json();
}

static cJSON *m_task_action(const cJSON *params, char error[256])
{
    const char *action = desktop_param_str(params, "action");
    if (!action || !desktop_online_task_action(desktop_app(), action)) {
        snprintf(error, 256, "This download task cannot do that now.");
        return NULL;
    }
    return task_json();
}

/* Called on the progress poll: finishes jobs whose worker has ended. */
void desktop_online_tick(void)
{
    static char last[96];
    DesktopOnlineTask t;
    desktop_online_task(desktop_app(), &t);
    char key[96];
    snprintf(key, sizeof(key), "%s|%s|%d", t.id, t.state, t.clearing);
    if (strcmp(key, last)) {
        snprintf(last, sizeof(last), "%s", key);
        desktop_emit("online", task_json());
    }
}

const DesktopMethod desktop_online_methods[] = {
    {"online.catalog", m_catalog, false},
    {"online.art", m_art, true},
    {"online.setConsent", m_set_consent, false},
    {"online.inspect", m_inspect, false},
    {"online.preview", m_preview, false},
    {"online.install", m_install, false},
    {"online.task", m_task, false},
    {"online.taskAction", m_task_action, false},
    {NULL, NULL, false},
};
