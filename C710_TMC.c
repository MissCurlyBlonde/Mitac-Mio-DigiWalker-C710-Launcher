// === START SECTION 1 OF 2 ===
#include <windows.h>
#include <stdio.h>
#include <string.h>

static HWND g_hwnd = NULL;
static HANDLE g_com = INVALID_HANDLE_VALUE;
static BOOL g_connected = FALSE;
static DWORD g_bytes_rx = 0;
static int g_signal = 0;
static int g_baud_idx = 0;
static const DWORD g_bauds[4] = { 38400, 19200, 9600, 4800 };
static WCHAR g_status[96] = L"Waking TMC chip on COM1:...";
static WCHAR g_freq[64] = L"FM Auto-Scan (87.5 - 108.0 MHz)";
static WCHAR g_alert1[128] = L"Waiting for TMC chip response...";
static WCHAR g_alert2[128] = L"Keep TMC antenna plugged into mini-USB port.";
static BYTE g_rx_buf[256];
static int g_rx_len = 0;

static void send_tmc_wake_commands(void) {
    DWORD wr = 0;
    /* Assert DTR & RTS hardware lines to power on the C710 TMC tuner IC */
    EscapeCommFunction(g_com, SETDTR);
    EscapeCommFunction(g_com, SETRTS);
    Sleep(80);

    /* 1. GNS FM-TMC wakeup + auto-tune command */
    const BYTE gns_wake[] = { 0xFF, 0x56, 0x78, 0x78, 0xFF, 0x47, 0x4E, 0x53 };
    WriteFile(g_com, gns_wake, sizeof(gns_wake), &wr, NULL);
    Sleep(40);

    /* 2. RoyalTek / NMEA TMC query command */
    const char *nmea_wake = "$PTMC,VER*3E\r\n$PTMC,SCAN*28\r\n";
    WriteFile(g_com, nmea_wake, (DWORD)strlen(nmea_wake), &wr, NULL);
}

static void configure_baud(int idx) {
    DCB dcb;
    COMMTIMEOUTS to;
    if (g_com == INVALID_HANDLE_VALUE) return;
    g_baud_idx = idx % 4;
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    GetCommState(g_com, &dcb);
    dcb.BaudRate = g_bauds[g_baud_idx];
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    SetCommState(g_com, &dcb);

    memset(&to, 0, sizeof(to));
    to.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts(g_com, &to);

    send_tmc_wake_commands();
    wsprintf(g_status, L"COM1: %lu baud (DTR/RTS ON) - Scanning...", g_bauds[g_baud_idx]);
}

static void open_tmc_port(void) {
    g_com = CreateFile(L"COM1:", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (g_com == INVALID_HANDLE_VALUE) {
        wsprintf(g_status, L"COM1: unavailable (err %lu)", GetLastError());
        g_connected = FALSE;
        return;
    }
    g_connected = TRUE;
    configure_baud(0);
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
        }
        /* Show live raw bytes even before a full RDS frame locks */
        wsprintf(g_alert1, L"RX (%lu B): %02X %02X %02X %02X %02X %02X %02X %02X",
                 g_bytes_rx,
                 g_rx_len > 0 ? g_rx_buf[0] : 0, g_rx_len > 1 ? g_rx_buf[1] : 0,
                 g_rx_len > 2 ? g_rx_buf[2] : 0, g_rx_len > 3 ? g_rx_buf[3] : 0,
                 g_rx_len > 4 ? g_rx_buf[4] : 0, g_rx_len > 5 ? g_rx_buf[5] : 0,
                 g_rx_len > 6 ? g_rx_buf[6] : 0, g_rx_len > 7 ? g_rx_buf[7] : 0);

        for (i = 0; i + 5 < g_rx_len; i++) {
            if (g_rx_buf[i] == 0xFF) {
                int raw_sig = g_rx_buf[i + 2] & 0x3F;
                g_signal = (raw_sig > 50) ? 100 : (raw_sig * 2);
                int f_mhz = 875 + g_rx_buf[i + 1];
                if (f_mhz >= 875 && f_mhz <= 1080) {
                    wsprintf(g_freq, L"Tuned: %d.%d MHz  |  Signal: %d%%", f_mhz / 10, f_mhz % 10, g_signal);
                }
                wsprintf(g_alert2, L"RDS-TMC Frame Locked at %lu baud!", g_bauds[g_baud_idx]);
                break;
            }
        }
        if (g_rx_len >= 128) g_rx_len = 0;
    }
}
// === END SECTION 1 OF 2 ===



// === START SECTION 2 OF 2 ===
static void draw_aero_ui(HDC dc, RECT *rc) {
    int y, i;
    for (y = 0; y < rc->bottom; y += 2) {
        int r = 10 + (y * 18) / rc->bottom;
        int g = 55 + (y * 65) / rc->bottom;
        int b = 120 + (y * 95) / rc->bottom;
        HBRUSH br = CreateSolidBrush(RGB(r, g, b));
        RECT row = { 0, y, rc->right, y + 2 };
        FillRect(dc, &row, br);
        DeleteObject(br);
    }

    HBRUSH hdr = CreateSolidBrush(RGB(8, 32, 72));
    RECT rtop = { 0, 0, rc->right, 28 };
    FillRect(dc, &rtop, hdr);
    DeleteObject(hdr);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT rtitle = { 10, 4, rc->right - 10, 26 };
    DrawText(dc, L"RDS-TMC Traffic & FM Signal", -1, &rtitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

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

    for (i = 0; i < 10; i++) {
        int bx = 22 + i * 27;
        RECT seg = { bx, 92, bx + 23, 106 };
        BOOL lit = (g_signal >= (i + 1) * 10);
        HBRUSH sb = CreateSolidBrush(lit ? RGB(80, 235, 130) : RGB(24, 65, 115));
        FillRect(dc, &seg, sb);
        DeleteObject(sb);
    }

    RoundRect(dc, 12, 126, rc->right - 12, 192, 12, 12);
    RECT r3 = { 22, 134, rc->right - 22, 156 };
    SetTextColor(dc, RGB(255, 230, 110));
    DrawText(dc, g_alert1, -1, &r3, DT_LEFT | DT_SINGLELINE);

    RECT r4 = { 22, 158, rc->right - 22, 182 };
    SetTextColor(dc, RGB(210, 235, 255));
    DrawText(dc, g_alert2, -1, &r4, DT_LEFT | DT_SINGLELINE);

    RECT b_scan = { 12, 200, 154, 232 };
    RECT b_exit = { 166, 200, rc->right - 12, 232 };
    RoundRect(dc, b_scan.left, b_scan.top, b_scan.right, b_scan.bottom, 10, 10);
    RoundRect(dc, b_exit.left, b_exit.top, b_exit.right, b_exit.bottom, 10, 10);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawText(dc, L"NEXT BAUD / SEEK", -1, &b_scan, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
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
            configure_baud(g_baud_idx + 1);
            InvalidateRect(hwnd, NULL, FALSE);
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
    SetTimer(g_hwnd, 1, 400, NULL);
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
// === END SECTION 2 OF 2 ===
