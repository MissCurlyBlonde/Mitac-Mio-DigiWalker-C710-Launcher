#include <windows.h>
#include <stdio.h>
#include <stdint.h>

/* Explicit WinCE 4.2 kernel memory mapping definitions for cegcc */
#ifndef PAGE_PHYSICAL
#define PAGE_PHYSICAL 0x400
#endif

extern BOOL VirtualCopy(LPVOID lpvDest, LPVOID lpvSrc, DWORD cbSize, DWORD fdwProtect);

/* S3C2440A Physical Peripheral Base Addresses */
#define S3C2440_LCD_BASE    0x4D000000
#define S3C2440_PWM_BASE    0x51000000
#define S3C2440_GPIO_BASE   0x56000000
#define MAP_WINDOW_SIZE     0x1000

/* Map a 4KB physical hardware register block into uncached virtual memory */
static volatile uint32_t* map_phys_block(uint32_t phys_addr) {
    void* vaddr = VirtualAlloc(NULL, MAP_WINDOW_SIZE, MEM_RESERVE, PAGE_NOACCESS);
    if (!vaddr) return NULL;

    /* VirtualCopy expects physical address shifted right by 8 bits when PAGE_PHYSICAL is set */
    if (!VirtualCopy(vaddr, (LPVOID)(phys_addr >> 8), MAP_WINDOW_SIZE,
                     PAGE_READWRITE | PAGE_NOCACHE | PAGE_PHYSICAL)) {
        VirtualFree(vaddr, 0, MEM_RELEASE);
        return NULL;
    }
    return (volatile uint32_t*)vaddr;
}

/* Safe PE Export Table Dumper for ROM DLLs (no SEH required) */
static void dump_rom_dll_exports(const wchar_t* dll_path, FILE* log) {
    fwprintf(log, L"\n=== PE EXPORT FORENSICS: %s ===\n", dll_path);

    HANDLE hFile = CreateFileW(dll_path, GENERIC_READ, FILE_SHARE_READ, NULL,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        fwprintf(log, L"[!] Cannot open file (Err: %lu)\n", GetLastError());
        return;
    }

    DWORD fileSize = GetFileSize(hFile, NULL);
    if (fileSize == INVALID_FILE_SIZE || fileSize < sizeof(IMAGE_DOS_HEADER)) {
        CloseHandle(hFile);
        return;
    }

    uint8_t* buf = (uint8_t*)LocalAlloc(LMEM_FIXED, fileSize);
    if (!buf) {
        CloseHandle(hFile);
        return;
    }

    DWORD bytesRead = 0;
    if (!ReadFile(hFile, buf, fileSize, &bytesRead, NULL) || bytesRead != fileSize) {
        fwprintf(log, L"[!] ReadFile failed (Err: %lu)\n", GetLastError());
        LocalFree(buf);
        CloseHandle(hFile);
        return;
    }
    CloseHandle(hFile);

    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)buf;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || (DWORD)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS) > fileSize) {
        fwprintf(log, L"[!] Invalid DOS/NT header\n");
        LocalFree(buf);
        return;
    }

    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(buf + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        fwprintf(log, L"[!] Invalid PE signature\n");
        LocalFree(buf);
        return;
    }

    DWORD expRva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress;
    DWORD expSize = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].Size;
    if (expRva == 0 || expSize == 0) {
        fwprintf(log, L"[*] No Export Directory present.\n");
        LocalFree(buf);
        return;
    }

    /* Convert RVA to Raw File Offset via Section Headers */
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    DWORD expOffset = 0;
    DWORD rvaDelta = 0;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        DWORD secStart = sec[i].VirtualAddress;
        DWORD secEnd   = secStart + sec[i].SizeOfRawData;
        if (expRva >= secStart && expRva < secEnd) {
            rvaDelta = sec[i].VirtualAddress - sec[i].PointerToRawData;
            expOffset = expRva - rvaDelta;
            break;
        }
    }

    if (expOffset == 0 || expOffset + sizeof(IMAGE_EXPORT_DIRECTORY) > fileSize) {
        fwprintf(log, L"[!] Export directory outside raw file bounds (XIP compressed section).\n");
        LocalFree(buf);
        return;
    }

    IMAGE_EXPORT_DIRECTORY* expDir = (IMAGE_EXPORT_DIRECTORY*)(buf + expOffset);
    DWORD* funcRvas = (DWORD*)(buf + (expDir->AddressOfFunctions - rvaDelta));
    DWORD* nameRvas = (DWORD*)(buf + (expDir->AddressOfNames - rvaDelta));
    WORD*  ordinals = (WORD*)(buf + (expDir->AddressOfNameOrdinals - rvaDelta));

    if (IsBadReadPtr(funcRvas, expDir->NumberOfFunctions * 4) ||
        IsBadReadPtr(nameRvas, expDir->NumberOfNames * 4) ||
        IsBadReadPtr(ordinals, expDir->NumberOfNames * 2)) {
        fwprintf(log, L"[!] Export table pointers out of bounds.\n");
        LocalFree(buf);
        return;
    }

    fwprintf(log, L"Exported Functions: %lu | Named: %lu\n",
             expDir->NumberOfFunctions, expDir->NumberOfNames);

    for (DWORD i = 0; i < expDir->NumberOfNames; i++) {
        DWORD nameOff = nameRvas[i] - rvaDelta;
        if (nameOff < fileSize) {
            const char* fnName = (const char*)(buf + nameOff);
            WORD ord = ordinals[i];
            DWORD fnRva = (ord < expDir->NumberOfFunctions) ? funcRvas[ord] : 0;
            fprintf(log, "  [Ord %3u] RVA: 0x%08lX | %s\n",
                    (unsigned)(ord + expDir->Base), fnRva, fnName);
        }
    }

    LocalFree(buf);
}

/* Probe S3C2440A Silicon Registers directly */
static void probe_s3c2440_silicon(FILE* log) {
    fwprintf(log, L"\n=== S3C2440A DIRECT SILICON PROBE ===\n");

    volatile uint32_t* lcd  = map_phys_block(S3C2440_LCD_BASE);
    volatile uint32_t* pwm  = map_phys_block(S3C2440_PWM_BASE);
    volatile uint32_t* gpio = map_phys_block(S3C2440_GPIO_BASE);

    if (lcd) {
        uint32_t lcdcon1   = lcd[0x00 / 4];
        uint32_t lcdsaddr1 = lcd[0x14 / 4];
        uint32_t lcdsaddr2 = lcd[0x18 / 4];
        /* Reconstruct 29-bit physical framebuffer start address from LCDBANK + LCDBASEU */
        uint32_t fb_phys = ((lcdsaddr1 >> 21) << 22) | ((lcdsaddr1 & 0x1FFFFF) << 1);
        fwprintf(log, L"[LCD] LCDCON1: 0x%08X | LCDSADDR1: 0x%08X | LCDSADDR2: 0x%08X\n",
                 lcdcon1, lcdsaddr1, lcdsaddr2);
        fwprintf(log, L"[LCD] Active Physical Framebuffer Address: 0x%08X\n", fb_phys);
        VirtualFree((void*)lcd, 0, MEM_RELEASE);
    } else {
        fwprintf(log, L"[!] Failed to map LCD Controller (0x4D000000)\n");
    }

    if (pwm) {
        /* Timer 0/1 typically drive LCD backlight PWM on MiTAC S3C2440 boards */
        fwprintf(log, L"[PWM] TCFG0: 0x%08X | TCFG1: 0x%08X | TCON: 0x%08X\n",
                 pwm[0x00 / 4], pwm[0x04 / 4], pwm[0x08 / 4]);
        fwprintf(log, L"[PWM] TCNTB0: 0x%08X | TCMPB0: 0x%08X | TCNTB1: 0x%08X | TCMPB1: 0x%08X\n",
                 pwm[0x0C / 4], pwm[0x10 / 4], pwm[0x18 / 4], pwm[0x1C / 4]);
        VirtualFree((void*)pwm, 0, MEM_RELEASE);
    }

    if (gpio) {
        /* GPBCON/GPBDAT (0x10/0x14) and GPGCON/GPGDAT (0x60/0x64) hold backlight & power-rail enables */
        fwprintf(log, L"[GPIO] GPBCON: 0x%08X | GPBDAT: 0x%08X\n", gpio[0x10 / 4], gpio[0x14 / 4]);
        fwprintf(log, L"[GPIO] GPGCON: 0x%08X | GPGDAT: 0x%08X\n", gpio[0x60 / 4], gpio[0x64 / 4]);
        VirtualFree((void*)gpio, 0, MEM_RELEASE);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    FILE* log = _wfopen(L"\\My Flash Disk\\mio_recon_log.txt", L"w");
    if (!log) {
        log = _wfopen(L"\\mio_recon_log.txt", L"w");
    }
    if (!log) return 1;

    fwprintf(log, L"MiTAC Mio C710 Bare-Metal Recon & PE Forensics\n");
    fwprintf(log, L"==============================================\n");

    dump_rom_dll_exports(L"\\Windows\\MipDll.dll", log);
    dump_rom_dll_exports(L"\\Windows\\s3c2410disp.dll", log);
    dump_rom_dll_exports(L"\\Windows\\battdrvr.dll", log);

    probe_s3c2440_silicon(log);

    fclose(log);
    MessageBoxW(NULL, L"Recon complete. Check \\My Flash Disk\\mio_recon_log.txt", L"Mio C710 Recon", MB_OK);
    return 0;
}