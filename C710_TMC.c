// === PART 1 OF 2: GNS V5.1 PROBE & DEBUG LOGGER ===
#include <windows.h>
#include <stdio.h>
#include <string.h>

#ifndef CLEARTYPE_QUALITY
#define CLEARTYPE_QUALITY 5
#endif

static HWND   g_hwnd = NULL;
static HANDLE g_com  = INVALID_HANDLE_VALUE;
static FILE  *g_log  = NULL;
static FILE  *g_bin  = NULL;
static DWORD  g_bytes_rx = 0;
static int    g_step = 0;
static DWORD  g_step_tick = 0;
static BOOL   g_done = FALSE;

static WCHAR g_ui_title[64]  = L"GNS V5.1 Hardware Probe";
static WCHAR g_ui_status[80] = L"Starting probe...";
static WCHAR g_ui_detail[160]= L"Writing \\Storage Card\\tmc_debug.txt";

static void log_line(const char *msg) {
    if (!g_log) return;
    fprintf(g_log, "[%lu ms] %s\r\n", GetTickCount(), msg);
    fflush(g_log);
}

static void log_bytes(const char *tag, const BYTE *buf, DWORD len) {
    DWORD i;
    if (!g_log || len == 0) return;
    fprintf(g_log, "[%lu ms] %s (%lu B): ", GetTickCount(), tag, len);
    for (i = 0; i < len && i < 64; i++) {
        fprintf(g_log, "%02X ", buf[i]);
    }
    fprintf(g_log, "| \"");
    for (i = 0; i < len && i < 64; i++) {
        char c = (buf[i] >= 0x20 && buf[i] <= 0x7E) ? (char)buf[i] : '.';
        fputc(c, g_log);
    }
    fprintf(g_log, "\"\r\n");
    fflush(g_log);
}

static void probe_set_baud(DWORD baud) {
    DCB dcb;
    COMMTIMEOUTS to;
    DWORD modem = 0;
    char msg[128];

    if (g_com == INVALID_HANDLE_VALUE) return;
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    GetCommState(g_com, &dcb);
    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    SetCommState(g_com, &dcb);

    memset(&to, 0, sizeof(to));
    to.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts(g_com, &to);

    EscapeCommFunction(g_com, SETDTR);
    EscapeCommFunction(g_com, SETRTS);
    GetCommModemStatus(g_com, &modem);

    sprintf(msg, "SET BAUD=%lu | ModemStatus=0x%08lX (CTS=%d DSR=%d RLSD=%d)",
            baud, modem,
            (modem & MS_CTS_ON) ? 1 : 0,
            (modem & MS_DSR_ON) ? 1 : 0,
            (modem & MS_RLSD_ON) ? 1 : 0);
    log_line(msg);
}

static void probe_send(const char *label, const BYTE *cmd, DWORD len) {
    DWORD wr = 0;
    if (g_com == INVALID_HANDLE_VALUE) return;
    WriteFile(g_com, cmd, len, &wr, NULL);
    log_bytes(label, cmd, len);
}

static void probe_read_all(const char *tag) {
    BYTE buf[256];
    DWORD rd = 0;
    if (g_com == INVALID_HANDLE_VALUE) return;
    while (ReadFile(g_com, buf, sizeof(buf), &rd, NULL) && rd > 0) {
        g_bytes_rx += rd;
        if (g_bin) {
            fwrite(buf, 1, rd, g_bin);
            fflush(g_bin);
        }
        log_bytes(tag, buf, rd);
    }
}
// === END PART 1 OF 2 ===


// === PART 2 OF 2: FLICKER-FREE UI & MAIN LOOP ===
static HFONT make_ce_font(int height, int weight) {
    LOGFONT lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = height;
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcscpy(lf.lfFaceName, L"Tahoma");
    return CreateFontIndirect(&lf);
}

static void draw_btn(HDC hdc, RECT *r, COLORREF bg, LPCWSTR txt, HFONT fnt) {
    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(110, 125, 150));
    HGDIOBJ oldB = SelectObject(hdc, br);
    HGDIOBJ oldP = SelectObject(hdc, pen);
    RoundRect(hdc, r->left, r->top, r->right, r->bottom, 6, 6);
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(br);
    DeleteObject(pen);
    SelectObject(hdc, fnt);
    SetTextColor(hdc, RGB(255, 255, 255));
    DrawText(hdc, txt, -1, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void poll_stream(void) {
    BYTE rx[256];
    DWORD rd = 0;
    if (g_com == INVALID_HANDLE_VALUE) return;
    if (ReadFile(g_com, rx, sizeof(rx), &rd, NULL) && rd > 0) {
        g_total_rx += rd;
        if (g_bin) {
            fwrite(rx, 1, rd, g_bin);
            fflush(g_bin);
        }
        /* Log first 2000 bytes in detail so tmc_probe.txt stays compact & readable */
        if (g_total_rx <= 2048) {
            log_hex_chunk("RX", rx, rd);
        }
        update_hex_banner(rx, rd);
        wsprintf(g_line2, L"COM%d @ %lu bps | Total RX: %lu B",
                 g_active_port, g_active_baud, g_total_rx);
        InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        SetTimer(hwnd, 1, 200, NULL);
        return 0;

    case WM_ERASEBKGND:
        return 1; /* Prevent background erase flicker */

    case WM_TIMER:
        if (!g_probe_done) {
            run_initial_probe();
            InvalidateRect(hwnd, NULL, FALSE);
        } else {
            poll_stream();
        }
        return 0;

    case WM_LBUTTONDOWN: {
        int x = LOWORD(lp), y = HIWORD(lp);
        /* Top-right Red X Close Button */
        if (x >= 278 && y <= 38) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (y >= 178 && y <= 232) {
            if (x < 64) {
                gns_tune_khz(g_tune_khz - 100);
            } else if (x < 128) {
                gns_tune_khz(g_tune_khz + 100);
            } else if (x < 192) {
                const BYTE seek[] = { 0xFF, 0x56, 0x01, 0x57 };
                gns_send(g_com, seek, sizeof(seek));
                wcscpy(g_line2, L"Sent SEEK command...");
            } else if (x < 256) {
                const BYTE wake[] = { 0xFF, 0x56, 0x78, 0x78 };
                gns_send(g_com, wake, sizeof(wake));
                wcscpy(g_line2, L"Sent WAKE command...");
            } else {
                log_msg("User tapped MARK in log (Total RX=%lu B)", g_total_rx);
                wcscpy(g_line4, L"Saved MARK to tmc_probe.txt!");
            }
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBmp = CreateCompatibleBitmap(hdc, 320, 240);
        HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

        RECT rc = { 0, 0, 320, 240 }, box;
        HBRUSH bg = CreateSolidBrush(RGB(16, 22, 34));
        FillRect(memDC, &rc, bg);
        DeleteObject(bg);

        SetBkMode(memDC, TRANSPARENT);
        HFONT fBig = make_ce_font(18, FW_BOLD);
        HFONT fMed = make_ce_font(14, FW_NORMAL);
        HFONT fBtn = make_ce_font(13, FW_BOLD);

        /* Top-right Red X button */
        RECT rClose = { 282, 4, 316, 34 };
        draw_btn(memDC, &rClose, RGB(185, 40, 40), L"X", fBtn);

        SetRect(&box, 8, 6, 276, 34);
        SelectObject(memDC, fBig);
        SetTextColor(memDC, RGB(0, 235, 145));
        DrawText(memDC, g_line1, -1, &box, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SetRect(&box, 8, 38, 312, 60);
        SelectObject(memDC, fMed);
        SetTextColor(memDC, RGB(130, 200, 255));
        DrawText(memDC, g_line2, -1, &box, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SetRect(&box, 8, 64, 312, 134);
        SetTextColor(memDC, RGB(255, 225, 110));
        DrawText(memDC, g_line3, -1, &box, DT_LEFT | DT_WORDBREAK);

        SetRect(&box, 8, 140, 312, 168);
        SetTextColor(memDC, RGB(175, 195, 220));
        DrawText(memDC, g_line4, -1, &box, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT b1 = {   4, 180,  62, 234 }, b2 = {  66, 180, 124, 234 };
        RECT b3 = { 128, 180, 188, 234 }, b4 = { 192, 180, 252, 234 };
        RECT b5 = { 256, 180, 316, 234 };

        draw_btn(memDC, &b1, RGB(40, 80, 140),  L"-0.1", fBtn);
        draw_btn(memDC, &b2, RGB(40, 80, 140),  L"+0.1", fBtn);
        draw_btn(memDC, &b3, RGB(35, 120, 85),  L"SEEK", fBtn);
        draw_btn(memDC, &b4, RGB(115, 75, 150), L"WAKE", fBtn);
        draw_btn(memDC, &b5, RGB(60, 100, 115), L"MARK", fBtn);

        BitBlt(hdc, 0, 0, 320, 240, memDC, 0, 0, SRCCOPY);

        DeleteObject(fBig);
        DeleteObject(fMed);
        DeleteObject(fBtn);
        SelectObject(memDC, oldBmp);
        DeleteObject(memBmp);
        DeleteDC(memDC);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        log_msg("=== PROBE CLOSED CLEANLY (Total RX=%lu B) ===", g_total_rx);
        if (g_bin) { fclose(g_bin); g_bin = NULL; }
        if (g_log) { fclose(g_log); g_log = NULL; }
        if (g_com != INVALID_HANDLE_VALUE) { CloseHandle(g_com); g_com = INVALID_HANDLE_VALUE; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    WNDCLASS wc;
    MSG msg;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710_TMC_PROBE";
    RegisterClass(&wc);

    g_hwnd = CreateWindow(L"C710_TMC_PROBE", L"C710 TMC Probe",
                          WS_POPUP | WS_VISIBLE, 0, 0, 320, 240,
                          NULL, NULL, hInst, NULL);
    ShowWindow(g_hwnd, nShow);
    UpdateWindow(g_hwnd);

    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}
// === END PART 2 OF 2 ===
