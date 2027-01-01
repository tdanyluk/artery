// The Windows part of the player: threads, FFmpeg's files, and sound through WASAPI.
#define COBJMACROS
#include "media_box_win.h"
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <timeapi.h>
#include "media_sys.h"

double sys_now(void) {
    LARGE_INTEGER at, per_second;
    QueryPerformanceCounter(&at);
    QueryPerformanceFrequency(&per_second);
    return (double)at.QuadPart / (double)per_second.QuadPart;
}

void sys_lock(SysLock *l) { AcquireSRWLockExclusive((SRWLOCK *)l); }
void sys_unlock(SysLock *l) { ReleaseSRWLockExclusive((SRWLOCK *)l); }
void sys_wait(SysSignal *s, SysLock *l, int ms) { SleepConditionVariableSRW((CONDITION_VARIABLE *)s, (SRWLOCK *)l, (DWORD)ms, 0); }
void sys_wake(SysSignal *s) { WakeAllConditionVariable((CONDITION_VARIABLE *)s); }

typedef struct { void (*run)(void *); void *arg; } Start;

static unsigned __stdcall enter(void *arg) {
    Start s = *(Start *)arg;
    free(arg);
    s.run(s.arg);
    return 0;
}

int sys_thread(void (*run)(void *), void *arg, void **handle) {
    Start *s = malloc(sizeof *s);
    if (!s) return 0;
    *s = (Start){ run, arg };
    HANDLE t = (HANDLE)_beginthreadex(NULL, 0, enter, s, 0, NULL);
    if (!t) { free(s); return 0; }
    if (handle) *handle = t; else CloseHandle(t);
    return 1;
}

void sys_join(void *handle) {
    if (!handle) return;
    WaitForSingleObject(handle, INFINITE);
    CloseHandle(handle);
}

void sys_sharp(int on) {
    static int is;
    if (is == on) return;
    if (on) timeBeginPeriod(1); else timeEndPeriod(1);
    is = on;
}

int ffmpeg_folder(WCHAR *path, DWORD room) {
    DWORD n = GetEnvironmentVariableW(L"ARTERY_FFMPEG", path, room);
    if (n > 0) return n < room;
    n = GetModuleFileNameW(NULL, path, room);
    if (n == 0 || n >= room) return 0;
    WCHAR *slash = wcsrchr(path, L'\\');
    if (!slash || slash - path + 8 > (ptrdiff_t)room) return 0;
    memcpy(slash, L"\\ffmpeg", sizeof L"\\ffmpeg");
    return 1;
}

void *sys_library(const char *name, int version) {
    WCHAR folder[MAX_PATH], path[MAX_PATH + 40];
    if (!ffmpeg_folder(folder, MAX_PATH)) return NULL;
    swprintf(path, MAX_PATH + 40, L"%ls\\%hs-%d.dll", folder, name, version);
    // Its own folder and Windows, never the current folder.
    return LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
}

void *sys_symbol(void *library, const char *name) { return (void *)GetProcAddress(library, name); }

// Microsoft's libraries don't have these.
static const GUID DEVICES = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
static const GUID DEVICES_FACE = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const GUID CLIENT_FACE = { 0x1CB9AD4C, 0xDBFA, 0x4C32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } };
static const GUID OUT_FACE = { 0xF294ACFC, 0x3146, 0x4483, { 0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2 } };

struct SysSound {
    SoundPull pull;
    void *arg, *thread;
    volatile LONG stop;
    HANDLE event;
    IAudioClient *client;
    IAudioRenderClient *out;
    UINT32 size;
    double latency;
};

static void close_device(SysSound *s) {
    if (s->client) IAudioClient_Stop(s->client);
    if (s->out) IAudioRenderClient_Release(s->out);
    if (s->client) IAudioClient_Release(s->client);
    s->out = NULL;
    s->client = NULL;
}

static HRESULT default_client(IAudioClient **client) {
    IMMDeviceEnumerator *all = NULL;
    IMMDevice *device = NULL;
    HRESULT hr = CoCreateInstance(&DEVICES, NULL, CLSCTX_ALL, &DEVICES_FACE, (void **)&all);
    if (SUCCEEDED(hr)) hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(all, eRender, eConsole, &device);
    if (SUCCEEDED(hr)) hr = IMMDevice_Activate(device, &CLIENT_FACE, CLSCTX_ALL, NULL, (void **)client);
    if (device) IMMDevice_Release(device);
    if (all) IMMDeviceEnumerator_Release(all);
    return hr;
}

// Windows converts to what the device wants.
static int open_device(SysSound *s) {
    WAVEFORMATEX f = { WAVE_FORMAT_IEEE_FLOAT, SOUND_CHANNELS, SOUND_RATE, SOUND_RATE * SOUND_CHANNELS * 4, SOUND_CHANNELS * 4, 32, 0 };
    DWORD how = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    REFERENCE_TIME late = 0;
    HRESULT hr = default_client(&s->client);
    if (SUCCEEDED(hr)) hr = IAudioClient_Initialize(s->client, AUDCLNT_SHAREMODE_SHARED, how, 400000 /* 40 ms */, 0, &f, NULL);
    if (SUCCEEDED(hr)) hr = IAudioClient_SetEventHandle(s->client, s->event);
    if (SUCCEEDED(hr)) hr = IAudioClient_GetBufferSize(s->client, &s->size);
    if (SUCCEEDED(hr)) hr = IAudioClient_GetService(s->client, &OUT_FACE, (void **)&s->out);
    if (SUCCEEDED(hr)) hr = IAudioClient_Start(s->client);
    if (FAILED(hr)) { close_device(s); return 0; }
    IAudioClient_GetStreamLatency(s->client, &late);
    s->latency = (double)late / 1e7;
    return 1;
}

static int feed(SysSound *s) {
    UINT32 waiting = 0;
    BYTE *to = NULL;
    WaitForSingleObject(s->event, 100);
    if (FAILED(IAudioClient_GetCurrentPadding(s->client, &waiting))) return 0;
    UINT32 n = s->size - waiting;
    if (n == 0) return 1;
    if (FAILED(IAudioRenderClient_GetBuffer(s->out, n, &to))) return 0;
    s->pull(s->arg, (float *)to, (int)n, (double)waiting / SOUND_RATE + s->latency);
    return SUCCEEDED(IAudioRenderClient_ReleaseBuffer(s->out, n, 0));
}

// Without a device the media plays on in silence, and a device is looked for every second.
static void feed_nothing(SysSound *s) {
    float lost[SOUND_RATE / 100 * SOUND_CHANNELS];
    double from = sys_now();
    for (int i = 0; i < 100 && !s->stop; i++) {
        s->pull(s->arg, lost, SOUND_RATE / 100, 0);
        double left = from + (i + 1) * 0.01 - sys_now();
        if (left > 0) Sleep((DWORD)(left * 1000));
    }
}

static void sound_run(void *arg) {
    SysSound *s = arg;
    HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    while (!s->stop) {
        if (!s->client && !open_device(s)) { feed_nothing(s); continue; }
        // Fails when the device was unplugged or its settings changed; the next turn opens the new default one.
        if (!feed(s)) close_device(s);
    }
    close_device(s);
    if (SUCCEEDED(com)) CoUninitialize();
}

SysSound *sys_sound_start(SoundPull pull, void *arg) {
    SysSound *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->pull = pull;
    s->arg = arg;
    s->event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (s->event && sys_thread(sound_run, s, &s->thread)) return s;
    if (s->event) CloseHandle(s->event);
    free(s);
    return NULL;
}

void sys_sound_stop(SysSound *s) {
    if (!s) return;
    InterlockedExchange(&s->stop, 1);
    SetEvent(s->event);
    sys_join(s->thread);
    CloseHandle(s->event);
    free(s);
}
