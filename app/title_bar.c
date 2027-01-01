// Colours the title bar of this thread's windows. Takes 0xRRGGBB; Windows wants 0xBBGGRR.
#include <windows.h>
#include <dwmapi.h>

void title_menu_add(HWND w);

static COLORREF turned(unsigned int c) { return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }

// The tests name another icon here, so their windows can be told from the user's own.
static void other_icon(HWND w) {
    WCHAR path[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"ARTERY_ICON", path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    for (int big = 0; big < 2; big++) {
        HANDLE icon = LoadImageW(NULL, path, IMAGE_ICON, GetSystemMetrics(big ? SM_CXICON : SM_CXSMICON), GetSystemMetrics(big ? SM_CYICON : SM_CYSMICON), LR_LOADFROMFILE);
        if (icon) SendMessageW(w, WM_SETICON, big ? ICON_BIG : ICON_SMALL, (LPARAM)icon);
    }
}

// The tests' windows stay out of the way: left of every screen, without a button in the taskbar, and never in front.
static LRESULT CALLBACK aside(int code, WPARAM w, LPARAM l) {
    if (code == HCBT_CREATEWND) {
        CREATESTRUCTW *c = ((CBT_CREATEWNDW *)l)->lpcs;
        if (!c->hwndParent && (c->style & WS_CAPTION) == WS_CAPTION) c->x = -20000;
    }
    if (code == HCBT_ACTIVATE) return 1;
    return CallNextHookEx(NULL, code, w, l);
}

static LRESULT CALLBACK unlisted(int code, WPARAM w, LPARAM l) {
    const CWPSTRUCT *m = (const CWPSTRUCT *)l;
    if (code >= 0 && m->message == WM_SHOWWINDOW && m->wParam) SetWindowLongW(m->hwnd, GWL_EXSTYLE, GetWindowLongW(m->hwnd, GWL_EXSTYLE) | WS_EX_TOOLWINDOW);
    return CallNextHookEx(NULL, code, w, l);
}

// Before the window opens.
void artery_title_aside(void) {
    WCHAR said[2];
    if (GetEnvironmentVariableW(L"ARTERY_ASIDE", said, 2) != 1) return;
    SetWindowsHookExW(WH_CBT, aside, NULL, GetCurrentThreadId());
    SetWindowsHookExW(WH_CALLWNDPROC, unlisted, NULL, GetCurrentThreadId());
}

// For a window that a program opens for itself: it comes up behind the others and the user keeps typing where they were.
// Somebody who takes it from the start menu or an icon wants to see it. Windows marks such starts.
// What shows it asks for the focus once more a moment after it opened, so this goes on for 3 s. A click always counts.
static HHOOK quiet;
static ULONGLONG quiet_until = ~0ull;

static LRESULT CALLBACK unasked(int code, WPARAM w, LPARAM l) {
    if (code == HCBT_ACTIVATE && !((const CBTACTIVATESTRUCT *)l)->fMouse && GetTickCount64() < quiet_until) return 1;
    return CallNextHookEx(NULL, code, w, l);
}

void artery_title_quiet(void) {
    STARTUPINFOW how = { sizeof how };
    GetStartupInfoW(&how);
    if (!(how.dwFlags & STARTF_TITLEISLINKNAME)) quiet = SetWindowsHookExW(WH_CBT, unasked, NULL, GetCurrentThreadId());
}

static BOOL CALLBACK to_back(HWND w, LPARAM p) {
    (void)p;
    if (GetWindowLongW(w, GWL_STYLE) & WS_CAPTION) SetWindowPos(w, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return TRUE;
}

// Once the window is open.
void artery_title_opened(void) {
    if (!quiet) return;
    EnumThreadWindows(GetCurrentThreadId(), to_back, 0);
    quiet_until = GetTickCount64() + 3000;
}

static BOOL CALLBACK tint(HWND w, LPARAM p) {
    const COLORREF *c = (const COLORREF *)p;
    if (!(GetWindowLongW(w, GWL_STYLE) & WS_CAPTION)) return TRUE;
    DwmSetWindowAttribute(w, 35 /* DWMWA_CAPTION_COLOR */, &c[0], sizeof c[0]);
    DwmSetWindowAttribute(w, 36 /* DWMWA_TEXT_COLOR */, &c[1], sizeof c[1]);
    DwmSetWindowAttribute(w, 34 /* DWMWA_BORDER_COLOR */, &c[2], sizeof c[2]);
    other_icon(w);
    title_menu_add(w);
    return TRUE;
}

int artery_title_bar(unsigned int back, unsigned int text) {
    COLORREF c[3] = { turned(back), turned(text), turned(0x2A2E38) };
    return EnumThreadWindows(GetCurrentThreadId(), tint, (LPARAM)c) ? 0 : 1;
}
