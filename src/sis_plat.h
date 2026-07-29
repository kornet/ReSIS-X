/*
 * sis_plat.h - thin Win32 / POSIX wrappers for wide paths and directories
 */
#ifndef SIS_PLAT_H
#define SIS_PLAT_H

#include <stdio.h>
#include <stddef.h>
#include <wchar.h>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  define SIS_PATH_MAX MAX_PATH
#  define sis_snwprintf _snwprintf
#else
#  include <limits.h>
#  ifndef PATH_MAX
#    define PATH_MAX 4096
#  endif
#  define SIS_PATH_MAX PATH_MAX
#  define sis_snwprintf swprintf
#endif

/* ASCII-only case-insensitive compare (enough for .sis / .bmp). */
int sis_wcsicmp(const wchar_t *a, const wchar_t *b);

FILE *sis_wfopen(const wchar_t *path, const wchar_t *mode);

/* Join dir + name with the platform path separator. */
void sis_path_join(wchar_t *out, size_t out_chars,
                   const wchar_t *dir, const wchar_t *name);

/*
 * Call cb for each entry in dir (skips "." / "..").
 * cb returns 0 to continue, non-zero to stop early.
 * Returns 0 on success (including empty/missing dir), -1 on hard error.
 */
typedef int (*sis_dir_cb)(const wchar_t *full_path, const wchar_t *name,
                          int is_dir, void *userdata);
int sis_dir_foreach(const wchar_t *dir, sis_dir_cb cb, void *userdata);

/* Convert UTF-8 argv strings to wchar (POSIX CLI). No-op alloc on Win32. */
int sis_utf8_to_wchar(const char *src, wchar_t *dst, size_t dst_chars);

#endif /* SIS_PLAT_H */
