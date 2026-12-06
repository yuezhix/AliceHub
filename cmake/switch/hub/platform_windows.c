/*
 * AliceHub desktop platform layer for Windows (MinGW-w64).
 *
 * Mirrors platform_linux.c (the SDL2 desktop flavour) with Win32 path, data
 * directory and process handling. All paths handed to the rest of the Hub are
 * UTF-8 with '/' separators, e.g. "C:/Users/me/AliceHub".
 */
#include "platform.h"

#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifdef ALICEHUB_HUB_APP
#include "hub.h"
#include "fs_util.h"
#include <SDL.h>
#include <curl/curl.h>
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <wchar.h>
#include <stdatomic.h>
#include <strings.h>
#endif

/* =========================================================================
 * Common path & directory helpers (engine-safe, zero Hub/SDL/curl deps)
 * ========================================================================= */

static wchar_t *win_utf8_to_wide(const char *s)
{
    if (!s)
        return NULL;
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (n <= 0)
        return NULL;
    wchar_t *w = malloc((size_t)n * sizeof(wchar_t));
    if (w && MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) <= 0) {
        free(w);
        w = NULL;
    }
    return w;
}

static bool win_wide_to_utf8(const wchar_t *w, char out[HUB_PATH_SIZE])
{
    if (!w)
        return false;
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, HUB_PATH_SIZE, NULL, NULL);
    if (n <= 0) {
        out[0] = '\0';
        return false;
    }
    for (char *p = out; *p; ++p) {
        if (*p == '\\')
            *p = '/';
    }
    return true;
}

/* Environment variables are read through the wide API so non-ASCII values
 * (user names, custom data folders) survive regardless of the code page. */
static bool win_getenv_utf8(const char *name, char out[HUB_PATH_SIZE])
{
    wchar_t wname[64];
    if (MultiByteToWideChar(CP_UTF8, 0, name, -1, wname, 64) <= 0)
        return false;
    const wchar_t *val = _wgetenv(wname);
    if (!val || !*val)
        return false;
    return win_wide_to_utf8(val, out);
}

/* "C:/..." or "//server/share/..." */
static bool win_is_absolute(const char *path)
{
    if (!path)
        return false;
    if (((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z')) &&
        path[1] == ':' && (path[2] == '/' || path[2] == '\\'))
        return true;
    return (path[0] == '/' || path[0] == '\\') && (path[1] == '/' || path[1] == '\\');
}

static void win_normalize_slashes(char *path)
{
    for (char *p = path; *p; ++p) {
        if (*p == '\\')
            *p = '/';
    }
}

static bool is_dir(const char *path)
{
    struct stat st;
    return path && *path && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool mkdir_p(const char *path)
{
    if (!path || !*path)
        return false;
    char buf[HUB_PATH_SIZE];
    int n = snprintf(buf, sizeof(buf), "%s", path);
    if (n < 0 || (size_t)n >= sizeof(buf))
        return false;
    win_normalize_slashes(buf);
    char *p = buf + 1;
    if (buf[1] == ':' && buf[2] == '/')
        p = buf + 3; /* skip "C:/" */
    else if (buf[0] == '/' && buf[1] == '/') {
        /* skip "//server/share/" */
        char *server_end = strchr(buf + 2, '/');
        char *share_end = server_end ? strchr(server_end + 1, '/') : NULL;
        if (!share_end)
            return is_dir(buf);
        p = share_end + 1;
    }
    for (; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(buf, 0777) != 0 && errno != EEXIST && !is_dir(buf))
                return false;
            *p = '/';
        }
    }
    if (mkdir(buf, 0777) != 0 && errno != EEXIST && !is_dir(buf))
        return false;
    return is_dir(buf);
}

static void trim_trailing_slashes(char *path)
{
    size_t len = strlen(path);
    size_t keep = (len >= 3 && path[1] == ':' && path[2] == '/') ? 3 : 1; /* keep "C:/" */
    while (len > keep && path[len - 1] == '/')
        path[--len] = '\0';
}

static bool get_exe_dir(char out[HUB_PATH_SIZE])
{
    wchar_t exe[32768];
    DWORD len = GetModuleFileNameW(NULL, exe, (DWORD)(sizeof(exe) / sizeof(*exe)));
    if (len == 0 || len >= sizeof(exe) / sizeof(*exe))
        return false;
    char utf8[HUB_PATH_SIZE];
    if (!win_wide_to_utf8(exe, utf8))
        return false;
    char *slash = strrchr(utf8, '/');
    if (!slash)
        return false;
    if (slash == utf8 + 2 && utf8[1] == ':')
        slash[1] = '\0'; /* "C:/" */
    else
        *slash = '\0';
    int n = snprintf(out, HUB_PATH_SIZE, "%s", utf8);
    return n >= 0 && (size_t)n < HUB_PATH_SIZE;
}

/* =========================================================================
 * Engine-usable APIs
 * ========================================================================= */

static pthread_once_t root_once = PTHREAD_ONCE_INIT;
static char resolved_root[HUB_PATH_SIZE];
static bool root_resolve_failed;

static bool resolve_absolute_path(const char *input, char out[HUB_PATH_SIZE])
{
    if (!input || !*input)
        return false;
    wchar_t *w = win_utf8_to_wide(input);
    if (!w)
        return false;
    wchar_t full[32768];
    DWORD n = GetFullPathNameW(w, (DWORD)(sizeof(full) / sizeof(*full)), full, NULL);
    free(w);
    if (n == 0 || n >= sizeof(full) / sizeof(*full))
        return false;
    if (!win_wide_to_utf8(full, out))
        return false;
    trim_trailing_slashes(out);
    return true;
}

static bool known_folder_utf8(REFKNOWNFOLDERID id, char out[HUB_PATH_SIZE])
{
    PWSTR path = NULL;
    bool ok = SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, NULL, &path)) && path &&
              win_wide_to_utf8(path, out);
    if (path)
        CoTaskMemFree(path);
    return ok;
}

static void resolve_root_once(void)
{
    char env_data[HUB_PATH_SIZE], env_root[HUB_PATH_SIZE];
    const char *override = win_getenv_utf8("ALICEHUB_DATA_DIR", env_data) ? env_data
                         : win_getenv_utf8("ALICEHUB_ROOT", env_root) ? env_root : NULL;
    char candidate[HUB_PATH_SIZE];
    char dir[HUB_PATH_SIZE];

    if (override) {
        if (!resolve_absolute_path(override, resolved_root)) {
            root_resolve_failed = true;
            fprintf(stderr, "AliceHub: failed to resolve data directory override '%s'\n", override);
            strcpy(resolved_root, "C:/nonexistent-alicehub-root");
            return;
        }
    } else if (get_exe_dir(dir) &&
               (size_t)snprintf(candidate, sizeof(candidate), "%s/AliceHub-data", dir) < sizeof(candidate) &&
               is_dir(candidate)) {
        /* Portable mode: an "AliceHub-data" folder next to AliceHub.exe (shipped in the zip). */
        strcpy(resolved_root, candidate);
    } else if (known_folder_utf8(&FOLDERID_RoamingAppData, dir) &&
               (size_t)snprintf(candidate, sizeof(candidate), "%s/AliceHub", dir) < sizeof(candidate)) {
        strcpy(resolved_root, candidate);
    } else if (win_getenv_utf8("APPDATA", dir) &&
               (size_t)snprintf(candidate, sizeof(candidate), "%s/AliceHub", dir) < sizeof(candidate)) {
        strcpy(resolved_root, candidate);
    } else {
        wchar_t tmp[MAX_PATH + 1];
        DWORD n = GetTempPathW(MAX_PATH + 1, tmp);
        if (n == 0 || n > MAX_PATH || !win_wide_to_utf8(tmp, dir) ||
            (size_t)snprintf(candidate, sizeof(candidate), "%s/AliceHub", dir) >= sizeof(candidate)) {
            root_resolve_failed = true;
            fprintf(stderr, "AliceHub: failed to locate a data directory\n");
            strcpy(resolved_root, "C:/nonexistent-alicehub-root");
            return;
        }
        strcpy(resolved_root, candidate);
    }
    win_normalize_slashes(resolved_root);
    trim_trailing_slashes(resolved_root);
    mkdir_p(resolved_root);
}

const char *hub_root(void)
{
    pthread_once(&root_once, resolve_root_once);
    return resolved_root;
}

static pthread_once_t asset_once = PTHREAD_ONCE_INIT;
static char resolved_asset_dir[HUB_PATH_SIZE];

static void resolve_asset_dir_once(void)
{
    char env_assets[HUB_PATH_SIZE];
    char exe_dir[HUB_PATH_SIZE];
    char candidate[HUB_PATH_SIZE];

    if (win_getenv_utf8("ALICEHUB_ASSET_DIR", env_assets)) {
        if (resolve_absolute_path(env_assets, resolved_asset_dir))
            return;
    }
    if (get_exe_dir(exe_dir)) {
        if ((size_t)snprintf(candidate, sizeof(candidate), "%s/share/alicehub", exe_dir) < sizeof(candidate) &&
            is_dir(candidate)) {
            strcpy(resolved_asset_dir, candidate);
            return;
        }
        if ((size_t)snprintf(candidate, sizeof(candidate), "%s/../share/alicehub", exe_dir) < sizeof(candidate) &&
            is_dir(candidate) && resolve_absolute_path(candidate, resolved_asset_dir))
            return;
        if ((size_t)snprintf(candidate, sizeof(candidate), "%s/share/alicehub", exe_dir) < sizeof(candidate)) {
            strcpy(resolved_asset_dir, candidate);
            return;
        }
    }
    strcpy(resolved_asset_dir, "share/alicehub");
}

static const char *hub_asset_base_dir(void)
{
    pthread_once(&asset_once, resolve_asset_dir_once);
    return resolved_asset_dir;
}

bool hub_asset_path(char out[HUB_PATH_SIZE], const char *rel)
{
    if (!out || !rel)
        return false;
    if (!strncmp(rel, "romfs:/", 7))
        rel += 7;
    while (*rel == '/' || *rel == '\\')
        ++rel;
    int n = snprintf(out, HUB_PATH_SIZE, "%s/%s", hub_asset_base_dir(), rel);
    return n >= 0 && (size_t)n < HUB_PATH_SIZE;
}

void hub_report_launch_error(const char *message)
{
    const char *error_file = getenv("ALICEHUB_ERROR_FILE");
    if (!error_file || !*error_file)
        return;
    if (!message)
        message = "Engine startup failed";
    size_t len = strcspn(message, "\r\n");
    FILE *fp = fopen(error_file, "wb");
    if (!fp)
        return;
    if (len)
        fwrite(message, 1, len, fp);
    else
        fputs("Engine startup failed", fp);
    fputc('\n', fp);
    fclose(fp);
}

void alicehub_switch_set_launch_error(const char *message)
{
    hub_report_launch_error(message);
}

uint64_t hub_monotonic_ns(void)
{
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (!freq.QuadPart && !QueryPerformanceFrequency(&freq))
        return 0;
    if (!QueryPerformanceCounter(&now))
        return 0;
    uint64_t sec = (uint64_t)now.QuadPart / (uint64_t)freq.QuadPart;
    uint64_t rem = (uint64_t)now.QuadPart % (uint64_t)freq.QuadPart;
    return sec * UINT64_C(1000000000) + rem * UINT64_C(1000000000) / (uint64_t)freq.QuadPart;
}

/* =========================================================================
 * Hub-only APIs
 * ========================================================================= */

#ifdef ALICEHUB_HUB_APP

static pthread_once_t browse_once = PTHREAD_ONCE_INIT;
static char resolved_browse_root[HUB_PATH_SIZE];

static void resolve_browse_root_once(void)
{
    char dir[HUB_PATH_SIZE];
    if ((known_folder_utf8(&FOLDERID_Profile, dir) || win_getenv_utf8("USERPROFILE", dir)) && is_dir(dir)) {
        strcpy(resolved_browse_root, dir);
        trim_trailing_slashes(resolved_browse_root);
    } else {
        strcpy(resolved_browse_root, "C:/");
    }
}

const char *hub_browse_root(void)
{
    pthread_once(&browse_once, resolve_browse_root_once);
    return resolved_browse_root;
}

bool hub_is_absolute_browse_path(const char *path)
{
    return win_is_absolute(path);
}

bool hub_engine_path(char out[HUB_PATH_SIZE], HubEngine engine)
{
    if (!out || (unsigned)engine >= HUB_ENGINE_COUNT)
        return false;
    char dir[HUB_PATH_SIZE];
    if (!get_exe_dir(dir))
        return false;
    int n = snprintf(out, HUB_PATH_SIZE, "%s/%s.exe", dir, hub_engines[engine].id);
    return n >= 0 && (size_t)n < HUB_PATH_SIZE;
}

const char *hub_platform_badge(void)
{
    return "WINDOWS HUB";
}

const char *hub_platform_name(void)
{
    return "Windows";
}

const char *hub_storage_label(void)
{
    return "Local storage";
}

bool hub_socket_acquire(void)
{
    return true;
}

void hub_socket_release(void)
{
}

/* --- Self-contained FIPS 180-4 SHA-256 --- */

static const uint32_t sha256_k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

static inline uint32_t sha_rotr(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(HubSha256 *ctx, const uint8_t block[64])
{
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)block[i * 4] << 24) |
               ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) |
               (uint32_t)block[i * 4 + 3];
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = sha_rotr(w[i - 15], 7) ^ sha_rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = sha_rotr(w[i - 2], 17) ^ sha_rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = sha_rotr(e, 6) ^ sha_rotr(e, 11) ^ sha_rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t temp1 = h + S1 + ch + sha256_k[i] + w[i];
        uint32_t S0 = sha_rotr(a, 2) ^ sha_rotr(a, 13) ^ sha_rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = S0 + maj;
        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

void hub_sha256_init(HubSha256 *ctx)
{
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
    ctx->count = 0;
}

void hub_sha256_update(HubSha256 *ctx, const void *data, size_t len)
{
    const uint8_t *p = data;
    size_t idx = (size_t)(ctx->count & 63u);
    ctx->count += len;
    if (idx && idx + len >= 64) {
        size_t take = 64 - idx;
        memcpy(ctx->buf + idx, p, take);
        sha256_transform(ctx, ctx->buf);
        p += take;
        len -= take;
        idx = 0;
    }
    while (len >= 64) {
        sha256_transform(ctx, p);
        p += 64;
        len -= 64;
    }
    if (len)
        memcpy(ctx->buf + idx, p, len);
}

void hub_sha256_final(HubSha256 *ctx, uint8_t hash[32])
{
    uint64_t bits = ctx->count * 8u;
    size_t idx = (size_t)(ctx->count & 63u);
    ctx->buf[idx++] = 0x80u;
    if (idx > 56) {
        memset(ctx->buf + idx, 0, 64 - idx);
        sha256_transform(ctx, ctx->buf);
        idx = 0;
    }
    memset(ctx->buf + idx, 0, 56 - idx);
    for (int i = 0; i < 8; ++i)
        ctx->buf[56 + i] = (uint8_t)(bits >> (56 - i * 8));
    sha256_transform(ctx, ctx->buf);
    for (int i = 0; i < 8; ++i) {
        hash[i * 4]     = (uint8_t)(ctx->state[i] >> 24);
        hash[i * 4 + 1] = (uint8_t)(ctx->state[i] >> 16);
        hash[i * 4 + 2] = (uint8_t)(ctx->state[i] >> 8);
        hash[i * 4 + 3] = (uint8_t)(ctx->state[i]);
    }
}

bool hub_open_url(const char *url)
{
    return url && *url && SDL_OpenURL(url) == 0;
}

#ifdef ALICEHUB_DESKTOP_UI
int hub_ui_language(void);
#endif

int hub_system_language(void)
{
#ifdef ALICEHUB_DESKTOP_UI
    return hub_ui_language();
#endif
    char val[HUB_PATH_SIZE];
    const char *vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    for (size_t i = 0; i < sizeof(vars) / sizeof(*vars); ++i) {
        if (!win_getenv_utf8(vars[i], val))
            continue;
        if (strncasecmp(val, "ja", 2) == 0)
            return 1;
        if (strncasecmp(val, "zh", 2) == 0)
            return 2;
        if (strncasecmp(val, "C", 1) == 0 || strncasecmp(val, "POSIX", 5) == 0)
            continue;
        return 0;
    }
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_JAPANESE:
        return 1;
    case LANG_CHINESE:
        return 2;
    default:
        return 0;
    }
}

static atomic_int exit_locks;

void hub_exit_lock(void)
{
    atomic_fetch_add(&exit_locks, 1);
}

void hub_exit_unlock(void)
{
    if (atomic_load(&exit_locks) > 0)
        atomic_fetch_sub(&exit_locks, 1);
}

static pthread_mutex_t lifecycle_mutex = PTHREAD_MUTEX_INITIALIZER;
static HubLifecycleNode *lifecycle_head;
static volatile sig_atomic_t quit_signal_received;

static void handle_termination_signal(int sig)
{
    (void)sig;
    quit_signal_received = 1;
}

static BOOL WINAPI handle_console_ctrl(DWORD type)
{
    switch (type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        quit_signal_received = 1;
        return TRUE;
    default:
        return FALSE;
    }
}

void hub_platform_install_signals(void)
{
    signal(SIGTERM, handle_termination_signal);
    signal(SIGINT, handle_termination_signal);
    SetConsoleCtrlHandler(handle_console_ctrl, TRUE);
}

bool hub_platform_quit_requested(void)
{
    return quit_signal_received != 0;
}

void hub_lifecycle_register(HubLifecycleNode *node, HubLifecycleCallback cb, void *userdata)
{
    if (!node || !cb)
        return;
    pthread_mutex_lock(&lifecycle_mutex);
    if (!node->registered) {
        node->callback = cb;
        node->userdata = userdata;
        node->next = lifecycle_head;
        lifecycle_head = node;
        node->registered = true;
    }
    pthread_mutex_unlock(&lifecycle_mutex);
}

void hub_lifecycle_unregister(HubLifecycleNode *node)
{
    if (!node)
        return;
    pthread_mutex_lock(&lifecycle_mutex);
    if (node->registered) {
        HubLifecycleNode **curr = &lifecycle_head;
        while (*curr) {
            if (*curr == node) {
                *curr = node->next;
                break;
            }
            curr = &(*curr)->next;
        }
        node->next = NULL;
        node->registered = false;
    }
    pthread_mutex_unlock(&lifecycle_mutex);
}

void hub_lifecycle_notify_exit(void)
{
    HubLifecycleNode *snapshot[32];
    size_t count = 0;
    pthread_mutex_lock(&lifecycle_mutex);
    for (HubLifecycleNode *n = lifecycle_head; n && count < sizeof(snapshot) / sizeof(*snapshot); n = n->next)
        snapshot[count++] = n;
    pthread_mutex_unlock(&lifecycle_mutex);
    for (size_t i = 0; i < count; ++i) {
        if (snapshot[i]->callback)
            snapshot[i]->callback(true, snapshot[i]->userdata);
    }
}

void hub_curl_apply_ca(void *curl_handle)
{
    if (!curl_handle)
        return;
    /* libcurl is built with Schannel, which validates against the Windows
     * certificate store. Honour an explicit bundle if the user provides one. */
    const char *env_ca = getenv("CURL_CA_BUNDLE");
    if (env_ca && *env_ca && access(env_ca, R_OK) == 0)
        curl_easy_setopt((CURL *)curl_handle, CURLOPT_CAINFO, env_ca);
}

bool hub_text_prompt(HubApp *app, const char *header, const char *guide,
                     const char *initial, bool numeric, char *out, size_t cap)
{
    return hub_app_text_prompt_modal(app, header, guide, initial, numeric, out, cap);
}

/* --- Game validation, save dir prep, modifier detection & process launch --- */

static const char *validate_engine_target(HubEngine engine, const char *game_dir,
                                          char target[HUB_PATH_SIZE], bool *uses_dsr)
{
    *uses_dsr = false;
    if (engine == HUB_XSYSTEM4)
        return hub_system4_resolve(game_dir, target, uses_dsr)
            ? NULL : "No readable System 4 launcher or script";

    if ((size_t)snprintf(target, HUB_PATH_SIZE, "%s", game_dir) >= HUB_PATH_SIZE)
        return "Game path is too long";
    DIR *dir = opendir(game_dir);
    if (!dir)
        return "Cannot open the game folder";
    bool found = false;
    for (struct dirent *ent = readdir(dir); ent; ent = readdir(dir)) {
        const char *name = ent->d_name;
        if (engine == HUB_XSYSTEM35) {
            if (strcasecmp(name, "xsystem35.gr") && strcasecmp(name, "adisk.ald")) {
                size_t len = strlen(name);
                size_t suffix = len >= 10 && !strcasecmp(name + len - 8, "_chs.ald") ? 8 : 4;
                if (len < suffix + 2 || strcasecmp(name + len - 4, ".ald") ||
                    toupper((unsigned char)name[len - suffix - 2]) != 'S' ||
                    toupper((unsigned char)name[len - suffix - 1]) < 'A' ||
                    toupper((unsigned char)name[len - suffix - 1]) > 'Z')
                    continue;
            }
        } else {
            if (strcasecmp(name, "ADISK.DAT") && strcasecmp(name, "GDISK.DAT") &&
                strcasecmp(name, "AGAME.DAT"))
                continue;
        }
        char path[768];
        struct stat st;
        if ((size_t)snprintf(path, sizeof(path), "%s/%s", game_dir, name) >= sizeof(path) ||
            stat(path, &st) || !S_ISREG(st.st_mode))
            continue;
        FILE *fp = fopen(path, "rb");
        if (!fp)
            continue;
        if (engine == HUB_SYSTEM3) {
            unsigned char header[4];
            if (fread(header, 1, sizeof(header), fp) == sizeof(header)) {
                int link = header[0] | (header[1] << 8);
                int data = header[2] | (header[3] << 8);
                found = link > 0 && data > link && (data - 1) * 256L < st.st_size;
            }
        } else {
            found = fgetc(fp) != EOF;
        }
        fclose(fp);
        if (found)
            break;
    }
    closedir(dir);
    if (found)
        return NULL;
    return engine == HUB_XSYSTEM35
        ? "No readable scenario ALD or xsystem35.gr"
        : "Missing or invalid System 3 scenario disk (ADISK.DAT, GDISK.DAT, or AGAME.DAT)";
}

/* Returns 1 if found, 0 if definitely absent, -1 if directory could not be enumerated. */
static int dir_has_file_icase(const char *dir_path, const char *filename)
{
    DIR *dir = opendir(dir_path);
    if (!dir)
        return -1;
    int found = 0;
    errno = 0;
    for (struct dirent *ent; (ent = readdir(dir)); ) {
        if (strcasecmp(ent->d_name, filename) == 0) {
            found = 1;
            break;
        }
    }
    if (!found && errno != 0)
        found = -1;
    closedir(dir);
    return found;
}

static void migrate_xsystem35_legacy_saves(const char *game_name, const char *game_dir,
                                           const char *save_dir)
{
    char marker_dir[HUB_PATH_SIZE], marker[HUB_PATH_SIZE];
    if ((size_t)snprintf(marker_dir, sizeof(marker_dir), "%s/xsystem35/.legacy-save-migrated",
                         hub_root()) >= sizeof(marker_dir) ||
        (size_t)snprintf(marker, sizeof(marker), "%s/%s", marker_dir, game_name) >= sizeof(marker))
        return;
    if (access(marker, F_OK) == 0)
        return;

    DIR *dir = opendir(game_dir);
    if (!dir)
        return;
    bool all_ok = true;
    for (struct dirent *ent; (ent = readdir(dir)); ) {
        const char *name = ent->d_name;
        if (strlen(name) != 10 || !isalpha((unsigned char)name[0]) ||
            strcasecmp(name + 1, "sleep.asd") != 0)
            continue;
        char src[HUB_PATH_SIZE], dst[HUB_PATH_SIZE];
        struct stat st;
        if ((size_t)snprintf(src, sizeof(src), "%s/%s", game_dir, name) >= sizeof(src) ||
            stat(src, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        char lower_name[12];
        snprintf(lower_name, sizeof(lower_name), "%csleep.asd",
                 (char)tolower((unsigned char)name[0]));
        if ((size_t)snprintf(dst, sizeof(dst), "%s/%s", save_dir, lower_name) >= sizeof(dst)) {
            all_ok = false;
            continue;
        }
        int exists = dir_has_file_icase(save_dir, lower_name);
        if (exists > 0)
            continue;
        if (exists < 0) {
            all_ok = false;
            continue;
        }
        FILE *in = fopen(src, "rb");
        if (!in) {
            all_ok = false;
            continue;
        }
        int fd = open(dst, O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd < 0) {
            int open_err = errno;
            fclose(in);
            if (open_err != EEXIST)
                all_ok = false;
            continue;
        }
        FILE *out = fdopen(fd, "wb");
        if (!out) {
            close(fd);
            unlink(dst);
            fclose(in);
            all_ok = false;
            continue;
        }
        unsigned char buf[8192];
        size_t n;
        bool ok = true;
        while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
            if (fwrite(buf, 1, n, out) != n) {
                ok = false;
                break;
            }
        }
        if (ferror(in))
            ok = false;
        fclose(in);
        if (fclose(out) != 0)
            ok = false;
        if (!ok) {
            unlink(dst);
            all_ok = false;
        }
    }
    closedir(dir);

    if (all_ok && mkdir_p(marker_dir)) {
        FILE *mf = fopen(marker, "wb");
        if (mf)
            fclose(mf);
    }
}

static bool find_xsystem35_descriptor(const char *game_dir, char out[256])
{
    DIR *dir = opendir(game_dir);
    if (!dir)
        return false;
    bool found = false;
    for (struct dirent *ent; (ent = readdir(dir)); ) {
        if (strcasecmp(ent->d_name, "xsystem35.gr") != 0)
            continue;
        char path[HUB_PATH_SIZE];
        struct stat st;
        if ((size_t)snprintf(path, sizeof(path), "%s/%s", game_dir, ent->d_name) < sizeof(path) &&
            stat(path, &st) == 0 && S_ISREG(st.st_mode) &&
            (size_t)snprintf(out, 256, "%s", ent->d_name) < 256) {
            found = true;
            if (strcmp(ent->d_name, "xsystem35.gr") == 0)
                break;
        }
    }
    closedir(dir);
    return found;
}

static bool prepare_desktop_save(const HubGame *game, const char *game_dir, const char *target,
                               char save[HUB_PATH_SIZE])
{
    char key[HUB_PATH_SIZE];
    if (game->engine == HUB_XSYSTEM4) {
        if (!hub_system4_save_key(game->name, game_dir, target, key))
            return false;
    } else {
        if ((size_t)snprintf(key, sizeof(key), "%s", game->name) >= sizeof(key))
            return false;
    }
    if ((size_t)snprintf(save, HUB_PATH_SIZE, "%s/%s/saves/%s",
                         hub_root(), hub_engines[game->engine].id, key) >= HUB_PATH_SIZE)
        return false;
    if (!mkdir_p(save) || !hub_save_recover(save) || !mkdir_p(save))
        return false;
    if (game->engine == HUB_XSYSTEM35)
        migrate_xsystem35_legacy_saves(key, game_dir, save);
    return true;
}

static bool contains_icase(const char *hay, const char *needle)
{
    if (!hay || !needle || !*needle)
        return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; ++p) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i]))
            ++i;
        if (i == nlen)
            return true;
    }
    return false;
}

static const char *match_xsystem35_modifier_game(const char *text)
{
    if (!text || !*text)
        return NULL;
    if (contains_icase(text, "kichiku") || strstr(text, "鬼畜王"))
        return "kichikuou";
    if ((contains_icase(text, "kaeru") || contains_icase(text, "panyo") ||
         strstr(text, "かえるにょ") || strstr(text, "ぱにょ") || strstr(text, "青蛙")) &&
        !contains_icase(text, "alice") && !strstr(text, "アリス") &&
        !strstr(text, "国にょ") && !strstr(text, "蛙国") && !strstr(text, "蛙國"))
        return "kaerunyo";
    if ((contains_icase(text, "escalayer") || contains_icase(text, "doki_sa") ||
         strstr(text, "エスカレイヤー") || strstr(text, "超昂")) &&
        !contains_icase(text, "reboot") && !contains_icase(text, "ixseal") &&
        !strstr(text, "エスカレイヤーR") && !strstr(text, "超昂神") &&
        !strstr(text, "超昂閃") && !strstr(text, "超昂闪") && !strstr(text, "超昂大"))
        return "escalayer";
    if (contains_icase(text, "daiakuji") || strstr(text, "大悪司") || strstr(text, "大恶司"))
        return "daiakuji";
    if (contains_icase(text, "rance5d") || contains_icase(text, "r5d_") ||
        strstr(text, "兰斯5D") || strstr(text, "兰斯5d") ||
        strstr(text, "ランス5D") || strstr(text, "ランス5d"))
        return "rance5d";
    if ((contains_icase(text, "tsumamigui") || strstr(text, "妻みぐい") || strstr(text, "妻中蜜")) &&
        !contains_icase(text, "tsumamigui2") && !contains_icase(text, "tsumamigui 2") &&
        !contains_icase(text, "tsumamigui3") && !contains_icase(text, "tsumamigui 3") &&
        !strstr(text, "妻みぐい2") && !strstr(text, "妻みぐい２") &&
        !strstr(text, "妻みぐい3") && !strstr(text, "妻みぐい３") &&
        !strstr(text, "妻中蜜2") && !strstr(text, "妻中蜜２") &&
        !strstr(text, "妻中蜜3") && !strstr(text, "妻中蜜３"))
        return "tsumamigui";
    return NULL;
}

static const char *resolve_xsystem35_modifier_game(const char *game_dir, char buf[64])
{
    char marker[HUB_PATH_SIZE];
    if ((size_t)snprintf(marker, sizeof(marker), "%s/.alicehub-online-v1", game_dir) < sizeof(marker)) {
        FILE *fp = fopen(marker, "rb");
        if (fp) {
            size_t n = fread(buf, 1, 63, fp);
            fclose(fp);
            buf[n] = '\0';
            buf[strcspn(buf, "\r\n")] = '\0';
            if (buf[0])
                return buf;
        }
    }
    const char *base = strrchr(game_dir, '/');
    const char *bslash = strrchr(game_dir, '\\');
    if (bslash && (!base || bslash > base))
        base = bslash;
    const char *matched = match_xsystem35_modifier_game(base ? base + 1 : game_dir);
    if (matched)
        return matched;
    DIR *dir = opendir(game_dir);
    if (!dir)
        return NULL;
    for (struct dirent *ent; (ent = readdir(dir)); ) {
        matched = match_xsystem35_modifier_game(ent->d_name);
        if (matched)
            break;
    }
    closedir(dir);
    return matched;
}

typedef struct {
    const char *key;
    const char *value; /* NULL means unset */
} EnvOverride;

/* Builds a CreateProcessW environment block: the current environment minus
 * the overridden keys, plus the overrides. */
static wchar_t *build_child_env_block(const EnvOverride *overrides, size_t count)
{
    wchar_t *current = GetEnvironmentStringsW();
    if (!current)
        return NULL;
    wchar_t *wkeys[32] = {0};
    wchar_t *wvals[32] = {0};
    wchar_t *block = NULL;
    if (count > 32)
        goto done;
    size_t total = 1;
    for (size_t j = 0; j < count; ++j) {
        wkeys[j] = win_utf8_to_wide(overrides[j].key);
        if (!wkeys[j])
            goto done;
        if (overrides[j].value) {
            wvals[j] = win_utf8_to_wide(overrides[j].value);
            if (!wvals[j])
                goto done;
            total += wcslen(wkeys[j]) + 1 + wcslen(wvals[j]) + 1;
        }
    }
    for (const wchar_t *e = current; *e; e += wcslen(e) + 1)
        total += wcslen(e) + 1;
    block = calloc(total, sizeof(wchar_t));
    if (!block)
        goto done;
    wchar_t *out = block;
    for (const wchar_t *e = current; *e; e += wcslen(e) + 1) {
        /* Entries such as "=C:=C:\\dir" start with '='; keep them. */
        const wchar_t *eq = wcschr(e + 1, L'=');
        size_t klen = eq ? (size_t)(eq - e) : wcslen(e);
        bool overridden = false;
        for (size_t j = 0; j < count; ++j) {
            if (wcslen(wkeys[j]) == klen && _wcsnicmp(e, wkeys[j], klen) == 0) {
                overridden = true;
                break;
            }
        }
        if (overridden)
            continue;
        size_t len = wcslen(e) + 1;
        memcpy(out, e, len * sizeof(wchar_t));
        out += len;
    }
    for (size_t j = 0; j < count; ++j) {
        if (!wvals[j])
            continue;
        size_t kl = wcslen(wkeys[j]), vl = wcslen(wvals[j]);
        memcpy(out, wkeys[j], kl * sizeof(wchar_t));
        out += kl;
        *out++ = L'=';
        memcpy(out, wvals[j], vl * sizeof(wchar_t));
        out += vl;
        *out++ = L'\0';
    }
    *out = L'\0';
done:
    for (size_t j = 0; j < count && j < 32; ++j) {
        free(wkeys[j]);
        free(wvals[j]);
    }
    FreeEnvironmentStringsW(current);
    return block;
}

/* Appends one argument to a CreateProcess command line using the quoting
 * rules of CommandLineToArgvW / the MSVC and MinGW CRT argv parsers. */
static bool append_quoted_arg(wchar_t **cmd, size_t *len, size_t *cap, const char *arg)
{
    wchar_t *w = win_utf8_to_wide(arg);
    if (!w)
        return false;
    size_t wl = wcslen(w);
    size_t need = *len + wl * 2 + 4;
    if (need > *cap) {
        size_t next = need * 2;
        wchar_t *grown = realloc(*cmd, next * sizeof(wchar_t));
        if (!grown) {
            free(w);
            return false;
        }
        *cmd = grown;
        *cap = next;
    }
    wchar_t *o = *cmd + *len;
    if (*len)
        *o++ = L' ';
    bool quote = wl == 0 || wcspbrk(w, L" \t\n\v\"") != NULL;
    if (!quote) {
        memcpy(o, w, wl * sizeof(wchar_t));
        o += wl;
    } else {
        *o++ = L'"';
        for (size_t i = 0; i < wl; ++i) {
            size_t backslashes = 0;
            while (i < wl && w[i] == L'\\') {
                ++backslashes;
                ++i;
            }
            if (i == wl) {
                for (size_t b = 0; b < backslashes * 2; ++b)
                    *o++ = L'\\';
                break;
            }
            if (w[i] == L'"') {
                for (size_t b = 0; b < backslashes * 2 + 1; ++b)
                    *o++ = L'\\';
            } else {
                for (size_t b = 0; b < backslashes; ++b)
                    *o++ = L'\\';
            }
            *o++ = w[i];
        }
        *o++ = L'"';
    }
    *o = L'\0';
    *len = (size_t)(o - *cmd);
    free(w);
    return true;
}

static const char *optional_asset(char out[HUB_PATH_SIZE], const char *rel, const char *alt_rel)
{
    if (rel && hub_asset_path(out, rel) && access(out, R_OK) == 0)
        return out;
    if (alt_rel && hub_asset_path(out, alt_rel) && access(out, R_OK) == 0)
        return out;
    return NULL;
}

/* ---- Fonts ------------------------------------------------------------
 * Games and the Hub use the font Windows itself uses for "Microsoft YaHei",
 * resolved through the registry (FontSubstitutes, then the per-user and
 * machine font tables), so a user who remapped YaHei to another font gets
 * that font. Falls back to msyh.ttc / simhei.ttf, then the bundled fonts. */
#ifdef ALICEHUB_DESKTOP_UI
int hub_game_font_mode(void);
#else
static int hub_game_font_mode(void) { return 0; }
#endif

static const wchar_t FONTS_KEY[] = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts";
static const wchar_t SUBST_KEY[] = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\FontSubstitutes";

static bool wide_to_utf8_path(const wchar_t *in, char out[HUB_PATH_SIZE])
{
    int n = WideCharToMultiByte(CP_UTF8, 0, in, -1, out, HUB_PATH_SIZE, NULL, NULL);
    return n > 0 && access(out, R_OK) == 0;
}

static bool font_file_path(const wchar_t *data, char out[HUB_PATH_SIZE])
{
    wchar_t full[1024];
    if (wcschr(data, L'\\') || wcschr(data, L':')) {
        if (!ExpandEnvironmentStringsW(data, full, sizeof(full) / sizeof(*full)))
            return false;
    } else {
        wchar_t windir[MAX_PATH];
        UINT len = GetWindowsDirectoryW(windir, MAX_PATH);
        if (!len || len >= MAX_PATH)
            return false;
        _snwprintf(full, sizeof(full) / sizeof(*full), L"%ls\\Fonts\\%ls", windir, data);
        full[sizeof(full) / sizeof(*full) - 1] = 0;
    }
    return wide_to_utf8_path(full, out);
}

static bool font_ext_ok(const wchar_t *file)
{
    size_t n = wcslen(file);
    if (n < 4)
        return false;
    const wchar_t *ext = file + n - 4;
    return !_wcsicmp(ext, L".ttf") || !_wcsicmp(ext, L".ttc") || !_wcsicmp(ext, L".otf");
}

static bool weight_variant(const wchar_t *name)
{
    static const wchar_t *const words[] = {L"Bold", L"Light", L"Heavy", L"Black", L"Thin", L"Semibold"};
    for (size_t i = 0; i < sizeof(words) / sizeof(*words); ++i)
        if (wcsstr(name, words[i]))
            return true;
    return false;
}

/* Find the font file registered under a face name such as "Microsoft YaHei"
 * (value names look like "Microsoft YaHei & Microsoft YaHei UI (TrueType)"). */
static bool registered_font_file(const wchar_t *face, char out[HUB_PATH_SIZE])
{
    size_t face_len = wcslen(face);
    HKEY roots[] = {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE};
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t r = 0; r < 2; ++r) {
            HKEY key;
            if (RegOpenKeyExW(roots[r], FONTS_KEY, 0, KEY_READ, &key) != ERROR_SUCCESS)
                continue;
            bool ok = false;
            for (DWORD i = 0; !ok; ++i) {
                wchar_t name[512], data[1024];
                DWORD name_len = sizeof(name) / sizeof(*name);
                DWORD data_size = sizeof(data) - sizeof(wchar_t), type = 0;
                LONG rc = RegEnumValueW(key, i, name, &name_len, NULL, &type, (BYTE *)data, &data_size);
                if (rc == ERROR_NO_MORE_ITEMS)
                    break;
                if (rc != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ))
                    continue;
                data[data_size / sizeof(wchar_t)] = 0;
                if (_wcsnicmp(name, face, face_len) || !font_ext_ok(data))
                    continue;
                wchar_t next = name[face_len];
                if (next != 0 && next != L' ' && next != L'&' && next != L'(')
                    continue;
                /* First pass: regular weight only. */
                if (pass == 0 && weight_variant(name + face_len))
                    continue;
                ok = font_file_path(data, out);
            }
            RegCloseKey(key);
            if (ok)
                return true;
        }
    }
    return false;
}

static bool substituted_face(const wchar_t *face, wchar_t *out, DWORD out_chars)
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, SUBST_KEY, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    DWORD size = (out_chars - 1) * sizeof(wchar_t), type = 0;
    LONG rc = RegQueryValueExW(key, face, NULL, &type, (BYTE *)out, &size);
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS || type != REG_SZ)
        return false;
    out[size / sizeof(wchar_t)] = 0;
    wchar_t *comma = wcschr(out, L',');
    if (comma)
        *comma = 0;
    return out[0] != 0;
}

static bool find_system_ui_font(char out[HUB_PATH_SIZE])
{
    static int state; /* 0 unknown, 1 found, 2 missing */
    static char cached[HUB_PATH_SIZE];
    if (state == 0) {
        static const wchar_t *const faces[] = {L"Microsoft YaHei", L"Microsoft YaHei UI", L"\x5fae\x8f6f\x96c5\x9ed1"};
        bool ok = false;
        for (size_t i = 0; !ok && i < sizeof(faces) / sizeof(*faces); ++i) {
            wchar_t sub[256];
            if (substituted_face(faces[i], sub, sizeof(sub) / sizeof(*sub)) && _wcsicmp(sub, faces[i]))
                ok = registered_font_file(sub, cached);
        }
        if (!ok)
            ok = registered_font_file(L"Microsoft YaHei", cached);
        static const wchar_t *const files[] = {L"msyh.ttc", L"msyh.ttf", L"simhei.ttf"};
        for (size_t i = 0; !ok && i < sizeof(files) / sizeof(*files); ++i)
            ok = font_file_path(files[i], cached);
        state = ok ? 1 : 2;
    }
    if (state == 1)
        snprintf(out, HUB_PATH_SIZE, "%s", cached);
    return state == 1;
}

/* Mode 0 = system font (resolved YaHei), 1 = bundled fonts only. */
static const char *preferred_cjk_font(char out[HUB_PATH_SIZE])
{
    if (hub_game_font_mode() == 1)
        return NULL;
    return find_system_ui_font(out) ? out : NULL;
}

bool hub_preferred_ui_font(char out[HUB_PATH_SIZE])
{
    return preferred_cjk_font(out) != NULL;
}

bool hub_launch_game(HubApp *app, const HubGame *game, char error[160])
{
    error[0] = '\0';
    (void)hub_root();
    if (root_resolve_failed) {
        snprintf(error, 160, "Failed to resolve AliceHub data directory");
        return false;
    }
    char engine_bin[HUB_PATH_SIZE];
    engine_bin[0] = '\0';
    if (!hub_engine_path(engine_bin, game->engine) || access(engine_bin, F_OK) != 0) {
        snprintf(error, 160, "Engine executable not found: %.120s",
                 engine_bin[0] ? engine_bin : hub_engines[game->engine].id);
        return false;
    }
    char game_dir[HUB_PATH_SIZE], target[HUB_PATH_SIZE], save[HUB_PATH_SIZE];
    if (!hub_game_path(hub_root(), game, game_dir)) {
        snprintf(error, 160, "Game path is too long");
        return false;
    }
    bool uses_dsr = false;
    const char *reason = validate_engine_target(game->engine, game_dir, target, &uses_dsr);
    if (reason) {
        snprintf(error, 160, "%s", reason);
        return false;
    }
    if (!prepare_desktop_save(game, game_dir, target, save)) {
        snprintf(error, 160, "Cannot create a writable save folder");
        return false;
    }

    char err_file[HUB_PATH_SIZE];
    if ((size_t)snprintf(err_file, sizeof(err_file), "%s/.launch-error-%ld",
                         hub_root(), (long)GetCurrentProcessId()) >= sizeof(err_file)) {
        snprintf(error, 160, "Data directory path is too long");
        return false;
    }
    unlink(err_file);

    char xs4_home[HUB_PATH_SIZE];
    snprintf(xs4_home, sizeof(xs4_home), "%s/xsystem4", hub_root());
    mkdir_p(xs4_home);
    char xs4_mod_cfg[HUB_PATH_SIZE];
    bool has_xs4_mod_cfg =
        (size_t)snprintf(xs4_mod_cfg, sizeof(xs4_mod_cfg), "%s/modifier_config.json", xs4_home) < sizeof(xs4_mod_cfg);

    char xs4_gothic[HUB_PATH_SIZE], xs4_mincho[HUB_PATH_SIZE], xs4_fallback[HUB_PATH_SIZE];
    char xs35_sf[HUB_PATH_SIZE], xs35_gothic[HUB_PATH_SIZE], xs35_mincho[HUB_PATH_SIZE], xs35_fallback[HUB_PATH_SIZE];
    char mod_game_buf[64] = {0};
    const char *mod_game = game->engine == HUB_XSYSTEM35
        ? resolve_xsystem35_modifier_game(game_dir, mod_game_buf) : NULL;

    const char *asset_dir = hub_asset_base_dir();
    char cjk_font_buf[HUB_PATH_SIZE];
    const char *cjk_font = preferred_cjk_font(cjk_font_buf);
    const char *cjk_fallback = cjk_font;
    /* The F1 menu draws Chinese labels, so it uses the system font even when
     * games are set to the bundled fonts. */
    char menu_font_buf[HUB_PATH_SIZE];
    const char *menu_font = find_system_ui_font(menu_font_buf) ? menu_font_buf : NULL;
    /* Enumerating DirectInput devices costs each engine ~150 ms at start.
     * Xbox, PlayStation and Switch pads also work through XInput, RawInput
     * and HIDAPI, so skip DirectInput when no controller is connected at all
     * (a pad plugged in later still works unless it is DirectInput-only).
     * A value the user set in the environment is kept. */
    const char *directinput = getenv("SDL_DIRECTINPUT_ENABLED");
    if (!directinput && SDL_WasInit(SDL_INIT_JOYSTICK) && SDL_NumJoysticks() == 0)
        directinput = "0";
    const EnvOverride overrides[] = {
        {"ALICEHUB_ROOT", hub_root()},
        {"ALICEHUB_ASSET_DIR", asset_dir},
        {"ALICEHUB_GAME_DIR", game_dir},
        {"ALICEHUB_ERROR_FILE", err_file},
        {"XSYSTEM4_HOME", xs4_home},
        {"XSYS4_MOD_CONFIG_FILE", has_xs4_mod_cfg ? xs4_mod_cfg : NULL},
        {"XSYS4_DATA_DIR", asset_dir},
        {"XSYSTEM4_FONT_GOTHIC", cjk_font ? cjk_font : optional_asset(xs4_gothic, "fonts/VL-Gothic-Regular.ttf", NULL)},
        {"XSYSTEM4_FONT_MINCHO", cjk_font ? cjk_font : optional_asset(xs4_mincho, "fonts/HanaMinA.ttf", "fonts/HanaMinA.ttf.gz")},
        {"XSYSTEM4_FONT_GOTHIC_SC", cjk_font},
        {"XSYSTEM4_FONT_MINCHO_SC", cjk_font},
        {"XSYSTEM4_FONT_FALLBACK", cjk_fallback ? cjk_fallback : optional_asset(xs4_fallback, "fonts/HanaMinA.ttf", "fonts/HanaMinA.ttf.gz")},
        {"XSYSTEM35_SOUNDFONT", optional_asset(xs35_sf, "soundfonts/TimGM6mb.sf2", NULL)},
        {"XSYSTEM35_FONT_GOTHIC", cjk_font ? cjk_font : optional_asset(xs35_gothic, "fonts/MTLc3m.ttf", "fonts/VL-Gothic-Regular.ttf")},
        {"XSYSTEM35_FONT_MINCHO", cjk_font ? cjk_font : optional_asset(xs35_mincho, "fonts/mincho.ttf", "fonts/HanaMinA.ttf")},
        {"XSYSTEM35_FONT_FALLBACK", cjk_fallback ? cjk_fallback : optional_asset(xs35_fallback, "fonts/HanaMinA.ttf", "fonts/HanaMinA.ttf.gz")},
        {"XSYSTEM35_MODIFIER_GAME", (mod_game && *mod_game) ? mod_game : NULL},
        {"ALICEHUB_SYSTEM3_DATA_DIR", asset_dir},
        {"ALICEHUB_MENU_FONT", menu_font},
        {"SDL_DIRECTINPUT_ENABLED", directinput},
    };
    wchar_t *child_env = build_child_env_block(overrides, sizeof(overrides) / sizeof(*overrides));
    if (!child_env) {
        snprintf(error, 160, "Out of memory preparing engine environment");
        return false;
    }

    char literal_save[HUB_PATH_SIZE + 2];
    snprintf(literal_save, sizeof(literal_save), "%s/", save);
    char xs35_gr_name[256] = {0};
    const char *enc = (game->engine == HUB_XSYSTEM4 || game->engine == HUB_XSYSTEM35)
        ? hub_text_encoding_cli(hub_game_encoding_get(game_dir)) : NULL;
    char *argv_buf[12] = {0};
    if (game->engine == HUB_XSYSTEM4) {
        int argc_out = 0;
        argv_buf[argc_out++] = engine_bin;
        argv_buf[argc_out++] = "--save-folder";
        argv_buf[argc_out++] = save;
        argv_buf[argc_out++] = "--save-format=rsm";
        argv_buf[argc_out++] = "--joypad";
        if (enc) {
            argv_buf[argc_out++] = "--encoding";
            argv_buf[argc_out++] = (char *)enc;
        }
        argv_buf[argc_out++] = target;
        argv_buf[argc_out] = NULL;
    } else if (game->engine == HUB_XSYSTEM35) {
        int argc_out = 0;
        argv_buf[argc_out++] = engine_bin;
        argv_buf[argc_out++] = "-gamedir";
        argv_buf[argc_out++] = target;
        argv_buf[argc_out++] = "-savedir";
        argv_buf[argc_out++] = save;
        if (find_xsystem35_descriptor(game_dir, xs35_gr_name)) {
            argv_buf[argc_out++] = "-gamefile";
            argv_buf[argc_out++] = xs35_gr_name;
        }
        if (enc) {
            argv_buf[argc_out++] = "-encoding";
            argv_buf[argc_out++] = (char *)enc;
        }
        argv_buf[argc_out] = NULL;
    } else {
        argv_buf[0] = engine_bin;
        argv_buf[1] = "-gamedir";
        argv_buf[2] = target;
        argv_buf[3] = "-savedir";
        argv_buf[4] = literal_save;
        argv_buf[5] = NULL;
    }

    wchar_t *cmdline = NULL;
    size_t cmd_len = 0, cmd_cap = 0;
    bool cmd_ok = true;
    for (int i = 0; argv_buf[i] && cmd_ok; ++i)
        cmd_ok = append_quoted_arg(&cmdline, &cmd_len, &cmd_cap, argv_buf[i]);
    wchar_t *wengine = win_utf8_to_wide(engine_bin);
    wchar_t *wcwd = win_utf8_to_wide(game_dir);
    if (!cmd_ok || !cmdline || !wengine) {
        free(cmdline);
        free(wengine);
        free(wcwd);
        free(child_env);
        snprintf(error, 160, "Out of memory preparing engine command line");
        return false;
    }

    hub_app_suspend_for_child(app);

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);

    /* Keep the engine's console output in AliceHub-data/logs/<engine>-last.log
     * (the engines are GUI programs, so it would otherwise be lost). */
    HANDLE log_handle = INVALID_HANDLE_VALUE;
    {
        char log_dir[HUB_PATH_SIZE], log_path[HUB_PATH_SIZE];
        if ((size_t)snprintf(log_dir, sizeof(log_dir), "%s/logs", hub_root()) < sizeof(log_dir) &&
            (mkdir(log_dir, 0777) == 0 || errno == EEXIST) &&
            (size_t)snprintf(log_path, sizeof(log_path), "%s/%s-last.log", log_dir,
                             hub_engines[game->engine].id) < sizeof(log_path)) {
            wchar_t *wlog = win_utf8_to_wide(log_path);
            if (wlog) {
                SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
                log_handle = CreateFileW(wlog, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                free(wlog);
            }
        }
    }
    BOOL inherit = FALSE;
    if (log_handle != INVALID_HANDLE_VALUE) {
        si.dwFlags |= STARTF_USESTDHANDLES;
        si.hStdInput = NULL;
        si.hStdOutput = log_handle;
        si.hStdError = log_handle;
        inherit = TRUE;
    }
    BOOL spawned = CreateProcessW(wengine, cmdline, NULL, NULL, inherit,
                                  CREATE_UNICODE_ENVIRONMENT, child_env,
                                  (wcwd && is_dir(game_dir)) ? wcwd : NULL, &si, &pi);
    DWORD spawn_err = spawned ? 0 : GetLastError();
    if (log_handle != INVALID_HANDLE_VALUE)
        CloseHandle(log_handle);
    free(cmdline);
    free(wengine);
    free(wcwd);
    free(child_env);
    if (!spawned) {
        hub_app_resume_from_child(app);
        snprintf(error, 160, "Could not start engine process (Windows error %lu)", (unsigned long)spawn_err);
        return false;
    }
    CloseHandle(pi.hThread);

    int status = 0;
    bool terminated_by_hub = false;
    for (;;) {
        DWORD wr = WaitForSingleObject(pi.hProcess, 100);
        if (wr == WAIT_OBJECT_0) {
            DWORD code = 0;
            status = GetExitCodeProcess(pi.hProcess, &code) ? (int)code : -1;
            break;
        }
        if (wr == WAIT_FAILED) {
            status = -1;
            break;
        }
        if (hub_platform_quit_requested()) {
            terminated_by_hub = true;
            if (WaitForSingleObject(pi.hProcess, 2000) != WAIT_OBJECT_0) {
                TerminateProcess(pi.hProcess, 1);
                WaitForSingleObject(pi.hProcess, 5000);
            }
            break;
        }
    }
    CloseHandle(pi.hProcess);

    if (terminated_by_hub) {
        unlink(err_file);
        return true;
    }

    hub_app_resume_from_child(app);

    bool has_error = false;
    FILE *ef = fopen(err_file, "rb");
    if (ef) {
        size_t n = fread(error, 1, 159, ef);
        fclose(ef);
        error[n] = '\0';
        error[strcspn(error, "\r\n")] = '\0';
        has_error = error[0] != '\0';
    }
    unlink(err_file);

    if (has_error)
        return false;
    if (status == -1) {
        snprintf(error, 160, "Lost contact with engine process");
        return false;
    }
    if ((unsigned)status >= 0xC0000000u) {
        snprintf(error, 160, "%s crashed (exception 0x%08X)",
                 hub_engines[game->engine].label, (unsigned)status);
        return false;
    }
    if (status != 0) {
        snprintf(error, 160, "%s exited with status %d",
                 hub_engines[game->engine].label, status);
        return false;
    }
    return true;
}

#endif /* ALICEHUB_HUB_APP */
