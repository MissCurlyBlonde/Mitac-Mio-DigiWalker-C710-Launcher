/*
 * C710_DeepProbe_v3.c
 * Deep-Kernel & Silicon Forensic Probe for MiTAC Mio C710 DigiWalker
 * Target: Windows CE 4.2 (Build 1088), Samsung S3C2440A ARM920T, cegcc
 * Build: arm-mingw32ce-gcc -O2 -static-libgcc -o out/C710_DeepProbe_v3.exe C710_DeepProbe_v3.c
 */

#include <windows.h>
#include <commctrl.h>
#include <string.h>
#include <wchar.h>
#include <stdarg.h>

#define IDC_BTN_TAB_BUS    2001
#define IDC_BTN_TAB_PE     2002
#define IDC_BTN_TAB_IO     2003
#define IDC_BTN_RUN        2004
#define IDC_BTN_SAVE       2005
#define IDC_BTN_EXIT       2006

#define MAX_LOG_LINES      160
#define MAX_EXPORTS_SHOWN  28

/* Windows CE Kernel / OAL constants */
#ifndef KDATA_BASE
#define KDATA_BASE         0xFFFFC800UL
#endif

#ifndef PAGE_PHYSICAL
#define PAGE_PHYSICAL      0x400
#endif

#ifndef FILE_DEVICE_HAL
#define FILE_DEVICE_HAL 0x00000101
#endif

#ifndef CTL_CODE
#define CTL_CODE(DeviceType, Function, Method, Access) \
    (((DeviceType) << 16) | ((Access) << 14) | ((Function) << 2) | (Method))
#endif

#ifndef METHOD_BUFFERED
#define METHOD_BUFFERED 0
#endif

#ifndef FILE_ANY_ACCESS
#define FILE_ANY_ACCESS 0
#endif

#ifndef IOCTL_HAL_GET_DEVICE_INFO
#define IOCTL_HAL_GET_DEVICE_INFO CTL_CODE(FILE_DEVICE_HAL, 27, METHOD_BUFFERED, FILE_ANY_ACCESS)
#endif

/* Dynamic kernel/hal function types (cegcc user-mode safe) */
typedef BOOL  (WINAPI *PFN_VirtualCopy)(LPVOID, LPVOID, DWORD, DWORD);
typedef LPVOID(WINAPI *PFN_MmMapIoSpace)(LARGE_INTEGER, ULONG, BOOLEAN);
typedef void  (WINAPI *PFN_MmUnmapIoSpace)(PVOID, ULONG);
typedef BOOL  (WINAPI *PFN_KernelIoControl)(DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD);

static PFN_VirtualCopy       g_pVirtualCopy = NULL;
static PFN_MmMapIoSpace      g_pMmMapIoSpace = NULL;
static PFN_MmUnmapIoSpace    g_pMmUnmapIoSpace = NULL;
static PFN_KernelIoControl   g_pKernelIoControl = NULL;

enum {
    TAB_BUS = 0,
    TAB_PE  = 1,
    TAB_IO  = 2
};

typedef struct {
    const wchar_t* name;
    DWORD physAddr;
    DWORD reg0Offset;
    DWORD reg1Offset;
    const wchar_t* reg0Label;
    const wchar_t* reg1Label;
} S3cBlockSpec;

static const S3cBlockSpec g_s3cBlocks[] = {
    { L"MEMCTL", 0x48000000UL, 0x00, 0x04, L"BWSCON",    L"BANKCON0"  },
    { L"INTCTL", 0x4A000000UL, 0x00, 0x08, L"SRCPND",    L"INTMSK"    },
    { L"DMACTR", 0x4B000000UL, 0x00, 0x20, L"DISRC0",    L"DMASKTRIG0"},
    { L"NANDFC", 0x4E000000UL, 0x00, 0x04, L"NFCONF",    L"NFCONT"    },
    { L"PWMTMR", 0x51000000UL, 0x00, 0x04, L"TCFG0",     L"TCFG1"     },
    { L"IISAUD", 0x55000000UL, 0x00, 0x04, L"IISCON",    L"IISMOD"    },
    { L"GPIO_B", 0x56000000UL, 0x10, 0x14, L"GPBCON",    L"GPBDAT"    },
    { L"GPIO_G", 0x56000000UL, 0x60, 0x64, L"GPGCON",    L"GPGDAT"    },
    { L"GPIO_J", 0x56000000UL, 0xD0, 0xD4, L"GPJCON",    L"GPJDAT"    },
    { L"RTCCLK", 0x57000000UL, 0x40, 0x70, L"RTCCON",    L"BCDSEC"    },
    { L"ADCTSC", 0x58000000UL, 0x00, 0x04, L"ADCCON",    L"ADCTSC"    }
};
#define S3C_BLOCK_COUNT (sizeof(g_s3cBlocks) / sizeof(g_s3cBlocks[0]))

static const wchar_t* g_oemDlls[] = {
    L"\\Windows\\MipDll.dll",
    L"\\Windows\\s3c2410disp.dll",
    L"\\Windows\\wavedev.dll",
    L"\\Windows\\GPSserial.dll",
    L"\\Windows\\STBDrv_FAT.dll"
};
#define OEM_DLL_COUNT (sizeof(g_oemDlls) / sizeof(g_oemDlls[0]))

static const wchar_t* g_comPorts[] = {
    L"COM1:",
    L"COM2:",
    L"COM3:",
    L"COM6:",
    L"COM7:"
};
#define COM_PORT_COUNT (sizeof(g_comPorts) / sizeof(g_comPorts[0]))

static wchar_t g_lines[MAX_LOG_LINES][128];
static int g_lineCount = 0;
static int g_activeTab = TAB_BUS;
static int g_scrollOffset = 0;

static HWND g_btnTabBus = NULL;
static HWND g_btnTabPe  = NULL;
static HWND g_btnTabIo  = NULL;
static HWND g_btnRun    = NULL;
static HWND g_btnSave   = NULL;
static HWND g_btnExit   = NULL;

static void ClearLog(void) {
    g_lineCount = 0;
    g_scrollOffset = 0;
}

static void AddLog(const wchar_t* fmt, ...) {
    wchar_t buf[128];
    va_list args;

    if (g_lineCount >= MAX_LOG_LINES) {
        return;
    }

    va_start(args, fmt);
    _vsnwprintf(buf, 127, fmt, args);
    va_end(args);
    buf[127] = L'\0';

    wcsncpy(g_lines[g_lineCount], buf, 127);
    g_lines[g_lineCount][127] = L'\0';
    g_lineCount++;
}

static void ResolveKernelApis(void) {
    HMODULE hCore = GetModuleHandleW(L"coredll.dll");
    if (!hCore) {
        hCore = LoadLibraryW(L"coredll.dll");
    }
    if (hCore) {
        g_pVirtualCopy     = (PFN_VirtualCopy)GetProcAddressW(hCore, L"VirtualCopy");
        g_pMmMapIoSpace    = (PFN_MmMapIoSpace)GetProcAddressW(hCore, L"MmMapIoSpace");
        g_pMmUnmapIoSpace  = (PFN_MmUnmapIoSpace)GetProcAddressW(hCore, L"MmUnmapIoSpace");
        g_pKernelIoControl = (PFN_KernelIoControl)GetProcAddressW(hCore, L"KernelIoControl");
    }
}

/* Safe pointer validation helper for cegcc (no MSVC SEH) */
static BOOL SafeReadDword(const volatile DWORD* addr, DWORD* outVal) {
    if (!addr || !outVal) {
        return FALSE;
    }
    if (IsBadReadPtr((const void*)addr, sizeof(DWORD))) {
        return FALSE;
    }
    *outVal = *addr;
    return TRUE;
}

/* Safe memory copy helper for cegcc (no MSVC SEH) */
static BOOL SafeCopyBytes(const BYTE* src, BYTE* dst, DWORD len) {
    if (!src || !dst || len == 0) {
        return FALSE;
    }
    if (IsBadReadPtr((const void*)src, len)) {
        return FALSE;
    }
    memcpy(dst, src, len);
    return TRUE;
}

/* Subagent 1: Silicon_Bus_Architect */
static void RunSiliconBusAudit(void) {
    size_t i;
    DWORD kDataVal = 0;
    DWORD ioctlBytes = 0;
    BYTE devInfo[64];

    ClearLog();
    AddLog(L"[SUBAGENT 1: SILICON_BUS_ARCHITECT]");

    if (SafeReadDword((const volatile DWORD*)KDATA_BASE, &kDataVal)) {
        AddLog(L"KData(0xFFFFC800): 0x%08lX", kDataVal);
    } else {
        AddLog(L"KData(0xFFFFC800): Guarded/Inaccessible");
    }

    if (g_pKernelIoControl) {
        memset(devInfo, 0, sizeof(devInfo));
        if (g_pKernelIoControl(IOCTL_HAL_GET_DEVICE_INFO, NULL, 0, devInfo, sizeof(devInfo), &ioctlBytes)) {
            AddLog(L"IOCTL_DEV_INFO OK (%lu bytes)", ioctlBytes);
        } else {
            AddLog(L"IOCTL_DEV_INFO: denied/unavail");
        }
    } else {
        AddLog(L"KernelIoControl: not exported");
    }

    for (i = 0; i < S3C_BLOCK_COUNT; i++) {
        const S3cBlockSpec* blk = &g_s3cBlocks[i];
        LPVOID virtPage = NULL;
        BOOL mapped = FALSE;

        if (g_pMmMapIoSpace) {
            LARGE_INTEGER physLi;
            memset(&physLi, 0, sizeof(physLi));
            physLi.LowPart = blk->physAddr & 0xFFFFF000UL;
            virtPage = g_pMmMapIoSpace(physLi, 4096, FALSE);
            if (virtPage) {
                DWORD v0 = 0, v1 = 0;
                BYTE* base = (BYTE*)virtPage + (blk->physAddr & 0xFFFUL);
                BOOL ok0 = SafeReadDword((const volatile DWORD*)(base + blk->reg0Offset), &v0);
                BOOL ok1 = SafeReadDword((const volatile DWORD*)(base + blk->reg1Offset), &v1);

                if (ok0 && ok1) {
                    AddLog(L"%s: %s=0x%08lX %s=0x%08lX", blk->name, blk->reg0Label, v0, blk->reg1Label, v1);
                } else {
                    AddLog(L"%s: mmio mapped, read guarded", blk->name);
                }
                if (g_pMmUnmapIoSpace) {
                    g_pMmUnmapIoSpace(virtPage, 4096);
                }
                continue;
            }
        }

        if (g_pVirtualCopy) {
            virtPage = VirtualAlloc(NULL, 4096, MEM_RESERVE, PAGE_NOACCESS);
            if (virtPage) {
                DWORD pfn = (blk->physAddr & 0xFFFFF000UL) >> 8;
                if (g_pVirtualCopy(virtPage, (LPVOID)pfn, 4096, PAGE_READWRITE | PAGE_PHYSICAL | PAGE_NOCACHE)) {
                    mapped = TRUE;
                } else {
                    VirtualFree(virtPage, 0, MEM_RELEASE);
                    virtPage = NULL;
                }
            }
        }

        if (mapped && virtPage) {
            DWORD v0 = 0, v1 = 0;
            BYTE* base = (BYTE*)virtPage + (blk->physAddr & 0xFFFUL);
            BOOL ok0 = SafeReadDword((const volatile DWORD*)(base + blk->reg0Offset), &v0);
            BOOL ok1 = SafeReadDword((const volatile DWORD*)(base + blk->reg1Offset), &v1);

            if (ok0 && ok1) {
                AddLog(L"%s: %s=0x%08lX %s=0x%08lX", blk->name, blk->reg0Label, v0, blk->reg1Label, v1);
            } else {
                AddLog(L"%s: mapped, read guarded", blk->name);
            }
            VirtualFree(virtPage, 0, MEM_RELEASE);
        } else {
            AddLog(L"%s (0x%08lX): kernel-protected", blk->name, blk->physAddr);
        }
    }
}

/* Subagent 2: OEM_Binary_Reverse_Engineer */
static void InspectSinglePeExports(const wchar_t* dllPath) {
    HANDLE hFile;
    HANDLE hMap;
    BYTE* base;
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS nt;
    DWORD expRva;
    DWORD expSize;
    DWORD expOffset;
    IMAGE_EXPORT_DIRECTORY expDir;
    DWORD nNames;
    DWORD namesOffset;
    DWORD funcsOffset;
    DWORD ordsOffset;
    DWORD idx;
    DWORD shown = 0;

    hFile = CreateFileW(dllPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        AddLog(L"MISS: %s", dllPath);
        return;
    }

    hMap = CreateFileMappingW(hFile, NULL, PAGE_READONLY, 0, 0, NULL);
    if (!hMap) {
        CloseHandle(hFile);
        AddLog(L"MAP_FAIL: %s", dllPath);
        return;
    }

    base = (BYTE*)MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
    if (!base) {
        CloseHandle(hMap);
        CloseHandle(hFile);
        AddLog(L"VIEW_FAIL: %s", dllPath);
        return;
    }

    if (!SafeCopyBytes(base, (BYTE*)&dos, sizeof(dos)) || dos.e_magic != 0x5A4D) {
        AddLog(L"BAD_DOS: %s", dllPath);
        goto cleanup_pe;
    }

    if (!SafeCopyBytes(base + dos.e_lfanew, (BYTE*)&nt, sizeof(nt)) || nt.Signature != 0x00004550UL) {
        AddLog(L"BAD_PE: %s", dllPath);
        goto cleanup_pe;
    }

    expRva = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    expSize = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].Size;
    if (expRva == 0 || expSize < sizeof(IMAGE_EXPORT_DIRECTORY)) {
        AddLog(L"NO_EXPORTS: %s", dllPath);
        goto cleanup_pe;
    }

    expOffset = expRva;
    if (!SafeCopyBytes(base + expOffset, (BYTE*)&expDir, sizeof(expDir))) {
        AddLog(L"EXP_READ_ERR: %s", dllPath);
        goto cleanup_pe;
    }

    nNames = expDir.NumberOfNames;
    AddLog(L"PE %s: %lu fns, %lu names", dllPath, expDir.NumberOfFunctions, nNames);

    namesOffset = expDir.AddressOfNames;
    funcsOffset = expDir.AddressOfFunctions;
    ordsOffset  = expDir.AddressOfNameOrdinals;

    for (idx = 0; idx < nNames && shown < MAX_EXPORTS_SHOWN; idx++) {
        DWORD nameRva = 0;
        WORD ordIdx = 0;
        DWORD fnRva = 0;
        char ascName[64];
        wchar_t wideName[64];
        int k;

        if (!SafeCopyBytes(base + namesOffset + idx * sizeof(DWORD), (BYTE*)&nameRva, sizeof(DWORD))) break;
        if (!SafeCopyBytes(base + ordsOffset + idx * sizeof(WORD), (BYTE*)&ordIdx, sizeof(WORD))) break;
        if (!SafeCopyBytes(base + funcsOffset + ordIdx * sizeof(DWORD), (BYTE*)&fnRva, sizeof(DWORD))) break;

        memset(ascName, 0, sizeof(ascName));
        if (!SafeCopyBytes(base + nameRva, (BYTE*)ascName, sizeof(ascName) - 1)) continue;
        ascName[sizeof(ascName) - 1] = '\0';

        for (k = 0; ascName[k] && k < 63; k++) {
            wideName[k] = (wchar_t)(unsigned char)ascName[k];
        }
        wideName[k] = L'\0';

        AddLog(L"  #%lu RVA=0x%05lX %s", (DWORD)(ordIdx + expDir.Base), fnRva, wideName);
        shown++;
    }

    if (nNames > shown) {
        AddLog(L"  ... +%lu more exports", nNames - shown);
    }

cleanup_pe:
    UnmapViewOfFile(base);
    CloseHandle(hMap);
    CloseHandle(hFile);
}

static void RunPeForensics(void) {
    size_t i;
    ClearLog();
    AddLog(L"[SUBAGENT 2: OEM_PE_EXPORTS]");
    for (i = 0; i < OEM_DLL_COUNT; i++) {
        InspectSinglePeExports(g_oemDlls[i]);
    }
}

/* Subagent 3: Storage_Comms_Benchmarker */
static void BenchmarkStoragePath(const wchar_t* dirPath, const wchar_t* tag) {
    wchar_t filePath[MAX_PATH];
    BYTE buf[4096];
    const DWORD totalChunks = 64;
    DWORD t0, t1, dtWrite, dtRead;
    DWORD i, written = 0, readBytes = 0;
    HANDLE hFile;

    _snwprintf(filePath, MAX_PATH - 1, L"%s\\probe_io.tmp", dirPath);
    filePath[MAX_PATH - 1] = L'\0';

    memset(buf, 0x5A, sizeof(buf));

    t0 = GetTickCount();
    hFile = CreateFileW(filePath, GENERIC_WRITE | GENERIC_READ, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        AddLog(L"%s IO: cannot create file", tag);
        return;
    }

    for (i = 0; i < totalChunks; i++) {
        if (!WriteFile(hFile, buf, sizeof(buf), &written, NULL) || written != sizeof(buf)) {
            break;
        }
    }
    FlushFileBuffers(hFile);
    dtWrite = GetTickCount() - t0;
    if (dtWrite == 0) dtWrite = 1;

    SetFilePointer(hFile, 0, NULL, FILE_BEGIN);
    t1 = GetTickCount();
    for (i = 0; i < totalChunks; i++) {
        if (!ReadFile(hFile, buf, sizeof(buf), &readBytes, NULL) || readBytes != sizeof(buf)) {
            break;
        }
    }
    dtRead = GetTickCount() - t1;
    if (dtRead == 0) dtRead = 1;

    CloseHandle(hFile);
    DeleteFileW(filePath);

    AddLog(L"%s 256K: W=%lums R=%lums", tag, dtWrite, dtRead);
}

static void ProbeComPorts(void) {
    size_t i;
    for (i = 0; i < COM_PORT_COUNT; i++) {
        HANDLE hCom = CreateFileW(
            g_comPorts[i],
            GENERIC_READ | GENERIC_WRITE,
            0,
            NULL,
            OPEN_EXISTING,
            0,
            NULL
        );
        if (hCom != INVALID_HANDLE_VALUE) {
            DCB dcb;
            memset(&dcb, 0, sizeof(dcb));
            dcb.DCBlength = sizeof(dcb);
            if (GetCommState(hCom, &dcb)) {
                AddLog(L"%s OPEN @ %lu baud", g_comPorts[i], dcb.BaudRate);
            } else {
                AddLog(L"%s OPEN (state err)", g_comPorts[i]);
            }
            CloseHandle(hCom);
        } else {
            AddLog(L"%s busy/absent (err=%lu)", g_comPorts[i], GetLastError());
        }
    }
}

static void RunStorageAndCommsBench(void) {
    MEMORYSTATUS ms;
    ClearLog();
    AddLog(L"[SUBAGENT 3: STORAGE & COMMS]");

    memset(&ms, 0, sizeof(ms));
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);
    AddLog(L"Free RAM: %lu KB (Load %lu%%)", (DWORD)(ms.dwAvailPhys / 1024), ms.dwMemoryLoad);

    BenchmarkStoragePath(L"\\My Flash Disk", L"Flash");
    BenchmarkStoragePath(L"\\Storage Card", L"SDCard");
    ProbeComPorts();
}

static void ExecuteActiveTab(void) {
    if (g_activeTab == TAB_BUS) {
        RunSiliconBusAudit();
    } else if (g_activeTab == TAB_PE) {
        RunPeForensics();
    } else {
        RunStorageAndCommsBench();
    }
}

static BOOL SaveReportToFlash(void) {
    HANDLE hFile;
    DWORD written = 0;
    int i;

    hFile = CreateFileW(
        L"\\My Flash Disk\\DeepProbe_v3.txt",
        GENERIC_WRITE,
        0,
        NULL,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );
    if (hFile == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    for (i = 0; i < g_lineCount; i++) {
        char utf8Line[256];
        int len = WideCharToMultiByte(CP_ACP, 0, g_lines[i], -1, utf8Line, sizeof(utf8Line) - 3, NULL, NULL);
        if (len > 1) {
            utf8Line[len - 1] = '\r';
            utf8Line[len] = '\n';
            utf8Line[len + 1] = '\0';
            WriteFile(hFile, utf8Line, (DWORD)(len + 1), &written, NULL);
        }
    }

    CloseHandle(hFile);
    return TRUE;
}

static void DrawScreen(HWND hwnd, HDC hdc) {
    RECT rc;
    HBRUSH bgBr;
    HFONT fnt;
    HFONT oldFnt;
    int y = 32;
    int lineH = 14;
    int idx;
    int visibleRows;

    GetClientRect(hwnd, &rc);
    bgBr = CreateSolidBrush(RGB(18, 22, 29));
    FillRect(hdc, &rc, bgBr);
    DeleteObject(bgBr);

    SetBkMode(hdc, TRANSPARENT);
    fnt = (HFONT)GetStockObject(SYSTEM_FONT);
    oldFnt = (HFONT)SelectObject(hdc, fnt);

    visibleRows = (rc.bottom - 34 - y) / lineH;
    if (visibleRows < 1) visibleRows = 1;

    SetTextColor(hdc, RGB(215, 226, 240));
    for (idx = g_scrollOffset; idx < g_lineCount && (idx - g_scrollOffset) < visibleRows; idx++) {
        RECT rLine = { 6, y, rc.right - 6, y + lineH };
        DrawTextW(hdc, g_lines[idx], -1, &rLine, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        y += lineH;
    }

    SelectObject(hdc, oldFnt);
}

static void LayoutUi(HWND hwnd) {
    RECT rc;
    int w, h;
    int topH = 26;
    int botH = 28;
    int pad = 4;
    int tabW;
    int actW;

    GetClientRect(hwnd, &rc);
    w = rc.right - rc.left;
    h = rc.bottom - rc.top;

    tabW = (w - 2 * pad - 2 * pad) / 3;
    MoveWindow(g_btnTabBus, pad, pad, tabW, topH, TRUE);
    MoveWindow(g_btnTabPe,  pad + tabW + pad, pad, tabW, topH, TRUE);
    MoveWindow(g_btnTabIo,  pad + 2 * (tabW + pad), pad, w - pad - (pad + 2 * (tabW + pad)), topH, TRUE);

    actW = (w - 2 * pad - 2 * pad) / 3;
    MoveWindow(g_btnRun,  pad, h - botH - pad, actW, botH, TRUE);
    MoveWindow(g_btnSave, pad + actW + pad, h - botH - pad, actW, botH, TRUE);
    MoveWindow(g_btnExit, pad + 2 * (actW + pad), h - botH - pad, w - pad - (pad + 2 * (actW + pad)), botH, TRUE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            LPCREATESTRUCTW cs = (LPCREATESTRUCTW)lParam;
            HINSTANCE hInst = cs->hInstance;

            g_btnTabBus = CreateWindowW(L"BUTTON", L"1:BUS", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 60, 26, hwnd, (HMENU)IDC_BTN_TAB_BUS, hInst, NULL);
            g_btnTabPe  = CreateWindowW(L"BUTTON", L"2:PE",  WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 60, 26, hwnd, (HMENU)IDC_BTN_TAB_PE,  hInst, NULL);
            g_btnTabIo  = CreateWindowW(L"BUTTON", L"3:IO",  WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 60, 26, hwnd, (HMENU)IDC_BTN_TAB_IO,  hInst, NULL);

            g_btnRun    = CreateWindowW(L"BUTTON", L"SCAN",  WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 70, 28, hwnd, (HMENU)IDC_BTN_RUN,     hInst, NULL);
            g_btnSave   = CreateWindowW(L"BUTTON", L"LOG",   WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 70, 28, hwnd, (HMENU)IDC_BTN_SAVE,    hInst, NULL);
            g_btnExit   = CreateWindowW(L"BUTTON", L"EXIT",  WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 70, 28, hwnd, (HMENU)IDC_BTN_EXIT,    hInst, NULL);

            LayoutUi(hwnd);
            ExecuteActiveTab();
            break;
        }

        case WM_COMMAND: {
            WORD id = LOWORD(wParam);
            if (id == IDC_BTN_TAB_BUS) {
                g_activeTab = TAB_BUS;
                ExecuteActiveTab();
                InvalidateRect(hwnd, NULL, TRUE);
            } else if (id == IDC_BTN_TAB_PE) {
                g_activeTab = TAB_PE;
                ExecuteActiveTab();
                InvalidateRect(hwnd, NULL, TRUE);
            } else if (id == IDC_BTN_TAB_IO) {
                g_activeTab = TAB_IO;
                ExecuteActiveTab();
                InvalidateRect(hwnd, NULL, TRUE);
            } else if (id == IDC_BTN_RUN) {
                ExecuteActiveTab();
                InvalidateRect(hwnd, NULL, TRUE);
            } else if (id == IDC_BTN_SAVE) {
                if (SaveReportToFlash()) {
                    AddLog(L"Saved \\My Flash Disk\\DeepProbe_v3.txt");
                } else {
                    AddLog(L"ERR saving DeepProbe_v3.txt");
                }
                InvalidateRect(hwnd, NULL, TRUE);
            } else if (id == IDC_BTN_EXIT) {
                DestroyWindow(hwnd);
            }
            break;
        }

        case WM_LBUTTONDOWN: {
            int y = HIWORD(lParam);
            RECT rc;
            GetClientRect(hwnd, &rc);
            if (y > 32 && y < rc.bottom - 36) {
                int mid = (rc.top + rc.bottom) / 2;
                if (y < mid) {
                    if (g_scrollOffset > 0) g_scrollOffset--;
                } else {
                    if (g_scrollOffset + 1 < g_lineCount) g_scrollOffset++;
                }
                InvalidateRect(hwnd, NULL, TRUE);
            }
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            DrawScreen(hwnd, hdc);
            EndPaint(hwnd, &ps);
            break;
        }

        case WM_DESTROY: {
            PostQuitMessage(0);
            break;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    const wchar_t* clsName = L"C710DeepProbeV3";
    WNDCLASSW wc;
    HWND hwnd;
    MSG msg;

    (void)hPrevInstance;
    (void)lpCmdLine;

    ResolveKernelApis();

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hbrBackground = NULL;
    wc.lpszClassName = clsName;

    if (!RegisterClassW(&wc)) {
        return 1;
    }

    hwnd = CreateWindowW(
        clsName,
        L"C710 DeepProbe v3",
        WS_VISIBLE | WS_POPUP,
        0,
        0,
        GetSystemMetrics(SM_CXSCREEN) > 0 ? GetSystemMetrics(SM_CXSCREEN) : 240,
        GetSystemMetrics(SM_CYSCREEN) > 0 ? GetSystemMetrics(SM_CYSCREEN) : 320,
        NULL,
        NULL,
        hInstance,
        NULL
    );

    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}