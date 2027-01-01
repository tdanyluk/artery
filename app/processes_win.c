// What this program and the programs it started use: memory and processor time.
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>

enum { MOST = 256 };

static double seconds(FILETIME t) { return (((unsigned long long)t.dwHighDateTime << 32) | t.dwLowDateTime) / 1e7; }

int artery_cores(void) { SYSTEM_INFO s; GetSystemInfo(&s); return (int)s.dwNumberOfProcessors; }

// This process first, then everything below it. A number whose parent is older belongs to somebody else.
static int family(DWORD *ids) {
    PROCESSENTRY32W e = { .dwSize = sizeof e };
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    int n = 1;
    ids[0] = GetCurrentProcessId();
    if (list == INVALID_HANDLE_VALUE) return n;
    for (int i = 0; i < n; i++)
        for (BOOL more = Process32FirstW(list, &e); more && n < MOST; more = Process32NextW(list, &e))
            if (e.th32ParentProcessID == ids[i] && e.th32ProcessID != ids[i]) ids[n++] = e.th32ProcessID;
    CloseHandle(list);
    return n;
}

// Writes the number, the reserved MB and the processor seconds of each process. Returns how many there are.
int artery_processes(double *out, size_t room) {
    DWORD ids[MOST];
    int n = family(ids), found = 0;
    for (int i = 0; i < n && (size_t)(found + 1) * 3 <= room; i++) {
        PROCESS_MEMORY_COUNTERS_EX m = { .cb = sizeof m };
        FILETIME made, ended, kernel, user;
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, ids[i]);
        if (!p) continue;
        if (K32GetProcessMemoryInfo(p, (PROCESS_MEMORY_COUNTERS *)&m, sizeof m) && GetProcessTimes(p, &made, &ended, &kernel, &user)) {
            double *row = out + found++ * 3;
            row[0] = ids[i]; row[1] = m.PrivateUsage / 1048576.0; row[2] = seconds(kernel) + seconds(user);
        }
        CloseHandle(p);
    }
    return found;
}

// The MB of RAM that are free for programs.
double artery_free_mb(void) {
    MEMORYSTATUSEX m = { .dwLength = sizeof m };
    return GlobalMemoryStatusEx(&m) ? m.ullAvailPhys / 1048576.0 : 1e9;
}

// Takes this program and those it started out of RAM. What they still use comes back at once, page by page, the rest
// (the graphics driver's start, scripts that ran once) stays away, compressed by Windows. Returns how many.
int artery_rest(void) {
    DWORD ids[MOST];
    int n = family(ids), done = 0;
    for (int i = 0; i < n; i++) {
        HANDLE p = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, ids[i]);
        if (!p) continue;
        done += K32EmptyWorkingSet(p) != 0;
        CloseHandle(p);
    }
    return done;
}
