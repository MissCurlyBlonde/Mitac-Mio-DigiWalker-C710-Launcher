// === START SECTION 1 OF 3 ===
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef struct { UINT cLeds; } NLED_COUNT_INFO_T;
typedef struct { UINT LedNum; INT OffOnBlink; LONG TotalCycleTime; LONG OnTime; LONG OffTime; INT MetaCycleOn; INT MetaCycleOff; } NLED_SETTINGS_INFO_T;
typedef BOOL (WINAPI *PFN_NLED_GET)(UINT, void*);
typedef BOOL (WINAPI *PFN_NLED_SET)(UINT, void*);
typedef int  (WINAPI *PFN_BTH_GET)(DWORD*);
typedef UINT (WINAPI *PFN_WAV_NUM)(void);
typedef UINT (WINAPI *PFN_WAV_GETVOL)(HWAVEOUT, LPDWORD);

static HWND g_hwnd = NULL;
static FILE *g_log = NULL;
static WCHAR g_last_key[128] = L"Press Volume, Menu, or Side buttons now...";
static WCHAR g_bench_summary[160] = L"Running benchmarks...";
static int g_led_count = -1;
static int g_bth_mode = -1;
static DWORD g_vol = 0;

static void log_line(const char *s) {
    if (g_log) {
        fprintf(g_log, "%s\r\n", s);
        fflush(g_log);
    }
}

static void open_report_file(void) {
    g_log = fopen("\\Storage Card\\C710_Device_Capabilities.txt", "wb");
    if (!g_log) g_log = fopen("\\C710_Device_Capabilities.txt", "wb");
    log_line("==========================================================");
    log_line("  MITAC MIO DIGIWALKER C710 - DEEP HARDWARE & BENCHMARK");
    log_line("==========================================================\r\n");
}

static void probe_system_and_drivers(void) {
    char buf[512];
    OSVERSIONINFO osv;
    SYSTEM_INFO si;
    MEMORYSTATUS ms;
    HKEY hk;
    DWORD idx = 0, name_len, val_type, val_len;
    WCHAR sub[128], drv_name[64], drv_key[128];
    WIN32_FIND_DATA fd;
    HANDLE hf;

    memset(&osv, 0, sizeof(osv));
    osv.dwOSVersionInfoSize = sizeof(osv);
    GetVersionEx(&osv);
    GetSystemInfo(&si);
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);

    log_line("[1] SYSTEM, CPU & MEMORY");
    sprintf(buf, "  WinCE Version: %lu.%lu (Build %lu)", osv.dwMajorVersion, osv.dwMinorVersion, osv.dwBuildNumber);
    log_line(buf);
    sprintf(buf, "  CPU Architecture: %u | Processor Type: %lu | Page Size: %lu",
            si.wProcessorArchitecture, si.dwProcessorType, si.dwPageSize);
    log_line(buf);
    sprintf(buf, "  Physical RAM: %lu KB free / %lu KB total (%lu%% in use)",
            ms.dwAvailPhys / 1024, ms.dwTotalPhys / 1024, ms.dwMemoryLoad);
    log_line(buf);
    sprintf(buf, "  Screen Resolution: %d x %d", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    log_line(buf);
    log_line("");

    log_line("[2] ACTIVE HARDWARE DRIVERS (HKLM\\Drivers\\Active)");
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, L"Drivers\\Active", 0, 0, &hk) == ERROR_SUCCESS) {
        while (1) {
            name_len = 128;
            if (RegEnumKeyEx(hk, idx++, sub, &name_len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            HKEY hsub;
            if (RegOpenKeyEx(hk, sub, 0, 0, &hsub) == ERROR_SUCCESS) {
                drv_name[0] = 0; drv_key[0] = 0;
                val_len = sizeof(drv_name);
                RegQueryValueEx(hsub, L"Name", NULL, &val_type, (LPBYTE)drv_name, &val_len);
                val_len = sizeof(drv_key);
                RegQueryValueEx(hsub, L"Key", NULL, &val_type, (LPBYTE)drv_key, &val_len);
                sprintf(buf, "  Active[%ls]: Name='%ls' | Key='%ls'", sub, drv_name, drv_key);
                log_line(buf);
                RegCloseKey(hsub);
            }
        }
        RegCloseKey(hk);
    }
    log_line("");

    log_line("[3] OEM FILES IN \\Windows\\ (Mio / LED / BTH / GPS / Audio / Power)");
    hf = FindFirstFile(L"\\Windows\\*.*", &fd);
    if (hf != INVALID_HANDLE_VALUE) {
        do {
            char fname[260];
            WideCharToMultiByte(CP_ACP, 0, fd.cFileName, -1, fname, sizeof(fname), NULL, NULL);
            if (strstr(fname, "Mio") || strstr(fname, "mio") || strstr(fname, "LED") || strstr(fname, "led") ||
                strstr(fname, "Bth") || strstr(fname, "bth") || strstr(fname, "GPS") || strstr(fname, "gps") ||
                strstr(fname, "Key") || strstr(fname, "Btn") || strstr(fname, "Wav") || strstr(fname, "Pwr") ||
                strstr(fname, "Backlight") || strstr(fname, "GPIO")) {
                sprintf(buf, "  \\Windows\\%s (%lu bytes)", fname, fd.nFileSizeLow);
                log_line(buf);
            }
        } while (FindNextFile(hf, &fd));
        FindClose(hf);
    }
    log_line("");
}
// === END SECTION 1 OF 3 ===




// === START SECTION 2 OF 3 ===
static void probe_leds_audio_radio(void) {
    char buf[256];
    HMODULE hCore = LoadLibrary(L"coredll.dll");
    HMODULE hBth = LoadLibrary(L"btdrt.dll");
    PFN_NLED_GET pNLedGet = hCore ? (PFN_NLED_GET)GetProcAddress(hCore, L"NLedGetDeviceInfo") : NULL;
    PFN_NLED_SET pNLedSet = hCore ? (PFN_NLED_SET)GetProcAddress(hCore, L"NLedSetDevice") : NULL;
    PFN_WAV_NUM pWavNum = hCore ? (PFN_WAV_NUM)GetProcAddress(hCore, L"waveOutGetNumDevs") : NULL;
    PFN_WAV_GETVOL pWavVol = hCore ? (PFN_WAV_GETVOL)GetProcAddress(hCore, L"waveOutGetVolume") : NULL;
    PFN_BTH_GET pBthGet = hBth ? (PFN_BTH_GET)GetProcAddress(hBth, L"BthGetMode") : NULL;

    log_line("[4] PHYSICAL LED & BLUETOOTH RADIO PROBE");
    if (pNLedGet) {
        NLED_COUNT_INFO_T ci;
        memset(&ci, 0, sizeof(ci));
        if (pNLedGet(0, &ci)) {
            g_led_count = (int)ci.cLeds;
            sprintf(buf, "  NLedGetDeviceInfo SUCCESS: cLeds = %u", ci.cLeds);
            log_line(buf);
            if (pNLedSet) {
                UINT i;
                for (i = 0; i < ci.cLeds && i < 4; i++) {
                    NLED_SETTINGS_INFO_T si;
                    memset(&si, 0, sizeof(si));
                    si.LedNum = i;
                    si.OffOnBlink = 1;
                    BOOL ok1 = pNLedSet(2, &si);
                    Sleep(350);
                    si.OffOnBlink = 0;
                    BOOL ok0 = pNLedSet(2, &si);
                    sprintf(buf, "  -> Tested LED #%u toggle: ON=%d, OFF=%d", i, ok1, ok0);
                    log_line(buf);
                }
            }
        } else {
            sprintf(buf, "  NLedGetDeviceInfo returned FALSE (err=%lu)", GetLastError());
            log_line(buf);
        }
    } else {
        log_line("  NLedGetDeviceInfo NOT exported in coredll.dll");
    }

    if (pBthGet) {
        DWORD mode = 0;
        int r = pBthGet(&mode);
        g_bth_mode = (r == 0) ? (int)mode : -1;
        sprintf(buf, "  Bluetooth BthGetMode: ret=%d, mode=%lu (0=Off, 1=Connectable, 2=Discoverable)", r, mode);
        log_line(buf);
    } else {
        log_line("  btdrt.dll / BthGetMode not available");
    }
    log_line("");

    log_line("[5] AUDIO & VOLUME CONTROL PROBE");
    if (pWavNum && pWavVol) {
        UINT devs = pWavNum();
        DWORD vol = 0;
        UINT vr = pWavVol(NULL, &vol);
        g_vol = vol;
        sprintf(buf, "  waveOut devices=%u | waveOutGetVolume ret=%u | raw=0x%08lX (L=0x%04X, R=0x%04X)",
                devs, vr, vol, LOWORD(vol), HIWORD(vol));
        log_line(buf);
    }
    log_line("");

    if (hBth) FreeLibrary(hBth);
    if (hCore) FreeLibrary(hCore);
}

static void run_benchmarks(void) {
    char buf[256];
    DWORD t0, dt, i;
    volatile DWORD acc = 0;
    BYTE *b1, *b2;
    HDC sdc, mdc;
    HBITMAP bmp, oldb;
    int w = GetSystemMetrics(SM_CXSCREEN);
    int h = GetSystemMetrics(SM_CYSCREEN);
    DWORD cpu_mops = 0, ram_mbs = 0, fps = 0, sd_w_kbs = 0, sd_r_kbs = 0;
    HKEY hk;

    log_line("[6] REAL-WORLD HARDWARE BENCHMARKS");

    /* 1. CPU Integer Loop (5 million iterations) */
    t0 = GetTickCount();
    for (i = 1; i <= 5000000UL; i++) {
        acc += (i ^ (i >> 3)) * 17UL;
    }
    dt = GetTickCount() - t0;
    if (dt == 0) dt = 1;
    cpu_mops = (5000UL / dt);
    sprintf(buf, "  1) CPU Integer Benchmark:  %lu ms for 5M ops (~%lu MOPS, check=0x%08lX)", dt, cpu_mops, acc);
    log_line(buf);

    /* 2. RAM Memory Bandwidth (64 passes of 512 KB = 32 MB copied) */
    b1 = (BYTE*)malloc(512 * 1024);
    b2 = (BYTE*)malloc(512 * 1024);
    if (b1 && b2) {
        memset(b1, 0x5A, 512 * 1024);
        t0 = GetTickCount();
        for (i = 0; i < 64; i++) {
            memcpy(b2, b1, 512 * 1024);
        }
        dt = GetTickCount() - t0;
        if (dt == 0) dt = 1;
        ram_mbs = (32UL * 1000UL) / dt;
        sprintf(buf, "  2) RAM Copy Throughput:    32 MB in %lu ms (~%lu MB/s)", dt, ram_mbs);
        log_line(buf);
    }
    if (b1) free(b1);
    if (b2) free(b2);

    /* 3. LCD Screen Blit Speed (60 full-screen 320x240 BitBlts) */
    sdc = GetDC(NULL);
    mdc = CreateCompatibleDC(sdc);
    bmp = CreateCompatibleBitmap(sdc, w, h);
    oldb = (HBITMAP)SelectObject(mdc, bmp);
    PatBlt(mdc, 0, 0, w, h, BLACKNESS);
    t0 = GetTickCount();
    for (i = 0; i < 60; i++) {
        BitBlt(sdc, 0, 0, w, h, mdc, 0, 0, SRCCOPY);
    }
    dt = GetTickCount() - t0;
    if (dt == 0) dt = 1;
    fps = (60UL * 1000UL) / dt;
    sprintf(buf, "  3) GDI Screen Blit Speed:  60 frames (%dx%d) in %lu ms (~%lu FPS)", w, h, dt, fps);
    log_line(buf);
    SelectObject(mdc, oldb);
    DeleteObject(bmp);
    DeleteDC(mdc);
    ReleaseDC(NULL, sdc);

    /* 4. Storage Card Read/Write Speed (256 KB temporary file) */
    b1 = (BYTE*)malloc(256 * 1024);
    if (b1) {
        HANDLE hf;
        DWORD rw = 0;
        memset(b1, 0xA5, 256 * 1024);
        t0 = GetTickCount();
        hf = CreateFile(L"\\Storage Card\\_c710_bench.tmp", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hf != INVALID_HANDLE_VALUE) {
            WriteFile(hf, b1, 256 * 1024, &rw, NULL);
            FlushFileBuffers(hf);
            CloseHandle(hf);
            dt = GetTickCount() - t0;
            if (dt == 0) dt = 1;
            sd_w_kbs = (256UL * 1000UL) / dt;

            t0 = GetTickCount();
            hf = CreateFile(L"\\Storage Card\\_c710_bench.tmp", GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (hf != INVALID_HANDLE_VALUE) {
                ReadFile(hf, b1, 256 * 1024, &rw, NULL);
                CloseHandle(hf);
                dt = GetTickCount() - t0;
                if (dt == 0) dt = 1;
                sd_r_kbs = (256UL * 1000UL) / dt;
            }
            DeleteFile(L"\\Storage Card\\_c710_bench.tmp");
            sprintf(buf, "  4) Storage Card I/O:       Write ~%lu KB/s | Read ~%lu KB/s", sd_w_kbs, sd_r_kbs);
            log_line(buf);
        } else {
            log_line("  4) Storage Card I/O:       Skipped (card busy or write-protected)");
        }
        free(b1);
    }

    /* 5. Backlight Registry Settings */
    if (RegOpenKeyEx(HKEY_CURRENT_USER, L"ControlPanel\\Backlight", 0, 0, &hk) == ERROR_SUCCESS) {
        DWORD bat_lvl = 0, ac_lvl = 0, sz = sizeof(DWORD);
        RegQueryValueEx(hk, L"Brightness", NULL, NULL, (LPBYTE)&bat_lvl, &sz);
        sz = sizeof(DWORD);
        RegQueryValueEx(hk, L"ACBrightness", NULL, NULL, (LPBYTE)&ac_lvl, &sz);
        sprintf(buf, "  5) Backlight Levels:       Battery=%lu | AC Power=%lu", bat_lvl, ac_lvl);
        log_line(buf);
        RegCloseKey(hk);
    }

    wsprintf(g_bench_summary, L"CPU: %lu MOPS | RAM: %lu MB/s | LCD: %lu FPS\nSD Write: %lu KB/s | SD Read: %lu KB/s",
             cpu_mops, ram_mbs, fps, sd_w_kbs, sd_r_kbs);
    log_line("");
    log_line("[7] LIVE HARDWARE BUTTON LOG (Press physical buttons now)");
}
// === END SECTION 2 OF 3 ===




// === START SECTION 3 OF 3 ===
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    char buf[256];
    switch (msg) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        UINT sc = (lp >> 16) & 0xFF;
        wsprintf(g_last_key, L"KEY DOWN: VK=0x%02X (%d)  Scan=0x%02X", (UINT)wp, (int)wp, sc);
        sprintf(buf, "  WM_KEYDOWN: VK=0x%02X (%d) | Scan=0x%02X | lParam=0x%08lX", (UINT)wp, (int)wp, sc, (DWORD)lp);
        log_line(buf);
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP: {
        UINT sc = (lp >> 16) & 0xFF;
        sprintf(buf, "  WM_KEYUP:   VK=0x%02X (%d) | Scan=0x%02X", (UINT)wp, (int)wp, sc);
        log_line(buf);
        return 0;
    }
    case WM_HOTKEY: {
        sprintf(buf, "  WM_HOTKEY:  id=%d | mod=0x%04X | vk=0x%04X", (int)wp, LOWORD(lp), HIWORD(lp));
        log_line(buf);
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int y = HIWORD(lp);
        if (y >= 175) {
            log_line("\r\n=== PROBE & BENCHMARK FINISHED BY USER ===");
            if (g_log) { fclose(g_log); g_log = NULL; }
            PostQuitMessage(0);
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        WCHAR info[512];
        GetClientRect(hwnd, &rc);
        FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(0, 230, 180));
        DrawText(dc, L"MIO C710 HARDWARE PROBE & BENCHMARK", -1, &rc, DT_CENTER | DT_TOP);

        SetTextColor(dc, RGB(255, 255, 255));
        wsprintf(info, L"\n\nLEDs: %d | BT: %d | Vol: 0x%04X\n%s\n\n%s",
                 g_led_count, g_bth_mode, LOWORD(g_vol), g_bench_summary, g_last_key);
        DrawText(dc, info, -1, &rc, DT_CENTER | DT_WORDBREAK);

        RECT btn = { 30, 180, rc.right - 30, 225 };
        FillRect(dc, &btn, (HBRUSH)GetStockObject(DKGRAY_BRUSH));
        SetTextColor(dc, RGB(255, 220, 80));
        DrawText(dc, L"TAP HERE TO SAVE REPORT & EXIT", -1, &btn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        if (g_log) { fclose(g_log); g_log = NULL; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    WNDCLASS wc;
    MSG msg;
    int vk;

    open_report_file();
    probe_system_and_drivers();
    probe_leds_audio_radio();
    run_benchmarks();

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710HWProbeClass";
    RegisterClass(&wc);

    g_hwnd = CreateWindow(L"C710HWProbeClass", L"C710 HW Probe", WS_VISIBLE,
                          0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                          NULL, NULL, hInst, NULL);

    for (vk = 0x70; vk <= 0xCF; vk++) {
        RegisterHotKey(g_hwnd, vk, 0, vk);
        RegisterHotKey(g_hwnd, 0x1000 + vk, MOD_WIN, vk);
    }

    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
// === END SECTION 3 OF 3 ===
