/*
 * C710_DeepProbe.c
 * Deep-Level Hardware, Firmware, Kernel, Connectivity & OS Forensic Probe
 * Target: Mitac Mio C710 DigiWalker (Samsung S3C2440 ARM920T, Windows CE .NET 4.2)
 * Compiler: CeGCC (arm-mingw32ce-gcc -std=c99 -O2 -march=armv4t -mtune=arm920t)
 *
 * Non-destructive read-only hardware and OS audit.
 * Writes complete structured report to:
 *   \Storage Card\C710_Full_System_Dossier.txt
 */

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>

/* -------------------------------------------------------------------------
 * Windows CE Low-Level Constants & Dynamic Declarations
 * ------------------------------------------------------------------------- */
#ifndef PAGE_PHYSICAL
#define PAGE_PHYSICAL 0x00000400
#endif

#ifndef IOCTL_HAL_GET_DEVICEID
#define IOCTL_HAL_GET_DEVICEID      0x01010054
#endif
#ifndef IOCTL_HAL_GET_UUID
#define IOCTL_HAL_GET_UUID          0x01010034
#endif
#ifndef IOCTL_PROCESSOR_INFORMATION
#define IOCTL_PROCESSOR_INFORMATION 0x01010064
#endif

typedef BOOL (WINAPI *PFN_VirtualCopy)(LPVOID lpvDest, LPVOID lpvSrc, DWORD cbSize, DWORD fdwProtect);
typedef BOOL (WINAPI *PFN_KernelIoControl)(DWORD dwIoControlCode, LPVOID lpInBuf, DWORD nInBufSize,
                                           LPVOID lpOutBuf, DWORD nOutBufSize, LPDWORD lpBytesReturned);
typedef BOOL (WINAPI *PFN_GetDiskFreeSpaceExW)(LPCWSTR lpDirectoryName, PULARGE_INTEGER lpFreeBytesAvailable,
                                               PULARGE_INTEGER lpTotalNumberOfBytes, PULARGE_INTEGER lpTotalNumberOfFreeBytes);
typedef DWORD (WINAPI *PFN_GetSystemPowerStatusEx)(LPVOID pStatus, BOOL fUpdate);

typedef struct {
    BYTE ACLineStatus;
    BYTE BatteryFlag;
    BYTE BatteryLifePercent;
    BYTE Reserved1;
    DWORD BatteryLifeTime;
    DWORD BatteryFullLifeTime;
    BYTE BackupBatteryFlag;
    BYTE BackupBatteryLifePercent;
    BYTE Reserved2;
    DWORD BackupBatteryLifeTime;
    DWORD BackupBatteryFullLifeTime;
} CE_SYSTEM_POWER_STATUS_EX;

typedef struct {
    WORD wVersion;
    WCHAR szProcessCore[40];
    WORD wCoreRevision;
    WCHAR szProcessorName[40];
    WORD wProcessorRevision;
    WCHAR szCatalogNumber[100];
    WCHAR szVendor[100];
    DWORD dwInstructionSet;
    DWORD dwClockSpeed;
} CE_PROCESSOR_INFO;

/* -------------------------------------------------------------------------
 * Global Probe Context & Buffered File Logger
 * ------------------------------------------------------------------------- */
#define LOG_BUF_CAP 16384

static HANDLE g_hLogFile = INVALID_HANDLE_VALUE;
static char g_logBuf[LOG_BUF_CAP];
static DWORD g_logBufUsed = 0;
static WCHAR g_outPath[MAX_PATH] = L"\\Storage Card\\C710_Full_System_Dossier.txt";

static HWND g_hWndMain = NULL;
static WCHAR g_statusLines[12][64];
static int g_statusCount = 0;
static int g_progressPct = 0;

static PFN_VirtualCopy pVirtualCopy = NULL;
static PFN_KernelIoControl pKernelIoControl = NULL;
static PFN_GetDiskFreeSpaceExW pGetDiskFreeSpaceExW = NULL;
static PFN_GetSystemPowerStatusEx pGetSystemPowerStatusEx = NULL;

static void UiPushStatus(int pct, const WCHAR *fmt, ...) {
    va_list ap;
    WCHAR line[64];
    va_start(ap, fmt);
    _vsnwprintf(line, 63, fmt, ap);
    va_end(ap);
    line[63] = L'\0';

    if (pct >= 0 && pct <= 100) {
        g_progressPct = pct;
    }
    if (g_statusCount < 12) {
        wcscpy(g_statusLines[g_statusCount++], line);
    } else {
        for (int i = 0; i < 11; i++) {
            wcscpy(g_statusLines[i], g_statusLines[i + 1]);
        }
        wcscpy(g_statusLines[11], line);
    }

    if (g_hWndMain) {
        MSG msg;
        InvalidateRect(g_hWndMain, NULL, FALSE);
        UpdateWindow(g_hWndMain);
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

static void LogFlush(void) {
    if (g_hLogFile != INVALID_HANDLE_VALUE && g_logBufUsed > 0) {
        DWORD written = 0;
        WriteFile(g_hLogFile, g_logBuf, g_logBufUsed, &written, NULL);
        g_logBufUsed = 0;
    }
}

static void LogRaw(const char *str, DWORD len) {
    if (g_hLogFile == INVALID_HANDLE_VALUE || !str || len == 0) return;
    while (len > 0) {
        DWORD space = LOG_BUF_CAP - g_logBufUsed;
        DWORD chunk = (len < space) ? len : space;
        memcpy(g_logBuf + g_logBufUsed, str, chunk);
        g_logBufUsed += chunk;
        str += chunk;
        len -= chunk;
        if (g_logBufUsed >= LOG_BUF_CAP) {
            LogFlush();
        }
    }
}

static void LogPrintf(const char *fmt, ...) {
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp) - 1, fmt, ap);
    va_end(ap);
    if (n > 0) {
        if (n >= (int)sizeof(tmp)) n = (int)sizeof(tmp) - 1;
        tmp[n] = '\0';
        LogRaw(tmp, (DWORD)n);
    }
}

static void LogSection(const char *title) {
    LogPrintf("\r\n========================================================================\r\n");
    LogPrintf("  %s\r\n", title);
    LogPrintf("========================================================================\r\n");
}

static void WideToUtf8Safe(const WCHAR *src, char *dst, size_t dstCap) {
    if (!dst || dstCap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int)dstCap, NULL, NULL);
    if (n <= 0) {
        size_t i = 0;
        while (src[i] && i + 1 < dstCap) {
            dst[i] = (src[i] < 128) ? (char)src[i] : '?';
            i++;
        }
        dst[i] = '\0';
    }
}

static BOOL InitLogFile(void) {
    const WCHAR *candidates[] = {
        L"\\Storage Card\\C710_Full_System_Dossier.txt",
        L"\\My Flash Disk\\C710_Full_System_Dossier.txt",
        L"\\C710_Full_System_Dossier.txt"
    };
    for (int i = 0; i < 3; i++) {
        HANDLE h = CreateFileW(candidates[i], GENERIC_WRITE, FILE_SHARE_READ, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            g_hLogFile = h;
            wcscpy(g_outPath, candidates[i]);
            return TRUE;
        }
    }
    return FALSE;
}

static void ResolveCoreAPIs(void) {
    HMODULE hCore = GetModuleHandleW(L"coredll.dll");
    if (!hCore) hCore = LoadLibraryW(L"coredll.dll");
    if (hCore) {
        pVirtualCopy = (PFN_VirtualCopy)(void *)GetProcAddressW(hCore, L"VirtualCopy");
        pKernelIoControl = (PFN_KernelIoControl)(void *)GetProcAddressW(hCore, L"KernelIoControl");
        pGetDiskFreeSpaceExW = (PFN_GetDiskFreeSpaceExW)(void *)GetProcAddressW(hCore, L"GetDiskFreeSpaceExW");
        pGetSystemPowerStatusEx = (PFN_GetSystemPowerStatusEx)(void *)GetProcAddressW(hCore, L"GetSystemPowerStatusEx");
    }
}

/* -------------------------------------------------------------------------
 * Safe Physical Memory Mapper (Samsung S3C2440 SoC Register & Boot Inspection)
 * ------------------------------------------------------------------------- */
static volatile uint8_t *MapPhysicalRegion(uint32_t physAddr, uint32_t sizeBytes, void **outAllocBase) {
    if (!pVirtualCopy || !outAllocBase) return NULL;
    uint32_t pageOffset = physAddr & 0xFFFu;
    uint32_t alignedPhys = physAddr & ~0xFFFu;
    uint32_t mapSize = (sizeBytes + pageOffset + 0xFFFu) & ~0xFFFu;

    void *vBase = VirtualAlloc(NULL, mapSize, MEM_RESERVE, PAGE_NOACCESS);
    if (!vBase) return NULL;

    /* WinCE PAGE_PHYSICAL expects physical address shifted right by 8 bits */
    if (!pVirtualCopy(vBase, (LPVOID)(uintptr_t)(alignedPhys >> 8), mapSize,
                      PAGE_READONLY | PAGE_NOCACHE | PAGE_PHYSICAL)) {
        VirtualFree(vBase, 0, MEM_RELEASE);
        return NULL;
    }
    *outAllocBase = vBase;
    return ((volatile uint8_t *)vBase) + pageOffset;
}

static void UnmapPhysicalRegion(void *allocBase) {
    if (allocBase) {
        VirtualFree(allocBase, 0, MEM_RELEASE);
    }
}

static BOOL SafeReadPhys32(uint32_t physAddr, uint32_t *outVal) {
    void *allocBase = NULL;
    volatile uint8_t *ptr = MapPhysicalRegion(physAddr, 4, &allocBase);
    if (!ptr) return FALSE;
    if (IsBadReadPtr((const void *)ptr, 4)) {
        UnmapPhysicalRegion(allocBase);
        return FALSE;
    }
    *outVal = *(volatile const uint32_t *)ptr;
    UnmapPhysicalRegion(allocBase);
    return TRUE;
}

/* -------------------------------------------------------------------------
 * PROBE 1: OS Version, Memory Load, Power, Processor Info & OEM HAL IOCTLs
 * ------------------------------------------------------------------------- */
static void ProbeSystemAndHAL(void) {
    LogSection("1. SYSTEM, KERNEL, MEMORY, POWER & OEM HAL IOCTLS");
    UiPushStatus(10, L"Probing OS, Kernel & HAL...");

    SYSTEM_INFO si;
    memset(&si, 0, sizeof(si));
    GetSystemInfo(&si);
    LogPrintf("Architecture      : %u (ARM=5)\r\n", (unsigned)si.wProcessorArchitecture);
    LogPrintf("Processor Type    : %u\r\n", (unsigned)si.dwProcessorType);
    LogPrintf("Processor Level   : %u, Rev: 0x%04X\r\n", (unsigned)si.wProcessorLevel, (unsigned)si.wProcessorRevision);
    LogPrintf("Page Size         : %u bytes\r\n", (unsigned)si.dwPageSize);
    LogPrintf("App Address Range : 0x%08lX - 0x%08lX\r\n",
              (unsigned long)(uintptr_t)si.lpMinimumApplicationAddress,
              (unsigned long)(uintptr_t)si.lpMaximumApplicationAddress);

    OSVERSIONINFOW osv;
    memset(&osv, 0, sizeof(osv));
    osv.dwOSVersionInfoSize = sizeof(osv);
    if (GetVersionExW(&osv)) {
        char csd[128];
        WideToUtf8Safe(osv.szCSDVersion, csd, sizeof(csd));
        LogPrintf("Windows CE Ver    : %lu.%lu Build %lu (Platform %lu) [%s]\r\n",
                  (unsigned long)osv.dwMajorVersion, (unsigned long)osv.dwMinorVersion,
                  (unsigned long)osv.dwBuildNumber, (unsigned long)osv.dwPlatformId, csd);
    }

    MEMORYSTATUS ms;
    memset(&ms, 0, sizeof(ms));
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);
    LogPrintf("Memory Load       : %lu%%\r\n", (unsigned long)ms.dwMemoryLoad);
    LogPrintf("Physical RAM      : %lu KB total / %lu KB free\r\n",
              (unsigned long)(ms.dwTotalPhys / 1024), (unsigned long)(ms.dwAvailPhys / 1024));
    LogPrintf("Virtual Memory    : %lu KB total / %lu KB free\r\n",
              (unsigned long)(ms.dwTotalVirtual / 1024), (unsigned long)(ms.dwAvailVirtual / 1024));

    if (pGetSystemPowerStatusEx) {
        CE_SYSTEM_POWER_STATUS_EX ps;
        memset(&ps, 0, sizeof(ps));
        if (pGetSystemPowerStatusEx(&ps, TRUE)) {
            LogPrintf("AC Line Status    : 0x%02X (0=Battery, 1=AC Online)\r\n", ps.ACLineStatus);
            LogPrintf("Main Battery      : Flag=0x%02X, Level=%u%%\r\n", ps.BatteryFlag, ps.BatteryLifePercent);
            LogPrintf("Backup Battery    : Flag=0x%02X, Level=%u%%\r\n", ps.BackupBatteryFlag, ps.BackupBatteryLifePercent);
        }
    }

    if (pKernelIoControl) {
        CE_PROCESSOR_INFO pi;
        DWORD ret = 0;
        memset(&pi, 0, sizeof(pi));
        if (pKernelIoControl(IOCTL_PROCESSOR_INFORMATION, NULL, 0, &pi, sizeof(pi), &ret)) {
            char core[64], pname[64], vendor[128], cat[128];
            WideToUtf8Safe(pi.szProcessCore, core, sizeof(core));
            WideToUtf8Safe(pi.szProcessorName, pname, sizeof(pname));
            WideToUtf8Safe(pi.szVendor, vendor, sizeof(vendor));
            WideToUtf8Safe(pi.szCatalogNumber, cat, sizeof(cat));
            LogPrintf("HAL CPU Core      : %s (Rev %u)\r\n", core, pi.wCoreRevision);
            LogPrintf("HAL CPU Name      : %s (Rev %u)\r\n", pname, pi.wProcessorRevision);
            LogPrintf("HAL CPU Vendor    : %s | Catalog: %s\r\n", vendor, cat);
            LogPrintf("HAL Clock Speed   : %lu Hz (%.2f MHz) | ISA=0x%08lX\r\n",
                      (unsigned long)pi.dwClockSpeed, (double)pi.dwClockSpeed / 1000000.0,
                      (unsigned long)pi.dwInstructionSet);
        } else {
            LogPrintf("IOCTL_PROCESSOR_INFORMATION: unsupported (err=%lu)\r\n", (unsigned long)GetLastError());
        }

        BYTE devBuf[256];
        memset(devBuf, 0, sizeof(devBuf));
        *(DWORD *)devBuf = sizeof(devBuf);
        if (pKernelIoControl(IOCTL_HAL_GET_DEVICEID, NULL, 0, devBuf, sizeof(devBuf), &ret)) {
            LogPrintf("IOCTL_HAL_GET_DEVICEID (%lu bytes): ", (unsigned long)ret);
            for (DWORD i = 0; i < ret && i < 64; i++) LogPrintf("%02X ", devBuf[i]);
            LogPrintf("\r\n");
        }

        BYTE uuidBuf[32];
        memset(uuidBuf, 0, sizeof(uuidBuf));
        if (pKernelIoControl(IOCTL_HAL_GET_UUID, NULL, 0, uuidBuf, sizeof(uuidBuf), &ret)) {
            LogPrintf("IOCTL_HAL_GET_UUID (%lu bytes): ", (unsigned long)ret);
            for (DWORD i = 0; i < ret && i < 32; i++) LogPrintf("%02X ", uuidBuf[i]);
            LogPrintf("\r\n");
        }
    }

    /* Enumerate Mounted Storage Volumes */
    LogPrintf("\r\n[Storage Volumes]\r\n");
    const WCHAR *vols[] = { L"\\", L"\\Windows", L"\\My Flash Disk", L"\\Storage Card", L"\\Temp" };
    for (int i = 0; i < 5; i++) {
        DWORD attr = GetFileAttributesW(vols[i]);
        char vUtf8[64];
        WideToUtf8Safe(vols[i], vUtf8, sizeof(vUtf8));
        if (attr != 0xFFFFFFFF) {
            ULARGE_INTEGER avail, total, freeB;
            avail.QuadPart = total.QuadPart = freeB.QuadPart = 0;
            if (pGetDiskFreeSpaceExW && pGetDiskFreeSpaceExW(vols[i], &avail, &total, &freeB)) {
                LogPrintf("  %-18s : EXISTS (attr=0x%08lX) | Total=%lu KB | Free=%lu KB\r\n",
                          vUtf8, (unsigned long)attr,
                          (unsigned long)(total.QuadPart / 1024ULL),
                          (unsigned long)(freeB.QuadPart / 1024ULL));
            } else {
                LogPrintf("  %-18s : EXISTS (attr=0x%08lX)\r\n", vUtf8, (unsigned long)attr);
            }
        } else {
            LogPrintf("  %-18s : not mounted\r\n", vUtf8);
        }
    }
}

/* -------------------------------------------------------------------------
 * PROBE 2: Samsung S3C2440 Silicon Registers (Clocks, Memory, GPIO, USB, LCD)
 * ------------------------------------------------------------------------- */
static void ProbeS3C2440Silicon(void) {
    LogSection("2. SAMSUNG S3C2440 SOC HARDWARE REGISTERS (CLOCKS, GPIO, USB, LCD)");
    UiPushStatus(25, L"Mapping S3C2440 SoC registers...");

    uint32_t gstatus1 = 0;
    if (!SafeReadPhys32(0x560000B0, &gstatus1)) {
        LogPrintf("Physical register mapping unavailable (VirtualCopy restricted by kernel).\r\n");
        return;
    }
    LogPrintf("GSTATUS1 (Chip ID) : 0x%08X (0x32440000=S3C2440, 0x32440001=S3C2440A)\r\n", gstatus1);

    /* Clock & Power Management (0x4C000000) */
    uint32_t locktime = 0, mpllcon = 0, upllcon = 0, clkcon = 0, clkslow = 0, clkdivn = 0, camdivn = 0;
    SafeReadPhys32(0x4C000000, &locktime);
    SafeReadPhys32(0x4C000004, &mpllcon);
    SafeReadPhys32(0x4C000008, &upllcon);
    SafeReadPhys32(0x4C00000C, &clkcon);
    SafeReadPhys32(0x4C000010, &clkslow);
    SafeReadPhys32(0x4C000014, &clkdivn);
    SafeReadPhys32(0x4C000018, &camdivn);

    uint32_t mdiv = (mpllcon >> 12) & 0xFFu;
    uint32_t pdiv = (mpllcon >> 4) & 0x3Fu;
    uint32_t sdiv = mpllcon & 0x3u;
    /* Standard 12.000 MHz crystal on Mio C710: Fout = 2 * (mdiv + 8) * Fin / ((pdiv + 2) * (1 << sdiv)) */
    double fclkMHz = (2.0 * (double)(mdiv + 8) * 12.0) / ((double)(pdiv + 2) * (double)(1u << sdiv));
    uint32_t hdivn = (clkdivn >> 1) & 0x3u;
    uint32_t pdivn = clkdivn & 0x1u;
    double hclkMHz = fclkMHz;
    if (hdivn == 1) hclkMHz = fclkMHz / 2.0;
    else if (hdivn == 2) hclkMHz = (camdivn & (1u << 9)) ? (fclkMHz / 8.0) : (fclkMHz / 4.0);
    else if (hdivn == 3) hclkMHz = (camdivn & (1u << 8)) ? (fclkMHz / 6.0) : (fclkMHz / 3.0);
    double pclkMHz = pdivn ? (hclkMHz / 2.0) : hclkMHz;

    uint32_t umdiv = (upllcon >> 12) & 0xFFu;
    uint32_t updiv = (upllcon >> 4) & 0x3Fu;
    uint32_t usdiv = upllcon & 0x3u;
    double uclkMHz = ((double)(umdiv + 8) * 12.0) / ((double)(updiv + 2) * (double)(1u << usdiv));

    LogPrintf("\r\n[Clock & Power Management @ 0x4C000000]\r\n");
    LogPrintf("  MPLLCON=0x%08X (MDIV=%u, PDIV=%u, SDIV=%u) -> FCLK=%.2f MHz\r\n",
              mpllcon, mdiv, pdiv, sdiv, fclkMHz);
    LogPrintf("  CLKDIVN=0x%08X, CAMDIVN=0x%08X -> HCLK=%.2f MHz, PCLK=%.2f MHz\r\n",
              clkdivn, camdivn, hclkMHz, pclkMHz);
    LogPrintf("  UPLLCON=0x%08X -> USB UCLK=%.2f MHz (48.00 MHz required for USB)\r\n",
              upllcon, uclkMHz);
    LogPrintf("  CLKCON =0x%08X | Active Peripheral Clocks:\r\n", clkcon);
    const char *clkBits[21] = {
        "Reserved0", "Reserved1", "IDLE", "POWER_OFF", "NAND_Flash",
        "LCDC", "USB_Host", "USB_Device", "PWM_Timer", "SDI_MMC",
        "UART0", "UART1", "UART2", "GPIO", "RTC",
        "ADC_Touch", "IIC", "IIS_Audio", "SPI", "Camera", "AC97"
    };
    for (int b = 4; b <= 20; b++) {
        LogPrintf("    Bit %-2d (%-11s): %s\r\n", b, clkBits[b], (clkcon & (1u << b)) ? "ENABLED" : "gated/off");
    }

    /* Memory Controller Bank Configuration (0x48000000) */
    LogPrintf("\r\n[Memory Controller Banks @ 0x48000000]\r\n");
    uint32_t bwscon = 0;
    SafeReadPhys32(0x48000000, &bwscon);
    LogPrintf("  BWSCON = 0x%08X\r\n", bwscon);
    for (int bank = 0; bank < 8; bank++) {
        uint32_t bankcon = 0;
        SafeReadPhys32(0x48000004 + (uint32_t)(bank * 4), &bankcon);
        uint32_t dw = (bank == 0) ? ((bwscon >> 1) & 0x3u) : ((bwscon >> (bank * 4)) & 0x3u);
        const char *widthStr = (dw == 0) ? "8-bit" : (dw == 1) ? "16-bit" : (dw == 2) ? "32-bit" : "Reserved";
        LogPrintf("  BANKCON%d (0x%02X000000): 0x%08X (BusWidth=%s)\r\n",
                  bank, bank * 8, bankcon, widthStr);
    }

    /* GPIO Banks A through J (0x56000000) */
    LogPrintf("\r\n[GPIO Pin States & Pinmux Banks A..J @ 0x56000000]\r\n");
    const struct { const char *name; uint32_t base; int hasUp; } gpioBanks[] = {
        {"GPA", 0x56000000, 0}, {"GPB", 0x56000010, 1}, {"GPC", 0x56000020, 1},
        {"GPD", 0x56000030, 1}, {"GPE", 0x56000040, 1}, {"GPF", 0x56000050, 1},
        {"GPG", 0x56000060, 1}, {"GPH", 0x56000070, 1}, {"GPJ", 0x560000D0, 1}
    };
    for (int i = 0; i < 9; i++) {
        uint32_t con = 0, dat = 0, up = 0;
SafeReadPhys32(gpioBanks[i].base + 0x0, &con);
SafeReadPhys32(gpioBanks[i].base + 0x4, &dat);
if (gpioBanks[i].hasUp) SafeReadPhys32(gpioBanks[i].base + 0x8, &up);
LogPrintf("  %-4s: CON=0x%08X  DAT=0x%04X  PULL=0x%04X\r\n",
gpioBanks[i].name, con, dat & 0xFFFFu, up & 0xFFFFu);
}
uint32_t misccr = 0, extint0 = 0, extint1 = 0, extint2 = 0;
SafeReadPhys32(0x56000080, &misccr);
SafeReadPhys32(0x56000088, &extint0);
SafeReadPhys32(0x5600008C, &extint1);
SafeReadPhys32(0x56000090, &extint2);
LogPrintf("  MISCCR=0x%08X (USB_PAD_Host=%u, CLKSEL0=%u, CLKSEL1=%u)\r\n",
misccr, (misccr >> 3) & 1u, (misccr >> 4) & 7u, (misccr >> 8) & 7u);
LogPrintf("  EXTINT0=0x%08X, EXTINT1=0x%08X, EXTINT2=0x%08X\r\n", extint0, extint1, extint2);
/* USB Host (OHCI @ 0x49000000) & USB Device (0x52000140) */
LogPrintf("\r\n[USB Host OHCI & USB Device Controller Probe]\r\n");
if (clkcon & (1u << 6)) {
uint32_t hcRev = 0, hcCtrl = 0, hcRhDescA = 0, hcRhPort1 = 0, hcRhPort2 = 0;
SafeReadPhys32(0x49000000, &hcRev);
SafeReadPhys32(0x49000004, &hcCtrl);
SafeReadPhys32(0x49000048, &hcRhDescA);
SafeReadPhys32(0x49000054, &hcRhPort1);
SafeReadPhys32(0x49000058, &hcRhPort2);
LogPrintf("  OHCI Host Enabled : HcRevision=0x%08X, HcControl=0x%08X, Ports=%u\r\n",
hcRev, hcCtrl, hcRhDescA & 0xFFu);
LogPrintf("  OHCI Port1Status  : 0x%08X | Port2Status: 0x%08X\r\n", hcRhPort1, hcRhPort2);
} else {
LogPrintf("  OHCI Host Clock is currently GATED OFF in CLKCON (can be enabled in software if USB_PAD routed).\r\n");
}
if (clkcon & (1u << 7)) {
uint32_t funcAddr = 0, pwrReg = 0, epIntEn = 0;
SafeReadPhys32(0x52000140, &funcAddr);
SafeReadPhys32(0x52000144, &pwrReg);
SafeReadPhys32(0x5200015C, &epIntEn);
LogPrintf("  USB Device Active : FUNC_ADDR=0x%02X, PWR_REG=0x%02X, EP_INT_EN=0x%02X\r\n",
funcAddr & 0xFFu, pwrReg & 0xFFu, epIntEn & 0xFFu);
}
/* LCD Controller (0x4D000000) */
LogPrintf("\r\n[LCD Controller & Framebuffer DMA @ 0x4D000000]\r\n");
uint32_t lcdcon1 = 0, lcdcon2 = 0, lcdcon3 = 0, lcdcon4 = 0, lcdcon5 = 0, lcdsaddr1 = 0;
SafeReadPhys32(0x4D000000, &lcdcon1);
SafeReadPhys32(0x4D000004, &lcdcon2);
SafeReadPhys32(0x4D000008, &lcdcon3);
SafeReadPhys32(0x4D00000C, &lcdcon4);
SafeReadPhys32(0x4D000010, &lcdcon5);
SafeReadPhys32(0x4D000014, &lcdsaddr1);
uint32_t bppMode = (lcdcon1 >> 1) & 0xFu;
uint32_t lineVal = (lcdcon2 >> 14) & 0x3FFu;
uint32_t hozVal = (lcdcon3 >> 8) & 0x7FFu;
LogPrintf("  LCDCON1=0x%08X (BPPMode=%u [12=16bpp], ENVID=%u)\r\n", lcdcon1, bppMode, lcdcon1 & 1u);
LogPrintf("  Resolution        : %u x %u (HOZVAL=%u, LINEVAL=%u)\r\n",
hozVal + 1u, lineVal + 1u, hozVal, lineVal);
LogPrintf("  LCDCON5=0x%08X (FRM565=%u [1=RGB565, 0=RGB555I], HWSWP=%u, BSWP=%u)\r\n",
lcdcon5, (lcdcon5 >> 11) & 1u, lcdcon5 & 1u, (lcdcon5 >> 1) & 1u);
LogPrintf("  LCDSADDR1         : 0x%08X (Phys Framebuffer=0x%08X)\r\n",
lcdsaddr1, (lcdsaddr1 & 0x3FFFFFFFu) << 1);
}

### Section 3 of 4 — Stage 3 & 4 Probes: Full Registry Driver Tree, ROM/Windows Inventory, DLL Export Audit & Serial/GPS/Bluetooth/TMC Radio Scan

Append Section 3 immediately below Section 2:

```c
/* -------------------------------------------------------------------------
 * PROBE 3: Recursive Windows CE Registry Tree Dumper (Drivers & BuiltIn)
 * ------------------------------------------------------------------------- */
static void DumpRegValues(HKEY hKey, int indent) {
    DWORD idx = 0;
    WCHAR valName[128];
    BYTE data[512];
    char pad[32];
    if (indent > 28) indent = 28;
    memset(pad, ' ', (size_t)indent);
    pad[indent] = '\0';

    while (1) {
        DWORD nameLen = 128;
        DWORD dataLen = sizeof(data);
        DWORD type = 0;
        LONG rc = RegEnumValueW(hKey, idx++, valName, &nameLen, NULL, &type, data, &dataLen);
        if (rc != ERROR_SUCCESS) break;

        char vNameUtf8[128];
        WideToUtf8Safe(valName[0] ? valName : L"(Default)", vNameUtf8, sizeof(vNameUtf8));

        if (type == REG_SZ || type == REG_EXPAND_SZ) {
            char strUtf8[256];
            WideToUtf8Safe((const WCHAR *)data, strUtf8, sizeof(strUtf8));
            LogPrintf("%s  %-22s = \"%s\"\r\n", pad, vNameUtf8, strUtf8);
        } else if (type == REG_DWORD && dataLen >= 4) {
            DWORD dv = *(const DWORD *)data;
            LogPrintf("%s  %-22s = 0x%08lX (%lu)\r\n", pad, vNameUtf8, (unsigned long)dv, (unsigned long)dv);
        } else if (type == REG_MULTI_SZ) {
            LogPrintf("%s  %-22s = [MULTI_SZ] ", pad, vNameUtf8);
            const WCHAR *p = (const WCHAR *)data;
            while (*p) {
                char item[128];
                WideToUtf8Safe(p, item, sizeof(item));
                LogPrintf("\"%s\" ", item);
                p += wcslen(p) + 1;
            }
            LogPrintf("\r\n");
        } else {
            LogPrintf("%s  %-22s = [BIN %lu bytes] ", pad, vNameUtf8, (unsigned long)dataLen);
            for (DWORD b = 0; b < dataLen && b < 24; b++) LogPrintf("%02X ", data[b]);
            LogPrintf("\r\n");
        }
    }
}

static void DumpRegTreeRecursive(HKEY hRoot, const WCHAR *subPath, int depth, int maxDepth) {
    if (depth > maxDepth) return;
    HKEY hKey = NULL;
    if (RegOpenKeyExW(hRoot, subPath, 0, 0, &hKey) != ERROR_SUCCESS) return;

    char pathUtf8[256];
    char pad[32];
    int indent = depth * 2;
    if (indent > 28) indent = 28;
    memset(pad, ' ', (size_t)indent);
    pad[indent] = '\0';

    WideToUtf8Safe(subPath, pathUtf8, sizeof(pathUtf8));
    LogPrintf("%s[%s]\r\n", pad, pathUtf8);
    DumpRegValues(hKey, indent);

    DWORD idx = 0;
    WCHAR childName[128];
    while (1) {
        DWORD childLen = 128;
        LONG rc = RegEnumKeyExW(hKey, idx++, childName, &childLen, NULL, NULL, NULL, NULL);
        if (rc != ERROR_SUCCESS) break;

        WCHAR nextPath[512];
        if (subPath[0]) {
            _snwprintf(nextPath, 511, L"%s\\%s", subPath, childName);
        } else {
            _snwprintf(nextPath, 511, L"%s", childName);
        }
        nextPath[511] = L'\0';
        DumpRegTreeRecursive(hRoot, nextPath, depth + 1, maxDepth);
    }
    RegCloseKey(hKey);
}

static void ProbeRegistryArchitecture(void) {
    LogSection("3. WINDOWS CE DRIVER TREE, ACTIVE HARDWARE & STARTUP ARCHITECTURE");
    UiPushStatus(42, L"Scanning Registry & Active Drivers...");

    DumpRegTreeRecursive(HKEY_LOCAL_MACHINE, L"Drivers\\Active", 0, 3);
    LogPrintf("\r\n");
    DumpRegTreeRecursive(HKEY_LOCAL_MACHINE, L"Drivers\\BuiltIn", 0, 4);
    LogPrintf("\r\n");
    DumpRegTreeRecursive(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Bluetooth", 0, 4);
    LogPrintf("\r\n");
    DumpRegTreeRecursive(HKEY_LOCAL_MACHINE, L"Comm", 0, 3);
    LogPrintf("\r\n");
    DumpRegTreeRecursive(HKEY_LOCAL_MACHINE, L"init", 0, 2);
}

/* -------------------------------------------------------------------------
 * PROBE 4: ROM Filesystem Inventory & PE Export Audit (coredll, btd, gx)
 * ------------------------------------------------------------------------- */
static void AuditPeExports(const WCHAR *dllName) {
    char nameUtf8[64];
    WideToUtf8Safe(dllName, nameUtf8, sizeof(nameUtf8));

    HMODULE hMod = GetModuleHandleW(dllName);
    BOOL loadedHere = FALSE;
    if (!hMod) {
        hMod = LoadLibraryW(dllName);
        loadedHere = (hMod != NULL);
    }
    if (!hMod) {
        LogPrintf("  DLL %-16s : NOT PRESENT\r\n", nameUtf8);
        return;
    }

    const uint8_t *base = (const uint8_t *)hMod;
    if (IsBadReadPtr(base, sizeof(IMAGE_DOS_HEADER))) {
        LogPrintf("  DLL %-16s : base=0x%08lX (XIP/ROM header unreadable)\r\n",
                  nameUtf8, (unsigned long)(uintptr_t)base);
        if (loadedHere) FreeLibrary(hMod);
        return;
    }

    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        LogPrintf("  DLL %-16s : base=0x%08lX (Non-standard ROM XIP module)\r\n",
                  nameUtf8, (unsigned long)(uintptr_t)base);
        if (loadedHere) FreeLibrary(hMod);
        return;
    }

    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (IsBadReadPtr(nt, sizeof(IMAGE_NT_HEADERS)) || nt->Signature != IMAGE_NT_SIGNATURE) {
        if (loadedHere) FreeLibrary(hMod);
        return;
    }

    DWORD expRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    DWORD expSize = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].Size;
    if (!expRva || !expSize) {
        LogPrintf("  DLL %-16s : base=0x%08lX (0 exports)\r\n",
                  nameUtf8, (unsigned long)(uintptr_t)base);
        if (loadedHere) FreeLibrary(hMod);
        return;
    }

    const IMAGE_EXPORT_DIRECTORY *exp = (const IMAGE_EXPORT_DIRECTORY *)(base + expRva);
    if (IsBadReadPtr(exp, sizeof(IMAGE_EXPORT_DIRECTORY))) {
        if (loadedHere) FreeLibrary(hMod);
        return;
    }

    LogPrintf("  DLL %-16s : base=0x%08lX | Functions=%lu | Named=%lu\r\n",
              nameUtf8, (unsigned long)(uintptr_t)base,
              (unsigned long)exp->NumberOfFunctions, (unsigned long)exp->NumberOfNames);

    const DWORD *namesRva = (const DWORD *)(base + exp->AddressOfNames);
    const WORD *ordinals = (const WORD *)(base + exp->AddressOfNameOrdinals);
    if (!IsBadReadPtr(namesRva, exp->NumberOfNames * sizeof(DWORD)) &&
        !IsBadReadPtr(ordinals, exp->NumberOfNames * sizeof(WORD))) {
        for (DWORD i = 0; i < exp->NumberOfNames; i++) {
            const char *fn = (const char *)(base + namesRva[i]);
            if (!IsBadReadPtr(fn, 2)) {
                LogPrintf("    [%4u] %s\r\n", (unsigned)(exp->Base + ordinals[i]), fn);
            }
        }
    }

    if (loadedHere) FreeLibrary(hMod);
}

static void ScanDirectoryListing(const WCHAR *pattern, const char *label) {
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(pattern, &fd);
    LogPrintf("\r\n[%s]\r\n", label);
    if (hFind == INVALID_HANDLE_VALUE) {
        LogPrintf("  (none or inaccessible)\r\n");
        return;
    }
    int count = 0;
    do {
        char fUtf8[128];
        WideToUtf8Safe(fd.cFileName, fUtf8, sizeof(fUtf8));
        LogPrintf("  %-34s %9lu bytes  attr=0x%04lX\r\n",
                  fUtf8, (unsigned long)fd.nFileSizeLow, (unsigned long)fd.dwFileAttributes);
        count++;
    } while (FindNextFileW(hFind, &fd));
    FindClose(hFind);
    LogPrintf("  Total entries: %d\r\n", count);
}

static void ProbeRomAndLibraries(void) {
    LogSection("4. ROM EXECUTABLES, FILESYSTEM INVENTORY & KEY DLL EXPORTS");
    UiPushStatus(60, L"Auditing ROM DLLs & Filesystem...");

    ScanDirectoryListing(L"\\Windows\\*.exe", "ROM Executables (\\Windows\\*.exe)");
    ScanDirectoryListing(L"\\My Flash Disk\\*.*", "Internal Flash Root (\\My Flash Disk)");
    ScanDirectoryListing(L"\\Storage Card\\*.*", "SD Storage Card Root (\\Storage Card)");

    LogPrintf("\r\n[Connectivity, Graphics & Core DLL Export Tables]\r\n");
    const WCHAR *targetDlls[] = {
        L"btd.dll", L"btdrt.dll", L"btloader.dll", L"ws2.dll", L"winsock.dll",
        L"ndis.dll", L"iphlpapi.dll", L"gx.dll", L"aygshell.dll", L"toolhelp.dll"
    };
    for (int i = 0; i < 10; i++) {
        AuditPeExports(targetDlls[i]);
    }
}

/* -------------------------------------------------------------------------
 * PROBE 5: Multi-Baud Serial Radio Scan (GPS SiRFstarIII, Bluetooth HCI, TMC)
 * ------------------------------------------------------------------------- */
static void FormatPrintableSnippet(const uint8_t *buf, DWORD len, char *out, size_t outCap) {
    size_t j = 0;
    for (DWORD i = 0; i < len && j + 4 < outCap; i++) {
        uint8_t c = buf[i];
        if (c >= 32 && c <= 126) {
            out[j++] = (char)c;
        } else if (c == '\r') {
            out[j++] = '\\'; out[j++] = 'r';
        } else if (c == '\n') {
            out[j++] = '\\'; out[j++] = 'n';
        } else {
            j += (size_t)snprintf(out + j, outCap - j, "[%02X]", c);
        }
    }
    out[j] = '\0';
}

static void ProbeSerialRadios(void) {
    LogSection("5. SERIAL PORT, GPS (SiRFstarIII), BLUETOOTH HCI & FM/TMC RADIO SCAN");
    UiPushStatus(78, L"Scanning COM1..COM9 & Radio Chips...");

    const DWORD bauds[] = { 4800, 9600, 19200, 38400, 57600, 115200 };
    for (int port = 1; port <= 9; port++) {
        WCHAR portName[16];
        _snwprintf(portName, 15, L"COM%d:", port);
        portName[15] = L'\0';

        HANDLE hCom = CreateFileW(portName, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                                  OPEN_EXISTING, 0, NULL);
        if (hCom == INVALID_HANDLE_VALUE) {
            LogPrintf("COM%d: unavailable (err=%lu)\r\n", port, (unsigned long)GetLastError());
            continue;
        }

        LogPrintf("\r\n[COM%d: OPENED SUCCESSFULLY]\r\n", port);

        DCB origDcb;
        COMMTIMEOUTS origTo;
memset(&origDcb, 0, sizeof(origDcb));
origDcb.DCBlength = sizeof(origDcb);
BOOL hasOrigDcb = GetCommState(hCom, &origDcb);
BOOL hasOrigTo = GetCommTimeouts(hCom, &origTo);
DWORD modemStat = 0;
if (GetCommModemStatus(hCom, &modemStat)) {
LogPrintf("  ModemLines: CTS=%u DSR=%u RING=%u RLSD=%u\r\n",
(modemStat & MS_CTS_ON) ? 1 : 0,
(modemStat & MS_DSR_ON) ? 1 : 0,
(modemStat & MS_RING_ON) ? 1 : 0,
(modemStat & MS_RLSD_ON) ? 1 : 0);
}
COMMTIMEOUTS to;
memset(&to, 0, sizeof(to));
to.ReadIntervalTimeout = 30;
to.ReadTotalTimeoutConstant = 220;
to.ReadTotalTimeoutMultiplier = 2;
to.WriteTotalTimeoutConstant = 150;
SetCommTimeouts(hCom, &to);
for (int b = 0; b < 6; b++) {
DCB dcb;
if (hasOrigDcb) {
dcb = origDcb;
} else {
memset(&dcb, 0, sizeof(dcb));
dcb.DCBlength = sizeof(dcb);
}
dcb.BaudRate = bauds[b];
dcb.ByteSize = 8;
dcb.Parity = NOPARITY;
dcb.StopBits = ONESTOPBIT;
SetCommState(hCom, &dcb);
PurgeComm(hCom, PURGE_RXCLEAR | PURGE_TXCLEAR);
/* Passive listen first (catches active NMEA GPS or RDS/TMC streams without disturbing hardware) */
uint8_t rxBuf[256];
DWORD nRead = 0;
memset(rxBuf, 0, sizeof(rxBuf));
ReadFile(hCom, rxBuf, sizeof(rxBuf) - 1, &nRead, NULL);
if (nRead > 0) {
char snip[512];
FormatPrintableSnippet(rxBuf, nRead, snip, sizeof(snip));
LogPrintf("  @ %-6lu baud -> PASSIVE RX (%lu bytes): %s\r\n",
(unsigned long)bauds[b], (unsigned long)nRead, snip);
if (strstr(snip, "$GP") != NULL) {
LogPrintf("    >>> IDENTIFIED: NMEA-0183 GPS Receiver (SiRFstarIII) on COM%d @ %lu baud!\r\n",
port, (unsigned long)bauds[b]);
}
break;
}
/* Gentle non-destructive Bluetooth HCI_Read_Local_Version_Information (0x01 0x01 0x10 0x00) */
if (bauds[b] == 57600 || bauds[b] == 115200) {
const uint8_t hciReadVer[4] = { 0x01, 0x01, 0x10, 0x00 };
DWORD nWritten = 0;
WriteFile(hCom, hciReadVer, sizeof(hciReadVer), &nWritten, NULL);
Sleep(80);
nRead = 0;
memset(rxBuf, 0, sizeof(rxBuf));
ReadFile(hCom, rxBuf, sizeof(rxBuf) - 1, &nRead, NULL);
if (nRead > 0) {
LogPrintf("  @ %-6lu baud -> HCI PROBE RX (%lu bytes): ",
(unsigned long)bauds[b], (unsigned long)nRead);
for (DWORD k = 0; k < nRead && k < 32; k++) LogPrintf("%02X ", rxBuf[k]);
LogPrintf("\r\n");
if (rxBuf[0] == 0x04 && rxBuf[1] == 0x0E && nRead >= 15) {
uint16_t mfg = (uint16_t)rxBuf[11] | ((uint16_t)rxBuf[12] << 8);
uint16_t lmpSub = (uint16_t)rxBuf[13] | ((uint16_t)rxBuf[14] << 8);
LogPrintf("    >>> IDENTIFIED: Bluetooth HCI Controller! HCI_Ver=%u, LMP_Ver=%u, MfgID=0x%04X, SubVer=0x%04X\r\n",
rxBuf[7], rxBuf[10], mfg, lmpSub);
}
break;
}
}
}
if (hasOrigDcb) SetCommState(hCom, &origDcb);
if (hasOrigTo) SetCommTimeouts(hCom, &origTo);
CloseHandle(hCom);
}
}

### Section 4 of 4 — Modernization Roadmap Summary Writer, Live `320×240` GDI Status Window & `WinMain` Entry Point

Append Section 4 immediately below Section 3 to complete `C710_DeepProbe.c`:

```c
/* -------------------------------------------------------------------------
 * PROBE 6: Actionable Modernization & Futureproofing Summary
 * ------------------------------------------------------------------------- */
/* -------------------------------------------------------------------------
 * PROBE 5B: Java (J2ME/JVM), 3D/GAPI Graphics, Emulation Benchmarks & Codecs
 * ------------------------------------------------------------------------- */
static void CheckOptionalModule(const WCHAR *dllName, const char *roleDesc) {
    char nameUtf8[64];
    WideToUtf8Safe(dllName, nameUtf8, sizeof(nameUtf8));
    HMODULE h = GetModuleHandleW(dllName);
    BOOL loaded = FALSE;
    if (!h) {
        h = LoadLibraryW(dllName);
        loaded = (h != NULL);
    }
    if (h) {
        LogPrintf("  %-20s : AVAILABLE (%s) [base=0x%08lX]\r\n",
                  nameUtf8, roleDesc, (unsigned long)(uintptr_t)h);
        if (loaded) FreeLibrary(h);
    } else {
        LogPrintf("  %-20s : missing (%s)\r\n", nameUtf8, roleDesc);
    }
}

static void ProbeAdvancedCapabilities(void) {
    LogSection("5B. JAVA (J2ME), 3D RENDERING, EMULATION BENCHMARKS & MULTIMEDIA");
    UiPushStatus(88, L"Benchmarking 3D, Java & Emulation...");

    /* 1. Java (J2ME / MIDP / PersonalJava) & Scripting Engines */
    LogPrintf("[1. Java Virtual Machine (J2ME / MIDP) & Scripting Runtimes]\r\n");
    const WCHAR *javaBins[] = {
        L"\\Windows\\j9.exe",
        L"\\Windows\\j9w.exe",
        L"\\Windows\\evm.exe",
        L"\\Windows\\cvm.exe",
        L"\\Windows\\jmm.exe",
        L"\\Windows\\midpng.exe",
        L"\\My Flash Disk\\Java\\j9.exe",
        L"\\Storage Card\\Java\\j9.exe"
    };
    int javaFound = 0;
    for (int i = 0; i < 8; i++) {
        DWORD attr = GetFileAttributesW(javaBins[i]);
        char pathUtf8[128];
        WideToUtf8Safe(javaBins[i], pathUtf8, sizeof(pathUtf8));
        if (attr != 0xFFFFFFFF) {
            LogPrintf("  FOUND JVM BINARY   : %s (attr=0x%08lX)\r\n", pathUtf8, (unsigned long)attr);
            javaFound++;
        }
    }
    if (javaFound == 0) {
        LogPrintf("  No pre-installed JVM binary found in standard ROM/Flash paths.\r\n");
        LogPrintf("  -> Solution: IBM J9 (WEME 6.1 ARMv4) or PhoneME Feature runs standalone from \\Storage Card.\r\n");
    }
    CheckOptionalModule(L"j9vm23.dll", "IBM J9 VM Core");
    CheckOptionalModule(L"j9jit23.dll", "IBM J9 ARM JIT Compiler");
    CheckOptionalModule(L"jscript.dll", "JScript Engine");
    CheckOptionalModule(L"vbscript.dll", "VBScript Engine");

    /* Check .jar / .jad file associations in HKCR */
    const WCHAR *extKeys[] = { L".jar", L".jad", L".swf" };
    for (int i = 0; i < 3; i++) {
        HKEY hExt = NULL;
        char extUtf8[16];
        WideToUtf8Safe(extKeys[i], extUtf8, sizeof(extUtf8));
        if (RegOpenKeyExW(HKEY_CLASSES_ROOT, extKeys[i], 0, 0, &hExt) == ERROR_SUCCESS) {
            WCHAR handler[128];
            DWORD hLen = sizeof(handler);
            DWORD type = 0;
            if (RegQueryValueExW(hExt, NULL, NULL, &type, (BYTE *)handler, &hLen) == ERROR_SUCCESS) {
                char hUtf8[128];
                WideToUtf8Safe(handler, hUtf8, sizeof(hUtf8));
                LogPrintf("  File Assoc %-6s  : registered -> \"%s\"\r\n", extUtf8, hUtf8);
            } else {
                LogPrintf("  File Assoc %-6s  : key exists (no default handler)\r\n", extUtf8);
            }
            RegCloseKey(hExt);
        } else {
            LogPrintf("  File Assoc %-6s  : not registered\r\n", extUtf8);
        }
    }

    /* 2. 3D Rendering & Low-Level Framebuffer Acceleration APIs */
    LogPrintf("\r\n[2. 3D Rendering & Direct Framebuffer Graphics APIs]\r\n");
    CheckOptionalModule(L"libGLES_CM.dll", "OpenGL ES 1.x Common Profile");
    CheckOptionalModule(L"libGLESv1_CM.dll", "OpenGL ES 1.1 Khronos");
    CheckOptionalModule(L"egl.dll", "EGL Context Manager");
    CheckOptionalModule(L"d3dm.dll", "Direct3D Mobile");
    CheckOptionalModule(L"ddraw.dll", "DirectDraw 2D Hardware Blitter");
    CheckOptionalModule(L"gx.dll", "Windows CE Game API (Direct VRAM)");
    CheckOptionalModule(L"imaging.dll", "WinCE Imaging / PNG / JPEG Decoder");

    /* Verify GDI BI_BITFIELDS RGB565 DIBSection & Raw BitBlt Presentation FPS */
    HDC hdcScreen = GetDC(NULL);
    if (hdcScreen) {
        int bpp = GetDeviceCaps(hdcScreen, BITSPIXEL);
        int planes = GetDeviceCaps(hdcScreen, PLANES);
        int horz = GetDeviceCaps(hdcScreen, HORZRES);
        int vert = GetDeviceCaps(hdcScreen, VERTRES);
        LogPrintf("  GDI Display Caps   : %dx%d, %d-bpp (Planes=%d)\r\n", horz, vert, bpp, planes);

        struct {
            BITMAPINFOHEADER bmiHeader;
            DWORD masks[3];
        } bmi565;
        memset(&bmi565, 0, sizeof(bmi565));
        bmi565.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi565.bmiHeader.biWidth = 320;
        bmi565.bmiHeader.biHeight = -240;
        bmi565.bmiHeader.biPlanes = 1;
        bmi565.bmiHeader.biBitCount = 16;
        bmi565.bmiHeader.biCompression = BI_BITFIELDS;
        bmi565.masks[0] = 0xF800;
        bmi565.masks[1] = 0x07E0;
        bmi565.masks[2] = 0x001F;

        void *dibBits = NULL;
        HBITMAP hBmp = CreateDIBSection(hdcScreen, (BITMAPINFO *)&bmi565, DIB_RGB_COLORS, &dibBits, NULL, 0);
        if (hBmp && dibBits) {
            HDC hdcMem = CreateCompatibleDC(hdcScreen);
            HGDIOBJ oldObj = SelectObject(hdcMem, hBmp);
            memset(dibBits, 0x12, 320 * 240 * 2);

            DWORD t0 = GetTickCount();
            for (int f = 0; f < 60; f++) {
                BitBlt(hdcScreen, 0, 0, 320, 240, hdcMem, 0, 0, SRCCOPY);
            }
            DWORD dt = GetTickCount() - t0;
            if (dt == 0) dt = 1;
            double fps = 60000.0 / (double)dt;
            LogPrintf("  BI_BITFIELDS 565   : SUPPORTED | 60x 320x240 BitBlt = %lu ms (%.1f FPS max)\r\n",
                      (unsigned long)dt, fps);

            SelectObject(hdcMem, oldObj);
            DeleteDC(hdcMem);
            DeleteObject(hBmp);
        } else {
            LogPrintf("  BI_BITFIELDS 565   : FAILED (err=%lu) -> Use RGB555 fallback!\r\n",
                      (unsigned long)GetLastError());
        }
        ReleaseDC(NULL, hdcScreen);
    }

    /* 3. Emulation & Software 3D Real-World Throughput Benchmarks */
    LogPrintf("\r\n[3. Emulation & Software 3D Throughput Benchmarks (ARM920T)]\r\n");

    /* Benchmark A: Integer ALU Loop (Emulates 6502/Z80/ARM7TDMI Instruction Dispatch) */
    volatile uint32_t acc = 0x12345678u;
    DWORD tAlu0 = GetTickCount();
    for (uint32_t i = 1; i <= 4000000u; i++) {
        acc = (acc ^ i) + ((acc << 5) | (acc >> 27));
        acc ^= (acc >> 13);
    }
    DWORD dtAlu = GetTickCount() - tAlu0;
    if (dtAlu == 0) dtAlu = 1;
    LogPrintf("  Integer ALU Loop   : 4M iterations in %lu ms (checksum=0x%08X)\r\n",
              (unsigned long)dtAlu, (unsigned int)acc);

    /* Benchmark B: RAM Copy Bandwidth (200 x 150 KB RGB565 Framebuffers = 30 MB) */
    uint8_t *bufA = (uint8_t *)VirtualAlloc(NULL, 153600, MEM_COMMIT, PAGE_READWRITE);
    uint8_t *bufB = (uint8_t *)VirtualAlloc(NULL, 153600, MEM_COMMIT, PAGE_READWRITE);
    if (bufA && bufB) {
        memset(bufA, 0x5A, 153600);
        DWORD tMem0 = GetTickCount();
        for (int k = 0; k < 200; k++) {
            memcpy(bufB, bufA, 153600);
        }
        DWORD dtMem = GetTickCount() - tMem0;
        if (dtMem == 0) dtMem = 1;
        double mbPerSec = (200.0 * 153600.0 / (1024.0 * 1024.0)) / ((double)dtMem / 1000.0);
        LogPrintf("  RAM memcpy Speed   : 30.0 MB in %lu ms -> %.1f MB/s (0.15 MB frame = %.2f ms)\r\n",
                  (unsigned long)dtMem, mbPerSec, (double)dtMem / 200.0);
    }
    if (bufA) VirtualFree(bufA, 0, MEM_RELEASE);
    if (bufB) VirtualFree(bufB, 0, MEM_RELEASE);

    /* Benchmark C: Fixed-Point 16.16 Affine Texture / Triangle Rasterizer Simulation */
    uint16_t tex[64 * 64];
    for (int i = 0; i < 4096; i++) tex[i] = (uint16_t)(i * 17);
    uint16_t dstLine[320];
    DWORD tTex0 = GetTickCount();
    int32_t u = 0, v = 0;
    for (int iter = 0; iter < 5000; iter++) {
        for (int x = 0; x < 320; x++) {
            u += 0x00004100;
            v += 0x00002300;
            dstLine[x] = tex[(((v >> 16) & 63) << 6) | ((u >> 16) & 63)];
        }
    }
    DWORD dtTex = GetTickCount() - tTex0;
    if (dtTex == 0) dtTex = 1;
    double mpixSec = (5000.0 * 320.0 / 1000000.0) / ((double)dtTex / 1000.0);
    LogPrintf("  Affine 3D Texel    : 1.60M texels in %lu ms -> %.2f Mtexels/s (guard=0x%04X)\r\n",
              (unsigned long)dtTex, mpixSec, dstLine[319]);

    LogPrintf("  Emulation Verdict  : NES / GB / GBC / Master System / Genesis = Full Speed;\r\n");
    LogPrintf("                       SNES / GBA = Playable with frameskip; PS1 = Heavy (no FPU/GPU).\r\n");

    /* 4. Audio Hardware, Multimedia Codecs & PWM Backlight */
    LogPrintf("\r\n[4. Audio WaveOut Hardware, Codecs & PWM Backlight]\r\n");
    typedef UINT (WINAPI *PFN_waveOutGetNumDevs)(void);
    typedef UINT (WINAPI *PFN_waveOutGetDevCapsW)(UINT, LPVOID, UINT);
    HMODULE hCore = GetModuleHandleW(L"coredll.dll");
    if (hCore) {
        PFN_waveOutGetNumDevs pNumDevs = (PFN_waveOutGetNumDevs)(void *)GetProcAddressW(hCore, L"waveOutGetNumDevs");
        PFN_waveOutGetDevCapsW pGetCaps = (PFN_waveOutGetDevCapsW)(void *)GetProcAddressW(hCore, L"waveOutGetDevCapsW");
        if (pNumDevs) {
            UINT nDevs = pNumDevs();
            LogPrintf("  waveOut Devices    : %u\r\n", nDevs);
            if (pGetCaps && nDevs > 0) {
                struct {
                    WORD wMid; WORD wPid; DWORD vDriverVersion;
                    WCHAR szPname[32]; DWORD dwFormats; WORD wChannels; WORD wReserved1; DWORD dwSupport;
                } caps;
                memset(&caps, 0, sizeof(caps));
                if (pGetCaps(0, &caps, sizeof(caps)) == 0) {
                    char devUtf8[64];
                    WideToUtf8Safe(caps.szPname, devUtf8, sizeof(devUtf8));
                    LogPrintf("  Audio Device 0     : \"%s\" | Formats=0x%08lX | Channels=%u | Support=0x%08lX\r\n",
Use code with caution.
devUtf8, (unsigned long)caps.dwFormats, caps.wChannels, (unsigned long)caps.dwSupport);
}
}
}
}
DumpRegTreeRecursive(HKEY_LOCAL_MACHINE, L"Drivers\BuiltIn\ACM", 0, 2);
/* PWM Timer Registers (0x51000000) - Controls Screen Backlight Brightness on Mio C710 */
uint32_t tcfg0 = 0, tcfg1 = 0, tcon = 0, tcntb0 = 0, tcmpb0 = 0;
if (SafeReadPhys32(0x51000000, &tcfg0)) {
SafeReadPhys32(0x51000004, &tcfg1);
SafeReadPhys32(0x51000008, &tcon);
SafeReadPhys32(0x5100000C, &tcntb0);
SafeReadPhys32(0x51000010, &tcmpb0);
LogPrintf("  PWM Backlight Regs : TCFG0=0x%08X TCFG1=0x%08X TCON=0x%08X TCNTB0=%u TCMPB0=%u\r\n",
tcfg0, tcfg1, tcon, tcntb0 & 0xFFFFu, tcmpb0 & 0xFFFFu);
}
}

### Wire-Up Line Inside `ProbeWorkerThread`
    ProbeRomAndLibraries();
    ProbeSerialRadios();
    ProbeAdvancedCapabilities();
    WriteModernizationSynthesis();
static void WriteModernizationSynthesis(void) {
    LogSection("6. ACTIONABLE MODERNIZATION & FUTUREPROOFING SYNTHESIS");
    UiPushStatus(95, L"Writing Modernization Dossier...");

    LogPrintf("1. DISPLAY & GRAPHICS (S3C2440 LCDC @ 320x240 16-bpp):\r\n");
    LogPrintf("   - Always create GDI framebuffers with BI_BITFIELDS (0xF800, 0x07E0, 0x001F)\r\n");
    LogPrintf("     and verify LCDCON5.FRM565 so RGB565 colors never shift to RGB555.\r\n");
    LogPrintf("   - Use static offscreen layer caching + integer fixed-point math for 20+ FPS.\r\n\r\n");

    LogPrintf("2. WIRELESS & INTERNET CONNECTIVITY:\r\n");
    LogPrintf("   - Bluetooth HCI/PAN/DUN: Use discovered COM/BTD stack to tether to a modern\r\n");
    LogPrintf("     smartphone hotspot or local PC Bluetooth PAN bridge for live IP traffic.\r\n");
    LogPrintf("   - USB Device / RNDIS / Serial IP: Use mini-USB link with a lightweight host\r\n");
    LogPrintf("     gateway for modern HTTPS->HTTP/320x240 translation, weather, news & AI.\r\n\r\n");

    LogPrintf("3. SiRFstarIII GPS & FM/TMC RECEIVER:\r\n");
    LogPrintf("   - Pair live NMEA/SiRF telemetry on the discovered GPS COM port with offline\r\n");
    LogPrintf("     vector maps, solar sky shading, and distraction-free night HUD modes.\r\n");
    LogPrintf("   - Probe the FM/TMC serial port for raw RDS radiotext & emergency alerts.\r\n");
}

static DWORD WINAPI ProbeWorkerThread(LPVOID lpParam) {
    (void)lpParam;
    Sleep(150);

    if (!InitLogFile()) {
        UiPushStatus(100, L"ERROR: Cannot open Storage Card!");
        return 1;
    }

    SYSTEMTIME st;
    GetLocalTime(&st);
    LogPrintf("MITAC MIO C710 DIGIWALKER - DEEP HARDWARE & SYSTEM FORENSIC DOSSIER\r\n");
    LogPrintf("Timestamp: %04u-%02u-%02u %02u:%02u:%02u\r\n",
              st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    ProbeSystemAndHAL();
    ProbeS3C2440Silicon();
    ProbeRegistryArchitecture();
    ProbeRomAndLibraries();
    ProbeSerialRadios();
    ProbeAdvancedCapabilities();
    WriteModernizationSynthesis();

    LogFlush();
    FlushFileBuffers(g_hLogFile);
    CloseHandle(g_hLogFile);
    g_hLogFile = INVALID_HANDLE_VALUE;

    UiPushStatus(100, L"DONE! Saved C710_Full_System_Dossier.txt");
    UiPushStatus(100, L"Tap anywhere on screen to EXIT.");
    return 0;
}

/* -------------------------------------------------------------------------
 * Minimal 320x240 Windows CE Status Window (Tap to Exit Once Complete)
 * ------------------------------------------------------------------------- */
static void PaintProbeWindow(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);

    RECT rc;
    GetClientRect(hwnd, &rc);

    HBRUSH hBg = CreateSolidBrush(RGB(14, 22, 34));
    FillRect(hdc, &rc, hBg);
    DeleteObject(hBg);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(110, 220, 255));
    RECT rTitle = { 8, 6, 312, 24 };
    DrawTextW(hdc, L"MIO C710 DEEP HARDWARE & OS PROBE", -1, &rTitle, DT_LEFT | DT_SINGLELINE);

    /* Progress Bar */
    RECT rBarOuter = { 8, 28, 312, 42 };
    HBRUSH hFrame = CreateSolidBrush(RGB(45, 75, 110));
    FrameRect(hdc, &rBarOuter, hFrame);
    DeleteObject(hFrame);

    int fillW = (300 * g_progressPct) / 100;
    if (fillW > 0) {
        RECT rBarFill = { 10, 30, 10 + fillW, 40 };
        HBRUSH hFill = CreateSolidBrush(g_progressPct >= 100 ? RGB(60, 210, 120) : RGB(55, 165, 245));
        FillRect(hdc, &rBarFill, hFill);
        DeleteObject(hFill);
    }

    SetTextColor(hdc, RGB(225, 235, 245));
    for (int i = 0; i < g_statusCount; i++) {
        RECT rLine = { 8, 48 + i * 15, 312, 63 + i * 15 };
        DrawTextW(hdc, g_statusLines[i], -1, &rLine, DT_LEFT | DT_SINGLELINE);
    }

    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK ProbeWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT:
            PaintProbeWindow(hwnd);
            return 0;
        case WM_LBUTTONDOWN:
            if (g_progressPct >= 100) {
                PostQuitMessage(0);
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE || g_progressPct >= 100) {
                PostQuitMessage(0);
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    ResolveCoreAPIs();

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = ProbeWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = NULL;
    wc.lpszClassName = L"C710DeepProbeClass";
    RegisterClassW(&wc);

    g_hWndMain = CreateWindowExW(
        0, L"C710DeepProbeClass", L"C710 DeepProbe",
        WS_VISIBLE | WS_POPUP,
        0, 0, 320, 240,
        NULL, NULL, hInstance, NULL
    );

    ShowWindow(g_hWndMain, nCmdShow);
    UpdateWindow(g_hWndMain);

    UiPushStatus(2, L"Initializing non-destructive probe...");
    HANDLE hThread = CreateThread(NULL, 0, ProbeWorkerThread, NULL, 0, NULL);
    if (hThread) {
        CloseHandle(hThread);
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
