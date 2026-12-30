// Decoded sound that waits to be heard: a circle of frames that always knows which moment of the media it holds.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "media_sound.h"

#define SEARCH 480                  // How far, in frames, to look for a piece that fits the last one
#define SLACK 0.04                  // Timestamps are often a little off. Correcting that would be heard.
#define FRAME (SOUND_CHANNELS * sizeof(float))

static int least(int a, int b) { return a < b ? a : b; }

int queue_open(SoundQueue *q) { return (q->data = calloc(QUEUE_FRAMES, FRAME)) != NULL; }
void queue_close(SoundQueue *q) { free(q->data); q->data = NULL; }

void queue_reset(SoundQueue *q, double at) {
    q->start = q->count = q->hop_left = q->has_tail = 0;
    q->end = at;
}

double queue_start(const SoundQueue *q) { return q->end - (double)q->count / SOUND_RATE; }

static float *frame_at(const SoundQueue *q, int i) { return q->data + (size_t)((q->start + i) % QUEUE_FRAMES) * SOUND_CHANNELS; }

// Silence when `from` is NULL.
static int append(SoundQueue *q, const float *from, int n) {
    n = least(n, QUEUE_FRAMES - q->count);
    for (int done = 0; done < n;) {
        int part = least(n - done, QUEUE_FRAMES - (q->start + q->count) % QUEUE_FRAMES);
        float *to = frame_at(q, q->count);
        if (from) memcpy(to, from + (size_t)done * SOUND_CHANNELS, part * FRAME); else memset(to, 0, part * FRAME);
        q->count += part;
        done += part;
    }
    q->end += (double)n / SOUND_RATE;
    return n;
}

int queue_write(SoundQueue *q, const float *from, int n, double at) {
    double gap = (at - q->end) * SOUND_RATE;
    int early = 0;
    if (gap > SLACK * SOUND_RATE) {
        int missing = gap < 1e9 ? (int)gap : 1000000000;
        if (append(q, NULL, missing) < missing) return 0;
    } else if (gap < -SLACK * SOUND_RATE) early = -gap < n ? (int)-gap : n;
    return early + append(q, from + (size_t)early * SOUND_CHANNELS, n - early);
}

static void skip(SoundQueue *q, int n) {
    n = least(n, q->count);
    q->start = (q->start + n) % QUEUE_FRAMES;
    q->count -= n;
}

static int copy_out(SoundQueue *q, float *to, int n) {
    n = least(n, q->count);
    for (int done = 0; done < n;) {
        int part = least(n - done, QUEUE_FRAMES - q->start);
        memcpy(to + (size_t)done * SOUND_CHANNELS, frame_at(q, 0), part * FRAME);
        skip(q, part);
        done += part;
    }
    return n;
}

// Where in the first SEARCH frames the sound goes on most like the end of the last piece.
static int best_fit(const SoundQueue *q) {
    int best = 0;
    float most = -INFINITY;
    for (int from = 0; from < SEARCH; from += 4) {
        float same = 0, power = 1e-6f;
        for (int i = 0; i < HOP; i += 8) {
            const float *f = frame_at(q, from + i);
            same += f[0] * q->tail[i * SOUND_CHANNELS];
            power += f[0] * f[0];
        }
        same /= sqrtf(power);
        if (same > most) { most = same; best = from; }
    }
    return best;
}

// Make the next piece: the end of the last one fades into a place that fits, and the queue moves on by `rate` pieces.
static int next_hop(SoundQueue *q, double rate, int last) {
    int need = SEARCH + 2 * HOP, real = q->count;
    double end = q->end;
    if (q->count < need) {
        if (!last || q->count < HOP) return 0;
        append(q, NULL, need - q->count);
    }
    int from = q->has_tail ? best_fit(q) : 0;
    for (int i = 0; i < HOP; i++) {
        const float *a = frame_at(q, from + i), *b = frame_at(q, from + HOP + i);
        float in = q->has_tail ? (float)i / HOP : 1;
        for (int c = 0; c < SOUND_CHANNELS; c++) {
            int k = i * SOUND_CHANNELS + c;
            q->hop[k] = q->tail[k] * (1 - in) + a[c] * in;
            q->tail[k] = b[c];
        }
    }
    q->has_tail = 1;
    q->hop_left = HOP;
    // The silence that filled up the last pieces doesn't stay, or the end would never come.
    if (real < need) { q->count = real; q->end = end; }
    skip(q, (int)(HOP * rate));
    return 1;
}

int queue_read(SoundQueue *q, float *to, int n, double rate, int last) {
    int done = 0;
    if (fabs(rate - 1) < 0.001) {
        q->hop_left = q->has_tail = 0;
        done = copy_out(q, to, n);
    } else while (done < n && (q->hop_left || next_hop(q, rate, last))) {
        int part = least(n - done, q->hop_left);
        memcpy(to + (size_t)done * SOUND_CHANNELS, q->hop + (size_t)(HOP - q->hop_left) * SOUND_CHANNELS, part * FRAME);
        q->hop_left -= part;
        done += part;
    }
    memset(to + (size_t)done * SOUND_CHANNELS, 0, (size_t)(n - done) * FRAME);
    return done;
}
