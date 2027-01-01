// What the player needs from the system. One file per system has these: media_win.c and media_linux.c.
#pragma once

#define SOUND_RATE 48000
#define SOUND_CHANNELS 2

// Room for any system's lock. All zeros is unlocked.
typedef union { void *p; long long room[8]; } SysLock;
typedef union { void *p; long long room[8]; } SysSignal;
typedef struct SysSound SysSound;

double sys_now(void);                                   // Seconds, never goes back
void sys_lock(SysLock *l);
void sys_unlock(SysLock *l);
void sys_wait(SysSignal *s, SysLock *l, int ms);        // May return early
void sys_wake(SysSignal *s);                            // Everyone who waits
int sys_thread(void (*run)(void *), void *arg, void **handle);  // A NULL handle: nobody waits for its end
void sys_join(void *handle);
void sys_sharp(int on);                                 // While `on`, short waits end within a millisecond or so

// A shared library of FFmpeg, from ARTERY_FFMPEG or the folder `ffmpeg` beside the program.
void *sys_library(const char *name, int version);
void *sys_symbol(void *library, const char *name);

// Fetches `frames` stereo frames. The first of them is heard after `delay` seconds.
typedef void (*SoundPull)(void *arg, float *out, int frames, double delay);
SysSound *sys_sound_start(SoundPull pull, void *arg);   // Pulls from a thread of its own
void sys_sound_stop(SysSound *s);                       // No more pulls after this returns
