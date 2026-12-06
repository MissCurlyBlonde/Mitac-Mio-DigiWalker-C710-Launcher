// === START SECTION 1 OF 4 ===
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>

#ifndef CLEARTYPE_QUALITY
#define CLEARTYPE_QUALITY 5
#endif

static HWND g_hwnd = NULL;
static HANDLE g_com = INVALID_HANDLE_VALUE;
static FILE *g_cap = NULL;
static BOOL g_connected = FALSE;
static BOOL g_spkr_force = TRUE;
static BOOL g_auto_scan = FALSE;
static DWORD g_bytes_rx = 0;
static DWORD g_frames_ok = 0;
static DWORD g_last_step_tick = 0;
static int g_signal = 0;
static int g_baud_idx = 0;
static int g_hw_khz = 0;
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

static WCHAR g_top_bar[64] = L"--.- MHz";
static WCHAR g_hw_info[64] = L"19200 bps | 0 B";
static WCHAR g_line1[128]  = L"";
static WCHAR g_line2[128]  = L"";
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
// === END SECTION 1 OF 4 ===




// === START SECTION 2 OF 4 ===
static void gns_start_stream(void) {
    DWORD wr = 0;
    if (g_com == INVALID_HANDLE_VALUE) return;
    EscapeCommFunction(g_com, SETDTR);
    EscapeCommFunction(g_com, SETRTS);
    Sleep(30);
    const BYTE start_cmd[] = { 0xFF, 0x56, 0x78, 0x78 };
    WriteFile(g_com, start_cmd, sizeof(start_cmd), &wr, NULL);
}

static void gns_tune_khz(int khz) {
    DWORD wr = 0;
    int step;
    if (khz < 87500) khz = 108000;
    if (khz > 108000) khz = 87500;
    g_target_khz = khz;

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
    Sleep(35);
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
    g_cap = fopen("\\Storage Card\\gns_capture.bin", "wb");
    set_baud_and_wake(0); /* Native 19200 bps */
}
// === END SECTION 2 OF 4 ===




// === START SECTION 3 OF 4 ===
static char clean_rds_char(BYTE b) {
    if (b >= 0x20 && b <= 0x7E) return (char)b;
    return ' ';
}

static void decode_rds_blocks(UINT blkA, UINT blkB, UINT blkC, UINT blkD) {
    UINT grp_type = (blkB >> 12) & 0x0F;
    BOOL ver_b    = (blkB & 0x0800) != 0;

    if (blkA != 0) g_pi_code = blkA;
    g_tp_flag = (blkB & 0x0400) != 0;

    if (grp_type == 0) {
        int seg = (blkB & 0x03) * 2;
        g_ta_flag = (blkB & 0x0010) != 0;
        g_ps_name[seg]     = clean_rds_char((BYTE)(blkD >> 8));
        g_ps_name[seg + 1] = clean_rds_char((BYTE)(blkD & 0xFF));
        g_ps_name[8] = 0;
        g_grp0_cnt++;
    } else if (grp_type == 2) {
        g_grp2_cnt++;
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
        g_grp8_cnt++;
        UINT evt = blkC & 0x07FF;
        UINT loc = blkD;
        wsprintf(g_line2, L"TMC 8A | Evt:%u Loc:%u (C:%04X D:%04X)", evt, loc, blkC, blkD);
    }
}

static void refresh_display_strings(void) {
    WCHAR psW[16] = L"";
    WCHAR rtW[80] = L"";
    int disp_khz = (g_hw_khz >= 87500 && g_hw_khz <= 108000) ? g_hw_khz : g_target_khz;

    if (g_ps_name[0] != 0) MultiByteToWideChar(CP_ACP, 0, g_ps_name, -1, psW, 16);
    if (g_rt_buf[0]  != 0) MultiByteToWideChar(CP_ACP, 0, g_rt_buf,  -1, rtW, 78);

    if (psW[0] != 0) {
        wsprintf(g_top_bar, L"%d.%d MHz [%s] PI:%04X", disp_khz / 1000, (disp_khz % 1000) / 100, psW, g_pi_code);
    } else if (g_pi_code != 0) {
        wsprintf(g_top_bar, L"%d.%d MHz [PI:%04X]", disp_khz / 1000, (disp_khz % 1000) / 100, g_pi_code);
    } else {
        wsprintf(g_top_bar, L"%d.%d MHz", disp_khz / 1000, (disp_khz % 1000) / 100);
    }

    wsprintf(g_hw_info, L"%lu bps | Sig:%d | Frm:%lu | %luB",
             g_bauds[g_baud_idx], g_signal, g_frames_ok, g_bytes_rx);

    if (rtW[0] != 0) {
        wsprintf(g_line1, L"RT: %s", rtW);
    } else if (g_grp0_cnt > 0 || g_grp8_cnt > 0) {
        wsprintf(g_line1, L"RDS G0:%lu G2:%lu TMC(8A):%lu %s%s",
                 g_grp0_cnt, g_grp2_cnt, g_grp8_cnt,
                 g_tp_flag ? L"[TP]" : L"", g_ta_flag ? L"[TA]" : L"");
    }
}

static void process_gns_stream(void) {
    int i = 0;
    while (i < g_rx_len) {
        if (g_rx_buf[i] == 0xFF) {
            if (g_rx_len - i < 11) break;
            if (g_rx_buf[i + 1] == 0x56) {
                /* Command echo */
                i += 4;
                continue;
            }
            BYTE f_step = g_rx_buf[i + 1];
            BYTE sig    = g_rx_buf[i + 2];
            if (f_step <= 205) g_hw_khz = 87500 + ((int)f_step * 100);
            g_signal = (int)(sig & 0x3F);

            UINT blkA = ((UINT)g_rx_buf[i + 3] << 8) | g_rx_buf[i + 4];
            UINT blkB = ((UINT)g_rx_buf[i + 5] << 8) | g_rx_buf[i + 6];
            UINT blkC = ((UINT)g_rx_buf[i + 7] << 8) | g_rx_buf[i + 8];
            UINT blkD = ((UINT)g_rx_buf[i + 9] << 8) | g_rx_buf[i + 10];

            g_frames_ok++;
            decode_rds_blocks(blkA, blkB, blkC, blkD);
            i += 11;
        } else {
            /* Printable ASCII ID string (e.g. GNS V51) */
            if (g_rx_buf[i] >= 0x20 && g_rx_buf[i] <= 0x7E) {
                int start = i;
                char tmp[64];
                int n = 0;
                while (i < g_rx_len && g_rx_buf[i] >= 0x20 && g_rx_buf[i] <= 0x7E && n < 60) {
                    tmp[n++] = (char)g_rx_buf[i++];
                }
                tmp[n] = 0;
                if (n >= 4) {
                    MultiByteToWideChar(CP_ACP, 0, tmp, -1, g_line2, 120);
                }
            } else {
                i++;
            }
        }
    }
    if (i > 0) {
        if (i < g_rx_len) memmove(g_rx_buf, g_rx_buf + i, g_rx_len - i);
        g_rx_len -= i;
    }
    refresh_display_strings();
}

static void poll_tmc_port(void) {
    BYTE tmp[128];
    DWORD rd = 0;
    if (!g_connected || g_com == INVALID_HANDLE_VALUE) return;

    if (ReadFile(g_com, tmp, sizeof(tmp), &rd, NULL) && rd > 0) {
        g_bytes_rx += rd;
        if (g_cap) {
            fwrite(tmp, 1, rd, g_cap);
            fflush(g_cap);
        }
        int copy_n = (int)rd;
        if (g_rx_len + copy_n > (int)sizeof(g_rx_buf)) {
            g_rx_len = 0;
            if (copy_n > (int)sizeof(g_rx_buf)) copy_n = sizeof(g_rx_buf);
        }
        memcpy(g_rx_buf + g_rx_len, tmp, copy_n);
        g_rx_len += copy_n;
        process_gns_stream();
    } else if (g_auto_scan && (GetTickCount() - g_last_step_tick > 1800)) {
        if (g_grp8_cnt > 0 || g_grp0_cnt > 2) {
            g_auto_scan = FALSE;
        } else {
            gns_tune_khz(g_target_khz + 200);
        }
    }
}
// === END SECTION 3 OF 4 ===




// === START SECTION 4 OF 4 ===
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
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(90, 105, 130));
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

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        open_tmc_port();
        if (g_spkr_force) force_internal_speaker();
        SetTimer(hwnd, 1, 150, NULL);
        return 0;

    case WM_TIMER:
        poll_tmc_port();
        if (g_spkr_force) force_internal_speaker();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_LBUTTONDOWN: {
        int x = LOWORD(lp), y = HIWORD(lp);
        if (y >= 175 && y <= 232) {
            if (x < 54) {
                g_auto_scan = FALSE;
                gns_tune_khz(g_target_khz - 100);
            } else if (x < 108) {
                g_auto_scan = FALSE;
                gns_tune_khz(g_target_khz + 100);
            } else if (x < 162) {
                g_auto_scan = FALSE;
                gns_seek_up();
            } else if (x < 216) {
                g_auto_scan = !g_auto_scan;
                g_last_step_tick = GetTickCount();
            } else if (x < 268) {
                set_baud_and_wake(g_baud_idx + 1);
            } else {
                g_spkr_force = !g_spkr_force;
                if (g_spkr_force) force_internal_speaker();
            }
            refresh_display_strings();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc, box;
        GetClientRect(hwnd, &rc);

        HBRUSH bg = CreateSolidBrush(RGB(14, 18, 28));
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);

        SetBkMode(hdc, TRANSPARENT);
        HFONT fBig = make_ce_font(21, FW_BOLD);
        HFONT fMed = make_ce_font(14, FW_NORMAL);
        HFONT fBtn = make_ce_font(13, FW_BOLD);

        SetRect(&box, 8, 6, 312, 34);
        SelectObject(hdc, fBig);
        SetTextColor(hdc, RGB(0, 230, 140));
        DrawText(hdc, g_top_bar, -1, &box, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SetRect(&box, 8, 36, 312, 56);
        SelectObject(hdc, fMed);
        SetTextColor(hdc, RGB(140, 200, 255));
        DrawText(hdc, g_hw_info, -1, &box, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        SetRect(&box, 8, 60, 312, 114);
        SetTextColor(hdc, RGB(255, 230, 120));
        DrawText(hdc, g_line1, -1, &box, DT_LEFT | DT_WORDBREAK);

        SetRect(&box, 8, 118, 312, 170);
        SetTextColor(hdc, RGB(220, 230, 245));
        DrawText(hdc, g_line2, -1, &box, DT_LEFT | DT_WORDBREAK);

        RECT b1 = {  4, 176,  52, 232 }, b2 = {  56, 176, 104, 232 };
        RECT b3 = { 108, 176, 158, 232 }, b4 = { 162, 176, 212, 232 };
        RECT b5 = { 216, 176, 266, 232 }, b6 = { 270, 176, 316, 232 };

        draw_btn(hdc, &b1, RGB(40, 75, 130),  L"-0.1", fBtn);
        draw_btn(hdc, &b2, RGB(40, 75, 130),  L"+0.1", fBtn);
        draw_btn(hdc, &b3, RGB(35, 115, 85),  L"SEEK", fBtn);
        draw_btn(hdc, &b4, g_auto_scan ? RGB(190, 110, 20) : RGB(45, 95, 115), L"SCAN", fBtn);
        draw_btn(hdc, &b5, RGB(95, 65, 135),  L"BAUD", fBtn);
        draw_btn(hdc, &b6, g_spkr_force ? RGB(35, 125, 65) : RGB(145, 45, 45), L"SPKR", fBtn);

        DeleteObject(fBig);
        DeleteObject(fMed);
        DeleteObject(fBtn);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        if (g_cap) { fclose(g_cap); g_cap = NULL; }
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
    wc.lpszClassName = L"C710_TMC_REAL";
    RegisterClass(&wc);

    g_hwnd = CreateWindow(L"C710_TMC_REAL", L"Mio C710 RDS/TMC",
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
// === END SECTION 4 OF 4 ===
