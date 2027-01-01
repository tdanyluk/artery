// The Linux part of the player: threads, FFmpeg's files, and sound through ALSA, which PipeWire and PulseAudio offer too.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "media_sys.h"

_Static_assert(sizeof(pthread_mutex_t) <= sizeof(SysLock) && sizeof(pthread_cond_t) <= sizeof(SysSignal), "SysLock is too small");

double sys_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

void sys_lock(SysLock *l) { pthread_mutex_lock((pthread_mutex_t *)l); }
void sys_unlock(SysLock *l) { pthread_mutex_unlock((pthread_mutex_t *)l); }
void sys_wake(SysSignal *s) { pthread_cond_broadcast((pthread_cond_t *)s); }

void sys_wait(SysSignal *s, SysLock *l, int ms) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    long long at = t.tv_nsec + ms * 1000000LL;
    t.tv_sec += at / 1000000000;
    t.tv_nsec = at % 1000000000;
    pthread_cond_timedwait((pthread_cond_t *)s, (pthread_mutex_t *)l, &t);
}

typedef struct { void (*run)(void *); void *arg; } Start;

static void *enter(void *arg) {
    Start s = *(Start *)arg;
    free(arg);
    s.run(s.arg);
    return NULL;
}

int sys_thread(void (*run)(void *), void *arg, void **handle) {
    Start *s = malloc(sizeof *s);
    pthread_t t;
    if (!s) return 0;
    *s = (Start){ run, arg };
    if (pthread_create(&t, NULL, enter, s)) { free(s); return 0; }
    if (handle) *handle = (void *)t; else pthread_detach(t);
    return 1;
}

void sys_sharp(int on) { (void)on; }

void sys_join(void *handle) { if (handle) pthread_join((pthread_t)handle, NULL); }

// The folder `ffmpeg` beside the program, or the system's own if it has the same version.
void *sys_library(const char *name, int version) {
    char folder[4000], path[4200];
    const char *named = getenv("ARTERY_FFMPEG");
    ssize_t n = named ? snprintf(folder, sizeof folder, "%s", named) : readlink("/proc/self/exe", folder, sizeof folder - 8);
    if (n <= 0 || n >= (ssize_t)sizeof folder - 8) return NULL;
    folder[n] = 0;
    if (!named) strcpy(strrchr(folder, '/'), "/ffmpeg");
    snprintf(path, sizeof path, "%s/lib%s.so.%d", folder, name, version);
    void *found = dlopen(path, RTLD_NOW | RTLD_GLOBAL);
    return found || named ? found : dlopen(strrchr(path, '/') + 1, RTLD_NOW | RTLD_GLOBAL);
}

void *sys_symbol(void *library, const char *name) { return dlsym(library, name); }

// What is used of ALSA, looked up while running, so that nothing has to be installed to build or start this.
typedef struct {
    int (*open)(void **pcm, const char *name, int stream, int mode);
    int (*set_params)(void *pcm, int format, int access, unsigned channels, unsigned rate, int resample, unsigned latency_us);
    long (*writei)(void *pcm, const void *from, unsigned long frames);
    int (*recover)(void *pcm, int error, int silent);
    int (*delay)(void *pcm, long *frames);
    int (*drop)(void *pcm);
    int (*close)(void *pcm);
} Alsa;

enum { PLAYBACK = 0, FLOAT_LE = 14, INTERLEAVED = 3, BLOCK = SOUND_RATE / 100 };

struct SysSound {
    SoundPull pull;
    void *arg, *thread, *pcm;
    Alsa alsa;
    volatile int stop;
};

static int load_alsa(Alsa *a) {
    void *lib = dlopen("libasound.so.2", RTLD_NOW);
    if (!lib) return 0;
    *(void **)&a->open = dlsym(lib, "snd_pcm_open");
    *(void **)&a->set_params = dlsym(lib, "snd_pcm_set_params");
    *(void **)&a->writei = dlsym(lib, "snd_pcm_writei");
    *(void **)&a->recover = dlsym(lib, "snd_pcm_recover");
    *(void **)&a->delay = dlsym(lib, "snd_pcm_delay");
    *(void **)&a->drop = dlsym(lib, "snd_pcm_drop");
    *(void **)&a->close = dlsym(lib, "snd_pcm_close");
    return a->open && a->set_params && a->writei && a->recover && a->delay && a->drop && a->close;
}

static int open_device(SysSound *s) {
    if (!s->alsa.open || s->alsa.open(&s->pcm, "default", PLAYBACK, 0) < 0) { s->pcm = NULL; return 0; }
    if (s->alsa.set_params(s->pcm, FLOAT_LE, INTERLEAVED, SOUND_CHANNELS, SOUND_RATE, 1, 40000) >= 0) return 1;
    s->alsa.close(s->pcm);
    s->pcm = NULL;
    return 0;
}

// Without a device the media plays on in silence, and a device is looked for every second.
static void feed_nothing(SysSound *s) {
    float lost[BLOCK * SOUND_CHANNELS];
    double from = sys_now();
    for (int i = 0; i < 100 && !s->stop; i++) {
        s->pull(s->arg, lost, BLOCK, 0);
        double left = from + (i + 1) * 0.01 - sys_now();
        if (left > 0) usleep((useconds_t)(left * 1e6));
    }
}

static int feed(SysSound *s) {
    float some[BLOCK * SOUND_CHANNELS];
    long waiting = 0;
    if (s->alsa.delay(s->pcm, &waiting) < 0 || waiting < 0) waiting = 0;
    s->pull(s->arg, some, BLOCK, (double)waiting / SOUND_RATE);
    long n = s->alsa.writei(s->pcm, some, BLOCK);
    return n >= 0 || s->alsa.recover(s->pcm, (int)n, 1) >= 0;
}

static void close_device(SysSound *s) {
    if (!s->pcm) return;
    s->alsa.drop(s->pcm);
    s->alsa.close(s->pcm);
    s->pcm = NULL;
}

static void sound_run(void *arg) {
    SysSound *s = arg;
    load_alsa(&s->alsa);
    while (!s->stop) {
        if (!s->pcm && !open_device(s)) { feed_nothing(s); continue; }
        if (!feed(s)) close_device(s);
    }
    close_device(s);
}

SysSound *sys_sound_start(SoundPull pull, void *arg) {
    SysSound *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->pull = pull;
    s->arg = arg;
    if (sys_thread(sound_run, s, &s->thread)) return s;
    free(s);
    return NULL;
}

void sys_sound_stop(SysSound *s) {
    if (!s) return;
    s->stop = 1;
    sys_join(s->thread);
    free(s);
}
