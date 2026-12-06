/*
 * POSIX compatibility layer for the AliceHub Windows (MinGW-w64) build.
 * See win_compat.h.
 */
#include "win_compat.h"

#include <windows.h>
#include <shlobj.h>

#include <ctype.h>
#include <limits.h>
#include <stdbool.h>

#include "iconv.h"
#include "sys/statvfs.h"

/* Undo the redirections inside this file. */
#undef mkdir
#undef rename
#undef symlink
#undef readlink
#undef link
#undef realpath
#undef mkdtemp
#undef strndup
#undef memmem
#undef setenv
#undef unsetenv

/* Make every CRT stream and descriptor binary by default (POSIX semantics). */
__attribute__((constructor)) static void alicehub_win_init_binary_mode(void)
{
    _fmode = _O_BINARY;
}

/* ------------------------------------------------------------------------- */
/* UTF-8 <-> UTF-16 helpers                                                  */
/* ------------------------------------------------------------------------- */

static wchar_t *utf8_to_wide(const char *s)
{
    if (!s)
        return NULL;
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (n <= 0)
        return NULL;
    wchar_t *w = malloc((size_t)n * sizeof(wchar_t));
    if (!w)
        return NULL;
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) <= 0) {
        free(w);
        return NULL;
    }
    return w;
}

static bool wide_to_utf8_buf(const wchar_t *w, char *out, size_t cap)
{
    if (!w || !out || !cap)
        return false;
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)(cap > INT_MAX ? INT_MAX : cap), NULL, NULL);
    if (n <= 0) {
        out[0] = '\0';
        return false;
    }
    return true;
}

static void set_errno_from_win32(DWORD err)
{
    switch (err) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    case ERROR_INVALID_DRIVE:
    case ERROR_BAD_NETPATH:
    case ERROR_BAD_NET_NAME:
        errno = ENOENT;
        break;
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION:
    case ERROR_WRITE_PROTECT:
        errno = EACCES;
        break;
    case ERROR_ALREADY_EXISTS:
    case ERROR_FILE_EXISTS:
        errno = EEXIST;
        break;
    case ERROR_DIR_NOT_EMPTY:
        errno = ENOTEMPTY;
        break;
    case ERROR_NOT_SAME_DEVICE:
        errno = EXDEV;
        break;
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL:
        errno = ENOSPC;
        break;
    case ERROR_FILENAME_EXCED_RANGE:
        errno = ENAMETOOLONG;
        break;
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY:
        errno = ENOMEM;
        break;
    case ERROR_DIRECTORY:
        errno = ENOTDIR;
        break;
    default:
        errno = EIO;
        break;
    }
}

/* ------------------------------------------------------------------------- */
/* dirent                                                                    */
/* ------------------------------------------------------------------------- */

struct alicehub_win_dir {
    HANDLE handle;
    WIN32_FIND_DATAW data;
    wchar_t *pattern;
    bool first;
    bool done;
    struct alicehub_win_dirent entry;
};

static HANDLE start_find(struct alicehub_win_dir *d)
{
    return FindFirstFileExW(d->pattern, FindExInfoBasic, &d->data, FindExSearchNameMatch, NULL,
                            FIND_FIRST_EX_LARGE_FETCH);
}

alicehub_win_DIR *alicehub_win_opendir(const char *path)
{
    if (!path || !*path) {
        errno = ENOENT;
        return NULL;
    }
    size_t len = strlen(path);
    char *pat = malloc(len + 3);
    if (!pat) {
        errno = ENOMEM;
        return NULL;
    }
    memcpy(pat, path, len);
    if (path[len - 1] != '/' && path[len - 1] != '\\')
        pat[len++] = '/';
    pat[len++] = '*';
    pat[len] = '\0';
    wchar_t *wpat = utf8_to_wide(pat);
    free(pat);
    if (!wpat) {
        errno = EINVAL;
        return NULL;
    }
    struct alicehub_win_dir *d = calloc(1, sizeof(*d));
    if (!d) {
        free(wpat);
        errno = ENOMEM;
        return NULL;
    }
    d->pattern = wpat;
    d->handle = start_find(d);
    if (d->handle == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_NO_MORE_FILES) {
            d->done = true; /* empty directory (no "." entry, e.g. drive roots) */
        } else {
            free(d->pattern);
            free(d);
            set_errno_from_win32(err);
            return NULL;
        }
    }
    d->first = true;
    return d;
}

struct alicehub_win_dirent *alicehub_win_readdir(alicehub_win_DIR *d)
{
    if (!d)
        return NULL;
    for (;;) {
        if (d->done)
            return NULL;
        if (!d->first) {
            if (!FindNextFileW(d->handle, &d->data)) {
                DWORD err = GetLastError();
                d->done = true;
                if (err != ERROR_NO_MORE_FILES)
                    set_errno_from_win32(err);
                return NULL;
            }
        }
        d->first = false;
        if (!wide_to_utf8_buf(d->data.cFileName, d->entry.d_name, sizeof(d->entry.d_name)))
            continue;
        DWORD attr = d->data.dwFileAttributes;
        if ((attr & FILE_ATTRIBUTE_REPARSE_POINT) &&
            (d->data.dwReserved0 == IO_REPARSE_TAG_SYMLINK || d->data.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT))
            d->entry.d_type = (attr & FILE_ATTRIBUTE_DIRECTORY) ? DT_DIR : DT_REG;
        else if (attr & FILE_ATTRIBUTE_DIRECTORY)
            d->entry.d_type = DT_DIR;
        else if (attr & FILE_ATTRIBUTE_DEVICE)
            d->entry.d_type = DT_CHR;
        else
            d->entry.d_type = DT_REG;
        d->entry.d_ino = 0;
        d->entry.d_namlen = (unsigned short)strlen(d->entry.d_name);
        d->entry.d_reclen = sizeof(d->entry);
        return &d->entry;
    }
}

int alicehub_win_closedir(alicehub_win_DIR *d)
{
    if (!d) {
        errno = EBADF;
        return -1;
    }
    if (d->handle && d->handle != INVALID_HANDLE_VALUE)
        FindClose(d->handle);
    free(d->pattern);
    free(d);
    return 0;
}

void alicehub_win_rewinddir(alicehub_win_DIR *d)
{
    if (!d)
        return;
    if (d->handle && d->handle != INVALID_HANDLE_VALUE)
        FindClose(d->handle);
    d->handle = start_find(d);
    d->done = d->handle == INVALID_HANDLE_VALUE;
    d->first = true;
}

/* ------------------------------------------------------------------------- */
/* File system                                                               */
/* ------------------------------------------------------------------------- */

int alicehub_win_mkdir(const char *path)
{
    wchar_t *w = utf8_to_wide(path);
    if (!w) {
        errno = EINVAL;
        return -1;
    }
    BOOL ok = CreateDirectoryW(w, NULL);
    DWORD err = ok ? 0 : GetLastError();
    free(w);
    if (ok)
        return 0;
    set_errno_from_win32(err);
    return -1;
}

int alicehub_win_rename(const char *from, const char *to)
{
    wchar_t *wf = utf8_to_wide(from);
    wchar_t *wt = utf8_to_wide(to);
    if (!wf || !wt) {
        free(wf);
        free(wt);
        errno = EINVAL;
        return -1;
    }
    DWORD attr = GetFileAttributesW(wf);
    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY))
        flags |= MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED;
    BOOL ok = MoveFileExW(wf, wt, flags);
    DWORD err = ok ? 0 : GetLastError();
    if (!ok && attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) &&
        (err == ERROR_ALREADY_EXISTS || err == ERROR_ACCESS_DENIED)) {
        /* POSIX allows renaming a directory over an empty directory. */
        if (RemoveDirectoryW(wt)) {
            ok = MoveFileExW(wf, wt, MOVEFILE_WRITE_THROUGH);
            err = ok ? 0 : GetLastError();
        }
    }
    free(wf);
    free(wt);
    if (ok)
        return 0;
    set_errno_from_win32(err);
    return -1;
}

int alicehub_win_symlink(const char *target, const char *linkpath)
{
    (void)target;
    (void)linkpath;
    errno = ENOSYS;
    return -1;
}

ssize_t alicehub_win_readlink(const char *path, char *buf, size_t size)
{
    (void)path;
    (void)buf;
    (void)size;
    errno = EINVAL;
    return -1;
}

int alicehub_win_link(const char *from, const char *to)
{
    wchar_t *wf = utf8_to_wide(from);
    wchar_t *wt = utf8_to_wide(to);
    BOOL ok = wf && wt && CreateHardLinkW(wt, wf, NULL);
    DWORD err = ok ? 0 : GetLastError();
    free(wf);
    free(wt);
    if (ok)
        return 0;
    set_errno_from_win32(err);
    return -1;
}

char *alicehub_win_realpath(const char *path, char *resolved)
{
    wchar_t *w = utf8_to_wide(path);
    if (!w) {
        errno = EINVAL;
        return NULL;
    }
    wchar_t full[32768];
    DWORD n = GetFullPathNameW(w, (DWORD)(sizeof(full) / sizeof(*full)), full, NULL);
    free(w);
    if (n == 0 || n >= sizeof(full) / sizeof(*full)) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    if (GetFileAttributesW(full) == INVALID_FILE_ATTRIBUTES) {
        set_errno_from_win32(GetLastError());
        return NULL;
    }
    char tmp[PATH_MAX];
    if (!wide_to_utf8_buf(full, tmp, sizeof(tmp))) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    for (char *p = tmp; *p; ++p) {
        if (*p == '\\')
            *p = '/';
    }
    size_t len = strlen(tmp);
    while (len > 3 && tmp[len - 1] == '/')
        tmp[--len] = '\0';
    if (!resolved) {
        resolved = malloc(len + 1);
        if (!resolved) {
            errno = ENOMEM;
            return NULL;
        }
    }
    memcpy(resolved, tmp, len + 1);
    return resolved;
}

char *alicehub_win_mkdtemp(char *tmpl)
{
    size_t len = tmpl ? strlen(tmpl) : 0;
    if (len < 6 || strcmp(tmpl + len - 6, "XXXXXX") != 0) {
        errno = EINVAL;
        return NULL;
    }
    static const char chars[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    for (int attempt = 0; attempt < 100; ++attempt) {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        unsigned long long seed = (unsigned long long)t.QuadPart ^ ((unsigned long long)GetCurrentProcessId() << 20) ^
                                  (unsigned long long)attempt * 7919u;
        for (int i = 0; i < 6; ++i) {
            tmpl[len - 6 + i] = chars[seed % (sizeof(chars) - 1)];
            seed = seed / (sizeof(chars) - 1) + (seed * 2654435761u);
        }
        if (alicehub_win_mkdir(tmpl) == 0)
            return tmpl;
        if (errno != EEXIST)
            return NULL;
    }
    errno = EEXIST;
    return NULL;
}

int statvfs(const char *path, struct statvfs *buf)
{
    if (!path || !buf) {
        errno = EINVAL;
        return -1;
    }
    wchar_t *w = utf8_to_wide(path);
    if (!w) {
        errno = EINVAL;
        return -1;
    }
    ULARGE_INTEGER avail, total, freeb;
    BOOL ok = GetDiskFreeSpaceExW(w, &avail, &total, &freeb);
    DWORD err = ok ? 0 : GetLastError();
    free(w);
    if (!ok) {
        set_errno_from_win32(err);
        return -1;
    }
    memset(buf, 0, sizeof(*buf));
    buf->f_bsize = 4096;
    buf->f_frsize = 4096;
    buf->f_blocks = total.QuadPart / 4096u;
    buf->f_bfree = freeb.QuadPart / 4096u;
    buf->f_bavail = avail.QuadPart / 4096u;
    buf->f_namemax = 255;
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Strings / environment                                                     */
/* ------------------------------------------------------------------------- */

char *alicehub_win_strndup(const char *s, size_t n)
{
    size_t len = strnlen(s, n);
    char *out = malloc(len + 1);
    if (!out)
        return NULL;
    memcpy(out, s, len);
    out[len] = '\0';
    return out;
}

void *alicehub_win_memmem(const void *hay, size_t hay_len, const void *needle, size_t needle_len)
{
    if (!needle_len)
        return (void *)hay;
    if (hay_len < needle_len)
        return NULL;
    const unsigned char *h = hay;
    const unsigned char *n = needle;
    for (size_t i = 0; i + needle_len <= hay_len; ++i) {
        if (h[i] == n[0] && !memcmp(h + i, n, needle_len))
            return (void *)(h + i);
    }
    return NULL;
}

int alicehub_win_setenv(const char *name, const char *value, int overwrite)
{
    if (!name || !*name || strchr(name, '=')) {
        errno = EINVAL;
        return -1;
    }
    if (!overwrite && getenv(name))
        return 0;
    return _putenv_s(name, value ? value : "") == 0 ? 0 : -1;
}

int alicehub_win_unsetenv(const char *name)
{
    if (!name || !*name || strchr(name, '=')) {
        errno = EINVAL;
        return -1;
    }
    return _putenv_s(name, "") == 0 ? 0 : -1;
}

/* ------------------------------------------------------------------------- */
/* iconv (code page based)                                                   */
/* ------------------------------------------------------------------------- */

typedef struct {
    UINT from_cp;
    UINT to_cp;
} WinIconv;

static UINT codepage_for(const char *name)
{
    if (!name)
        return 0;
    char buf[32];
    size_t i = 0;
    for (; name[i] && i + 1 < sizeof(buf); ++i)
        buf[i] = (char)toupper((unsigned char)name[i]);
    buf[i] = '\0';
    char *suffix = strstr(buf, "//");
    if (suffix)
        *suffix = '\0';
    if (!strcmp(buf, "UTF-8") || !strcmp(buf, "UTF8"))
        return CP_UTF8;
    if (!strcmp(buf, "CP932") || !strcmp(buf, "SHIFT_JIS") || !strcmp(buf, "SHIFT-JIS") ||
        !strcmp(buf, "SJIS") || !strcmp(buf, "MS932") || !strcmp(buf, "WINDOWS-31J"))
        return 932;
    if (!strcmp(buf, "GBK") || !strcmp(buf, "CP936") || !strcmp(buf, "GB2312") || !strcmp(buf, "MS936"))
        return 936;
    if (!strcmp(buf, "GB18030"))
        return 54936;
    if (!strcmp(buf, "BIG5") || !strcmp(buf, "CP950"))
        return 950;
    if (!strcmp(buf, "CP949") || !strcmp(buf, "EUC-KR") || !strcmp(buf, "UHC"))
        return 949;
    if (!strcmp(buf, "EUC-JP"))
        return 20932;
    if (!strcmp(buf, "CP1252") || !strcmp(buf, "WINDOWS-1252") || !strcmp(buf, "ISO-8859-1") ||
        !strcmp(buf, "LATIN1"))
        return 1252;
    return 0;
}

iconv_t iconv_open(const char *tocode, const char *fromcode)
{
    UINT to = codepage_for(tocode);
    UINT from = codepage_for(fromcode);
    if (!to || !from || !IsValidCodePage(to) || !IsValidCodePage(from)) {
        errno = EINVAL;
        return (iconv_t)-1;
    }
    WinIconv *cd = malloc(sizeof(*cd));
    if (!cd) {
        errno = ENOMEM;
        return (iconv_t)-1;
    }
    cd->from_cp = from;
    cd->to_cp = to;
    return cd;
}

int iconv_close(iconv_t cd)
{
    if (cd == (iconv_t)-1 || !cd) {
        errno = EBADF;
        return -1;
    }
    free(cd);
    return 0;
}

/* Converts the whole input in one go (callers pass complete strings). */
size_t iconv(iconv_t handle, char **inbuf, size_t *inbytesleft, char **outbuf, size_t *outbytesleft)
{
    WinIconv *cd = handle;
    if (!cd || handle == (iconv_t)-1) {
        errno = EBADF;
        return (size_t)-1;
    }
    if (!inbuf || !*inbuf || !inbytesleft || !*inbytesleft)
        return 0;
    if (!outbuf || !*outbuf || !outbytesleft) {
        errno = E2BIG;
        return (size_t)-1;
    }
    if (*inbytesleft > INT_MAX) {
        errno = E2BIG;
        return (size_t)-1;
    }
    int in_len = (int)*inbytesleft;
    int wlen = MultiByteToWideChar(cd->from_cp, MB_ERR_INVALID_CHARS, *inbuf, in_len, NULL, 0);
    if (wlen <= 0) {
        errno = EILSEQ;
        return (size_t)-1;
    }
    wchar_t *w = malloc((size_t)wlen * sizeof(wchar_t));
    if (!w) {
        errno = ENOMEM;
        return (size_t)-1;
    }
    MultiByteToWideChar(cd->from_cp, MB_ERR_INVALID_CHARS, *inbuf, in_len, w, wlen);
    BOOL used_default = FALSE;
    BOOL *used_ptr = (cd->to_cp == CP_UTF8 || cd->to_cp == 54936) ? NULL : &used_default;
    DWORD flags = (cd->to_cp == CP_UTF8 || cd->to_cp == 54936) ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS;
    int olen = WideCharToMultiByte(cd->to_cp, flags, w, wlen, NULL, 0, NULL, used_ptr);
    if (olen <= 0 || used_default) {
        free(w);
        errno = EILSEQ;
        return (size_t)-1;
    }
    if ((size_t)olen > *outbytesleft) {
        free(w);
        errno = E2BIG;
        return (size_t)-1;
    }
    WideCharToMultiByte(cd->to_cp, flags, w, wlen, *outbuf, olen, NULL, used_ptr);
    free(w);
    *inbuf += *inbytesleft;
    *inbytesleft = 0;
    *outbuf += olen;
    *outbytesleft -= (size_t)olen;
    return 0;
}

void alicehub_startup_mark(const char *what)
{
    FILETIME created, exited, kernel, user, now;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        return;
    GetSystemTimePreciseAsFileTime(&now);
    ULARGE_INTEGER a = {.LowPart = created.dwLowDateTime, .HighPart = created.dwHighDateTime};
    ULARGE_INTEGER b = {.LowPart = now.dwLowDateTime, .HighPart = now.dwHighDateTime};
    unsigned long long ms = b.QuadPart > a.QuadPart ? (b.QuadPart - a.QuadPart) / 10000u : 0;
    printf("Startup: %s after %llu ms\n", what, ms);
    fflush(stdout);
}
