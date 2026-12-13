/* ==================== START OF PART 1 OF 10 ==================== */
/*
 * C710_DeepProbe.c (v2 - Full Forensic Edition)
 * Deep-Level Hardware, Bootloader, Firmware, Kernel, Connectivity & OS Probe
 * Target: Mitac Mio C710 DigiWalker (Samsung S3C2440A ARM920T, Windows CE .NET 4.2)
 * Compiler: CeGCC (arm-mingw32ce-gcc -std=c99 -O2 -march=armv4t -mtune=arm920t)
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
    WORD szVendor[100];
    DWORD dwInstructionSet;
    DWORD dwClockSpeed;
} CE_PROCESSOR_INFO;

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
/* ===================== END OF PART 1 OF 10 ===================== */




/* ==================== START OF PART 2 OF 10 ==================== */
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
/* ===================== END OF PART 2 OF 10 ===================== */




/* ==================== START OF PART 3 OF 10 ==================== */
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

static volatile uint8_t *MapPhysicalRegion(uint32_t physAddr, uint32_t sizeBytes, void **outAllocBase) {
    if (!pVirtualCopy || !outAllocBase) return NULL;
    uint32_t pageOffset = physAddr & 0xFFFu;
    uint32_t alignedPhys = physAddr & ~0xFFFu;
    uint32_t mapSize = (sizeBytes + pageOffset + 0xFFFu) & ~0xFFFu;

    void *vBase = VirtualAlloc(NULL, mapSize, MEM_RESERVE, PAGE_NOACCESS);
    if (!vBase) return NULL;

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
/* ===================== END OF PART 3 OF 10 ===================== */





/* ==================== START OF PART 4 OF 10 ==================== */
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
        CE_PROCESSOR_INFO procInfo;
        DWORD ret = 0;
        memset(&procInfo, 0, sizeof(procInfo));
        if (pKernelIoControl(IOCTL_PROCESSOR_INFORMATION, NULL, 0, &procInfo, sizeof(procInfo), &ret)) {
            char core[64], pname[64], vendor[128], cat[128];
            WideToUtf8Safe(procInfo.szProcessCore, core, sizeof(core));
            WideToUtf8Safe(procInfo.szProcessorName, pname, sizeof(pname));
            WideToUtf8Safe((const WCHAR *)procInfo.szVendor, vendor, sizeof(vendor));
            WideToUtf8Safe(procInfo.szCatalogNumber, cat, sizeof(cat));
            LogPrintf("HAL CPU Core      : %s (Rev %u)\r\n", core, procInfo.wCoreRevision);
            LogPrintf("HAL CPU Name      : %s (Rev %u)\r\n", pname, procInfo.wProcessorRevision);
            LogPrintf("HAL CPU Vendor    : %s | Catalog: %s\r\n", vendor, cat);
            LogPrintf("HAL Clock Speed   : %lu Hz (%.2f MHz) | ISA=0x%08lX\r\n",
                      (unsigned long)procInfo.dwClockSpeed, (double)procInfo.dwClockSpeed / 1000000.0,
                      (unsigned long)procInfo.dwInstructionSet);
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
/* ===================== END OF PART 4 OF 10 ===================== */





/* ==================== START OF PART 5 OF 10 ==================== */
static void ProbeS3C2440Silicon(void) {
    LogSection("2. SAMSUNG S3C2440A SOC HARDWARE REGISTERS, BOOTLOADER & CLOCKS");
    UiPushStatus(22, L"Mapping S3C2440A SoC & Bootloader...");

    uint32_t gstatus1 = 0;
    if (!SafeReadPhys32(0x560000B0, &gstatus1)) {
        LogPrintf("Physical register mapping unavailable (VirtualCopy restricted by kernel).\r\n");
        return;
    }
    LogPrintf("GSTATUS1 (Chip ID) : 0x%08X (0x32440000=S3C2440, 0x32440001=S3C2440A)\r\n", gstatus1);

    /* Bootloader / NOR / SteppingStone Header Scan @ 0x00000000 */
    void *bootBase = NULL;
    volatile uint8_t *bootPtr = MapPhysicalRegion(0x00000000, 4096, &bootBase);
    if (bootPtr && !IsBadReadPtr((const void *)bootPtr, 4096)) {
        LogPrintf("\r\n[Bootloader / Reset Vector @ 0x00000000]\r\n");
        LogPrintf("  First 32 bytes: ");
        for (int b = 0; b < 32; b++) LogPrintf("%02X ", bootPtr[b]);
        LogPrintf("\r\n  Printable Bootloader Strings: ");
        char strRun[80];
        int sLen = 0;
        for (int b = 0; b < 4096; b++) {
            uint8_t c = bootPtr[b];
            if (c >= 32 && c <= 126) {
                if (sLen < 78) strRun[sLen++] = (char)c;
            } else {
                if (sLen >= 5) {
                    strRun[sLen] = '\0';
                    LogPrintf("\"%s\" ", strRun);
                }
                sLen = 0;
            }
        }
        LogPrintf("\r\n");
        UnmapPhysicalRegion(bootBase);
    }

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
}
/* ===================== END OF PART 5 OF 10 ===================== */






/* ==================== START OF PART 6 OF 10 ==================== */
static void ProbeS3C2440Peripherals(void) {
    uint32_t gstatus1 = 0;
    if (!SafeReadPhys32(0x560000B0, &gstatus1)) return;

    uint32_t clkcon = 0;
    SafeReadPhys32(0x4C00000C, &clkcon);

    uint32_t misccr = 0, extint0 = 0, extint1 = 0, extint2 = 0;
    SafeReadPhys32(0x56000080, &misccr);
    SafeReadPhys32(0x56000088, &extint0);
    SafeReadPhys32(0x5600008C, &extint1);
    SafeReadPhys32(0x56000090, &extint2);
    LogPrintf("  MISCCR=0x%08X (USB_PAD_Host=%u, CLKSEL0=%u, CLKSEL1=%u)\r\n",
              misccr, (misccr >> 3) & 1u, (misccr >> 4) & 7u, (misccr >> 8) & 7u);
    LogPrintf("  EXTINT0=0x%08X, EXTINT1=0x%08X, EXTINT2=0x%08X\r\n", extint0, extint1, extint2);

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
        LogPrintf("  OHCI Host Clock is GATED OFF in CLKCON (can be enabled in software if USB_PAD routed).\r\n");
    }
    if (clkcon & (1u << 7)) {
        uint32_t funcAddr = 0, pwrReg = 0, epIntEn = 0;
        SafeReadPhys32(0x52000140, &funcAddr);
        SafeReadPhys32(0x52000144, &pwrReg);
        SafeReadPhys32(0x5200015C, &epIntEn);
        LogPrintf("  USB Device Active : FUNC_ADDR=0x%02X, PWR_REG=0x%02X, EP_INT_EN=0x%02X\r\n",
                  funcAddr & 0xFFu, pwrReg & 0xFFu, epIntEn & 0xFFu);
    }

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
/* ===================== END OF PART 6 OF 10 ===================== */




/* ==================== START OF PART 7 OF 10 ==================== */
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
        DWORD dataLen = sizeof(data) - 4;
        DWORD type = 0;
        memset(data, 0, sizeof(data));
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
            const WCHAR *end = (const WCHAR *)(data + (dataLen & ~1u));
            while (p < end && *p) {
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
    UiPushStatus(38, L"Scanning Registry & Active Drivers...");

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
/* ===================== END OF PART 7 OF 10 ===================== */





/* ==================== START OF PART 8 OF 10 ==================== */
static void ProbeSerialPorts(void) {
    LogSection("4. SERIAL PORTS (COM0..COM9) & LIVE GPS / TMC STREAM CAPTURE");
    UiPushStatus(55, L"Capturing live GPS (COM2) & TMC (COM1)...");

    for (int port = 0; port <= 9; port++) {
        WCHAR devName[16];
        _snwprintf(devName, 15, L"COM%d:", port);
        devName[15] = L'\0';

        HANDLE hCom = CreateFileW(devName, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (hCom == INVALID_HANDLE_VALUE) {
            DWORD err = GetLastError();
            if (err != ERROR_FILE_NOT_FOUND && err != ERROR_DEV_NOT_EXIST) {
                LogPrintf("  COM%d: BUSY / IN USE (err=%lu - likely active GPS or Bluetooth stack)\r\n",
                          port, (unsigned long)err);
            }
            continue;
        }

        DCB dcb;
        memset(&dcb, 0, sizeof(dcb));
        dcb.DCBlength = sizeof(dcb);
        GetCommState(hCom, &dcb);
        LogPrintf("  COM%d: OPENED OK (Default Baud=%lu, ByteSize=%u, Parity=%u, StopBits=%u)\r\n",
                  port, (unsigned long)dcb.BaudRate, dcb.ByteSize, dcb.Parity, dcb.StopBits);

        /* Listen longer (1.5s) on COM1 (TMC) & COM2 (GPS) at 4800 bps to capture full NMEA/RDS sentences */
        DWORD bauds[] = { 4800, 9600, 57600, 115200 };
        int maxBaudIdx = (port == 1 || port == 2) ? 2 : 4;
        for (int b = 0; b < maxBaudIdx; b++) {
            dcb.BaudRate = bauds[b];
            dcb.ByteSize = 8;
            dcb.Parity = NOPARITY;
            dcb.StopBits = ONESTOPBIT;
            SetCommState(hCom, &dcb);

            COMMTIMEOUTS to;
            memset(&to, 0, sizeof(to));
            to.ReadIntervalTimeout = 100;
            to.ReadTotalTimeoutConstant = (port == 1 || port == 2) ? 1500 : 250;
            SetCommTimeouts(hCom, &to);

            PurgeComm(hCom, PURGE_RXCLEAR | PURGE_TXCLEAR);
            Sleep((port == 1 || port == 2) ? 600 : 120);

            char rxBuf[512];
            DWORD bytesRead = 0;
            memset(rxBuf, 0, sizeof(rxBuf));
            if (ReadFile(hCom, rxBuf, sizeof(rxBuf) - 1, &bytesRead, NULL) && bytesRead > 0) {
                LogPrintf("    -> Live Stream @ %lu bps (%lu bytes):\r\n       ",
                          (unsigned long)bauds[b], (unsigned long)bytesRead);
                for (DWORD k = 0; k < bytesRead; k++) {
                    unsigned char c = (unsigned char)rxBuf[k];
                    if (c == '\r') continue;
                    if (c == '\n') {
                        LogPrintf("\r\n       ");
                    } else if (c >= 32 && c <= 126) {
                        LogPrintf("%c", (char)c);
                    } else {
                        LogPrintf("[%02X]", c);
                    }
                }
                LogPrintf("\r\n");
                break;
            }
        }
        CloseHandle(hCom);
    }
}

static void ProbeRunningProcesses(void) {
    LogSection("5. ACTIVE PROCESSES & LOADED SYSTEM MODULES (TOOLHELP NOHEAPS)");
    UiPushStatus(72, L"Enumerating Processes (NOHEAPS mode)...");

    HMODULE hToolhelp = LoadLibraryW(L"toolhelp.dll");
    if (!hToolhelp) {
        LogPrintf("toolhelp.dll not available on this OS image.\r\n");
        return;
    }

    typedef HANDLE (WINAPI *PFN_CreateToolhelp32Snapshot)(DWORD, DWORD);
    typedef BOOL (WINAPI *PFN_Process32FirstW)(HANDLE, void *);
    typedef BOOL (WINAPI *PFN_Process32NextW)(HANDLE, void *);
    typedef BOOL (WINAPI *PFN_CloseToolhelp32Snapshot)(HANDLE);

    PFN_CreateToolhelp32Snapshot pSnap = (PFN_CreateToolhelp32Snapshot)(void *)GetProcAddressW(hToolhelp, L"CreateToolhelp32Snapshot");
    PFN_Process32FirstW pFirst = (PFN_Process32FirstW)(void *)GetProcAddressW(hToolhelp, L"Process32FirstW");
    PFN_Process32NextW pNext = (PFN_Process32NextW)(void *)GetProcAddressW(hToolhelp, L"Process32NextW");
    PFN_CloseToolhelp32Snapshot pCloseSnap = (PFN_CloseToolhelp32Snapshot)(void *)GetProcAddressW(hToolhelp, L"CloseToolhelp32Snapshot");

    if (pSnap && pFirst && pNext) {
        /* 0x80000002 = TH32CS_SNAPNOHEAPS | TH32CS_SNAPPROCESS (required on WinCE 4.2) */
        HANDLE hSnap = pSnap(0x80000002u, 0);
        if (hSnap == INVALID_HANDLE_VALUE) {
            hSnap = pSnap(0x00000002u, 0);
        }
        if (hSnap != INVALID_HANDLE_VALUE) {
            struct {
                DWORD dwSize;
                DWORD cntUsage;
                DWORD th32ProcessID;
                DWORD th32DefaultHeapID;
                DWORD th32ModuleID;
                DWORD cntThreads;
                DWORD th32ParentProcessID;
                LONG  pcPriClassBase;
                DWORD dwFlags;
                WCHAR szExeFile[MAX_PATH];
                DWORD th32MemoryBase;
                DWORD th32AccessKey;
            } pe;
            memset(&pe, 0, sizeof(pe));
            pe.dwSize = sizeof(pe);
            if (pFirst(hSnap, &pe)) {
                do {
                    char exeUtf8[MAX_PATH];
                    WideToUtf8Safe(pe.szExeFile, exeUtf8, sizeof(exeUtf8));
                    LogPrintf("  PID=0x%08lX | Threads=%-3lu | Base=0x%08lX | %s\r\n",
                              (unsigned long)pe.th32ProcessID, (unsigned long)pe.cntThreads,
                              (unsigned long)pe.th32MemoryBase, exeUtf8);
                } while (pNext(hSnap, &pe));
            } else {
                LogPrintf("  Process32FirstW returned FALSE (err=%lu)\r\n", (unsigned long)GetLastError());
            }
            if (pCloseSnap) pCloseSnap(hSnap);
            else CloseHandle(hSnap);
        } else {
            LogPrintf("  CreateToolhelp32Snapshot failed (err=%lu)\r\n", (unsigned long)GetLastError());
        }
    }
    FreeLibrary(hToolhelp);
}
/* ===================== END OF PART 8 OF 10 ===================== */





/* ==================== START OF PART 9 OF 10 ==================== */
static void DumpConfigFileSnippet(const WCHAR *path) {
    char pathUtf8[MAX_PATH];
    WideToUtf8Safe(path, pathUtf8, sizeof(pathUtf8));

    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;

    BYTE buf[2048];
    DWORD readBytes = 0;
    if (ReadFile(h, buf, sizeof(buf) - 2, &readBytes, NULL) && readBytes > 0) {
        buf[readBytes] = 0;
        buf[readBytes + 1] = 0;
        LogPrintf("\r\n--- [FILE CONTENT: %s (%lu bytes)] ---\r\n", pathUtf8, (unsigned long)readBytes);
        /* Detect UTF-16LE vs ASCII */
        if (readBytes >= 4 && buf[1] == 0 && buf[3] == 0) {
            char utf8Out[2048];
            WideToUtf8Safe((const WCHAR *)buf, utf8Out, sizeof(utf8Out));
            LogPrintf("%s\r\n", utf8Out);
        } else {
            for (DWORD i = 0; i < readBytes; i++) {
                unsigned char c = buf[i];
                if (c == '\r' || c == '\n' || c == '\t' || (c >= 32 && c <= 126)) {
                    LogPrintf("%c", (char)c);
                } else {
                    LogPrintf("[%02X]", c);
                }
            }
            LogPrintf("\r\n");
        }
    }
    CloseHandle(h);
}

static void ScanFileSystemTree(const WCHAR *dirPath, int depth, int maxDepth, DWORD *fileCount, DWORD *dirCount) {
    if (depth > maxDepth) return;

    WCHAR searchPattern[MAX_PATH];
    if (wcscmp(dirPath, L"\\") == 0) {
        wcscpy(searchPattern, L"\\*");
    } else {
        _snwprintf(searchPattern, MAX_PATH - 1, L"%s\\*", dirPath);
        searchPattern[MAX_PATH - 1] = L'\0';
    }

    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(searchPattern, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    char pad[32];
    int indent = depth * 2;
    if (indent > 28) indent = 28;
    memset(pad, ' ', (size_t)indent);
    pad[indent] = '\0';

    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;

        WCHAR fullPath[MAX_PATH];
        if (wcscmp(dirPath, L"\\") == 0) {
            _snwprintf(fullPath, MAX_PATH - 1, L"\\%s", fd.cFileName);
        } else {
            _snwprintf(fullPath, MAX_PATH - 1, L"%s\\%s", dirPath, fd.cFileName);
        }
        fullPath[MAX_PATH - 1] = L'\0';

        char nameUtf8[MAX_PATH];
        WideToUtf8Safe(fd.cFileName, nameUtf8, sizeof(nameUtf8));

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            (*dirCount)++;
            LogPrintf("%s[DIR]  %s (attr=0x%04lX)\r\n", pad, nameUtf8, (unsigned long)fd.dwFileAttributes);
            if (depth == 0 && _wcsicmp(fd.cFileName, L"Storage Card") == 0) continue;
            ScanFileSystemTree(fullPath, depth + 1, maxDepth, fileCount, dirCount);
        } else {
            (*fileCount)++;
            LogPrintf("%s[FILE] %-32s | %9lu bytes | attr=0x%04lX\r\n",
                      pad, nameUtf8, (unsigned long)fd.nFileSizeLow, (unsigned long)fd.dwFileAttributes);
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
}

static void ProbeFileSystemAndExecutables(void) {
    LogSection("6. KEY OEM CONFIG FILES & INTERNAL FILESYSTEM INVENTORY");
    UiPushStatus(85, L"Reading OEM configs & ROM files...");

    DumpConfigFileSnippet(L"\\Windows\\ppath.txt");
    DumpConfigFileSnippet(L"\\Windows\\ceconfig.h");
    DumpConfigFileSnippet(L"\\Windows\\BTDynamicConfig.ini");
    DumpConfigFileSnippet(L"\\Windows\\bttl.ini");
    DumpConfigFileSnippet(L"\\My Flash Disk\\config.sys");
    DumpConfigFileSnippet(L"\\My Flash Disk\\Setting.dat");
    DumpConfigFileSnippet(L"\\My Flash Disk\\launcher_time.txt");

    LogPrintf("\r\n[Directory Tree]\r\n");
    DWORD files = 0, dirs = 0;
    ScanFileSystemTree(L"\\", 0, 3, &files, &dirs);
    LogPrintf("\r\nTotal Indexed: %lu directories, %lu files.\r\n",
              (unsigned long)dirs, (unsigned long)files);
}
/* ===================== END OF PART 9 OF 10 ===================== */





/* ==================== START OF PART 10 OF 10 ==================== */
static void RunFullSystemProbe(void) {
    ResolveCoreAPIs();
    if (!InitLogFile()) {
        UiPushStatus(100, L"ERROR: Cannot create log file!");
        return;
    }

    LogPrintf("MITAC MIO C710 DIGIWALKER - DEEP SYSTEM & HARDWARE FORENSIC DOSSIER (v2)\r\n");
    LogPrintf("Generated by C710_DeepProbe.exe\r\n");

    ProbeSystemAndHAL();
    LogFlush();

    ProbeS3C2440Silicon();
    ProbeS3C2440Peripherals();
    LogFlush();

    ProbeRegistryArchitecture();
    LogFlush();

    ProbeSerialPorts();
    LogFlush();

    ProbeRunningProcesses();
    LogFlush();

    ProbeFileSystemAndExecutables();
    LogFlush();

    if (g_hLogFile != INVALID_HANDLE_VALUE) {
        CloseHandle(g_hLogFile);
        g_hLogFile = INVALID_HANDLE_VALUE;
    }

    UiPushStatus(100, L"DONE! Saved: %s", g_outPath);
}

static LRESULT CALLBACK ProbeWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);
            RECT rc;
            GetClientRect(hWnd, &rc);

            HBRUSH bgBrush = CreateSolidBrush(RGB(18, 24, 38));
            FillRect(hdc, &rc, bgBrush);
            DeleteObject(bgBrush);

            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(100, 220, 255));
            RECT titleRc = { 10, 8, rc.right - 10, 28 };
            DrawTextW(hdc, L"Mio C710 Deep System Probe v2", -1, &titleRc, DT_LEFT | DT_SINGLELINE);

            RECT barBg = { 10, 32, rc.right - 10, 46 };
            HBRUSH barFrame = CreateSolidBrush(RGB(45, 60, 85));
            FillRect(hdc, &barBg, barFrame);
            DeleteObject(barFrame);

            int fillW = ((rc.right - 20) * g_progressPct) / 100;
            if (fillW > 0) {
                RECT barFill = { 10, 32, 10 + fillW, 46 };
                HBRUSH greenBr = CreateSolidBrush(RGB(40, 210, 120));
                FillRect(hdc, &barFill, greenBr);
                DeleteObject(greenBr);
            }

            SetTextColor(hdc, RGB(230, 240, 250));
            for (int i = 0; i < g_statusCount; i++) {
                RECT lineRc = { 10, 54 + (i * 15), rc.right - 10, 69 + (i * 15) };
                DrawTextW(hdc, g_statusLines[i], -1, &lineRc, DT_LEFT | DT_SINGLELINE);
            }
            EndPaint(hWnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_KEYDOWN:
            if (g_progressPct >= 100) {
                PostQuitMessage(0);
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrev;
    (void)lpCmdLine;

    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = ProbeWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"C710DeepProbeWnd";
    RegisterClassW(&wc);

    int scrW = GetSystemMetrics(SM_CXSCREEN);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    if (scrW <= 0) scrW = 320;
    if (scrH <= 0) scrH = 240;

    g_hWndMain = CreateWindowW(L"C710DeepProbeWnd", L"C710 DeepProbe v2", WS_POPUP | WS_VISIBLE,
                               0, 0, scrW, scrH, NULL, NULL, hInst, NULL);
    ShowWindow(g_hWndMain, nCmdShow);
    UpdateWindow(g_hWndMain);

    UiPushStatus(2, L"Starting hardware, bootloader & OS scan...");
    RunFullSystemProbe();

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
/* ===================== END OF PART 10 OF 10 ===================== */