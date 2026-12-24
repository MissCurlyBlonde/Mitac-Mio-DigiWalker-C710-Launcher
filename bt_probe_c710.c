#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

typedef HANDLE (WINAPI *PFN_CreateToolhelp32Snapshot)(DWORD, DWORD);
typedef BOOL   (WINAPI *PFN_Process32FirstW)(HANDLE, LPPROCESSENTRY32W);
typedef BOOL   (WINAPI *PFN_Process32NextW)(HANDLE, LPPROCESSENTRY32W);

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
    DWORD subkey_len;

    log_both(fp, L"[REG] Drivers\\Active snapshot:");
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Drivers\\Active", 0, 0, &hActive) != ERROR_SUCCESS) {
        log_both(fp, L"  (failed to open Drivers\\Active)");
        return;
    }

    for (;;) {
        HKEY hItem = NULL;
        wchar_t path[256] = L"Drivers\\Active\\";
        wchar_t name[64] = L"";
        wchar_t key[128] = L"";
        DWORD szName = sizeof(name);
        DWORD szKey = sizeof(key);
        wchar_t line[512];

        subkey_len = 128;
        if (RegEnumKeyExW(hActive, i++, subkey, &subkey_len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) {
            break;
        }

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
    int th_ok = 0;
    wchar_t line[512];

    HMODULE hTH = LoadLibraryW(L"toolhelp.dll");
    if (hTH) {
        PFN_CreateToolhelp32Snapshot pSnap =
            (PFN_CreateToolhelp32Snapshot)GetProcAddressW(hTH, L"CreateToolhelp32Snapshot");
        PFN_Process32FirstW pFirst =
            (PFN_Process32FirstW)GetProcAddressW(hTH, L"Process32FirstW");
        PFN_Process32NextW pNext =
            (PFN_Process32NextW)GetProcAddressW(hTH, L"Process32NextW");

        if (pSnap && pFirst && pNext) {
            HANDLE snap = pSnap(TH32CS_SNAPPROCESS, 0);
            if (snap != INVALID_HANDLE_VALUE) {
                PROCESSENTRY32W pe;
                pe.dwSize = sizeof(pe);
                th_ok = 1;
                if (pFirst(snap, &pe)) {
                    do {
                        if (_wcsicmp(pe.szExeFile, L"BlueSoleil.exe") == 0) found_bs = 1;
                        if (_wcsicmp(pe.szExeFile, L"IVTDialor.exe") == 0) found_dialor = 1;
                        if (_wcsicmp(pe.szExeFile, L"rnaapp.exe") == 0) found_rna = 1;
                    } while (pNext(snap, &pe));
                }
                CloseHandle(snap);
            }
        }
        FreeLibrary(hTH);
    }

    HWND w_bs = FindWindowW(NULL, L"BlueSoleil");
    HWND w_dl = FindWindowW(NULL, L"IVTDialor");
    swprintf(
        line,
        L"[STATE] toolhelp=%d procs: BlueSoleil=%d IVTDialor=%d rnaapp=%d | hwnd: BlueSoleil=0x%p IVTDialor=0x%p",
        th_ok, found_bs, found_dialor, found_rna, (void *)w_bs, (void *)w_dl
    );
    log_both(fp, line);
}

static void parse_tag(LPWSTR cmdline, wchar_t *out, size_t out_len) {
    size_t i = 0;
    if (!cmdline) {
        wcsncpy(out, L"run", out_len - 1);
        out[out_len - 1] = L'\0';
        return;
    }
    while (*cmdline == L' ' || *cmdline == L'\t' || *cmdline == L'"') {
        cmdline++;
    }
    while (*cmdline && *cmdline != L' ' && *cmdline != L'\t' && *cmdline != L'"' && i + 1 < out_len) {
        out[i++] = *cmdline++;
    }
    out[i] = L'\0';
    if (i == 0) {
        wcsncpy(out, L"run", out_len - 1);
        out[out_len - 1] = L'\0';
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    wchar_t tag[64];
    const wchar_t *targets[] = {
        L"COM6:", L"BRF6:", L"BMG0:", L"BMG1:", L"BMG2:", L"BMG4:",
        L"COM7:", L"COM8:", L"COM9:", L"COM1:", L"COM2:", L"COM3:"
    };

    wchar_t out_path[MAX_PATH];
    SYSTEMTIME st;
    GetLocalTime(&st);

    parse_tag(lpCmdLine, tag, 64);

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
    (void)hInstance;
    (void)hPrevInstance;
    (void)nCmdShow;
    return 0;
}
