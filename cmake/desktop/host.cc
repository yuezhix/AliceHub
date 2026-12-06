// AliceHub desktop host: one WebView window that shows the embedded page
// (desktop_web.h) and runs the page's hub() calls on worker threads.
#include "webview/webview.h"

#include "desktop.h"
#include "desktop_web.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include "WebView2.h"
#elif defined(__APPLE__)
// host_mac.mm
std::string mac_pick_path(int kind, const char *title);
bool mac_open_path(const char *path);
void mac_window_show(void *window, bool show);
void mac_window_fullscreen(void *window, bool on);
void mac_setup_menu(bool chinese);
#else
#include <gtk/gtk.h>
#endif

namespace {

webview::webview *g_view;
std::atomic<bool> g_page_ready{false};
std::atomic<bool> g_quitting{false};
std::atomic<bool> g_fullscreen{false};
std::mutex g_pending_lock;
std::vector<std::string> g_pending; // events sent before the page was ready

template <typename T> T on_ui(std::function<T()> fn)
{
    auto task = std::make_shared<std::packaged_task<T()>>(fn);
    std::future<T> result = task->get_future();
    g_view->dispatch([task] { (*task)(); });
    return result.get();
}

void eval_event(const std::string &js)
{
    g_view->dispatch([js] { g_view->eval(js); });
}

#ifdef _WIN32
HWND main_window()
{
    auto handle = g_view->window();
    return handle.ok() ? static_cast<HWND>(handle.value()) : nullptr;
}

std::wstring widen(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1)
        MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    return w;
}

std::string narrow(const wchar_t *s)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n - 1 : 0, '\0');
    if (n > 1)
        WideCharToMultiByte(CP_UTF8, 0, s, -1, &out[0], n, nullptr, nullptr);
    return out;
}

// Turn off the browser's own context menu, zoom, status bar and shortcuts
// (Ctrl+F, F5, Ctrl+P...): the page provides its own.
void tune_webview2()
{
    auto handle = g_view->browser_controller();
    if (!handle.ok() || !handle.value())
        return;
    auto *controller = static_cast<ICoreWebView2Controller *>(handle.value());
    ICoreWebView2 *core = nullptr;
    if (FAILED(controller->get_CoreWebView2(&core)) || !core)
        return;
    ICoreWebView2Settings *settings = nullptr;
    if (SUCCEEDED(core->get_Settings(&settings)) && settings) {
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_IsStatusBarEnabled(FALSE);
        settings->put_IsZoomControlEnabled(FALSE);
        ICoreWebView2Settings3 *settings3 = nullptr;
        if (SUCCEEDED(settings->QueryInterface(IID_ICoreWebView2Settings3,
                                               reinterpret_cast<void **>(&settings3))) && settings3) {
            settings3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
            settings3->Release();
        }
        settings->Release();
    }
    core->Release();
}

WINDOWPLACEMENT g_placement = {sizeof(WINDOWPLACEMENT)};
#endif

} // namespace

// ---- functions the C side calls ------------------------------------------

extern "C" void desktop_emit(const char *name, cJSON *data)
{
    char *json = data ? cJSON_PrintUnformatted(data) : nullptr;
    std::string js = "window.hubEvent && window.hubEvent(" + webview::detail::json_escape(name) + "," +
                     (json ? std::string(json) : std::string("null")) + ")";
    if (json)
        cJSON_free(json);
    if (data)
        cJSON_Delete(data);
    if (!g_view || g_quitting)
        return;
    {
        std::lock_guard<std::mutex> guard(g_pending_lock);
        if (!g_page_ready) {
            if (g_pending.size() < 64)
                g_pending.push_back(js);
            return;
        }
    }
    eval_event(js);
}

extern "C" const char *desktop_platform_id(void)
{
#ifdef _WIN32
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}

extern "C" bool desktop_pick_path(int kind, const char *title, char *out, size_t cap)
{
    *out = '\0';
    std::string chosen = on_ui<std::string>([kind, title]() -> std::string {
#ifdef _WIN32
        std::string path;
        IFileOpenDialog *dialog = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&dialog))))
            return path;
        DWORD options = 0;
        dialog->GetOptions(&options);
        options |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST;
        if (kind == 0)
            options |= FOS_PICKFOLDERS;
        dialog->SetOptions(options);
        if (title && *title)
            dialog->SetTitle(widen(title).c_str());
        if (kind == 1) {
            COMDLG_FILTERSPEC filters[] = {
                {L"Archives and disc images", L"*.zip;*.iso;*.mdf;*.fdi;*.hdi;*.hdm"},
                {L"All files", L"*.*"},
            };
            dialog->SetFileTypes(2, filters);
        }
        if (SUCCEEDED(dialog->Show(main_window()))) {
            IShellItem *item = nullptr;
            if (SUCCEEDED(dialog->GetResult(&item)) && item) {
                PWSTR wide = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &wide)) && wide) {
                    path = narrow(wide);
                    for (char &c : path)
                        if (c == '\\')
                            c = '/';
                    CoTaskMemFree(wide);
                }
                item->Release();
            }
        }
        dialog->Release();
        return path;
#elif defined(__APPLE__)
        return mac_pick_path(kind, title);
#else
        GtkWidget *dialog = gtk_file_chooser_dialog_new(
            title, GTK_WINDOW(g_view->window().value()),
            kind == 0 ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER : GTK_FILE_CHOOSER_ACTION_OPEN,
            "_Cancel", GTK_RESPONSE_CANCEL, "_Open", GTK_RESPONSE_ACCEPT, nullptr);
        std::string path;
        if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
            char *name = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
            if (name) {
                path = name;
                g_free(name);
            }
        }
        gtk_widget_destroy(dialog);
        return path;
#endif
    });
    if (chosen.empty() || chosen.size() >= cap)
        return false;
    memcpy(out, chosen.c_str(), chosen.size() + 1);
    return true;
}

extern "C" bool desktop_open_path(const char *path)
{
#ifdef _WIN32
    std::wstring wide = widen(path);
    for (wchar_t &c : wide)
        if (c == L'/')
            c = L'\\';
    return (INT_PTR)ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
#elif defined(__APPLE__)
    return on_ui<bool>([path]() -> bool { return mac_open_path(path); });
#else
    char *uri = g_filename_to_uri(path, nullptr, nullptr);
    if (!uri)
        return false;
    bool ok = g_app_info_launch_default_for_uri(uri, nullptr, nullptr);
    g_free(uri);
    return ok;
#endif
}

extern "C" void desktop_window_hide_for_game(bool hide)
{
    if (!g_view)
        return;
    on_ui<int>([hide]() -> int {
#ifdef _WIN32
        HWND hwnd = main_window();
        if (hwnd) {
            ShowWindow(hwnd, hide ? SW_HIDE : SW_SHOW);
            if (!hide) {
                SetForegroundWindow(hwnd);
                BringWindowToTop(hwnd);
            }
        }
#elif defined(__APPLE__)
        mac_window_show(g_view->window().value(), !hide);
#else
        GtkWidget *window = GTK_WIDGET(g_view->window().value());
        if (hide)
            gtk_widget_hide(window);
        else
            gtk_window_present(GTK_WINDOW(window));
#endif
        return 0;
    });
    cJSON *data = cJSON_CreateObject();
    cJSON_AddBoolToObject(data, "running", hide);
    desktop_emit("game", data);
}

extern "C" bool desktop_window_fullscreen(void) { return g_fullscreen; }

extern "C" void desktop_window_set_fullscreen(bool on)
{
    if (!g_view || on == g_fullscreen)
        return;
    on_ui<int>([on]() -> int {
#ifdef _WIN32
        HWND hwnd = main_window();
        LONG style = GetWindowLongW(hwnd, GWL_STYLE);
        if (on) {
            MONITORINFO mi = {sizeof(mi)};
            if (GetWindowPlacement(hwnd, &g_placement) &&
                GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
                SetWindowLongW(hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
                SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                             mi.rcMonitor.right - mi.rcMonitor.left,
                             mi.rcMonitor.bottom - mi.rcMonitor.top,
                             SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            }
        } else {
            SetWindowLongW(hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
            SetWindowPlacement(hwnd, &g_placement);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
#elif defined(__APPLE__)
        mac_window_fullscreen(g_view->window().value(), on);
#else
        GtkWindow *window = GTK_WINDOW(g_view->window().value());
        if (on)
            gtk_window_fullscreen(window);
        else
            gtk_window_unfullscreen(window);
#endif
        return 0;
    });
    g_fullscreen = on;
}

// ---- system UI font --------------------------------------------------------

#ifdef _WIN32
namespace {

uint16_t be16(const unsigned char *p) { return (uint16_t)(p[0] << 8 | p[1]); }
uint32_t be32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

// Family name (name ID 16, else 1) of the first font in a TTF/OTF/TTC file,
// preferring the English (US) record, which is what CSS matches reliably.
std::string font_family(const std::wstring &file)
{
    HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return std::string();
    LARGE_INTEGER size;
    std::vector<unsigned char> data;
    if (GetFileSizeEx(h, &size) && size.QuadPart > 12 && size.QuadPart < (64ll << 20)) {
        data.resize((size_t)size.QuadPart);
        DWORD got = 0;
        if (!ReadFile(h, data.data(), (DWORD)data.size(), &got, nullptr) || got != data.size())
            data.clear();
    }
    CloseHandle(h);
    auto in = [&](size_t off, size_t len) { return off <= data.size() && len <= data.size() - off; };
    if (!in(0, 12))
        return std::string();
    size_t font = 0;
    if (!memcmp(data.data(), "ttcf", 4)) {
        if (!in(12, 4))
            return std::string();
        font = be32(&data[12]);
    }
    if (!in(font, 12))
        return std::string();
    uint16_t tables = be16(&data[font + 4]);
    size_t name = 0;
    for (uint16_t i = 0; i < tables && in(font + 12 + i * 16u, 16); ++i) {
        const unsigned char *rec = &data[font + 12 + i * 16u];
        if (!memcmp(rec, "name", 4))
            name = be32(rec + 8);
    }
    if (!name || !in(name, 6))
        return std::string();
    uint16_t count = be16(&data[name + 2]), strings = be16(&data[name + 4]);
    std::string best;
    int best_rank = 0;
    for (uint16_t i = 0; i < count && in(name + 6 + i * 12u, 12); ++i) {
        const unsigned char *rec = &data[name + 6 + i * 12u];
        uint16_t platform = be16(rec), lang = be16(rec + 4), id = be16(rec + 6);
        uint16_t len = be16(rec + 8), off = be16(rec + 10);
        if (platform != 3 || (id != 1 && id != 16) || !in(name + strings + off, len))
            continue;
        int rank = (id == 16 ? 2 : 0) + (lang == 0x409 ? 4 : 1);
        if (rank <= best_rank)
            continue;
        std::wstring w;
        for (uint16_t k = 0; k + 1 < len; k += 2)
            w.push_back((wchar_t)be16(&data[name + strings + off + k]));
        best = narrow(w.c_str());
        best_rank = rank;
    }
    return best;
}

std::wstring reg_string(HKEY root, const wchar_t *key, const wchar_t *value)
{
    wchar_t buf[MAX_PATH * 2];
    DWORD size = sizeof(buf), type = 0;
    if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, &type, buf, &size) != ERROR_SUCCESS)
        return std::wstring();
    return buf;
}

std::wstring registered_font_file(const wchar_t *face)
{
    static const wchar_t *const keys[] = {L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts"};
    HKEY roots[] = {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE};
    size_t face_len = wcslen(face);
    for (HKEY root : roots) {
        HKEY key;
        if (RegOpenKeyExW(root, keys[0], 0, KEY_READ, &key) != ERROR_SUCCESS)
            continue;
        std::wstring file;
        for (DWORD i = 0; file.empty(); ++i) {
            wchar_t value[256], data[MAX_PATH];
            DWORD value_len = 256, data_size = sizeof(data), type = 0;
            LONG rc = RegEnumValueW(key, i, value, &value_len, nullptr, &type, (BYTE *)data, &data_size);
            if (rc == ERROR_NO_MORE_ITEMS)
                break;
            if (rc != ERROR_SUCCESS || type != REG_SZ || _wcsnicmp(value, face, face_len))
                continue;
            // "Microsoft YaHei & Microsoft YaHei UI (TrueType)", not "Microsoft YaHei Light".
            const wchar_t *rest = value + face_len;
            if (*rest && wcsncmp(rest, L" &", 2) && wcsncmp(rest, L" (", 2))
                continue;
            file = data;
        }
        RegCloseKey(key);
        if (file.empty())
            continue;
        if (file.find(L'\\') == std::wstring::npos) {
            wchar_t dir[MAX_PATH];
            if (root == HKEY_LOCAL_MACHINE && GetWindowsDirectoryW(dir, MAX_PATH))
                file = std::wstring(dir) + L"\\Fonts\\" + file;
            else if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, dir) == S_OK)
                file = std::wstring(dir) + L"\\Microsoft\\Windows\\Fonts\\" + file;
        }
        return file;
    }
    return std::wstring();
}

} // namespace
#endif

extern "C" const char *desktop_ui_font_family(void)
{
    static std::string family;
    static std::once_flag once;
    std::call_once(once, [] {
#ifdef _WIN32
        // A user who swapped Microsoft YaHei for another font did it either
        // with a FontSubstitutes entry or by pointing the YaHei registry
        // entry at another file; CSS must name that font's real family.
        const wchar_t *subst = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\FontSubstitutes";
        for (const wchar_t *face : {L"Microsoft YaHei UI", L"Microsoft YaHei"}) {
            std::wstring s = reg_string(HKEY_LOCAL_MACHINE, subst, face);
            if (!s.empty()) {
                family = narrow(s.c_str());
                return;
            }
        }
        std::wstring file = registered_font_file(L"Microsoft YaHei");
        if (!file.empty())
            family = font_family(file);
#endif
    });
    return family.c_str();
}

// ---- progress polling --------------------------------------------------------

namespace {

void progress_loop()
{
    std::string last;
    while (!g_quitting) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        desktop_tick();
        HubProgress items[16];
        size_t n = hub_progress_snapshot(items, 16);
        std::string key;
        for (size_t i = 0; i < n; ++i)
            key += std::string(items[i].id) + "|" + items[i].title + "|" + items[i].detail + "|" +
                   std::to_string(items[i].permille) + "|" + std::to_string(items[i].state) + "\n";
        if (key == last)
            continue;
        last = key;
        desktop_progress_changed();
    }
}

void handle_call(const std::string &id, const std::string &req)
{
    // req is the JSON array of the JS arguments: [method, params].
    cJSON *args = cJSON_Parse(req.c_str());
    const cJSON *method = cJSON_GetArrayItem(args, 0);
    const cJSON *params = cJSON_GetArrayItem(args, 1);
    std::string name = cJSON_IsString(method) ? method->valuestring : "";
    char *params_text = params ? cJSON_PrintUnformatted(params) : nullptr;
    std::string params_json = params_text ? params_text : "{}";
    if (params_text)
        cJSON_free(params_text);
    cJSON_Delete(args);
    std::thread([id, name, params_json] {
        bool ok = false;
        char *result = desktop_rpc(name.c_str(), params_json.c_str(), &ok);
        std::string text = result ? result : "null";
        free(result);
        if (!g_quitting)
            g_view->resolve(id, ok ? 0 : 1, text);
    }).detach();
}

const char *bridge_script = R"JS(
window.hub = function (method, params) {
  return window.__hubCall(method, params || {});
};
)JS";

} // namespace

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    desktop_core_init();
    const char *devtools = getenv("ALICEHUB_DEVTOOLS");
    try {
        webview::webview view(devtools && *devtools == '1', nullptr);
        g_view = &view;
        view.set_title("AliceHub");
        view.set_size(960, 600, WEBVIEW_HINT_MIN);
        view.set_size(1280, 800, WEBVIEW_HINT_NONE);
#ifdef _WIN32
        HWND hwnd = main_window();
        HICON icon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                       0, 0, LR_DEFAULTSIZE | LR_SHARED);
        if (hwnd && icon) {
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)icon);
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)icon);
        }
        tune_webview2();
#elif defined(__APPLE__)
        mac_setup_menu(desktop_ui_language_zh());
#endif
        view.init(bridge_script);
        view.bind("__hubCall", [](std::string id, std::string req, void *) { handle_call(id, req); }, nullptr);
        // The page calls __hubReady once its event handler is installed.
        view.bind("__hubReady", [](std::string id, std::string, void *) {
            std::vector<std::string> pending;
            {
                std::lock_guard<std::mutex> guard(g_pending_lock);
                g_page_ready = true;
                pending.swap(g_pending);
            }
            for (const std::string &js : pending)
                eval_event(js);
            g_view->resolve(id, 0, "true");
        }, nullptr);
        const char *web_dir = getenv("ALICEHUB_WEB_DIR");
        if (web_dir && *web_dir)
            view.navigate(std::string("file://") + web_dir + "/index.html");
        else
            view.set_html(reinterpret_cast<const char *>(desktop_web_html));
        std::thread progress(progress_loop);
        view.run();
        g_quitting = true;
        progress.join();
        g_view = nullptr;
    } catch (const webview::exception &e) {
#ifdef _WIN32
        std::wstring msg = widen(e.what());
        MessageBoxW(nullptr,
                    (L"AliceHub needs the Microsoft Edge WebView2 Runtime, which is part of "
                     L"Windows 10 and 11. Install it from Microsoft and start AliceHub again.\n\n" + msg).c_str(),
                    L"AliceHub", MB_ICONERROR);
#else
        fprintf(stderr, "AliceHub: %s\n", e.what());
#endif
        desktop_core_shutdown();
        return 1;
    }
    desktop_core_shutdown();
    return 0;
}
