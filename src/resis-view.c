/*
 * resis-view.c - Win32 viewer for Brew/KTF .sis images
 *
 * Minimal UI: open a file, step through frames, optionally dump a GIF.
 * Indexed pixels are expanded to 32-bit BGRX for StretchDIBits; the
 * transparent index is painted with the window background color.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "sis.h"

#define IDC_BTN_OPEN   1001
#define IDC_BTN_SAVE   1002
#define IDC_BTN_PLAY   1003
#define IDC_BTN_PREV   1004
#define IDC_BTN_NEXT   1005
#define IDC_LBL_STATUS 1006

/* Dark navy-ish backdrop — also used as the "transparent" fill. */
#define BG_R 37
#define BG_G 37
#define BG_B 56

static HWND g_btn_open, g_btn_save, g_btn_play, g_btn_prev, g_btn_next, g_lbl_status;
static SisImage g_img;
static int g_have_image;
static int g_frame;
static int g_playing;
static wchar_t g_path[MAX_PATH];

static void clear_image(void)
{
    if (g_have_image) {
        sis_free(&g_img);
        g_have_image = 0;
    }
    g_frame = 0;
    g_playing = 0;
    g_path[0] = L'\0';
}

/*
 * Expand 8-bit indexed pixels into top-down 32-bit BGRX. Transparent
 * entries get the window background so they blend into the chrome.
 */
static void pixels_to_bgrx(const unsigned char *src, int w, int h,
                           const unsigned char *pal, int trans,
                           unsigned int *dst)
{
    unsigned int bg = (BG_B) | (BG_G << 8) | (BG_R << 16);
    int i;

    for (i = 0; i < w * h; i++) {
        int idx = src[i];
        if (idx == trans) {
            dst[i] = bg;
        } else {
            unsigned char r = pal[idx * 3];
            unsigned char g = pal[idx * 3 + 1];
            unsigned char b = pal[idx * 3 + 2];
            dst[i] = b | (g << 8) | (r << 16);
        }
    }
}

static void load_sis(HWND hwnd, const wchar_t *path)
{
    char err[256];
    wchar_t status[512];
    const wchar_t *name;

    KillTimer(hwnd, 1);
    clear_image();

    if (sis_load(path, &g_img, err, (int)sizeof(err)) != 0) {
        /* Library errors are plain ASCII. */
        MultiByteToWideChar(CP_UTF8, 0, err, -1, status, 512);
        SetWindowTextW(g_lbl_status, status);
        return;
    }

    g_have_image = 1;
    g_frame = 0;
    wcsncpy(g_path, path, MAX_PATH - 1);
    g_path[MAX_PATH - 1] = L'\0';

    name = wcsrchr(path, L'\\');
    if (!name)
        name = wcsrchr(path, L'/');
    name = name ? name + 1 : path;

    _snwprintf(status, 512,
               L"File: %s | Size: %dx%d | Frames: %d",
               name,
               g_img.frames[0].width, g_img.frames[0].height,
               g_img.frame_count);
    status[511] = L'\0';
    SetWindowTextW(g_lbl_status, status);

    EnableWindow(g_btn_play, g_img.frame_count > 1);
    EnableWindow(g_btn_prev, g_img.frame_count > 1);
    EnableWindow(g_btn_next, g_img.frame_count > 1);
    SetWindowTextW(g_btn_play, L"Play");

    InvalidateRect(hwnd, NULL, TRUE);
}

static void open_dialog(HWND hwnd)
{
    OPENFILENAMEW ofn;
    wchar_t file[MAX_PATH] = {0};

    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = L"SAF/SIS files (*.sis)\0*.sis\0All files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;

    if (GetOpenFileNameW(&ofn))
        load_sis(hwnd, file);
}

static void save_dialog(HWND hwnd)
{
    OPENFILENAMEW ofn;
    wchar_t file[MAX_PATH] = {0};
    wchar_t *slash;
    wchar_t *ext;
    wchar_t *name;

    if (!g_have_image)
        return;

    /* Suggest "<basename>.gif" based on whatever we currently have open. */
    wcsncpy(file, g_path, MAX_PATH - 1);
    file[MAX_PATH - 1] = L'\0';
    ext = wcsrchr(file, L'.');
    if (ext)
        *ext = L'\0';

    slash = wcsrchr(file, L'\\');
    if (!slash)
        slash = wcsrchr(file, L'/');
    name = slash ? slash + 1 : file;

    {
        wchar_t tmp[MAX_PATH];
        _snwprintf(tmp, MAX_PATH, L"%s.gif", name);
        tmp[MAX_PATH - 1] = L'\0';
        wcsncpy(file, tmp, MAX_PATH - 1);
        file[MAX_PATH - 1] = L'\0';
    }

    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = L"GIF images (*.gif)\0*.gif\0All files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrDefExt = L"gif";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn))
        return;

    if (sis_save_gif(file, &g_img, -1) == 0)
        MessageBoxW(hwnd, L"Saved successfully.", L"Success", MB_OK | MB_ICONINFORMATION);
    else
        MessageBoxW(hwnd, L"Save failed.", L"Error", MB_OK | MB_ICONERROR);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_CREATE:
        g_btn_open = CreateWindowW(L"BUTTON", L"Open",
            WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
            20, 20, 80, 30, hwnd, (HMENU)IDC_BTN_OPEN, NULL, NULL);
        g_btn_save = CreateWindowW(L"BUTTON", L"Save (.gif)",
            WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
            110, 20, 120, 30, hwnd, (HMENU)IDC_BTN_SAVE, NULL, NULL);
        g_btn_play = CreateWindowW(L"BUTTON", L"Play",
            WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
            240, 20, 70, 30, hwnd, (HMENU)IDC_BTN_PLAY, NULL, NULL);
        g_btn_prev = CreateWindowW(L"BUTTON", L"<<",
            WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
            320, 20, 40, 30, hwnd, (HMENU)IDC_BTN_PREV, NULL, NULL);
        g_btn_next = CreateWindowW(L"BUTTON", L">>",
            WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
            370, 20, 40, 30, hwnd, (HMENU)IDC_BTN_NEXT, NULL, NULL);
        g_lbl_status = CreateWindowW(L"STATIC", L"No file loaded",
            WS_VISIBLE | WS_CHILD | SS_LEFT,
            20, 60, 450, 20, hwnd, (HMENU)IDC_LBL_STATUS, NULL, NULL);

        EnableWindow(g_btn_play, FALSE);
        EnableWindow(g_btn_prev, FALSE);
        EnableWindow(g_btn_next, FALSE);
        break;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDC_BTN_OPEN:
            open_dialog(hwnd);
            break;
        case IDC_BTN_SAVE:
            save_dialog(hwnd);
            break;
        case IDC_BTN_PLAY:
            if (g_have_image && g_img.frame_count > 1) {
                g_playing = !g_playing;
                if (g_playing) {
                    SetTimer(hwnd, 1, 100, NULL); /* ~10 fps */
                    SetWindowTextW(g_btn_play, L"Stop");
                } else {
                    KillTimer(hwnd, 1);
                    SetWindowTextW(g_btn_play, L"Play");
                }
            }
            break;
        case IDC_BTN_PREV:
            if (g_have_image && g_img.frame_count > 1) {
                g_frame = (g_frame - 1 + g_img.frame_count) % g_img.frame_count;
                InvalidateRect(hwnd, NULL, TRUE);
            }
            break;
        case IDC_BTN_NEXT:
            if (g_have_image && g_img.frame_count > 1) {
                g_frame = (g_frame + 1) % g_img.frame_count;
                InvalidateRect(hwnd, NULL, TRUE);
            }
            break;
        }
        break;

    case WM_TIMER:
        if (g_have_image && g_playing && g_img.frame_count > 1) {
            g_frame = (g_frame + 1) % g_img.frame_count;
            InvalidateRect(hwnd, NULL, TRUE);
        }
        break;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        if (g_have_image && g_img.frames[g_frame].pixels) {
            int w = g_img.frames[g_frame].width;
            int h = g_img.frames[g_frame].height;
            unsigned int *buf = malloc((size_t)w * (size_t)h * sizeof(unsigned int));

            if (buf) {
                BITMAPINFO bmi;
                int scale = 1;

                pixels_to_bgrx(g_img.frames[g_frame].pixels, w, h,
                               g_img.palette, g_img.transparent_index, buf);

                ZeroMemory(&bmi, sizeof(bmi));
                bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bmi.bmiHeader.biWidth = w;
                bmi.bmiHeader.biHeight = -h; /* top-down DIB */
                bmi.bmiHeader.biPlanes = 1;
                bmi.bmiHeader.biBitCount = 32;
                bmi.bmiHeader.biCompression = BI_RGB;

                /* Feature-phone art is tiny; scale it up so it's actually visible. */
                if (w < 120)
                    scale = 3;
                else if (w < 240)
                    scale = 2;

                StretchDIBits(hdc, 20, 90, w * scale, h * scale,
                              0, 0, w, h,
                              buf, &bmi, DIB_RGB_COLORS, SRCCOPY);
                free(buf);
            }
        }
        EndPaint(hwnd, &ps);
        break;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wParam;
        static HBRUSH brush;

        SetTextColor(hdc, RGB(220, 220, 220));
        SetBkColor(hdc, RGB(BG_R, BG_G, BG_B));
        if (!brush)
            brush = CreateSolidBrush(RGB(BG_R, BG_G, BG_B));
        return (LRESULT)brush;
    }

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        clear_image();
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                    PWSTR lpCmdLine, int nCmdShow)
{
    WNDCLASSEXW wc;
    HWND hwnd;
    MSG msg;

    (void)hPrevInstance;

    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"SisViewerClass";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(BG_R, BG_G, BG_B));

    if (!RegisterClassExW(&wc)) {
        MessageBoxW(NULL, L"Failed to register window class.", L"Error",
                    MB_ICONEXCLAMATION | MB_OK);
        return 0;
    }

    hwnd = CreateWindowExW(
        WS_EX_CLIENTEDGE,
        L"SisViewerClass",
        L"Brew .sis Image Viewer",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 500, 400,
        NULL, NULL, hInstance, NULL);

    if (!hwnd) {
        MessageBoxW(NULL, L"Failed to create window.", L"Error",
                    MB_ICONEXCLAMATION | MB_OK);
        return 0;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    /* Optional path on the command line (quoted paths from Explorer are fine). */
    if (lpCmdLine && lpCmdLine[0]) {
        wchar_t path[MAX_PATH];
        size_t len;

        wcsncpy(path, lpCmdLine, MAX_PATH - 1);
        path[MAX_PATH - 1] = L'\0';
        len = wcslen(path);
        if (path[0] == L'"' && len >= 2) {
            if (path[len - 1] == L'"')
                path[len - 1] = L'\0';
            memmove(path, path + 1, (wcslen(path + 1) + 1) * sizeof(wchar_t));
        }
        load_sis(hwnd, path);
    }

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
