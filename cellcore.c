#include <windows.h>

BOOL WINAPI DllMain(HANDLE hInst, DWORD reason, LPVOID reserved) {
    (void)hInst;
    (void)reason;
    (void)reserved;
    return TRUE;
}

long WINAPI cell_stub_1(void) {
    return 0x80004001L;
}

long WINAPI cell_stub_130(void) {
    return 0x80004001L;
}
