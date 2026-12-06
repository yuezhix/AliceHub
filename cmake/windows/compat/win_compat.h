/*
 * POSIX compatibility layer for the AliceHub Windows (MinGW-w64) build.
 *
 * This header is force-included (-include) into the AliceHub Hub and the
 * bundled engines when building for Windows. It pulls in the CRT headers
 * first and then maps the handful of POSIX APIs the desktop (Linux) code
 * paths use onto Win32 equivalents. Paths are UTF-8 throughout: the
 * executables carry an activeCodePage=UTF-8 manifest, and the helpers
 * below use the wide-character Win32 API so they work even without it.
 */
#ifndef ALICEHUB_WIN_COMPAT_H
#define ALICEHUB_WIN_COMPAT_H

#ifdef _WIN32

#ifndef _POSIX_THREAD_SAFE_FUNCTIONS
#define _POSIX_THREAD_SAFE_FUNCTIONS 200809L
#endif

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <time.h>
#include <io.h>
#include <direct.h>
#include <fcntl.h>
#include <process.h>
#include <sys/types.h>
#include <sys/stat.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- dirent with d_type and UTF-8 names (FindFirstFileW based) ----
 * MinGW's <dirent.h> has no d_type and uses the ANSI code page. Keep its
 * wide-character API (_WDIR, used by libsys4) and redirect the narrow one. */
#include <dirent.h>

#ifndef DT_UNKNOWN
#define DT_UNKNOWN 0
#define DT_FIFO 1
#define DT_CHR 2
#define DT_DIR 4
#define DT_BLK 6
#define DT_REG 8
#define DT_LNK 10
#define DT_SOCK 12
#endif

struct alicehub_win_dirent {
    long d_ino;
    unsigned short d_reclen;
    unsigned short d_namlen;
    unsigned char d_type;
    char d_name[260 * 4 + 1];
};
typedef struct alicehub_win_dir alicehub_win_DIR;

alicehub_win_DIR *alicehub_win_opendir(const char *path);
struct alicehub_win_dirent *alicehub_win_readdir(alicehub_win_DIR *dir);
int alicehub_win_closedir(alicehub_win_DIR *dir);
void alicehub_win_rewinddir(alicehub_win_DIR *dir);
#define dirent alicehub_win_dirent
#define DIR alicehub_win_DIR
#define opendir alicehub_win_opendir
#define readdir alicehub_win_readdir
#define closedir alicehub_win_closedir
#define rewinddir alicehub_win_rewinddir

/* ---- File system ---- */
int alicehub_win_mkdir(const char *path);
int alicehub_win_rename(const char *from, const char *to);
#ifndef __cplusplus
/* POSIX mkdir(path, mode) and rename() that replaces an existing file. */
#define mkdir(path, ...) alicehub_win_mkdir(path)
#define rename(from, to) alicehub_win_rename((from), (to))
#endif

#ifndef S_ISLNK
#define S_ISLNK(m) 0
#endif
#ifndef S_IFLNK
#define S_IFLNK 0
#endif
#ifndef lstat
#define lstat stat
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC _O_NOINHERIT
#endif
#ifndef O_DIRECTORY
#define O_DIRECTORY 0
#endif
#ifndef O_SYNC
#define O_SYNC 0
#endif

static inline int alicehub_win_fsync(int fd) { return _commit(fd); }
#define fsync(fd) alicehub_win_fsync(fd)
#define fdatasync(fd) alicehub_win_fsync(fd)

int alicehub_win_symlink(const char *target, const char *linkpath);
#define symlink(target, linkpath) alicehub_win_symlink((target), (linkpath))
ssize_t alicehub_win_readlink(const char *path, char *buf, size_t size);
#define readlink(path, buf, size) alicehub_win_readlink((path), (buf), (size))
int alicehub_win_link(const char *from, const char *to);
#define link(from, to) alicehub_win_link((from), (to))

char *alicehub_win_realpath(const char *path, char *resolved);
#define realpath(path, resolved) alicehub_win_realpath((path), (resolved))
char *alicehub_win_mkdtemp(char *tmpl);
#define mkdtemp(tmpl) alicehub_win_mkdtemp(tmpl)

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* ---- Process / user ---- */
typedef int alicehub_uid_t;
#define uid_t alicehub_uid_t
static inline uid_t alicehub_win_getuid(void) { return 0; }
#define getuid() alicehub_win_getuid()
#define geteuid() alicehub_win_getuid()

/* ---- Strings / environment / time ---- */
#ifndef __cplusplus
char *alicehub_win_strndup(const char *s, size_t n);
#define strndup(s, n) alicehub_win_strndup((s), (n))
#endif
void *alicehub_win_memmem(const void *hay, size_t hay_len, const void *needle, size_t needle_len);
#define memmem(h, hl, n, nl) alicehub_win_memmem((h), (hl), (n), (nl))
int alicehub_win_setenv(const char *name, const char *value, int overwrite);
int alicehub_win_unsetenv(const char *name);
#define setenv(n, v, o) alicehub_win_setenv((n), (v), (o))
#define unsetenv(n) alicehub_win_unsetenv(n)
#define timegm(tm) _mkgmtime(tm)
/* Logs "Startup: <what> after N ms" (time since the process was created) to
 * stdout, which the Hub keeps in AliceHub-data/logs/<engine>-last.log. */
void alicehub_startup_mark(const char *what);

#ifdef __cplusplus
}
#endif

#endif /* _WIN32 */
#endif /* ALICEHUB_WIN_COMPAT_H */
