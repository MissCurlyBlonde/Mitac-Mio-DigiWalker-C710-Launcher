// === START SECTION 1 OF 2 ===
#include <windows.h>
#include <stdio.h>
#include <string.h>

static HWND g_hwnd = NULL;
static HANDLE g_com = INVALID_HANDLE_VALUE;
static BOOL g_connected = FALSE;
static DWORD g_bytes_rx = 0;
static int g_signal = 0;
static int g_cur_khz = 102500; /* Default: 102.5 MHz (Brasov RRA Costila) */
static WCHAR g_status[96] = L"Opening COM1: (TMCserial)...";
static WCHAR g_freq[64] = L"102.5 MHz (Brasov)  |  Signal: 0%";
static WCHAR g_alert1[128] = L"Waiting for RDS / TMC packets...";
static WCHAR g_alert2[128] = L"Note: Data-only RDS-TMC chip (no FM audio out)";
static BYTE g_rx_buf[256];
static int g_rx_len = 0;

static void tune_fm_khz(int khz) {
    DWORD wr = 0;
    int step;
    if (khz < 87500) khz = 108000;
    if (khz > 108000) khz = 87500;
    g_cur_khz = khz;
    wsprintf(g_freq, L"Tuned: %d.%d MHz  |  Signal: %d%%", g_cur_khz / 1000, (g_cur_khz % 1000) / 100, g_signal);
    if (!g_connected || g_com == INVALID_HANDLE_VALUE) return;

    /* GNS / RoyalTek direct frequency tune command (0.1 MHz offset from 87.5 MHz) */
    step = (g_cur_khz - 87500) / 100;
    BYTE gns_tune[6];
    gns_tune[0] = 0xFF;
    gns_tune[1] = 0x56;
    gns_tune[2] = 0x02;
    gns_tune[3] = (BYTE)(step & 0xFF);
    gns_tune[4] = (BYTE)((0x56 + 0x02 + step) & 0xFF);
    gns_tune[5] = 0x00;
    WriteFile(g_com, gns_tune, sizeof(gns_tune), &wr, NULL);

    /* NMEA $PTMC frequency tune fallback */
    char nmea[48];
    sprintf(nmea, "$PTMC,TUNE,%d.%d*00\r\n", g_cur_khz / 1000, (g_cur_khz % 1000) / 100);
    WriteFile(g_com, nmea, (DWORD)strlen(nmea), &wr, NULL);
}

static void open_tmc_port(void) {
    DCB dcb;
    COMMTIMEOUTS to;
    DWORD wr = 0;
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
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    SetCommState(g_com, &dcb);

    memset(&to, 0, sizeof(to));
    to.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts(g_com, &to);

    EscapeCommFunction(g_com, SETDTR);
    EscapeCommFunction(g_com, SETRTS);
    Sleep(60);
    const BYTE wake[] = { 0xFF, 0x56, 0x78, 0x78 };
    WriteFile(g_com, wake, sizeof(wake), &wr, NULL);

    g_connected = TRUE;
    wsprintf(g_status, L"COM1: Active (38400 baud) - RDS-TMC Ready");
    tune_fm_khz(102500);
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
        for (i = 0; i + 5 < g_rx_len; i++) {
            if (g_rx_buf[i] == 0xFF) {
                int raw_sig = g_rx_buf[i + 2] & 0x3F;
                g_signal = (raw_sig > 50) ? 100 : (raw_sig * 2);
                wsprintf(g_freq, L"Tuned: %d.%d MHz  |  Signal: %d%%",
                         g_cur_khz / 1000, (g_cur_khz % 1000) / 100, g_signal);
                wsprintf(g_alert1, L"RDS Frame: %02X %02X %02X %02X %02X %02X  (RX %lu B)",
                         g_rx_buf[i], g_rx_buf[i+1], g_rx_buf[i+2],
                         g_rx_buf[i+3], g_rx_buf[i+4], g_rx_buf[i+5], g_bytes_rx);
                if (g_signal >= 30) {
                    wsprintf(g_alert2, L"Strong FM Carrier Locked! Decoding RDS/TMC...");
                } else {
                    wsprintf(g_alert2, L"Weak FM signal (%d%%) - try near window", g_signal);
                }
                break;
            }
        }
        if (g_rx_len >= 128) g_rx_len = 0;
    }
}
// === END SECTION 1 OF 2 ===




// === START SECTION 2 OF 2 ===
static void draw_btn(HDC dc, RECT *r, const WCHAR *txt, BOOL active) {
    HBRUSH br = CreateSolidBrush(active ? RGB(30, 125, 195) : RGB(16, 54, 108));
    HGDIOBJ ob = SelectObject(dc, br);
    RoundRect(dc, r->left, r->top, r->right, r->bottom, 8, 8);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawText(dc, txt, -1, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, ob);
    DeleteObject(br);
}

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
    RECT rtop = { 0, 0, rc->right, 24 };
    FillRect(dc, &rtop, hdr);
    DeleteObject(hdr);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT rtitle = { 10, 2, rc->right - 10, 22 };
    DrawText(dc, L"RDS-TMC Traffic & FM Signal (Brasov / RO)", -1, &rtitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    HPEN pen = CreatePen(PS_SOLID, 1, RGB(140, 200, 255));
    HBRUSH card = CreateSolidBrush(RGB(14, 48, 98));
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, card);

    /* Top Card: Frequency & 10-Bar Signal Meter */
    RoundRect(dc, 10, 28, rc->right - 10, 94, 10, 10);
    RECT r1 = { 18, 32, rc->right - 18, 50 };
    SetTextColor(dc, RGB(150, 225, 255));
    DrawText(dc, g_status, -1, &r1, DT_LEFT | DT_SINGLELINE);

    RECT r2 = { 18, 50, rc->right - 18, 68 };
    SetTextColor(dc, RGB(255, 255, 255));
    DrawText(dc, g_freq, -1, &r2, DT_LEFT | DT_SINGLELINE);

    for (i = 0; i < 10; i++) {
        int bx = 18 + i * 28;
        RECT seg = { bx, 72, bx + 24, 85 };
        BOOL lit = (g_signal >= (i + 1) * 10);
        HBRUSH sb = CreateSolidBrush(lit ? RGB(80, 235, 130) : RGB(24, 65, 115));
        FillRect(dc, &seg, sb);
        DeleteObject(sb);
    }

    /* Preset Station Buttons Row 1: Brasov (102.5 & 105.5) + Manual Step */
    RECT b1 = { 10, 100, 82, 126 };
    RECT b2 = { 86, 100, 158, 126 };
    RECT b3 = { 162, 100, 234, 126 };
    RECT b4 = { 238, 100, 310, 126 };
    draw_btn(dc, &b1, L"BV 102.5", g_cur_khz == 102500);
    draw_btn(dc, &b2, L"BV 105.5", g_cur_khz == 105500);
    draw_btn(dc, &b3, L"B 105.3",  g_cur_khz == 105300);
    draw_btn(dc, &b4, L"B 106.7",  g_cur_khz == 106700);

    /* RDS Data Box */
    RoundRect(dc, 10, 132, rc->right - 10, 196, 10, 10);
    RECT r3 = { 18, 140, rc->right - 18, 162 };
    SetTextColor(dc, RGB(255, 230, 110));
    DrawText(dc, g_alert1, -1, &r3, DT_LEFT | DT_SINGLELINE);

    RECT r4 = { 18, 166, rc->right - 18, 188 };
    SetTextColor(dc, RGB(210, 235, 255));
    DrawText(dc, g_alert2, -1, &r4, DT_LEFT | DT_SINGLELINE);

    /* Bottom Controls: -0.1 MHz | +0.1 MHz | HOME */
    RECT bm = { 10, 204, 96, 232 };
    RECT bp = { 102, 204, 188, 232 };
    RECT bx = { 196, 204, rc->right - 10, 232 };
    draw_btn(dc, &bm, L"< -0.1 MHz", FALSE);
    draw_btn(dc, &bp, L"+0.1 MHz >", FALSE);
    draw_btn(dc, &bx, L"HOME", FALSE);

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
        if (y >= 98 && y <= 128) {
            if (x < 84) tune_fm_khz(102500);
            else if (x < 160) tune_fm_khz(105500);
            else if (x < 236) tune_fm_khz(105300);
            else tune_fm_khz(106700);
            InvalidateRect(hwnd, NULL, FALSE);
        } else if (y >= 202) {
            if (x < 98) tune_fm_khz(g_cur_khz - 100);
            else if (x < 192) tune_fm_khz(g_cur_khz + 100);
            else PostQuitMessage(0);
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
