// Pixels of a page that are half see-through over a video, as the graphics card wants them: shared.blood.
#include <math.h>
#include <stdint.h>
#include <string.h>

enum { FINE = 65536 };
static float light[256];        // How bright each value is
static uint8_t value[FINE];     // And back, by brightness
static volatile int ready;

// Two threads may do it at once: both write the same.
static void prepare(void) {
    for (int i = 0; i < 256; i++) light[i] = (float)(i <= 10 ? i / 255.0 / 12.92 : pow((i / 255.0 + 0.055) / 1.055, 2.4));
    for (int i = 0; i < FINE; i++) {
        double l = (double)i / (FINE - 1);
        value[i] = (uint8_t)(255 * (l <= 0.0031308 ? l * 12.92 : 1.055 * pow(l, 1 / 2.4) - 0.055) + 0.5);
    }
    ready = 1;
}

// A page blends values, x + (1 - a) * below, with x already multiplied by a. The card takes the colour by itself and
// blends brightness. What it makes of the result is right over black and, on average of the colours, over white.
static void convert(uint8_t *p) {
    float through = 0;
    for (int k = 0; k < 3; k++) {
        int x = p[k] < p[3] ? p[k] : p[3];
        through += light[x + 255 - p[3]] - light[x];
    }
    int a = (int)(255 * (1 - through / 3) + 0.5f);
    if (a < 1) a = 1;
    for (int k = 0; k < 3; k++) {
        float l = light[p[k]] * 255 / (float)a;
        p[k] = value[l < 1 ? (int)(l * (FINE - 1) + 0.5f) : FINE - 1];
    }
    p[3] = (uint8_t)a;
}

// `n` bytes of pixels, RGBA. Most are fully there or not at all, and stay as they are.
void artery_shared_blend(uint8_t *pixels, size_t n) {
    uint32_t last = 0, made = 0;
    if (!ready) prepare();
    for (uint8_t *p = pixels, *end = pixels + n / 4 * 4; p < end; p += 4) {
        if (p[3] == 255 || p[3] == 0) continue;
        uint32_t now;
        memcpy(&now, p, 4);
        if (now == last) { memcpy(p, &made, 4); continue; }
        last = now;
        convert(p);
        memcpy(&made, p, 4);
    }
}
