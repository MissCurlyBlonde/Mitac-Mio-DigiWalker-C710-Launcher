// === START SECTION 1 OF 5 ===
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>

#ifndef CLEARTYPE_QUALITY
#define CLEARTYPE_QUALITY 5
#endif

static HWND g_hwnd = NULL;
static HANDLE g_com = INVALID_HANDLE_VALUE;
static BOOL g_connected = FALSE;
static BOOL g_spkr_force = TRUE;
static BOOL g_auto_scan = FALSE;
static DWORD g_bytes_rx = 0;
static DWORD g_frames_ok = 0;
static DWORD g_last_step_tick = 0;
static int g_signal = 0;
static int g_baud_idx = 0;
static int g_hw_khz = 0;      /* Actual frequency reported OVER THE AIR by GNS chip */
static int g_target_khz = 97100;
static const DWORD g_bauds[4] = { 19200, 38400, 9600, 4800 };

static char  g_ps_name[10] = {0};
static char  g_rt_buf[66]  = {0};
static UINT  g_pi_code = 0;
static BOOL  g_tp_flag = FALSE;
static BOOL  g_ta_flag = FALSE;
static DWORD g_grp0_cnt = 0;
static DWORD g_grp2_cnt = 0;
static DWORD g_grp8_cnt = 0;

static WCHAR g_top_bar[64]   = L"--.- MHz";
static WCHAR g_hw_info[64]   = L"19200 bps | 0 B";
static WCHAR g_line1[128]    = L"";
static WCHAR g_line2[128]    = L"";
static BYTE  g_rx_buf[512];
static int   g_rx_len = 0;

static void force_internal_speaker(void) {
    HMIXER hMix = NULL;
    MIXERLINE mxl;
    MIXERLINECONTROLS mxlc;
    MIXERCONTROL mxc;
    MIXERCONTROLDETAILS mxcd;
    MIXERCONTROLDETAILS_BOOLEAN mxBool;

    waveOutSetVolume(NULL, 0xCCCCCCCUL);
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
                    mxBool.fValue = 0;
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
// === END SECTION 1 OF 5 ===




// === START SECTION 2 OF 5 ===
static void gns_start_stream(void) {
    DWORD wr = 0;
    if (g_com == INVALID_HANDLE_VALUE) return;
    EscapeCommFunction(g_com, SETDTR);
    EscapeCommFunction(g_com, SETRTS);
    Sleep(30);
    /* Standard GNS FM-TMC continuous RDS stream command (sent ONCE, never resets PLL) */
    const BYTE start_cmd[] = { 0xFF, 0x56, 0x78, 0x78 };
    WriteFile(g_com, start_cmd, sizeof(start_cmd), &wr, NULL);
}

static void gns_tune_khz(int khz) {
    DWORD wr = 0;
    int step;
    if (khz < 87500) khz = 108000;
    if (khz > 108000) khz = 87500;
    g_target_khz = khz;

    /* Clear old station over-the-air buffers when changing frequency */
    memset(g_ps_name, 0, sizeof(g_ps_name));
    memset(g_rt_buf, 0, sizeof(g_rt_buf));
    g_pi_code = 0;
    g_tp_flag = FALSE;
    g_ta_flag = FALSE;
    g_grp0_cnt = 0;
    g_grp2_cnt = 0;
    g_grp8_cnt = 0;
    g_line1[0] = 0;
    g_line2[0] = 0;
    g_last_step_tick = GetTickCount();

    if (!g_connected || g_com == INVALID_HANDLE_VALUE) return;
    step = (g_target_khz - 87500) / 100;
    BYTE cmd[6] = { 0xFF, 0x56, 0x02, (BYTE)(step & 0xFF), (BYTE)((0x58 + step) & 0xFF), 0x00 };
    WriteFile(g_com, cmd, sizeof(cmd), &wr, NULL);
}

static void gns_seek_up(void) {
    DWORD wr = 0;
    if (!g_connected || g_com == INVALID_HANDLE_VALUE) return;
    memset(g_ps_name, 0, sizeof(g_ps_name));
    memset(g_rt_buf, 0, sizeof(g_rt_buf));
    g_pi_code = 0;
    g_grp0_cnt = 0;
    g_grp2_cnt = 0;
    g_grp8_cnt = 0;
    g_line1[0] = 0;
    g_line2[0] = 0;
    const BYTE seek[] = { 0xFF, 0x56, 0x01, 0x57 };
    WriteFile(g_com, seek, sizeof(seek), &wr, NULL);
    g_last_step_tick = GetTickCount();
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

    gns_start_stream();
    Sleep(30);
    gns_tune_khz(g_target_khz);
}

static void open_tmc_port(void) {
    g_com = CreateFile(L"COM1:", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (g_com == INVALID_HANDLE_VALUE) {
        wsprintf(g_top_bar, L"COM1: Err %lu", GetLastError());
        g_connected = FALSE;
        return;
    }
    g_connected = TRUE;
    set_baud_and_wake(0); /* 19200 bps */
}
// === END SECTION 2 OF 5 ===




// === START SECTION 3 OF 5 ===
static const WCHAR* translate_tmc_event(UINT code) {
    if (code == 0) return L"TMC: Clear (0 incidents)";
    if (code >= 1 && code <= 150) return L"TMC: Congestion / Slow Queue";
    if (code >= 200 && code <= 399) return L"TMC: Accident / Hazard";
    if (code >= 400 && code <= 699) return L"TMC: Roadworks / Lane Closed";
    if (code >= 700 && code <= 999) return L"TMC: Slippery / Fog / Weather";
    return L"TMC: Alert Packet Active";
}

static void decode_rds_blocks(UINT blkA, UINT blkB, UINT blkC, UINT blkD) {
    UINT grp = (blkB >> 12) & 0x0F;
    BOOL verB = (blkB >> 11) & 0x01;
    g_tp_flag = ((blkB >> 10) & 0x01) ? TRUE : FALSE;
    g_ta_flag = ((blkB >> 4) & 0x01) ? TRUE : FALSE;
    if (blkA != 0) g_pi_code = blkA;

    if (grp == 0) {
        int seg = (blkB & 0x03) * 2;
        char c1 = (char)((blkD >> 8) & 0xFF);
        char c2 = (char)(blkD & 0xFF);
        g_grp0_cnt++;
        if (c1 >= 32 && c1 <= 126) g_ps_name[seg] = c1;
        if (c2 >= 32 && c2 <= 126) g_ps_name[seg + 1] = c2;
        g_ps_name[8] = 0;
    } else if (grp == 2) {
        int seg = (blkB & 0x0F) * (verB ? 2 : 4);
        char chars[4] = {
            (char)((blkC >> 8) & 0xFF), (char)(blkC & 0xFF),
            (char)((blkD >> 8) & 0xFF), (char)(blkD & 0xFF)
        };
        int k, lim = verB ? 2 : 4;
        g_grp2_cnt++;
        for (k = 0; k < lim && (seg + k) < 64; k++) {
            char ch = verB ? chars[k + 2] : chars[k];
            if (ch >= 32 && ch <= 126) g_rt_buf[seg + k] = ch;
        }
        g_rt_buf[64] = 0;
    } else if (grp == 8 && !verB) {
        UINT evt = blkC & 0x07FF;
        g_grp8_cnt++;
        wsprintf(g_line2, L"%s", translate_tmc_event(evt));
    }
}

static void refresh_honest_labels(void) {
    int disp_khz = (g_hw_khz >= 87500 && g_hw_khz <= 108000) ? g_hw_khz : g_target_khz;
    WCHAR wps[16] = {0}, wrt[72] = {0};
    int i, has_ps = 0, has_rt = 0;

    for (i = 0; i < 8; i++) {
        if (g_ps_name[i] > 32 && g_ps_name[i] <= 126) has_ps = 1;
    }
    for (i = 0; i < 64; i++) {
        if (g_rt_buf[i] > 32 && g_rt_buf[i] <= 126) has_rt = 1;
    }

    if (has_ps) {
        for (i = 0; i < 8; i++) if (g_ps_name[i] == 0) g_ps_name[i] = ' ';
        g_ps_name[8] = 0;
        MultiByteToWideChar(CP_ACP, 0, g_ps_name, -1, wps, 15);
        wsprintf(g_top_bar, L"%d.%d MHz  |  %s", disp_khz / 1000, (disp_khz % 1000) / 100, wps);
    } else {
        wsprintf(g_top_bar, L"%d.%d MHz", disp_khz / 1000, (disp_khz % 1000) / 100);
    }

    if (has_rt) {
        for (i = 0; i < 64; i++) if (g_rt_buf[i] == 0) g_rt_buf[i] = ' ';
        g_rt_buf[64] = 0;
        MultiByteToWideChar(CP_ACP, 0, g_rt_buf, -1, wrt, 70);
        wsprintf(g_line1, L"%s", wrt);
    } else {
        wsprintf(g_line1, L"RDS Groups RX: Name=%lu  Text=%lu  TMC=%lu",
                 g_grp0_cnt, g_grp2_cnt, g_grp8_cnt);
    }

    if (g_grp8_cnt == 0) {
        if (g_ta_flag) wsprintf(g_line2, L"Traffic Bulletin On Air (TA=1)");
        else if (g_tp_flag) wsprintf(g_line2, L"Traffic Station (TP=1) | TMC Groups: 0");
        else wsprintf(g_line2, L"Frames: %lu | PI: %04X | TP:%d TA:%d",
                      g_frames_ok, g_pi_code, g_tp_flag ? 1 : 0, g_ta_flag ? 1 : 0);
    }
    wsprintf(g_hw_info, L"%lu bps | %lu B", g_bauds[g_baud_idx], g_bytes_rx);
}

static void poll_tmc(void) {
    BYTE tmp[64];
    DWORD rd = 0;
    DWORD now = GetTickCount();
    int i;
    if (!g_connected || g_com == INVALID_HANDLE_VALUE) return;

    if (ReadFile(g_com, tmp, sizeof(tmp), &rd, NULL) && rd > 0) {
        g_bytes_rx += rd;
        for (i = 0; i < (int)rd; i++) {
            if (g_rx_len < 500) g_rx_buf[g_rx_len++] = tmp[i];
        }
        for (i = 0; i + 9 < g_rx_len; i++) {
            if (g_rx_buf[i] == 0xFF) {
                int raw_sig = g_rx_buf[i + 2] & 0x3F;
                g_signal = (raw_sig > 50) ? 100 : (raw_sig * 2);
                int f_mhz = 875 + g_rx_buf[i + 1];
                if (f_mhz >= 875 && f_mhz <= 1080) g_hw_khz = f_mhz * 100;
                g_frames_ok++;

                if (g_auto_scan && g_signal >= 30) g_auto_scan = FALSE;

                UINT blkA = ((UINT)g_rx_buf[i + 2] << 8) | g_rx_buf[i + 3];
                UINT blkB = ((UINT)g_rx_buf[i + 4] << 8) | g_rx_buf[i + 5];
                UINT blkC = ((UINT)g_rx_buf[i + 6] << 8) | g_rx_buf[i + 7];
                UINT blkD = ((UINT)g_rx_buf[i + 8] << 8) | g_rx_buf[i + 9];
                decode_rds_blocks(blkA, blkB, blkC, blkD);

                memmove(g_rx_buf, g_rx_buf + i + 10, g_rx_len - (i + 10));
                g_rx_len -= (i + 10);
                i = -1;
            }
        }
        if (g_rx_len >= 256) g_rx_len = 0;
    }

    refresh_honest_labels();

    if (g_auto_scan && g_signal < 30 && (now - g_last_step_tick) >= 2500) {
        gns_tune_khz(g_target_khz + 200);
    }
}
// === END SECTION 3 OF 5 ===




// === START SECTION 4 OF 5 ===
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
    HPEN pShadow = CreatePen(PS_SOLID, 1, RGB(6, 22, 48));
    HBRUSH bFill = CreateSolidBrush(RGB(13, 45, 92));
    HGDIOBJ op = SelectObject(dc, pShadow);
    HGDIOBJ ob = SelectObject(dc, bFill);
    RoundRect(dc, l, t, r, b, 12, 12);

    HPEN pRim = CreatePen(PS_SOLID, 1, RGB(125, 195, 250));
    SelectObject(dc, pRim);
    SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, l + 1, t + 1, r - 1, b - 1, 10, 10);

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

    HBRUSH bTop = CreateSolidBrush(active ? RGB(52, 148, 222) : RGB(28, 76, 138));
    RECT rTop = { r->left + 2, r->top + 2, r->right - 2, mid };
    FillRect(dc, &rTop, bTop);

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
// === END SECTION 4 OF 5 ===




// === START SECTION 5 OF 5 ===
static void draw_aero_ui(HDC dc, RECT *rc) {
    int y, i;
    WCHAR sig_txt[48];
    HFONT fBold = make_aero_font(12, TRUE);
    HFONT fReg  = make_aero_font(11, FALSE);
    HFONT fBtn  = make_aero_font(10, TRUE);

    for (y = 0; y < rc->bottom; y += 2) {
        int r = 7 + (y * 22) / rc->bottom;
        int g = 42 + (y * 78) / rc->bottom;
        int b = 98 + (y * 115) / rc->bottom;
        HBRUSH br = CreateSolidBrush(RGB(r, g, b));
        RECT row = { 0, y, rc->right, y + 2 };
        FillRect(dc, &row, br);
        DeleteObject(br);
    }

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

    HBRUSH bOrb = CreateSolidBrush((g_signal >= 25) ? RGB(70, 240, 135) : RGB(255, 195, 65));
    HPEN pOrb = CreatePen(PS_SOLID, 1, RGB(220, 250, 255));
    SelectObject(dc, bOrb);
    SelectObject(dc, pOrb);
    Ellipse(dc, 8, 7, 18, 17);
    DeleteObject(bOrb);
    DeleteObject(pOrb);

    SetBkMode(dc, TRANSPARENT);
    HFONT of = (HFONT)SelectObject(dc, fBold);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT rtitle = { 24, 2, rc->right - 8, 23 };
    DrawText(dc, g_top_bar, -1, &rtitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    draw_aero_card(dc, 8, 30, rc->right - 8, 84);
    wsprintf(sig_txt, L"Signal Quality: %d%%", g_signal);
    RECT rs1 = { 16, 33, 155, 50 };
    SetTextColor(dc, RGB(155, 240, 190));
    DrawText(dc, sig_txt, -1, &rs1, DT_LEFT | DT_SINGLELINE);

    SelectObject(dc, fReg);
    RECT rs2 = { 150, 34, rc->right - 16, 50 };
    SetTextColor(dc, RGB(175, 220, 255));
    DrawText(dc, g_hw_info, -1, &rs2, DT_RIGHT | DT_SINGLELINE);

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

    draw_aero_card(dc, 8, 90, rc->right - 8, 194);
    SelectObject(dc, fBold);
    RECT rt1 = { 16, 96, rc->right - 16, 138 };
    SetTextColor(dc, RGB(255, 255, 255));
    DrawText(dc, g_line1, -1, &rt1, DT_LEFT | DT_WORDBREAK);

    HPEN pDiv = CreatePen(PS_SOLID, 1, RGB(55, 115, 175));
    SelectObject(dc, pDiv);
    MoveToEx(dc, 16, 141, NULL);
    LineTo(dc, rc->right - 16, 141);
    DeleteObject(pDiv);

    SelectObject(dc, fReg);
    RECT rt2 = { 16, 146, rc->right - 16, 188 };
    SetTextColor(dc, RGB(255, 230, 125));
    DrawText(dc, g_line2, -1, &rt2, DT_LEFT | DT_WORDBREAK);

    RECT b1 = { 6,   201, 55,  233 };
    RECT b2 = { 58,  201, 107, 233 };
    RECT b3 = { 110, 201, 158, 233 };
    RECT b4 = { 161, 201, 212, 233 };
    RECT b5 = { 215, 201, 261, 233 };
    RECT b6 = { 264, 201, 314, 233 };
    draw_aero_pill(dc, &b1, L"97.1",  g_target_khz == 97100, fBtn);
    draw_aero_pill(dc, &b2, L"105.5", g_target_khz == 105500, fBtn);
    draw_aero_pill(dc, &b3, L"SEEK",  FALSE, fBtn);
    draw_aero_pill(dc, &b4, L"AUTO",  g_auto_scan, fBtn);
    draw_aero_pill(dc, &b5, L"BAUD",  FALSE, fBtn);
    draw_aero_pill(dc, &b6, L"HOME",  FALSE, fBtn);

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
            if (x < 57) { g_auto_scan = FALSE; gns_tune_khz(97100); }
            else if (x < 109) { g_auto_scan = FALSE; gns_tune_khz(105500); }
            else if (x < 160) { g_auto_scan = FALSE; gns_seek_up(); }
            else if (x < 214) { g_auto_scan = !g_auto_scan; g_last_step_tick = GetTickCount(); }
            else if (x < 263) set_baud_and_wake(g_baud_idx + 1);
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
// === END SECTION 5 OF 5 ===
