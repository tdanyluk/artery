// Our own entries in the menu that a right-click on the title bar opens.
#include <windows.h>

enum { LINE = -1, FIRST = 0x1000, STEP = 0x10, ENTRIES = 6 }; // Windows uses the last four bits itself, and all from 0xF000

static const WCHAR *const NAMES[ENTRIES] = { L"Task manager", L"Photos", L"Audio", L"Video", L"Copy", L"Paste" };
static const int ORDER[] = { 4, 5, LINE, 0, LINE, 1, 2, 3 };
static HWND window;
static WNDPROC before;
static int chosen;

static LRESULT CALLBACK watch_menu(HWND w, UINT message, WPARAM wp, LPARAM lp) {
    UINT id = (UINT)(wp & 0xFFF0);
    if (message == WM_SYSCOMMAND && id >= FIRST && id < FIRST + ENTRIES * STEP) {
        chosen = (int)((id - FIRST) / STEP) + 1;
        return 0;
    }
    return CallWindowProcW(before, w, message, wp, lp);
}

void title_menu_add(HWND w) {
    HMENU menu = GetSystemMenu(w, FALSE);
    if (window || !menu) return;
    window = w;
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    for (size_t k = 0; k < sizeof ORDER / sizeof *ORDER; k++) {
        int i = ORDER[k];
        if (i == LINE) AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        else AppendMenuW(menu, MF_STRING, FIRST + i * STEP, NAMES[i]);
    }
    before = (WNDPROC)SetWindowLongPtrW(w, GWLP_WNDPROC, (LONG_PTR)watch_menu);
}

// The entry that was chosen since the last call, counted from 1. 0 for none.
int artery_title_chosen(void) {
    int now = chosen;
    chosen = 0;
    return now;
}

// Puts a tick before entry `i`, counted from 1, or takes it away.
void artery_title_tick(int i, int on) {
    if (window) CheckMenuItem(GetSystemMenu(window, FALSE), FIRST + (i - 1) * STEP, MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
}
