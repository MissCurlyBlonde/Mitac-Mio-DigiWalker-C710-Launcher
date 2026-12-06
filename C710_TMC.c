// === START SECTION 1 OF 2 ===
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>

static HWND g_hwnd = NULL;
static HANDLE g_com = INVALID_HANDLE_VALUE;
static BOOL g_connected = FALSE;
static BOOL g_spkr_force = TRUE;
static DWORD g_bytes_rx = 0;
static DWORD g_last_rx_tick = 0;
static int g_signal = 0;
static int g_baud_idx = 0;
static int g_cur_khz = 102500; /* 102.5 MHz Brasov RRA */
static const DWORD g_bauds[4] = { 38400, 19200, 9600, 4800 };

static WCHAR g_station[48] = L"Scanning FM-RDS...";
static WCHAR g_radiotext[128] = L"Listening for RDS station name & RadioText...";
static WCHAR g_tmc_event[128] = L"Waiting for RDS-TMC traffic frames...";
static WCHAR g_raw_line[96] = L"38400 bps | 0 B";
static BYTE g_rx_buf[512];
static int g_rx_len = 0;

/* Attempt to route audio back to internal speaker even with 3.5mm antenna plugged in */
static void force_internal_speaker(void) {
    HMIXER hMix = NULL;
    MIXERLINE mxl;
    MIXERLINECONTROLS mxlc;
    MIXERCONTROL mxc;
    MIXERCONTROLDETAILS mxcd;
    MIXERCONTROLDETAILS_BOOLEAN mxBool;
    DWORD vol = 0xCCCCCCCUL;

    waveOutSetVolume(NULL, vol);
    if (mixerOpen(&hMix, 0, 0, 0, MIXER_OBJECTF_MIXER) == MMSYSERR_NOERROR && hMix) {
        DWORD dest;
        for (dest = 0; dest < 4; dest++) {
            memset(&mxl, 0, sizeof(mxl));
            mxl.cbStruct = sizeof(mxl);
            mxl.dwDestination = dest;
            if (mixerGetLineInfo((HMIXEROBJ)hMix, &mxl, MIXER_GETLINEINFOF_DESTINATION) == MMSYSERR_NOERROR) {
                memset(&mxlc, 0, sizeof(mxlc));
                memset(&mxc, 0, sizeof(mxc));
                mxlc.cbStruct = sizeof(mxlc);
                mxlc.dwLineID = mxl.dwLineID;
                mxlc.dwControlType = MIXERCONTROL_CONTROLTYPE_MUTE;
                mxlc.cControls = 1;
                mxlc.cbmxctrl = sizeof(mxc);
                mxlc.pamxctrl = &mxc;
                if (mixerGetLineControls((HMIXEROBJ)hMix, &mxlc, MIXER_GETLINECONTROLSF_ONEBYTYPE) == MMSYSERR_NOERROR) {
                    mxBool.fValue = 0; /* Unmute speaker line */
                    memset(&mxcd, 0, sizeof(mxcd));
                    mxcd.cbStruct = sizeof(mxcd);
                    mxcd.dwControlID = mxc.dwControlID;
                    mxcd.cChannels = 1;
                    mxcd.cbDetails = sizeof(mxBool);
                    mxcd.paDetails = &mxBool;
                    mixerSetControlDetails((HMIXEROBJ)hMix, &mxcd, MIXER_SETCONTROLDETAILSF_VALUE);
                }
            }
        }
        mixerClose(hMix);
    }
}

static void send_wake_and_scan(void) {
    DWORD wr = 0;
    int step = (g_cur_khz - 87500) / 100;
    if (g_com == INVALID_HANDLE_VALUE) return;

    EscapeCommFunction(g_com, SETDTR);
    EscapeCommFunction(g_com, SETRTS);
    Sleep(50);

    const BYTE wake[] = { 0xFF, 0x56, 0x78, 0x78, 0xFF, 0x56, 0x01, 0x00 };
    WriteFile(g_com, wake, sizeof(wake), &wr, NULL);
    Sleep(25);

    BYTE tune[6] = { 0xFF, 0x56, 0x02, (BYTE)(step & 0xFF), (BYTE)((0x58 + step) & 0xFF), 0x00 };
    WriteFile(g_com, tune, sizeof(tune), &wr, NULL);

    const char *nmea = "$PTMC,VER*3E\r\n$PTMC,SCAN*28\r\n";
    WriteFile(g_com, nmea, (DWORD)strlen(nmea), &wr, NULL);
}

static void set_baud_and_wake(int idx) {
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

    g_last_rx_tick = GetTickCount();
    send_wake_and_scan();
    wsprintf(g_raw_line, L"%lu bps | %lu B", g_bauds[g_baud_idx], g_bytes_rx);
}

static void tune_khz(int khz) {
    if (khz < 87500) khz = 108000;
    if (khz > 108000) khz = 87500;
    g_cur_khz = khz;
    wsprintf(g_station, L"Tuning %d.%d MHz...", g_cur_khz / 1000, (g_cur_khz % 1000) / 100);
    send_wake_and_scan();
}

static void open_tmc_port(void) {
    g_com = CreateFile(L"COM1:", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (g_com == INVALID_HANDLE_VALUE) {
        wsprintf(g_station, L"COM1: Error %lu", GetLastError());
        g_connected = FALSE;
        return;
    }
    g_connected = TRUE;
    set_baud_and_wake(0);
}

static const WCHAR* decode_tmc_code(UINT code) {
    if (code == 0) return L"TMC Status: Roads Clear (No active incidents)";
    if (code >= 1 && code <= 150) return L"TMC Alert: Traffic Congestion / Slow Queue";
    if (code >= 200 && code <= 399) return L"TMC Alert: Accident / Road Hazard";
    if (code >= 400 && code <= 699) return L"TMC Alert: Roadworks / Lane Closure";
    if (code >= 700 && code <= 999) return L"TMC Alert: Weather / Slippery / Fog";
    return L"TMC Data Packet Active";
}

static void extract_ascii_rds(const BYTE *buf, int len) {
    char clean[96];
    int n = 0, i;
    for (i = 0; i < len && n < 90; i++) {
        if (buf[i] >= 32 && buf[i] <= 126) clean[n++] = (char)buf[i];
    }
    clean[n] = 0;
    if (n >= 4) {
        WCHAR wtxt[96];
        MultiByteToWideChar(CP_ACP, 0, clean, -1, wtxt, 95);
        wsprintf(g_radiotext, L"%s", wtxt);
    }
}

static void poll_tmc(void) {
    BYTE tmp[64];
    DWORD rd = 0;
    int i;
    if (!g_connected || g_com == INVALID_HANDLE_VALUE) return;

    if (ReadFile(g_com, tmp, sizeof(tmp), &rd, NULL) && rd > 0) {
        g_bytes_rx += rd;
        g_last_rx_tick = GetTickCount();
        for (i = 0; i < (int)rd; i++) {
            if (g_rx_len < 500) g_rx_buf[g_rx_len++] = tmp[i];
        }
        extract_ascii_rds(tmp, (int)rd);

        for (i = 0; i + 5 < g_rx_len; i++) {
            if (g_rx_buf[i] == 0xFF) {
                int raw_sig = g_rx_buf[i + 2] & 0x3F;
                g_signal = (raw_sig > 50) ? 100 : (raw_sig * 2);
                int f_mhz = 875 + g_rx_buf[i + 1];
                if (f_mhz >= 875 && f_mhz <= 1080) g_cur_khz = f_mhz * 100;

                UINT evt = ((UINT)g_rx_buf[i + 4] << 8) | g_rx_buf[i + 5];
                wsprintf(g_tmc_event, L"%s (0x%04X)", decode_tmc_code(evt), evt);
                wsprintf(g_raw_line, L"%lu bps | %lu B", g_bauds[g_baud_idx], g_bytes_rx);
                if (g_signal >= 20) {
                    wsprintf(g_station, L"FM Locked %d.%d MHz", g_cur_khz / 1000, (g_cur_khz % 1000) / 100);
                }
                break;
            }
        }
        if (g_rx_len >= 256) g_rx_len = 0;
    } else if (g_bytes_rx == 0 && (GetTickCount() - g_last_rx_tick) > 3000) {
        set_baud_and_wake(g_baud_idx + 1);
    }
}
// === END SECTION 1 OF 2 ===




// === START SECTION 2 OF 2 ===
static HFONT make_aero_font(int sz, BOOL bold) {
    LOGFONT lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = -sz;
    lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcscpy(lf.lfFaceName, L"Tahoma");
    return CreateFontIndirect(&lf);
}

static void draw_aero_card(HDC dc, int l, int t, int r, int b) {
    /* Outer dark Aero shadow border + inner glass fill + top specular sheen */
    HPEN pShadow = CreatePen(PS_SOLID, 1, RGB(6, 22, 48));
    HBRUSH bFill = CreateSolidBrush(RGB(13, 45, 92));
    HGDIOBJ op = SelectObject(dc, pShadow);
    HGDIOBJ ob = SelectObject(dc, bFill);
    RoundRect(dc, l, t, r, b, 12, 12);

    HPEN pRim = CreatePen(PS_SOLID, 1, RGB(125, 195, 250));
    SelectObject(dc, pRim);
    SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, l + 1, t + 1, r - 1, b - 1, 10, 10);

    /* Subtle upper glass reflection strip */
    HBRUSH bGloss = CreateSolidBrush(RGB(22, 66, 126));
    RECT rGloss = { l + 4, t + 2, r - 4, t + 14 };
    FillRect(dc, &rGloss, bGloss);

    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(pShadow);
    DeleteObject(bFill);
    DeleteObject(pRim);
    DeleteObject(bGloss);
}

static void draw_aero_pill(HDC dc, RECT *r, const WCHAR *txt, BOOL active, HFONT fnt) {
    int mid = (r->top + r->bottom) / 2;
    HPEN pOut = CreatePen(PS_SOLID, 1, active ? RGB(190, 240, 255) : RGB(85, 145, 205));
    HBRUSH bBot = CreateSolidBrush(active ? RGB(18, 98, 168) : RGB(11, 38, 80));
    HGDIOBJ op = SelectObject(dc, pOut);
    HGDIOBJ ob = SelectObject(dc, bBot);
    RoundRect(dc, r->left, r->top, r->right, r->bottom, 10, 10);

    /* Glossy top half of Windows 7 Aero pill */
    HBRUSH bTop = CreateSolidBrush(active ? RGB(52, 148, 222) : RGB(28, 76, 138));
    RECT rTop = { r->left + 2, r->top + 2, r->right - 2, mid };
    FillRect(dc, &rTop, bTop);

    /* Top specular highlight line */
    HPEN pHi = CreatePen(PS_SOLID, 1, active ? RGB(220, 248, 255) : RGB(135, 195, 245));
    SelectObject(dc, pHi);
    MoveToEx(dc, r->left + 5, r->top + 1, NULL);
    LineTo(dc, r->right - 5, r->top + 1);

    HFONT of = (HFONT)SelectObject(dc, fnt);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawText(dc, txt, -1, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(dc, of);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(pOut);
    DeleteObject(bBot);
    DeleteObject(bTop);
    DeleteObject(pHi);
}

static void draw_aero_ui(HDC dc, RECT *rc) {
    int y, i;
    WCHAR top_hdr[80], sig_txt[48];
    HFONT fBold = make_aero_font(12, TRUE);
    HFONT fReg  = make_aero_font(11, FALSE);
    HFONT fBtn  = make_aero_font(10, TRUE);

    /* Windows 7 Aero Aurora Deep Sky Gradient */
    for (y = 0; y < rc->bottom; y += 2) {
        int r = 7 + (y * 22) / rc->bottom;
        int g = 42 + (y * 78) / rc->bottom;
        int b = 98 + (y * 115) / rc->bottom;
        HBRUSH br = CreateSolidBrush(RGB(r, g, b));
        RECT row = { 0, y, rc->right, y + 2 };
        FillRect(dc, &row, br);
        DeleteObject(br);
    }

    /* Translucent Aero Glass Top Header */
    HBRUSH hdr = CreateSolidBrush(RGB(6, 24, 56));
    RECT rtop = { 0, 0, rc->right, 25 };
    FillRect(dc, &rtop, hdr);
    DeleteObject(hdr);

    HPEN pHdrLine = CreatePen(PS_SOLID, 1, RGB(115, 185, 245));
    HGDIOBJ op = SelectObject(dc, pHdrLine);
    MoveToEx(dc, 0, 25, NULL);
    LineTo(dc, rc->right, 25);
    SelectObject(dc, op);
    DeleteObject(pHdrLine);

    /* Glowing Status Orb (Green = Locked, Amber = Scanning) */
    HBRUSH bOrb = CreateSolidBrush((g_signal >= 20) ? RGB(70, 240, 135) : RGB(255, 195, 65));
    HPEN pOrb = CreatePen(PS_SOLID, 1, RGB(220, 250, 255));
    SelectObject(dc, bOrb);
    SelectObject(dc, pOrb);
    Ellipse(dc, 8, 7, 18, 17);
    DeleteObject(bOrb);
    DeleteObject(pOrb);

    SetBkMode(dc, TRANSPARENT);
    HFONT of = (HFONT)SelectObject(dc, fBold);
    SetTextColor(dc, RGB(255, 255, 255));
    wsprintf(top_hdr, L"%s  (%d.%d MHz)", g_station, g_cur_khz / 1000, (g_cur_khz % 1000) / 100);
    RECT rtitle = { 24, 2, rc->right - 8, 23 };
    DrawText(dc, top_hdr, -1, &rtitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Card 1: Glossy FM Signal & Stream Card (y=30..84) */
    draw_aero_card(dc, 8, 30, rc->right - 8, 84);
    wsprintf(sig_txt, L"Signal Strength: %d%%", g_signal);
    RECT rs1 = { 16, 33, 175, 50 };
    SetTextColor(dc, RGB(155, 240, 190));
    DrawText(dc, sig_txt, -1, &rs1, DT_LEFT | DT_SINGLELINE);

    SelectObject(dc, fReg);
    RECT rs2 = { 170, 34, rc->right - 16, 50 };
    SetTextColor(dc, RGB(175, 220, 255));
    DrawText(dc, g_raw_line, -1, &rs2, DT_RIGHT | DT_SINGLELINE);

    /* 10-Segment Aero Glass Signal Meter */
    for (i = 0; i < 10; i++) {
        int bx = 16 + i * 29;
        RECT seg = { bx, 54, bx + 25, 74 };
        BOOL lit = (g_signal >= (i + 1) * 10);
        COLORREF cMain = (i < 3) ? RGB(255, 195, 70) : (i < 7) ? RGB(70, 225, 165) : RGB(85, 245, 125);
        HBRUSH sb = CreateSolidBrush(lit ? cMain : RGB(18, 52, 98));
        FillRect(dc, &seg, sb);
        DeleteObject(sb);
        if (lit) {
            HBRUSH sHi = CreateSolidBrush(RGB(210, 255, 235));
            RECT rHi = { bx + 1, 55, bx + 24, 60 };
            FillRect(dc, &rHi, sHi);
            DeleteObject(sHi);
        }
    }

    /* Card 2: Live RDS RadioText & TMC Traffic Alert Card (y=90..194) */
    draw_aero_card(dc, 8, 90, rc->right - 8, 194);
    SelectObject(dc, fBold);
    RECT rt1 = { 16, 96, rc->right - 16, 138 };
    SetTextColor(dc, RGB(255, 255, 255));
    DrawText(dc, g_radiotext, -1, &rt1, DT_LEFT | DT_WORDBREAK);

    /* Subtle glass divider inside Card 2 */
    HPEN pDiv = CreatePen(PS_SOLID, 1, RGB(55, 115, 175));
    SelectObject(dc, pDiv);
    MoveToEx(dc, 16, 141, NULL);
    LineTo(dc, rc->right - 16, 141);
    DeleteObject(pDiv);

    SelectObject(dc, fReg);
    RECT rt2 = { 16, 146, rc->right - 16, 188 };
    SetTextColor(dc, RGB(255, 230, 125));
    DrawText(dc, g_tmc_event, -1, &rt2, DT_LEFT | DT_WORDBREAK);

    /* Bottom Windows 7 Aero Glass Pill Bar (5 clean buttons) */
    RECT b1 = { 8,   201, 68,  233 };
    RECT b2 = { 72,  201, 132, 233 };
    RECT b3 = { 136, 201, 204, 233 };
    RECT b4 = { 208, 201, 258, 233 };
    RECT b5 = { 262, 201, 312, 233 };
    draw_aero_pill(dc, &b1, L"102.5", g_cur_khz == 102500, fBtn);
    draw_aero_pill(dc, &b2, L"105.5", g_cur_khz == 105500, fBtn);
    draw_aero_pill(dc, &b3, L"SCAN",  FALSE, fBtn);
    draw_aero_pill(dc, &b4, L"SPKR",  g_spkr_force, fBtn);
    draw_aero_pill(dc, &b5, L"HOME",  FALSE, fBtn);

    SelectObject(dc, of);
    DeleteObject(fBold);
    DeleteObject(fReg);
    DeleteObject(fBtn);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_TIMER:
        poll_tmc();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = LOWORD(lp), y = HIWORD(lp);
        if (y >= 199) {
            if (x < 70) tune_khz(102500);
            else if (x < 134) tune_khz(105500);
            else if (x < 206) set_baud_and_wake(g_baud_idx + 1);
            else if (x < 260) {
                g_spkr_force = !g_spkr_force;
                if (g_spkr_force) force_internal_speaker();
            } else {
                PostQuitMessage(0);
            }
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
    force_internal_speaker();
    open_tmc_port();
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710TMCClass";
    RegisterClass(&wc);
    g_hwnd = CreateWindow(L"C710TMCClass", L"C710 TMC", WS_VISIBLE,
                          0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                          NULL, NULL, hInst, NULL);
    SetTimer(g_hwnd, 1, 350, NULL);
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
// === END SECTION 2 OF 2 ===
