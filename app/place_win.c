// Where the window starts: about two thirds of the screen that the pointer is on, in its middle. Another one comes up a bit
// lower and further right, so it doesn't cover the first. The tests keep the window's old size: they know where things are.
#include <windows.h>

enum { LEAST_W = 800, LEAST_H = 560, STEP = 28, STEPS = 6 };
static RECT room;
static int dpi = 96;

static int larger(int a, int b) { return a > b ? a : b; }
static int smaller(int a, int b) { return a < b ? a : b; }

static BOOL find_room(void) {
    typedef HRESULT (WINAPI *Ask)(HMONITOR, int, UINT *, UINT *);
    POINT at = { 0, 0 };
    MONITORINFO m = { sizeof m };
    UINT x = 96, y = 96;
    GetCursorPos(&at);
    HMONITOR screen = MonitorFromPoint(at, MONITOR_DEFAULTTOPRIMARY);
    HMODULE lib = LoadLibraryExW(L"shcore.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    Ask ask = lib ? (Ask)(void *)GetProcAddress(lib, "GetDpiForMonitor") : NULL;
    if (ask && SUCCEEDED(ask(screen, 0, &x, &y)) && x >= 96) dpi = (int)x;
    if (!GetMonitorInfoW(screen, &m)) return FALSE;
    room = m.rcWork;
    return TRUE;
}

// The size to open with, in points: the width in the upper half, the height in the lower. 0 when there is none to say.
int artery_place_size(void) {
    WCHAR said[2];
    if (GetEnvironmentVariableW(L"ARTERY_ASIDE", said, 2) == 1) return 0;
    DPI_AWARENESS_CONTEXT was = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    BOOL found = find_room();
    if (was) SetThreadDpiAwarenessContext(was);
    if (!found) return 0;
    int w = MulDiv(room.right - room.left, 96, dpi), h = MulDiv(room.bottom - room.top, 96, dpi);
    w = larger(w * 2 / 3, smaller(LEAST_W, w * 9 / 10));
    h = larger(h * 2 / 3, smaller(LEAST_H, h * 9 / 10));
    return w << 16 | h;
}

typedef struct { HWND ours; WCHAR kind[64]; int others; } Found;

static BOOL CALLBACK count_same(HWND w, LPARAM p) {
    Found *f = (Found *)p;
    WCHAR kind[64];
    if (w != f->ours && IsWindowVisible(w) && !IsIconic(w) && GetClassNameW(w, kind, 64) && !lstrcmpW(kind, f->kind)) f->others++;
    return TRUE;
}

static BOOL CALLBACK place(HWND w, LPARAM p) {
    Found f = { w, { 0 }, 0 };
    RECT r;
    (void)p;
    if ((GetWindowLongW(w, GWL_STYLE) & WS_CAPTION) != WS_CAPTION || !GetWindowRect(w, &r) || !GetClassNameW(w, f.kind, 64)) return TRUE;
    EnumWindows(count_same, (LPARAM)&f);
    int step = MulDiv(STEP, dpi, 96) * (f.others % STEPS);
    int x = room.left + larger(0, room.right - room.left - (r.right - r.left)) / 2 + step;
    int y = room.top + larger(0, room.bottom - room.top - (r.bottom - r.top)) / 2 + step;
    SetWindowPos(w, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    return TRUE;
}

// Right after the window opened. Nothing has been drawn in it by then.
void artery_place_after(void) {
    if (room.right > room.left) EnumThreadWindows(GetCurrentThreadId(), place, 0);
}
