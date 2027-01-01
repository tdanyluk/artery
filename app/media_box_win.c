// The media process's box on Windows: an AppContainer, as apps from the Store run in, of the strict kind that Chromium has
// for its network. It can read Windows, installed programs and the registry, but none of the user's files. It reaches the
// internet, but not the home network. It can't start programs or touch other programs' windows, and it ends with this one.
#include "media_box_win.h"
#include <stdio.h>
#include <stdlib.h>
#include <userenv.h>
#include "media_box.h"

struct Box { HANDLE process, job; DWORD id; };

typedef BOOL (WINAPI *DeriveSids)(const WCHAR *, PSID **, DWORD *, PSID **, DWORD *);

// What the box may use: the internet, and what Windows needs for names of web sites, sound and encryption. Tried one by
// one: without any of them one of the three is missing.
static const WCHAR *const USES[] = { L"internetClient", L"registryRead", L"lpacCom", L"lpacMedia", L"lpacCryptoServices", L"lpacIdentityServices" };
enum { USED = sizeof USES / sizeof *USES };
typedef struct { PSID name; SID_AND_ATTRIBUTES uses[USED]; } Rights;

static void free_all(PSID *all, DWORD n, DWORD but) {
    for (DWORD i = 0; i < n; i++) if (i != but) LocalFree(all[i]);
    LocalFree(all);
}

static int make_uses(Rights *r) {
    DeriveSids derive = (DeriveSids)(void *)GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "DeriveCapabilitySidsFromName");
    for (int i = 0; i < USED; i++) {
        PSID *groups, *sids;
        DWORD group_count, count;
        if (!derive || !derive(USES[i], &groups, &group_count, &sids, &count)) return 0;
        r->uses[i] = (SID_AND_ATTRIBUTES){ count ? sids[0] : NULL, SE_GROUP_ENABLED };
        free_all(groups, group_count, group_count);
        free_all(sids, count, 0);
        if (!count) return 0;
    }
    return 1;
}

static void free_rights(Rights *r) {
    for (int i = 0; i < USED; i++) LocalFree(r->uses[i].Sid);
    if (r->name) FreeSid(r->name);
}

// The container's name as Windows knows it. Windows wants it set up once, with a folder of its own for the user, or it gets
// neither sound nor the addresses of web sites. The uninstaller removes it again.
static PSID container(void) {
    PSID name = NULL;
    HRESULT hr = CreateAppContainerProfile(MEDIA_CONTAINER, L"Artery media", L"Plays Artery's sound and video", NULL, 0, &name);
    if (hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) hr = DeriveAppContainerSidFromAppContainerName(MEDIA_CONTAINER, &name);
    return SUCCEEDED(hr) ? name : NULL;
}

// Our own rights without the privileges. The container takes most of the rest.
static HANDLE make_token(void) {
    HANDLE own = NULL, less = NULL;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ALL_ACCESS, &own) && !CreateRestrictedToken(own, DISABLE_MAX_PRIVILEGE, 0, NULL, 0, NULL, 0, NULL, &less)) less = NULL;
    if (own) CloseHandle(own);
    return less;
}

// It ends with the last handle to its job, which only this program has: also when this one crashes.
static HANDLE make_job(void) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = { 0 };
    JOBOBJECT_BASIC_UI_RESTRICTIONS ui = { JOB_OBJECT_UILIMIT_DESKTOP | JOB_OBJECT_UILIMIT_DISPLAYSETTINGS | JOB_OBJECT_UILIMIT_EXITWINDOWS | JOB_OBJECT_UILIMIT_GLOBALATOMS
        | JOB_OBJECT_UILIMIT_HANDLES | JOB_OBJECT_UILIMIT_READCLIPBOARD | JOB_OBJECT_UILIMIT_SYSTEMPARAMETERS | JOB_OBJECT_UILIMIT_WRITECLIPBOARD };
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    limits.BasicLimitInformation.ActiveProcessLimit = 1;
    HANDLE job = CreateJobObjectW(NULL, NULL);
    if (job && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)
        && SetInformationJobObject(job, JobObjectBasicUIRestrictions, &ui, sizeof ui)) return job;
    if (job) CloseHandle(job);
    return NULL;
}

// Only what it needs: a variable may hold a secret.
static WCHAR *make_environment(void) {
    static const WCHAR *names[] = { L"SystemRoot", L"SystemDrive", L"windir", L"LOCALAPPDATA", L"ARTERY_FFMPEG", L"http_proxy", L"no_proxy" };
    const size_t room = 32768;
    WCHAR *all = calloc(room, sizeof *all);
    size_t used = 0;
    for (size_t i = 0; all && i < sizeof names / sizeof *names; i++) {
        size_t name = wcslen(names[i]);
        if (used + name + 3 >= room) break;
        DWORD left = (DWORD)(room - used - name - 2), n = GetEnvironmentVariableW(names[i], all + used + name + 1, left);
        if (!n || n >= left) { all[used + name + 1] = 0; continue; }
        memcpy(all + used, names[i], name * sizeof *all);
        all[used + name] = L'=';
        used += name + 1 + n + 1;
    }
    if (all) all[used] = 0;
    return all;
}

#define ON(name) PROCESS_CREATION_MITIGATION_POLICY_##name##_ALWAYS_ON
static const DWORD64 GUARDS = ON(HEAP_TERMINATE) | ON(BOTTOM_UP_ASLR) | ON(HIGH_ENTROPY_ASLR) | ON(STRICT_HANDLE_CHECKS) | ON(EXTENSION_POINT_DISABLE)
    | ON(PROHIBIT_DYNAMIC_CODE) | ON(FONT_DISABLE) | ON(IMAGE_LOAD_NO_REMOTE) | ON(IMAGE_LOAD_NO_LOW_LABEL) | ON(IMAGE_LOAD_PREFER_SYSTEM32);

enum { ATTRIBUTES = 6 };

static int start(Box *b, Rights *r, HANDLE token, HANDLE *ends, WCHAR *command, WCHAR *environment) {
    DWORD no_children = PROCESS_CREATION_CHILD_PROCESS_RESTRICTED, strict = PROCESS_CREATION_ALL_APPLICATION_PACKAGES_OPT_OUT;
    WCHAR me[MAX_PATH];
    SECURITY_CAPABILITIES rights = { r->name, r->uses, USED, 0 };
    SIZE_T size = 0;
    STARTUPINFOEXW s = { .StartupInfo = { .cb = sizeof s, .dwFlags = STARTF_FORCEOFFFEEDBACK } };
    PROCESS_INFORMATION p = { 0 };
    DWORD n = GetModuleFileNameW(NULL, me, MAX_PATH);
    InitializeProcThreadAttributeList(NULL, ATTRIBUTES, 0, &size);
    LPPROC_THREAD_ATTRIBUTE_LIST a = s.lpAttributeList = malloc(size);
    if (!n || n == MAX_PATH || !a || !InitializeProcThreadAttributeList(a, ATTRIBUTES, 0, &size)) { free(a); return 0; }
    int good = UpdateProcThreadAttribute(a, 0, PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES, &rights, sizeof rights, NULL, NULL)
        && UpdateProcThreadAttribute(a, 0, PROC_THREAD_ATTRIBUTE_ALL_APPLICATION_PACKAGES_POLICY, &strict, sizeof strict, NULL, NULL)
        && UpdateProcThreadAttribute(a, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, ends, 2 * sizeof *ends, NULL, NULL)
        && UpdateProcThreadAttribute(a, 0, PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY, (void *)&GUARDS, sizeof GUARDS, NULL, NULL)
        && UpdateProcThreadAttribute(a, 0, PROC_THREAD_ATTRIBUTE_CHILD_PROCESS_POLICY, &no_children, sizeof no_children, NULL, NULL)
        && UpdateProcThreadAttribute(a, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &b->job, sizeof b->job, NULL, NULL)
        && CreateProcessAsUserW(token, me, command, NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT, environment, NULL, &s.StartupInfo, &p);
    DeleteProcThreadAttributeList(a);
    free(a);
    if (!good) return 0;
    CloseHandle(p.hThread);
    b->process = p.hProcess;
    b->id = p.dwProcessId;
    return 1;
}

// Its ends of the pipes are `ends`.
static int start_with(Box *b, HANDLE *ends) {
    WCHAR command[100];
    WCHAR *environment = make_environment();
    HANDLE token = make_token();
    Rights r = { .name = container() };
    swprintf(command, 100, L"Artery " TEXT(MEDIA_ARGUMENT) L" %llu,%llu", (unsigned long long)(uintptr_t)ends[0], (unsigned long long)(uintptr_t)ends[1]);
    // Without that it starts all the same, and says that FFmpeg is missing.
    if (r.name) box_grant(r.name);
    int good = environment && token && r.name && make_uses(&r) && (b->job = make_job()) && start(b, &r, token, ends, command, environment);
    if (token) CloseHandle(token);
    free_rights(&r);
    free(environment);
    return good;
}

static void drop(HANDLE *h) { if (*h) CloseHandle(*h); *h = NULL; }

Box *box_start(Wire *w) {
    HANDLE ours[2] = { NULL, NULL }, ends[2] = { NULL, NULL };
    Box *b = calloc(1, sizeof *b);
    int good = b && CreatePipe(&ends[0], &ours[0], NULL, 1 << 20) && CreatePipe(&ours[1], &ends[1], NULL, 1 << 16)
        && SetHandleInformation(ends[0], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT) && SetHandleInformation(ends[1], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)
        && start_with(b, ends);
    drop(&ends[0]);
    drop(&ends[1]);
    *w = (Wire){ .in = (intptr_t)ours[1], .out = (intptr_t)ours[0] };
    if (good) return b;
    if (b) box_free(b, w);
    return NULL;
}

void box_kill(Box *b) { TerminateJobObject(b->job, 0); }

void box_free(Box *b, Wire *w) {
    HANDLE *all[] = { &b->job, &b->process, (HANDLE *)&w->in, (HANDLE *)&w->out };
    for (int i = 0; i < 4; i++) drop(all[i]);
    free(b);
}

unsigned box_number(const Box *b) { return b->id; }

void *block_make(Box *b, size_t size, uint64_t *handle) {
    HANDLE theirs = NULL, map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, (DWORD)((uint64_t)size >> 32), (DWORD)size, NULL);
    void *at = map ? MapViewOfFile(map, FILE_MAP_READ, 0, 0, size) : NULL;
    if (at && !DuplicateHandle(GetCurrentProcess(), map, b->process, &theirs, FILE_MAP_WRITE | FILE_MAP_READ, FALSE, 0)) { UnmapViewOfFile(at); at = NULL; }
    if (map) CloseHandle(map);
    *handle = (uint64_t)(uintptr_t)theirs;
    return at;
}

void block_close(void *at, size_t size) { (void)size; if (at) UnmapViewOfFile(at); }

// It is the other process's.
void block_forget(uint64_t handle) { (void)handle; }

void *block_open(uint64_t handle, size_t size) {
    HANDLE map = (HANDLE)(uintptr_t)handle;
    void *at = MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, size);
    CloseHandle(map);
    return at;
}

int wire_write(Wire *w, const void *from, size_t n, uint64_t handle) {
    (void)handle;
    for (DWORD done; n; from = (const char *)from + done, n -= done)
        if (!WriteFile((HANDLE)w->out, from, n < 1 << 20 ? (DWORD)n : 1 << 20, &done, NULL)) return 0;
    return 1;
}

int wire_read(Wire *w, void *to, size_t n, uint64_t *handle) {
    (void)handle;
    for (DWORD done; n; to = (char *)to + done, n -= done)
        if (!ReadFile((HANDLE)w->in, to, n < 1 << 20 ? (DWORD)n : 1 << 20, &done, NULL) || !done) return 0;
    return 1;
}

int box_enter(const char *argument, Wire *w) {
    unsigned long long in = 0, out = 0;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    if (sscanf(argument, "%llu,%llu", &in, &out) != 2) return 0;
    *w = (Wire){ .in = (intptr_t)in, .out = (intptr_t)out };
    return GetFileType((HANDLE)w->in) == FILE_TYPE_PIPE && GetFileType((HANDLE)w->out) == FILE_TYPE_PIPE;
}

// All of its rights were left out from the start.
int box_shut(void *formats) {
    if (formats) home_hooks(formats);
    return 1;
}
