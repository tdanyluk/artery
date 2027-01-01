// For a second start of the program: single.blood. Texts are UTF-8.
#include <windows.h>
#include <stdint.h>

// The program `pid` may bring its window to the front.
void artery_single_allow(uint32_t pid) { AllowSetForegroundWindow(pid); }

static BOOL CALLBACK to_front(HWND w, LPARAM p) {
    (void)p;
    if (!(GetWindowLongW(w, GWL_STYLE) & WS_CAPTION) || !IsWindowVisible(w)) return TRUE;
    if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
    SetForegroundWindow(w);
    return FALSE;
}

void artery_single_front(void) { EnumThreadWindows(GetCurrentThreadId(), to_front, 0); }

void artery_single_say(const uint8_t *text, size_t n) {
    WCHAR w[512];
    int k = MultiByteToWideChar(CP_UTF8, 0, (const char *)text, (int)n, w, 511);
    w[k] = 0;
    MessageBoxW(NULL, w, L"Artery", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
}
