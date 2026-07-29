/*
 * sis_plat.c - Win32 / POSIX path and directory helpers
 */
#include "sis_plat.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#else
#  include <dirent.h>
#  include <sys/stat.h>
#  include <errno.h>
#endif

int sis_wcsicmp(const wchar_t *a, const wchar_t *b)
{
    while (*a && *b) {
        wchar_t ca = *a++;
        wchar_t cb = *b++;
        if (ca >= L'A' && ca <= L'Z')
            ca = (wchar_t)(ca + (L'a' - L'A'));
        if (cb >= L'A' && cb <= L'Z')
            cb = (wchar_t)(cb + (L'a' - L'A'));
        if (ca != cb)
            return (ca < cb) ? -1 : 1;
    }
    if (*a)
        return 1;
    if (*b)
        return -1;
    return 0;
}

int sis_utf8_to_wchar(const char *src, wchar_t *dst, size_t dst_chars)
{
    size_t di = 0;
    const unsigned char *s = (const unsigned char *)src;

    if (!dst || dst_chars == 0)
        return -1;
    if (!src) {
        dst[0] = L'\0';
        return -1;
    }

    while (*s && di + 1 < dst_chars) {
        unsigned int cp;
        if (s[0] < 0x80) {
            cp = s[0];
            s += 1;
        } else if ((s[0] & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
            cp = ((s[0] & 0x1Fu) << 6) | (s[1] & 0x3Fu);
            s += 2;
        } else if ((s[0] & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 &&
                   (s[2] & 0xC0) == 0x80) {
            cp = ((s[0] & 0x0Fu) << 12) | ((s[1] & 0x3Fu) << 6) | (s[2] & 0x3Fu);
            s += 3;
        } else if ((s[0] & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 &&
                   (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
            cp = ((s[0] & 0x07u) << 18) | ((s[1] & 0x3Fu) << 12) |
                 ((s[2] & 0x3Fu) << 6) | (s[3] & 0x3Fu);
            s += 4;
            if (cp > 0x10FFFF)
                cp = 0xFFFD;
#if WCHAR_MAX <= 0xFFFF
            /* UTF-16 wchar_t: emit replacement for supplementary planes. */
            if (cp > 0xFFFF)
                cp = 0xFFFD;
#endif
        } else {
            cp = 0xFFFD;
            s += 1;
        }
        dst[di++] = (wchar_t)cp;
    }
    dst[di] = L'\0';
    return (*s && di + 1 >= dst_chars) ? -1 : 0;
}

#ifndef _WIN32
static int wchar_to_utf8(const wchar_t *src, char *dst, size_t dst_bytes)
{
    size_t di = 0;

    if (!dst || dst_bytes == 0)
        return -1;
    if (!src) {
        dst[0] = '\0';
        return -1;
    }

    while (*src) {
        unsigned int cp = (unsigned int)*src++;
        char tmp[4];
        int n;

        if (cp < 0x80) {
            tmp[0] = (char)cp;
            n = 1;
        } else if (cp < 0x800) {
            tmp[0] = (char)(0xC0 | (cp >> 6));
            tmp[1] = (char)(0x80 | (cp & 0x3F));
            n = 2;
        } else if (cp < 0x10000) {
            tmp[0] = (char)(0xE0 | (cp >> 12));
            tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            tmp[2] = (char)(0x80 | (cp & 0x3F));
            n = 3;
        } else {
            if (cp > 0x10FFFF)
                cp = 0xFFFD;
            tmp[0] = (char)(0xF0 | (cp >> 18));
            tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
            tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
            tmp[3] = (char)(0x80 | (cp & 0x3F));
            n = 4;
        }

        if (di + (size_t)n + 1 > dst_bytes)
            return -1;
        memcpy(dst + di, tmp, (size_t)n);
        di += (size_t)n;
    }
    dst[di] = '\0';
    return 0;
}
#endif

FILE *sis_wfopen(const wchar_t *path, const wchar_t *mode)
{
#ifdef _WIN32
    return _wfopen(path, mode);
#else
    char path_u8[SIS_PATH_MAX * 4];
    char mode_u8[16];
    if (wchar_to_utf8(path, path_u8, sizeof(path_u8)) != 0)
        return NULL;
    if (wchar_to_utf8(mode, mode_u8, sizeof(mode_u8)) != 0)
        return NULL;
    return fopen(path_u8, mode_u8);
#endif
}

void sis_path_join(wchar_t *out, size_t out_chars,
                   const wchar_t *dir, const wchar_t *name)
{
    size_t dlen;

    if (!out || out_chars == 0)
        return;
    out[0] = L'\0';
    if (!dir || !name)
        return;

    dlen = wcslen(dir);
    if (dlen > 0 && (dir[dlen - 1] == L'\\' || dir[dlen - 1] == L'/'))
        sis_snwprintf(out, out_chars, L"%s%s", dir, name);
    else {
#ifdef _WIN32
        sis_snwprintf(out, out_chars, L"%s\\%s", dir, name);
#else
        sis_snwprintf(out, out_chars, L"%s/%s", dir, name);
#endif
    }
    out[out_chars - 1] = L'\0';
}

#ifdef _WIN32

int sis_dir_foreach(const wchar_t *dir, sis_dir_cb cb, void *userdata)
{
    wchar_t search[SIS_PATH_MAX];
    WIN32_FIND_DATAW fd;
    HANDLE find;

    sis_path_join(search, SIS_PATH_MAX, dir, L"*");
    find = FindFirstFileW(search, &fd);
    if (find == INVALID_HANDLE_VALUE)
        return 0;

    do {
        wchar_t full[SIS_PATH_MAX];
        int is_dir;
        int stop;

        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
            continue;

        sis_path_join(full, SIS_PATH_MAX, dir, fd.cFileName);
        is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        stop = cb(full, fd.cFileName, is_dir, userdata);
        if (stop) {
            FindClose(find);
            return 0;
        }
    } while (FindNextFileW(find, &fd));

    FindClose(find);
    return 0;
}

#else /* POSIX */

int sis_dir_foreach(const wchar_t *dir, sis_dir_cb cb, void *userdata)
{
    char dir_u8[SIS_PATH_MAX * 4];
    DIR *d;
    struct dirent *ent;

    if (wchar_to_utf8(dir, dir_u8, sizeof(dir_u8)) != 0)
        return -1;

    d = opendir(dir_u8);
    if (!d)
        return (errno == ENOENT) ? 0 : -1;

    while ((ent = readdir(d)) != NULL) {
        wchar_t name_w[SIS_PATH_MAX];
        wchar_t full[SIS_PATH_MAX];
        char full_u8[SIS_PATH_MAX * 4];
        struct stat st;
        int is_dir;
        int stop;

        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        if (sis_utf8_to_wchar(ent->d_name, name_w, SIS_PATH_MAX) != 0)
            continue;

        sis_path_join(full, SIS_PATH_MAX, dir, name_w);
        if (wchar_to_utf8(full, full_u8, sizeof(full_u8)) != 0)
            continue;

        if (stat(full_u8, &st) != 0)
            continue;
        is_dir = S_ISDIR(st.st_mode);

        stop = cb(full, name_w, is_dir, userdata);
        if (stop) {
            closedir(d);
            return 0;
        }
    }

    closedir(d);
    return 0;
}

#endif /* _WIN32 */
