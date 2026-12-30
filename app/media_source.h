// Where a player's bytes come from. Everything FFmpeg reads goes through here, also what a playlist (HLS) names.
// FFmpeg fetches from the web itself, with the cookies the browser's engine has for the address.
#pragma once
#include "media_ff.h"

typedef struct Source Source;
struct Source {
    int (*read)(Source *s, uint8_t *to, int n);             // At least one byte, AVERROR_EOF at the end, or an error
    int64_t (*seek)(Source *s, int64_t to, int whence);     // As in avio_alloc_context; NULL when it can't
    void (*close)(Source *s);
};

// On whose behalf something is fetched. `cookies` has one per line, as a server would set them. "" for nothing.
typedef struct {
    const char *agent, *referer, *cookies;
    const volatile int *quit;
} Asker;

// `options` may hold `offset` and `end_offset`, the part of the file that is wanted. A read must give up soon after
// `*who->quit` is set.
int source_open(Source **out, const char *url, AVDictionary **options, const Asker *who);

// The same for FFmpeg's use.
int source_io_open(AVIOContext **out, const char *url, AVDictionary **options, const Asker *who);
void source_io_close(AVIOContext **io);
int source_allowed(const char *url);
