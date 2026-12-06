// === START SECTION 1 OF 2 ===
#include <windows.h>
#include <stdio.h>
#include <string.h>

static HWND g_hwnd = NULL;
static HANDLE g_com = INVALID_HANDLE_VALUE;
static BOOL g_connected = FALSE;
static DWORD g_bytes_rx = 0;
static int g_signal = 0;
static WCHAR g_status[96] = L"Opening COM1: (TMCserial)...";
static WCHAR g_freq[48] = L"FM Auto-Scan (87.5 - 108.0 MHz)";
static WCHAR g_alert1[128] = L"Waiting for TMC antenna signal on COM1:...";
static WCHAR g_alert2[128] = L"Plug in car charger / TMC wire to receive RDS-TMC.";
static BYTE g_rx_buf[256];
static int g_rx_len = 0;

static void open_tmc_port(void) {
    DCB dcb;
    COMMTIMEOUTS to;
    g_com = CreateFile(L"COM1:", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (g_com == INVALID_HANDLE_VALUE) {
        wsprintf(g_status, L"COM1: unavailable (err %lu)", GetLastError());
        g_connected = FALSE;
        return;
    }
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    GetCommState(g_com, &dcb);
    dcb.BaudRate = CBR_38400;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    SetCommState(g_com, &dcb);

    memset(&to, 0, sizeof(to));
    to.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts(g_com, &to);

    /* Send standard RoyalTek / GNS TMC wakeup & tune query */
    DWORD wr = 0;
    const BYTE wake[] = { 0xFF, 0x56, 0x78, 0x00 };
    WriteFile(g_com, wake, sizeof(wake), &wr, NULL);
    g_connected = TRUE;
    wsprintf(g_status, L"COM1: Active (38400 baud) - Listening");
}

static void poll_tmc(void) {
    BYTE tmp[64];
    DWORD rd = 0;
    int i;
    if (!g_connected || g_com == INVALID_HANDLE_VALUE) return;
    if (ReadFile(g_com, tmp, sizeof(tmp), &rd, NULL) && rd > 0) {
        g_bytes_rx += rd;
        for (i = 0; i < (int)rd; i++) {
            if (g_rx_len < 250) g_rx_buf[g_rx_len++] = tmp[i];
            /* Parse GNS / RoyalTek RDS-TMC frame header (0xFF) */
            if (tmp[i] == 0xFF && g_rx_len >= 6) {
                int raw_sig = g_rx_buf[2] & 0x3F;
                g_signal = (raw_sig > 50) ? 100 : (raw_sig * 2);
                int f_mhz = 875 + g_rx_buf[1];
                if (f_mhz >= 875 && f_mhz <= 1080) {
                    wsprintf(g_freq, L"Tuned: %d.%d MHz  |  Signal: %d%%", f_mhz / 10, f_mhz % 10, g_signal);
                }
                wsprintf(g_alert1, L"RDS-TMC Packet RX: %02X %02X %02X %02X %02X %02X",
                         g_rx_buf[0], g_rx_buf[1], g_rx_buf[2], g_rx_buf[3], g_rx_buf[4], g_rx_buf[5]);
                wsprintf(g_alert2, L"Total TMC data received: %lu bytes", g_bytes_rx);
                g_rx_len = 0;
            }
        }
        if (g_rx_len >= 240) g_rx_len = 0;
    }
}
// === END SECTION 1 OF 2 ===




// === START SECTION 2 OF 2 ===
static void draw_aero_ui(HDC dc, RECT *rc) {
    int y, i;
    /* Windows 7 Aero Deep Blue Gradient Background */
    for (y = 0; y < rc->bottom; y += 2) {
        int r = 10 + (y * 18) / rc->bottom;
        int g = 55 + (y * 65) / rc->bottom;
        int b = 120 + (y * 95) / rc->bottom;
        HBRUSH br = CreateSolidBrush(RGB(r, g, b));
        RECT row = { 0, y, rc->right, y + 2 };
        FillRect(dc, &row, br);
        DeleteObject(br);
    }

    /* Top Aero Glass Header Bar */
    HBRUSH hdr = CreateSolidBrush(RGB(8, 32, 72));
    RECT rtop = { 0, 0, rc->right, 28 };
    FillRect(dc, &rtop, hdr);
    DeleteObject(hdr);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT rtitle = { 10, 4, rc->right - 10, 26 };
    DrawText(dc, L"RDS-TMC Traffic & FM Signal", -1, &rtitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Status & Frequency Card */
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(140, 200, 255));
    HBRUSH card = CreateSolidBrush(RGB(14, 48, 98));
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, card);
    RoundRect(dc, 12, 36, rc->right - 12, 118, 12, 12);

    RECT r1 = { 22, 42, rc->right - 22, 62 };
    SetTextColor(dc, RGB(150, 225, 255));
    DrawText(dc, g_status, -1, &r1, DT_LEFT | DT_SINGLELINE);

    RECT r2 = { 22, 64, rc->right - 22, 86 };
    SetTextColor(dc, RGB(255, 255, 255));
    DrawText(dc, g_freq, -1, &r2, DT_LEFT | DT_SINGLELINE);

    /* 10-Segment Aero Signal Strength Bar */
    for (i = 0; i < 10; i++) {
        int bx = 22 + i * 27;
        RECT seg = { bx, 92, bx + 23, 106 };
        BOOL lit = (g_signal >= (i + 1) * 10);
        HBRUSH sb = CreateSolidBrush(lit ? RGB(80, 235, 130) : RGB(24, 65, 115));
        FillRect(dc, &seg, sb);
        DeleteObject(sb);
    }

    /* Live Traffic Incident Box */
    RoundRect(dc, 12, 126, rc->right - 12, 192, 12, 12);
    RECT r3 = { 22, 134, rc->right - 22, 156 };
    SetTextColor(dc, RGB(255, 230, 110));
    DrawText(dc, g_alert1, -1, &r3, DT_LEFT | DT_SINGLELINE);

    RECT r4 = { 22, 158, rc->right - 22, 182 };
    SetTextColor(dc, RGB(210, 235, 255));
    DrawText(dc, g_alert2, -1, &r4, DT_LEFT | DT_SINGLELINE);

    /* Bottom Aero Action Buttons: RESCAN & EXIT */
    RECT b_scan = { 12, 200, 154, 232 };
    RECT b_exit = { 166, 200, rc->right - 12, 232 };
    RoundRect(dc, b_scan.left, b_scan.top, b_scan.right, b_scan.bottom, 10, 10);
    RoundRect(dc, b_exit.left, b_exit.top, b_exit.right, b_exit.bottom, 10, 10);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawText(dc, L"TUNE / SCAN", -1, &b_scan, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DrawText(dc, L"BACK TO HOME", -1, &b_exit, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(pen);
    DeleteObject(card);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_TIMER:
        poll_tmc();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = LOWORD(lp), y = HIWORD(lp);
        if (y >= 198 && x >= 166) {
            PostQuitMessage(0);
        } else if (y >= 198 && x <= 154) {
            if (g_com != INVALID_HANDLE_VALUE) {
                DWORD wr = 0;
                const BYTE seek[] = { 0xFF, 0x56, 0x01, 0x00 };
                WriteFile(g_com, seek, sizeof(seek), &wr, NULL);
                wsprintf(g_status, L"COM1: Seeking next FM TMC station...");
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HDC mdc = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mdc, bmp);
        draw_aero_ui(mdc, &rc);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
        DeleteObject(bmp);
        DeleteDC(mdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        if (g_com != INVALID_HANDLE_VALUE) CloseHandle(g_com);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    WNDCLASS wc;
    MSG msg;
    open_tmc_port();
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710TMCClass";
    RegisterClass(&wc);
    g_hwnd = CreateWindow(L"C710TMCClass", L"C710 TMC", WS_VISIBLE,
                          0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                          NULL, NULL, hInst, NULL);
    SetTimer(g_hwnd, 1, 500, NULL);
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
// === END SECTION 2 OF 2 ===
