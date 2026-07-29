/*
 * resis-convert.c - batch convert .sis → transparent .gif
 *
 * Tiny CLI wrapper around the sis library. Walks a directory tree looking
 * for .sis files and writes a sibling .gif next to each one.
 */
#include "sis.h"
#include "sis_plat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* Replace a trailing ".sis" with ".gif", otherwise just append ".gif". */
static void make_gif_path(const wchar_t *sis_path, wchar_t *out, size_t out_chars)
{
    wchar_t *ext;

    wcsncpy(out, sis_path, out_chars - 1);
    out[out_chars - 1] = L'\0';

    ext = wcsrchr(out, L'.');
    if (ext && sis_wcsicmp(ext, L".sis") == 0) {
        wcscpy(ext, L".gif");
        return;
    }

    if (wcslen(out) + 4 < out_chars)
        wcscat(out, L".gif");
}

static void decode_file(const wchar_t *sis_path)
{
    SisImage img;
    char err[256];
    wchar_t out_path[SIS_PATH_MAX];

    if (sis_load(sis_path, &img, err, (int)sizeof(err)) != 0) {
        printf("  [FAIL] %ls: %s\n", sis_path, err);
        return;
    }

    make_gif_path(sis_path, out_path, SIS_PATH_MAX);
    if (sis_save_gif(out_path, &img, -1) != 0) {
        printf("  [FAIL] could not write GIF: %ls\n", out_path);
        sis_free(&img);
        return;
    }

    printf("OK: %ls -> %ls (%d frame%s)\n",
           sis_path, out_path, img.frame_count,
           img.frame_count == 1 ? "" : "s");
    sis_free(&img);
}

static int process_entry(const wchar_t *full_path, const wchar_t *name,
                         int is_dir, void *userdata);

/* Recurse into subdirs; convert every .sis we find along the way. */
static void process_dir(const wchar_t *dir_path)
{
    (void)sis_dir_foreach(dir_path, process_entry, NULL);
}

static int process_entry(const wchar_t *full_path, const wchar_t *name,
                         int is_dir, void *userdata)
{
    const wchar_t *ext;

    (void)userdata;

    if (is_dir) {
        process_dir(full_path);
        return 0;
    }

    ext = wcsrchr(name, L'.');
    if (ext && sis_wcsicmp(ext, L".sis") == 0)
        decode_file(full_path);
    return 0;
}

#ifdef _WIN32
int wmain(int argc, wchar_t **argv)
#else
int main(int argc, char **argv)
#endif
{
#ifndef _WIN32
    wchar_t warg2[SIS_PATH_MAX];
#endif

#ifdef _WIN32
    /* Keep Korean filenames readable in the console when the code page allows. */
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    printf("=====================================================\n");
    printf(" KTF Multipack / Korean feature-phone .sis decoder\n");
    printf("=====================================================\n");

#ifdef _WIN32
    if (argc >= 3 && wcscmp(argv[1], L"--file") == 0) {
        decode_file(argv[2]);
    } else if (argc >= 3 && wcscmp(argv[1], L"--dir") == 0) {
        process_dir(argv[2]);
    } else {
        printf("Usage:\n");
        printf("  %ls --file <file.sis>\n", argv[0]);
        printf("  %ls --dir  <directory>\n", argv[0]);
        printf("\nWith no arguments, converts resources/ in place.\n");
        process_dir(L"resources");
    }
#else
    if (argc >= 3 && strcmp(argv[1], "--file") == 0) {
        sis_utf8_to_wchar(argv[2], warg2, SIS_PATH_MAX);
        decode_file(warg2);
    } else if (argc >= 3 && strcmp(argv[1], "--dir") == 0) {
        sis_utf8_to_wchar(argv[2], warg2, SIS_PATH_MAX);
        process_dir(warg2);
    } else {
        printf("Usage:\n");
        printf("  %s --file <file.sis>\n", argv[0]);
        printf("  %s --dir  <directory>\n", argv[0]);
        printf("\nWith no arguments, converts resources/ in place.\n");
        process_dir(L"resources");
    }
#endif

    return 0;
}
