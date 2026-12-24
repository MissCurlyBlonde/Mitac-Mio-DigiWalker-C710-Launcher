#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static void log_both(FILE *fp, const wchar_t *msg) {
    OutputDebugStringW(msg);
    OutputDebugStringW(L"\r\n");
    if (fp) {
        fwprintf(fp, L"%ls\n", msg);
        fflush(fp);
    }
}

static void log_active_drivers(FILE *fp) {
    HKEY hActive = NULL;
    DWORD i = 0;
    wchar_t subkey[128];

    log_both(fp, L"[REG] Drivers\\Active snapshot:");
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Drivers\\Active", 0, 0, &hActive) != ERROR_SUCCESS) {
        log_both(fp, L"  (failed to open Drivers\\Active)");
        return;
    }

    while (RegEnumKeyW(hActive, i++, subkey, 128) == ERROR_SUCCESS) {
        HKEY hItem = NULL;
        wchar_t path[256] = L"Drivers\\Active\\";
        wchar_t name[64] = L"";
        wchar_t key[128] = L"";
        DWORD szName = sizeof(name);
        DWORD szKey = sizeof(key);
        wchar_t line[512];

        wcsncat(path, subkey, 255 - wcslen(path));
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, 0, &hItem) == ERROR_SUCCESS) {
            RegQueryValueExW(hItem, L"Name", NULL, NULL, (LPBYTE)name, &szName);
            RegQueryValueExW(hItem, L"Key", NULL, NULL, (LPBYTE)key, &szKey);
            swprintf(line, L"  Slot %ls -> Name='%ls' Key='%ls'", subkey, name, key);
            log_both(fp, line);
            RegCloseKey(hItem);
        }
    }
    RegCloseKey(hActive);
}

static void check_handle(FILE *fp, const wchar_t *dev) {
    wchar_t line[512];
    HANDLE h = CreateFileW(
        dev,
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL,
        OPEN_EXISTING,
        0,
        NULL
    );

    if (h != INVALID_HANDLE_VALUE) {
        DCB dcb;
        COMMTIMEOUTS to;
        ZeroMemory(&dcb, sizeof(dcb));
        dcb.DCBlength = sizeof(dcb);
        BOOL got_dcb = GetCommState(h, &dcb);
        BOOL got_to = GetCommTimeouts(h, &to);
        swprintf(
            line,
            L"[OK] %-6ls | GetCommState=%d (baud=%lu, fRts=%lu, fDtr=%lu) | GetCommTimeouts=%d",
            dev,
            got_dcb ? 1 : 0,
            got_dcb ? (unsigned long)dcb.BaudRate : 0UL,
            got_dcb ? (unsigned long)dcb.fRtsControl : 0UL,
            got_dcb ? (unsigned long)dcb.fDtrControl : 0UL,
            got_to ? 1 : 0
        );
        CloseHandle(h);
    } else {
        DWORD err = GetLastError();
        swprintf(line, L"[ERR] %-6ls | CreateFile failed (err=%lu)", dev, (unsigned long)err);
    }
    log_both(fp, line);
}

static void check_procs_and_windows(FILE *fp) {
    int found_bs = 0;
    int found_dialor = 0;
    int found_rna = 0;
    wchar_t line[512];

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe;
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                if (_wcsicmp(pe.szExeFile, L"BlueSoleil.exe") == 0) found_bs = 1;
                if (_wcsicmp(pe.szExeFile, L"IVTDialor.exe") == 0) found_dialor = 1;
                if (_wcsicmp(pe.szExeFile, L"rnaapp.exe") == 0) found_rna = 1;
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }

    HWND w_bs = FindWindowW(NULL, L"BlueSoleil");
    HWND w_dl = FindWindowW(NULL, L"IVTDialor");
    swprintf(
        line,
        L"[STATE] procs: BlueSoleil=%d IVTDialor=%d rnaapp=%d | hwnd: BlueSoleil=0x%p IVTDialor=0x%p",
        found_bs, found_dialor, found_rna, (void *)w_bs, (void *)w_dl
    );
    log_both(fp, line);
}

int wmain(int argc, wchar_t **argv) {
    const wchar_t *tag = (argc > 1 && argv[1][0]) ? argv[1] : L"run";
    const wchar_t *targets[] = {
        L"COM6:", L"BRF6:", L"BMG0:", L"BMG1:", L"BMG2:", L"BMG4:",
        L"COM7:", L"COM8:", L"COM9:", L"COM1:", L"COM2:", L"COM3:"
    };

    wchar_t out_path[MAX_PATH];
    SYSTEMTIME st;
    GetLocalTime(&st);

    swprintf(out_path, L"\\Storage Card\\bt_probe_%ls.txt", tag);
    FILE *fp = _wfopen(out_path, L"w");
    if (!fp) {
        swprintf(out_path, L"\\Temp\\bt_probe_%ls.txt", tag);
        fp = _wfopen(out_path, L"w");
    }

    wchar_t header[256];
    swprintf(
        header,
        L"=== C710 BT Probe [%ls] %04u-%02u-%02u %02u:%02u:%02u ===",
        tag, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond
    );
    log_both(fp, header);

    check_procs_and_windows(fp);
    log_active_drivers(fp);

    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        check_handle(fp, targets[i]);
    }

    if (fp) fclose(fp);
    return 0;
}
