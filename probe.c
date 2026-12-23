/* hwprobe v1 - read-only hardware survey for Mio C710 (CE 4.2, CeGCC, coredll only).
   Writes hwprobe_log.txt next to the exe. Never writes to registers or flash. */
#include <windows.h>

#define PHYS 0x400  /* PAGE_PHYSICAL */
typedef BOOL (*VCOPY)(LPVOID, LPVOID, DWORD, DWORD);
typedef BOOL (*SKMODE)(BOOL);
typedef DWORD (*SPERM)(DWORD);

static HANDLE logf;
static VCOPY vcopy;

static void out(const WCHAR *s)
{
    char a[2100]; DWORD w;
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, a, sizeof(a) - 3, NULL, NULL);
    if (n <= 0) return;
    n--; a[n++] = '\r'; a[n++] = '\n';
    WriteFile(logf, a, n, &w, NULL);
    FlushFileBuffers(logf);   /* so a hang still leaves the log */
}
#define LOG(...) do { WCHAR b_[1024]; wsprintfW(b_, __VA_ARGS__); out(b_); } while (0)

static volatile DWORD *map(DWORD pa)
{
    void *v = VirtualAlloc(0, 4096, MEM_RESERVE, PAGE_NOACCESS);
    if (!v || !vcopy) return NULL;
    if (!vcopy(v, (LPVOID)(pa >> 8), 4096, PAGE_READWRITE | PAGE_NOCACHE | PHYS)) {
        VirtualFree(v, 0, MEM_RELEASE);
        return NULL;
    }
    return (volatile DWORD *)v;
}

/* Only listed offsets are read: FIFO and data registers are left alone. */
static void regs(const WCHAR *name, DWORD pa, const WORD *off, int n)
{
    volatile DWORD *r;
    int i;
    LOG(L"[%s @ %08X]", name, pa);
    r = map(pa);
    if (!r) { LOG(L"  map failed, error %d", GetLastError()); return; }
    for (i = 0; i < n; i++)
        LOG(L"  +%02X = %08X", off[i], r[off[i] / 4]);
    VirtualFree((void *)r, 0, MEM_RELEASE);
}
#define REGS(name, pa, ...) do { static const WORD o_[] = {__VA_ARGS__}; \
    regs(name, pa, o_, sizeof(o_) / sizeof(o_[0])); } while (0)

static void reg_dump(const WCHAR *path, int depth)
{
    HKEY k; DWORD i, j, nl, dl, type;
    WCHAR name[128], sub[400];
    BYTE data[512];
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, 0, &k) != ERROR_SUCCESS) return;
    LOG(L"[%s]", path);
    for (i = 0; ; i++) {
        nl = 128; dl = sizeof(data) - 4;
        memset(data, 0, sizeof(data));
        if (RegEnumValueW(k, i, name, &nl, NULL, &type, data, &dl) != ERROR_SUCCESS) break;
        if (type == REG_DWORD)
            LOG(L"  %s = 0x%08X", name, *(DWORD *)data);
        else if (type == REG_SZ || type == REG_EXPAND_SZ || type == REG_MULTI_SZ) {
            WCHAR *s = (WCHAR *)data;
            if (type == REG_MULTI_SZ)
                for (j = 0; j + 2 < dl / 2; j++) if (!s[j] && s[j + 1]) s[j] = L'|';
            LOG(L"  %s = %s", name, s);
        } else {
            WCHAR hex[80]; int p = 0;
            hex[0] = 0;
            for (j = 0; j < dl && j < 32; j++) p += wsprintfW(hex + p, L"%02X", data[j]);
            LOG(L"  %s = bin(%d) %s", name, dl, hex);
        }
    }
    for (i = 0; depth > 0; i++) {
        nl = 128;
        if (RegEnumKeyExW(k, i, name, &nl, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
        if (lstrlenW(path) + nl + 2 < 400) {
            wsprintfW(sub, L"%s\\%s", path, name);
            reg_dump(sub, depth - 1);
        }
    }
    RegCloseKey(k);
}

static void files(const WCHAR *pattern)
{
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pattern, &f);
    LOG(L"[files %s]", pattern);
    if (h == INVALID_HANDLE_VALUE) return;
    do LOG(L"  %s  %d  attr=%08X", f.cFileName, f.nFileSizeLow, f.dwFileAttributes);
    while (FindNextFileW(h, &f));
    FindClose(h);
}

static void cpu(SKMODE kmode)
{
    DWORD psr, id, cache, ctrl;
    if (kmode) kmode(TRUE);
    __asm__ volatile("mrs %0, cpsr" : "=r"(psr));   /* allowed in any mode */
    LOG(L"CPSR = %08X", psr);
    if ((psr & 0x1F) == 0x10) { LOG(L"user mode: CP15 skipped"); return; }
    __asm__ volatile("mrc p15, 0, %0, c0, c0, 0" : "=r"(id));
    __asm__ volatile("mrc p15, 0, %0, c0, c0, 1" : "=r"(cache));
    __asm__ volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(ctrl));
    LOG(L"CPU id=%08X cache=%08X control=%08X", id, cache, ctrl);
}

/* Log which GPIO pins change while buttons and cables are used. */
static void watch(void)
{
    static const WORD dat[] = {0x04,0x14,0x24,0x34,0x44,0x54,0x64,0x74,0xD4};
    static const char bank[] = "ABCDEFGHJ";
    DWORD last[9], count[9] = {0}, start, now, v;
    volatile DWORD *g = map(0x56000000);
    int i;
    if (!g) { LOG(L"watch: GPIO map failed"); return; }
    MessageBoxW(NULL, L"Tap OK, then press every button ONE at a time (hold 1 sec). "
        L"Then plug and unplug USB and headphones. 40 seconds. "
        L"Do not touch reset, power switch or SD card.", L"hwprobe", MB_OK);
    LOG(L"[pin changes, ms bank old new]");
    for (i = 0; i < 9; i++) last[i] = g[dat[i] / 4];
    start = GetTickCount();
    while ((now = GetTickCount()) - start < 40000) {
        for (i = 0; i < 9; i++) {
            v = g[dat[i] / 4];
            if (v != last[i] && count[i] < 80) {
                LOG(L"  %d GP%c %08X %08X", now - start, bank[i], last[i], v);
                count[i]++;
            }
            last[i] = v;
        }
        Sleep(30);
    }
    VirtualFree((void *)g, 0, MEM_RELEASE);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPWSTR cmd, int show)
{
    WCHAR path[MAX_PATH];
    HMODULE core = LoadLibraryW(L"coredll.dll");
    SKMODE kmode = (SKMODE)GetProcAddressW(core, L"SetKMode");
    SPERM perm = (SPERM)GetProcAddressW(core, L"SetProcPermissions");
    SYSTEM_INFO si;
    OSVERSIONINFOW os;
    MEMORYSTATUS ms;
    int i;

    GetModuleFileNameW(NULL, path, MAX_PATH);
    for (i = lstrlenW(path); i > 0 && path[i - 1] != L'\\'; i--) ;
    lstrcpyW(path + i, L"hwprobe_log.txt");
    logf = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
    if (logf == INVALID_HANDLE_VALUE) {
        MessageBoxW(NULL, L"Cannot create the log file.", L"hwprobe", MB_OK);
        return 1;
    }
    vcopy = (VCOPY)GetProcAddressW(core, L"VirtualCopy");

    LOG(L"hwprobe v1");
    memset(&os, 0, sizeof(os)); os.dwOSVersionInfoSize = sizeof(os);
    GetVersionExW(&os);
    GetSystemInfo(&si);
    ms.dwLength = sizeof(ms); GlobalMemoryStatus(&ms);
    LOG(L"CE %d.%d build %d", os.dwMajorVersion, os.dwMinorVersion, os.dwBuildNumber);
    LOG(L"processor %d, page %d, RAM total %d free %d", si.dwProcessorType,
        si.dwPageSize, ms.dwTotalPhys, ms.dwAvailPhys);

    files(L"\\*");
    files(L"\\Windows\\*.dll");
    files(L"\\Windows\\*.exe");
    reg_dump(L"Drivers\\BuiltIn", 4);
    reg_dump(L"Drivers\\Active", 2);
    reg_dump(L"Drivers\\USB", 3);
    reg_dump(L"System\\StorageManager", 4);

    LOG(L"--- hardware ---");
    if (perm) perm(0xFFFFFFFF);
    cpu(kmode);
    REGS(L"GPIO", 0x56000000, 0x00,0x04,0x10,0x14,0x18,0x20,0x24,0x28,0x30,0x34,0x38,
         0x40,0x44,0x48,0x50,0x54,0x58,0x60,0x64,0x68,0x70,0x74,0x78,0x80,0x88,0x8C,
         0x90,0xB0,0xD0,0xD4,0xD8);
    REGS(L"CLOCK", 0x4C000000, 0x00,0x04,0x08,0x0C,0x10,0x14,0x18);
    REGS(L"MEMCTRL", 0x48000000, 0x00,0x04,0x08,0x0C,0x10,0x14,0x18,0x1C,0x20,0x24,
         0x28,0x2C,0x30);
    REGS(L"LCD", 0x4D000000, 0x00,0x04,0x08,0x0C,0x10,0x14,0x18,0x1C,0x50,0x60);
    REGS(L"NAND", 0x4E000000, 0x00,0x04);
    REGS(L"PWM", 0x51000000, 0x00,0x04,0x08,0x0C,0x10,0x18,0x1C,0x24,0x28,0x30,0x34);
    REGS(L"IRQ", 0x4A000000, 0x04,0x08,0x1C);
    REGS(L"ADC", 0x58000000, 0x00,0x04,0x08);
    REGS(L"SDI", 0x5A000000, 0x00,0x04,0x08);
    REGS(L"IIS", 0x55000000, 0x00,0x04,0x08,0x0C);
    REGS(L"IIC", 0x54000000, 0x00,0x04);
    REGS(L"UART0", 0x50000000, 0x00,0x04,0x08,0x28);
    REGS(L"UART1", 0x50004000, 0x00,0x04,0x08,0x28);
    REGS(L"UART2", 0x50008000, 0x00,0x04,0x08,0x28);

    watch();
    LOG(L"--- done ---");
    CloseHandle(logf);
    MessageBoxW(NULL, L"Done. Send me hwprobe_log.txt.", L"hwprobe", MB_OK);
    return 0;
}
