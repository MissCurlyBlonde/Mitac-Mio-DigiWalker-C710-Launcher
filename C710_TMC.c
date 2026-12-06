// === PART 1 OF 2 ===
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#ifndef CLEARTYPE_QUALITY
#define CLEARTYPE_QUALITY 5
#endif

static HWND   g_hwnd        = NULL;
static HANDLE g_com         = INVALID_HANDLE_VALUE;
static FILE  *g_log         = NULL;
static FILE  *g_bin         = NULL;
static DWORD  g_total_rx    = 0;
static int    g_active_port = 1;
static DWORD  g_active_baud = 19200;
static int    g_tune_khz    = 97100;
static BOOL   g_probe_done  = FALSE;
static int    g_probe_stage = 0;

static WCHAR g_line1[64]  = L"97.1 MHz [PROBE]";
static WCHAR g_line2[80]  = L"Initializing COM probe...";
static WCHAR g_line3[160] = L"HEX: (waiting for bytes)";
static WCHAR g_line4[80]  = L"Log: \\Storage Card\\tmc_probe.txt";

static void log_msg(const char *fmt, ...) {
    va_list ap;
    if (!g_log) return;
    fprintf(g_log, "[%lu ms] ", GetTickCount());
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fprintf(g_log, "\r\n");
    fflush(g_log);
}

static void log_hex_chunk(const char *tag, const BYTE *buf, DWORD len) {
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

static void update_hex_banner(const BYTE *buf, DWORD len) {
    WCHAR tmp[8];
    DWORD i, lim = (len > 14) ? 14 : len;
    wcscpy(g_line3, L"RX: ");
    for (i = 0; i < lim; i++) {
        wsprintf(tmp, L"%02X ", buf[i]);
        wcscat(g_line3, tmp);
    }
}

static void gns_send(HANDLE h, const BYTE *buf, DWORD len) {
    DWORD wr = 0;
    if (h != INVALID_HANDLE_VALUE) {
        WriteFile(h, buf, len, &wr, NULL);
        log_hex_chunk("TX", buf, len);
    }
}

static void gns_tune_khz(int khz) {
    int step;
    BYTE cmd[5];
    if (khz < 87500) khz = 108000;
    if (khz > 108000) khz = 87500;
    g_tune_khz = khz;
    wsprintf(g_line1, L"%d.%d MHz [PROBE]", g_tune_khz / 1000, (g_tune_khz % 1000) / 100);

    step = (g_tune_khz - 87500) / 100;
    cmd[0] = 0xFF;
    cmd[1] = 0x56;
    cmd[2] = 0x02;
    cmd[3] = (BYTE)(step & 0xFF);
    cmd[4] = (BYTE)((0x58 + step) & 0xFF);
    gns_send(g_com, cmd, 5);
}

static void configure_port(DWORD baud) {
    DCB dcb;
    COMMTIMEOUTS to;
    DWORD modem = 0;
    if (g_com == INVALID_HANDLE_VALUE) return;

    g_active_baud = baud;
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
    log_msg("COM%d configured @ %lu bps | Modem=0x%08lX (CTS=%d DSR=%d RLSD=%d)",
            g_active_port, baud, modem,
            (modem & MS_CTS_ON) ? 1 : 0,
            (modem & MS_DSR_ON) ? 1 : 0,
            (modem & MS_RLSD_ON) ? 1 : 0);
}

static void run_initial_probe(void) {
    const BYTE wake[] = { 0xFF, 0x56, 0x78, 0x78 };
    const BYTE seek[] = { 0xFF, 0x56, 0x01, 0x57 };

    if (g_probe_stage == 0) {
        g_log = fopen("\\Storage Card\\tmc_probe.txt", "wb");
        g_bin = fopen("\\Storage Card\\tmc_raw.bin", "wb");
        log_msg("=== MIO C710 GNS TMC PROBE STARTED ===");

        g_com = CreateFile(L"COM1:", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (g_com == INVALID_HANDLE_VALUE) {
            log_msg("CreateFile(COM1:) FAILED err=%lu", GetLastError());
            wsprintf(g_line2, L"COM1: Open Err %lu", GetLastError());
            g_probe_done = TRUE;
            return;
        }
        g_active_port = 1;
        configure_port(19200);
        gns_send(g_com, wake, sizeof(wake));
        wsprintf(g_line2, L"COM1 @ 19200 bps | Sent WAKE...");
        g_probe_stage = 1;
    } else if (g_probe_stage == 1) {
        gns_tune_khz(97100);
        wsprintf(g_line2, L"COM1 @ 19200 bps | Tuned 97.1 MHz...");
        g_probe_stage = 2;
    } else if (g_probe_stage == 2) {
        gns_send(g_com, seek, sizeof(seek));
        wsprintf(g_line2, L"COM1 @ 19200 bps | Sent SEEK...");
        g_probe_done = TRUE;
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
