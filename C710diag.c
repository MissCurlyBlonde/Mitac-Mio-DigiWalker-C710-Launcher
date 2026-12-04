#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdio.h>
#include <stdarg.h>

/* Windows CE VirtualCopy prototype for direct physical register access */
BOOL VirtualCopy(LPVOID lpvDest, LPVOID lpvSrc, DWORD cbSize, DWORD fdwProtect);
#ifndef PAGE_PHYSICAL
#define PAGE_PHYSICAL 0x00000400
#endif

/* Samsung S3C2440 Physical Register Base Addresses */
#define S3C2440_GPIO_BASE  0x56000000
#define S3C2440_ADC_BASE   0x58000000

/* Control IDs */
#define ID_BTN_SCAN_COM    101
#define ID_BTN_READ_HW     102
#define ID_BTN_SEND_TEST   103
#define ID_BTN_CLEAR       104
#define ID_BTN_EXIT        105
#define ID_COMBO_PORT      106
#define ID_EDIT_LOG        107

static HWND hLog = NULL;
static HWND hComboPort = NULL;
static HANDLE hSerial = INVALID_HANDLE_VALUE;

/* Append formatted text to the on-screen log box */
static void LogPrint(const wchar_t *fmt, ...) {
    wchar_t buf[512];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf(buf, 511, fmt, args);
    va_end(args);
    buf[511] = L'\0';

    int len = GetWindowTextLengthW(hLog);
    SendMessageW(hLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)buf);
}

/* Scan COM1: through COM9: to see which ports exist or are busy */
static void ScanComPorts(void) {
    LogPrint(L"--- Scanning Serial Ports (COM1-COM9) ---\r\n");
    SendMessageW(hComboPort, CB_RESETCONTENT, 0, 0);

    for (int i = 1; i <= 9; i++) {
        wchar_t portName[16];
        wsprintfW(portName, L"COM%d:", i);

        HANDLE hTest = CreateFileW(portName, GENERIC_READ | GENERIC_WRITE,
                                   0, NULL, OPEN_EXISTING, 0, NULL);
        if (hTest != INVALID_HANDLE_VALUE) {
            CloseHandle(hTest);
            LogPrint(L"  %s -> AVAILABLE\r\n", portName);
            SendMessageW(hComboPort, CB_ADDSTRING, 0, (LPARAM)portName);
        } else {
            DWORD err = GetLastError();
            if (err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION) {
                LogPrint(L"  %s -> IN USE BY SYSTEM/DRIVER\r\n", portName);
            }
        }
    }
    if (SendMessageW(hComboPort, CB_GETCOUNT, 0, 0) > 0) {
        SendMessageW(hComboPort, CB_SETCURSEL, 0, 0);
    }
}

/* Read WinCE memory, battery status, and raw S3C2440 GPIO/ADC registers */
static void ReadHardwareDiagnostics(void) {
    LogPrint(L"--- Hardware & Register Diagnostics ---\r\n");

    MEMORYSTATUS ms;
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatus(&ms);
    LogPrint(L"  Free RAM: %lu KB / %lu KB\r\n",
             ms.dwAvailPhys / 1024, ms.dwTotalPhys / 1024);

    SYSTEM_POWER_STATUS_EX2 sps;
    if (GetSystemPowerStatusEx2(&sps, sizeof(sps), FALSE)) {
        LogPrint(L"  OS Battery: %d%% | Voltage: %lu mV | AC: %d\r\n",
                 sps.BatteryLifePercent, sps.BatteryVoltage, sps.ACLineStatus);
    }

    /* Map S3C2440 GPIO Bank (0x56000000) to inspect live pin states */
    volatile DWORD *pGPIO = (volatile DWORD *)VirtualAlloc(0, 0x1000, MEM_RESERVE, PAGE_NOACCESS);
    if (pGPIO) {
        if (VirtualCopy((LPVOID)pGPIO, (LPVOID)(S3C2440_GPIO_BASE >> 8),
                        0x1000, PAGE_READWRITE | PAGE_NOCACHE | PAGE_PHYSICAL)) {
            /* GPBDAT is at offset 0x14, GPFDAT at 0x54, GPGDAT at 0x64 */
            DWORD gpbDat = pGPIO[0x14 / 4];
            DWORD gpfDat = pGPIO[0x54 / 4];
            DWORD gpgDat = pGPIO[0x64 / 4];
            LogPrint(L"  S3C2440 GPBDAT: 0x%04lX | GPFDAT: 0x%02lX | GPGDAT: 0x%04lX\r\n",
                     gpbDat & 0xFFFF, gpfDat & 0xFF, gpgDat & 0xFFFF);
        } else {
            LogPrint(L"  GPIO VirtualCopy failed (Err %lu)\r\n", GetLastError());
        }
        VirtualFree((LPVOID)pGPIO, 0, MEM_RELEASE);
    }
}

/* Open selected COM port at 9600 baud and transmit a test command */
static void SendSerialCommand(void) {
    int idx = (int)SendMessageW(hComboPort, CB_GETCURSEL, 0, 0);
    if (idx == CB_ERR) {
        LogPrint(L"No available COM port selected. Tap 'Scan COM' first.\r\n");
        return;
    }

    wchar_t portName[16];
    SendMessageW(hComboPort, CB_GETLBTEXT, idx, (LPARAM)portName);

    HANDLE hPort = CreateFileW(portName, GENERIC_READ | GENERIC_WRITE,
                               0, NULL, OPEN_EXISTING, 0, NULL);
    if (hPort == INVALID_HANDLE_VALUE) {
        LogPrint(L"Failed to open %s (Err %lu)\r\n", portName, GetLastError());
        return;
    }

    DCB dcb;
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    GetCommState(hPort, &dcb);
    dcb.BaudRate = CBR_9600;
    dcb.ByteSize = 8;
    dcb.Parity   = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    SetCommState(hPort, &dcb);

    COMMTIMEOUTS timeouts = { 50, 10, 100, 10, 100 };
    SetCommTimeouts(hPort, &timeouts);

    const char *testMsg = "PING_C710\r\n";
    DWORD written = 0;
    WriteFile(hPort, testMsg, (DWORD)strlen(testMsg), &written, NULL);
    LogPrint(L"Sent %lu bytes to %s: \"PING_C710\"\r\n", written, portName);

    /* Check if any external device replied */
    char rxBuf[64];
    DWORD bytesRead = 0;
    if (ReadFile(hPort, rxBuf, sizeof(rxBuf) - 1, &bytesRead, NULL) && bytesRead > 0) {
        rxBuf[bytesRead] = '\0';
        wchar_t wRx[64];
        MultiByteToWideChar(CP_ACP, 0, rxBuf, -1, wRx, 64);
        LogPrint(L"Received (%lu B): %s\r\n", bytesRead, wRx);
    } else {
        LogPrint(L"No serial reply received (normal if no RX wire connected).\r\n");
    }

    CloseHandle(hPort);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            /* Top toolbar row sized for 320x240 touchscreen */
            CreateWindowW(L"BUTTON", L"Scan COM", WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
                          4, 4, 68, 28, hwnd, (HMENU)ID_BTN_SCAN_COM, NULL, NULL);

            CreateWindowW(L"BUTTON", L"HW Info", WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
                          76, 4, 62, 28, hwnd, (HMENU)ID_BTN_READ_HW, NULL, NULL);

            hComboPort = CreateWindowW(L"COMBOBOX", L"",
                          WS_VISIBLE | WS_CHILD | CBS_DROPDOWNLIST | WS_VSCROLL,
                          142, 5, 64, 100, hwnd, (HMENU)ID_COMBO_PORT, NULL, NULL);

            CreateWindowW(L"BUTTON", L"Send", WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
                          210, 4, 48, 28, hwnd, (HMENU)ID_BTN_SEND_TEST, NULL, NULL);

            CreateWindowW(L"BUTTON", L"X", WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
                          288, 4, 28, 28, hwnd, (HMENU)ID_BTN_EXIT, NULL, NULL);

            CreateWindowW(L"BUTTON", L"Clr", WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
                          260, 4, 26, 28, hwnd, (HMENU)ID_BTN_CLEAR, NULL, NULL);

            /* Main output log area */
            hLog = CreateWindowW(L"EDIT", L"",
                          WS_VISIBLE | WS_CHILD | WS_BORDER | WS_VSCROLL |
                          ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                          4, 36, 312, 200, hwnd, (HMENU)ID_EDIT_LOG, NULL, NULL);

            LogPrint(L"Mio C710 Hardware & Serial Diagnostic Ready.\r\n");
            ReadHardwareDiagnostics();
            ScanComPorts();
            return 0;
        }

        case WM_COMMAND: {
            switch (LOWORD(wParam)) {
                case ID_BTN_SCAN_COM:  ScanComPorts(); break;
                case ID_BTN_READ_HW:   ReadHardwareDiagnostics(); break;
                case ID_BTN_SEND_TEST: SendSerialCommand(); break;
                case ID_BTN_CLEAR:     SetWindowTextW(hLog, L""); break;
                case ID_BTN_EXIT:      PostQuitMessage(0); break;
            }
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hbrBackground = (HBRUSH)GetStockObject(LTGRAY_BRUSH);
    wc.lpszClassName = L"C710DiagClass";
    RegisterClassW(&wc);

    /* Full-screen borderless 320x240 window */
    HWND hwnd = CreateWindowW(L"C710DiagClass", L"C710 Diagnostics",
                              WS_POPUP | WS_VISIBLE,
                              0, 0, 320, 240,
                              NULL, NULL, hInstance, NULL);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
