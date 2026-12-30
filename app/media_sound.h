// Decoded sound that waits to be heard. Knows nothing of FFmpeg or the system; the owner does the locking.
#pragma once
#include "media_sys.h"

#define QUEUE_FRAMES SOUND_RATE     // One second
#define HOP 960                     // 20 ms: the pieces that are laid over each other at other speeds

typedef struct {
    float *data;                    // QUEUE_FRAMES stereo frames, used in a circle
    int start, count;
    double end;                     // The moment of the media at which the queue ends
    // Playing faster or slower without changing the pitch.
    float tail[HOP * SOUND_CHANNELS], hop[HOP * SOUND_CHANNELS];
    int hop_left, has_tail;
} SoundQueue;

int queue_open(SoundQueue *q);
void queue_close(SoundQueue *q);
void queue_reset(SoundQueue *q, double at);
double queue_start(const SoundQueue *q);
// Add frames that belong at the moment `at`. A gap becomes silence and what is too early is dropped, so sound never
// shifts against the picture. Returns how many of `n` are dealt with: call again for the rest when there is room.
int queue_write(SoundQueue *q, const float *from, int n, double at);
// Fetch `n` frames at `rate`. Returns how many had sound; the rest is silence. `last`: nothing more will come.
int queue_read(SoundQueue *q, float *to, int n, double rate, int last);
