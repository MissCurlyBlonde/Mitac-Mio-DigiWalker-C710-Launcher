// === START SECTION 1 OF 2 (C710_TMC.c) ===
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
static DWORD  g_frames_ok   = 0;
static int    g_signal      = 0;
static int    g_hw_khz      = 0;
static int    g_tune_khz    = 97100;
static int    g_boot_state  = 0;
static DWORD  g_boot_tick   = 0;

static char  g_ps_name[10]  = {0};
static char  g_rt_buf[66]   = {0};
static UINT  g_pi_code      = 0;
static DWORD g_grp8_cnt     = 0;

static BYTE  g_rx_buf[512];
static int   g_rx_len       = 0;

static WCHAR g_line1[80]    = L"97.1 MHz [38400 bps]";
static WCHAR g_line2[96]    = L"Opening COM1 @ 38400 bps...";
static WCHAR g_line3[160]   = L"Waking GNS V5.1 (headphone antenna)...";
static WCHAR g_line4[128]   = L"Log: \\Storage Card\\tmc_probe.txt";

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
    g_hw_khz = 0;
    memset(g_ps_name, 0, sizeof(g_ps_name));
    memset(g_rt_buf, 0, sizeof(g_rt_buf));
    g_pi_code = 0;
    g_grp8_cnt = 0;

    wsprintf(g_line1, L"%d.%d MHz", g_tune_khz / 1000, (g_tune_khz % 1000) / 100);
    wcscpy(g_line3, L"Tuned - waiting for RDS/TMC...");

    step = (g_tune_khz - 87500) / 100;
    cmd[0] = 0xFF;
    cmd[1] = 0x56;
    cmd[2] = 0x02;
    cmd[3] = (BYTE)(step & 0xFF);
    cmd[4] = (BYTE)((0x58 + step) & 0xFF);
    gns_send(g_com, cmd, 5);
}

static char clean_rds_char(BYTE b) {
    if (b >= 0x20 && b <= 0x7E) return (char)b;
    return ' ';
}

static void refresh_rds_ui(void) {
    WCHAR psW[16] = L"";
    WCHAR rtW[80] = L"";
    int disp_khz = (g_hw_khz >= 87500 && g_hw_khz <= 108000) ? g_hw_khz : g_tune_khz;

    if (g_ps_name[0] != 0) MultiByteToWideChar(CP_ACP, 0, g_ps_name, -1, psW, 16);
    if (g_rt_buf[0]  != 0) MultiByteToWideChar(CP_ACP, 0, g_rt_buf,  -1, rtW, 78);

    if (psW[0] != 0) {
        wsprintf(g_line1, L"%d.%d MHz [%s] PI:%04X",
                 disp_khz / 1000, (disp_khz % 1000) / 100, psW, g_pi_code);
    } else if (g_pi_code != 0) {
        wsprintf(g_line1, L"%d.%d MHz [PI:%04X]",
                 disp_khz / 1000, (disp_khz % 1000) / 100, g_pi_code);
    } else {
        wsprintf(g_line1, L"%d.%d MHz",
                 disp_khz / 1000, (disp_khz % 1000) / 100);
    }

    wsprintf(g_line2, L"COM1 @ 38400 bps | Sig:%d | Frm:%lu | RX:%lu B",
             g_signal, g_frames_ok, g_total_rx);

    if (rtW[0] != 0) {
        wsprintf(g_line3, L"RT: %s", rtW);
    } else if (g_grp8_cnt > 0) {
        wsprintf(g_line3, L"TMC Active | Group 8A Packets: %lu", g_grp8_cnt);
    }
}

static void decode_rds_blocks(UINT blkA, UINT blkB, UINT blkC, UINT blkD) {
    UINT grp_type = (blkB >> 12) & 0x0F;
    BOOL ver_b    = (blkB & 0x0800) != 0;

    if (blkA != 0) g_pi_code = blkA;

    if (grp_type == 0) {
        int seg = (blkB & 0x03) * 2;
        g_ps_name[seg]     = clean_rds_char((BYTE)(blkD >> 8));
        g_ps_name[seg + 1] = clean_rds_char((BYTE)(blkD & 0xFF));
        g_ps_name[8] = 0;
    } else if (grp_type == 2) {
        if (!ver_b) {
            int seg = (blkB & 0x0F) * 4;
            if (seg <= 60) {
                g_rt_buf[seg]     = clean_rds_char((BYTE)(blkC >> 8));
                g_rt_buf[seg + 1] = clean_rds_char((BYTE)(blkC & 0xFF));
                g_rt_buf[seg + 2] = clean_rds_char((BYTE)(blkD >> 8));
                g_rt_buf[seg + 3] = clean_rds_char((BYTE)(blkD & 0xFF));
            }
        } else {
            int seg = (blkB & 0x0F) * 2;
            if (seg <= 30) {
                g_rt_buf[seg]     = clean_rds_char((BYTE)(blkD >> 8));
                g_rt_buf[seg + 1] = clean_rds_char((BYTE)(blkD & 0xFF));
            }
        }
    } else if (grp_type == 8 && !ver_b) {
        UINT evt = blkC & 0x07FF;
        UINT loc = blkD;
        g_grp8_cnt++;
        wsprintf(g_line3, L"TMC 8A | Evt:%u Loc:%u (C:%04X D:%04X)", evt, loc, blkC, blkD);
    }
}
// === END SECTION 1 OF 2 (C710_TMC.c) ===








// === START PART 2A OF 3 (C710_TMC.c) ===
static void process_gns_bytes(void) {
    int i = 0;
    while (i < g_rx_len) {
        if (g_rx_buf[i] == 0xFF) {
            if (g_rx_len - i < 11) break;
            if (g_rx_buf[i + 1] == 0x56) {
                i += 4;
                continue;
            }
            if (g_rx_buf[i + 1] <= 205) {
                g_hw_khz = 87500 + ((int)g_rx_buf[i + 1] * 100);
            }
            g_signal = (int)(g_rx_buf[i + 2] & 0x3F);

            UINT blkA = ((UINT)g_rx_buf[i + 3] << 8) | g_rx_buf[i + 4];
            UINT blkB = ((UINT)g_rx_buf[i + 5] << 8) | g_rx_buf[i + 6];
            UINT blkC = ((UINT)g_rx_buf[i + 7] << 8) | g_rx_buf[i + 8];
            UINT blkD = ((UINT)g_rx_buf[i + 9] << 8) | g_rx_buf[i + 10];

            g_frames_ok++;
            decode_rds_blocks(blkA, blkB, blkC, blkD);
            i += 11;
        } else if (g_rx_buf[i] >= 0x20 && g_rx_buf[i] <= 0x7E) {
            char ascii[64];
            int n = 0;
            while (i < g_rx_len && g_rx_buf[i] >= 0x20 && g_rx_buf[i] <= 0x7E && n < 60) {
                ascii[n++] = (char)g_rx_buf[i++];
            }
            ascii[n] = 0;
            if (n >= 2) {
                MultiByteToWideChar(CP_ACP, 0, ascii, -1, g_line4, 120);
                if (g_boot_state == 1 && (strstr(ascii, "G0") != NULL || strstr(ascii, "GNS") != NULL)) {
                    g_boot_state = 2;
                    g_boot_tick = GetTickCount();
                }
            }
        } else {
            i++;
        }
    }
    if (i > 0) {
        if (i < g_rx_len) memmove(g_rx_buf, g_rx_buf + i, g_rx_len - i);
        g_rx_len -= i;
    }
    refresh_rds_ui();
}
// === END PART 2A OF 3 (C710_TMC.c) ===




// === START PART 2B OF 3 (C710_TMC.c) ===
static void wake_internal_tmc(void) {
    DCB dcb;
    COMMTIMEOUTS to;
    DWORD modem = 0;
    const BYTE wake[] = { 0xFF, 0x56, 0x78, 0x78 };

    g_log = fopen("\\Storage Card\\tmc_probe.txt", "wb");
    g_bin = fopen("\\Storage Card\\tmc_raw.bin", "wb");
    log_msg("=== MIO C710 INTERNAL TMC BOOT-SYNCED WAKE (38400 BPS) ===");

    g_com = CreateFile(L"COM1:", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (g_com == INVALID_HANDLE_VALUE) {
        log_msg("COM1 Open Failed err=%lu", GetLastError());
        wsprintf(g_line2, L"COM1: Open Err %lu", GetLastError());
        g_boot_state = 99;
        return;
    }

    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    GetCommState(g_com, &dcb);
    dcb.BaudRate = 38400;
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
    Sleep(50);

    GetCommModemStatus(g_com, &modem);
    log_msg("COM1 @ 38400 bps | Modem=0x%08lX (CTS=%d DSR=%d RLSD=%d)",
            modem, (modem & MS_CTS_ON) ? 1 : 0, (modem & MS_DSR_ON) ? 1 : 0, (modem & MS_RLSD_ON) ? 1 : 0);

    gns_send(g_com, wake, sizeof(wake));
    wsprintf(g_line2, L"COM1 @ 38400 bps | Waiting for GNS V51 boot...");
    g_boot_state = 1;
    g_boot_tick = GetTickCount();
}

static void poll_stream(void) {
    BYTE rx[256];
    DWORD rd = 0;
    int copy_n;
    if (g_com == INVALID_HANDLE_VALUE) return;

    if (ReadFile(g_com, rx, sizeof(rx), &rd, NULL) && rd > 0) {
        g_total_rx += rd;
        if (g_bin) {
            fwrite(rx, 1, rd, g_bin);
            fflush(g_bin);
        }
        if (g_total_rx <= 4096) {
            log_hex_chunk("RX", rx, rd);
        }
        copy_n = (int)rd;
        if (g_rx_len + copy_n > (int)sizeof(g_rx_buf)) {
            g_rx_len = 0;
            if (copy_n > (int)sizeof(g_rx_buf)) copy_n = sizeof(g_rx_buf);
        }
        memcpy(g_rx_buf + g_rx_len, rx, copy_n);
        g_rx_len += copy_n;
        process_gns_bytes();
        InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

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
// === END PART 2B OF 3 (C710_TMC.c) ===




// === START PART 2C OF 3 (C710_TMC.c) ===
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        SetTimer(hwnd, 1, 200, NULL);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_TIMER:
        if (g_boot_state == 0) {
            wake_internal_tmc();
            InvalidateRect(hwnd, NULL, FALSE);
        } else {
            poll_stream();
            if (g_boot_state == 1 && (GetTickCount() - g_boot_tick >= 900)) {
                g_boot_state = 2;
                g_boot_tick = GetTickCount();
            }
            if (g_boot_state == 2 && (GetTickCount() - g_boot_tick >= 100)) {
                const BYTE start_rds[] = { 0xFF, 0x56, 0x00, 0x56 };
                gns_send(g_com, start_rds, sizeof(start_rds));
                g_boot_state = 3;
                g_boot_tick = GetTickCount();
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (g_boot_state == 3 && (GetTickCount() - g_boot_tick >= 200)) {
                gns_tune_khz(97100);
                g_boot_state = 4;
                g_boot_tick = GetTickCount();
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (g_boot_state == 4 && (GetTickCount() - g_boot_tick >= 300)) {
                const BYTE seek[] = { 0xFF, 0x56, 0x01, 0x57 };
                gns_send(g_com, seek, sizeof(seek));
                g_boot_state = 5;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;

    case WM_LBUTTONDOWN: {
        int x = LOWORD(lp), y = HIWORD(lp);
        if (x >= 278 && y <= 38) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (y >= 178 && y <= 234) {
            if (x < 64) {
                gns_tune_khz(g_tune_khz - 100);
            } else if (x < 128) {
                gns_tune_khz(g_tune_khz + 100);
            } else if (x < 192) {
                const BYTE seek[] = { 0xFF, 0x56, 0x01, 0x57 };
                gns_send(g_com, seek, sizeof(seek));
                wcscpy(g_line3, L"Seeking next FM station...");
            } else if (x < 256) {
                const BYTE wake[] = { 0xFF, 0x56, 0x78, 0x78 };
                EscapeCommFunction(g_com, SETDTR);
                EscapeCommFunction(g_com, SETRTS);
                gns_send(g_com, wake, sizeof(wake));
                g_boot_state = 1;
                g_boot_tick = GetTickCount();
                wcscpy(g_line3, L"Re-waking GNS V5.1...");
            } else {
                log_msg("User tapped MARK (RX=%lu B, Frm=%lu)", g_total_rx, g_frames_ok);
                wcscpy(g_line4, L"Marked in tmc_probe.txt!");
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
        log_msg("=== CLOSED CLEANLY (RX=%lu B, Frm=%lu) ===", g_total_rx, g_frames_ok);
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
    wc.lpszClassName = L"C710_TMC_BOOTSYNC";
    RegisterClass(&wc);

    g_hwnd = CreateWindow(L"C710_TMC_BOOTSYNC", L"C710 TMC BootSync",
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
// === END PART 2C OF 3 (C710_TMC.c) ===





