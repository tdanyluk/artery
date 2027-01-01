// One playing file. Threads: a reader fetches packets, one decoder each makes pictures and sound of them, a
// painter makes the pictures ready to show, the system's sound thread pulls the sound, and the desk's gives orders (media_desk.c).
// All of this is in the media process.
#pragma once
#include "media_source.h"
#include "media_canvas.h"
#include "media_feed.h"
#include "media_ff.h"
#include "media_sound.h"
#include "media_sys.h"

#define FRAMES 4            // Pictures decoded ahead

typedef struct Packet { AVPacket *data; struct Packet *next; } Packet;

typedef struct {
    Player *player;
    void *thread;
    AVStream *stream;
    AVCodecContext *codec;  // NULL when the file has no such track
    Packet *first, *last;
    int64_t bytes;
    double end;             // The moment up to which packets have been read
    int turn, done;         // The last seek the decoder has seen, and whether everything after it is decoded
    double next;            // Where the next picture belongs when it doesn't say so itself
} Track;

// A decoded picture and what was painted of it.
typedef struct { AVFrame *source, *picture; double at; int turn; } Film;

struct Player {
    unsigned id;
    char *url;              // The first line of what the window sent; the others are in `who`
    Asker who;
    int has_ffmpeg;
    volatile int quit;

    // `lock` guards everything from here to the sound decoder's part. `changed` is woken after every change.
    SysLock lock;
    SysSignal changed;
    AVFormatContext *format;
    AVIOContext *io;
    double begin, duration; // `duration` is -1 when unknown and -2 when there is no end
    int opened, error;      // `error` is a MediaError code
    int all_read, lost;     // `lost`: the connection broke before the end
    int turn, read_turn;    // Counts seeks: the ones ordered and the last one the reader has done
    double target;
    Track video, sound;
    AVFrame *frames[FRAMES];
    double frame_at[FRAMES];
    int frame_count, reached;   // `reached`: pictures have come to the place that was sought
    // `next` is painted once `painted` is set, and waits for its time. `again`: `other` is `shown` in another size.
    Film shown, next;
    AVFrame *other;
    int painted, painting, again, repainting;
    int old;                // `shown.picture` is of an earlier picture than `shown.source`
    int room_w, room_h;     // The place on the screen, 0 when it can't be seen
    Canvas *canvas;         // Where pictures are painted, NULL until the window gave it
    size_t want;            // Bytes for a picture that `canvas` has no room for
    int feeding, fed_all;   // The page hands the media over (media_feed.h), and has said that this was all
    Feed *feeds[FEEDS];
    Store stores[2];        // Pictures, sound
    SoundQueue queue;
    float gain;
    double rate;
    // The clock: at the moment `wall` the media was at `media`. The sound that is heard sets it.
    double media, wall, least;  // It started from `least`, so it is never before that
    int running, held;      // `held`: it waits for the sound device, which may take half a second to open

    // The sound decoder's own
    SwrContext *swr;
    AVFrame *heard;         // The format `swr` was made for
    float *samples;
    int samples_room;

    // The painter's own
    SwsContext *sws;
    AVFrame *spare;
    void *painter;

    // The desk's own, as is `shown.picture`
    SysSound *out;
    size_t asked;           // What the window was asked for, and when
    double asked_at;
    double volume, told_at, told_time, told_buffer;
    int muted, loop, playing, ended, ready, seeking, told_open, told_data, told_play, failed;
};

// media_player.c
Player *player_open(unsigned id, const char *lines);
void player_close(Player *p);               // Returns at once; the threads clean up
void player_free(Player *p);                // Only for the last one who uses it
void player_run(Player *p, int on);
void player_seek(Player *p, double to);
double player_clock(const Player *p);       // Locked, like all below
int player_full(const Player *p);           // Enough decoded to start
int player_starved(const Player *p);        // Nothing left to go on with
int player_finished(const Player *p);
double player_buffered(const Player *p);

// media_read.c, media_track.c
void reader_run(void *player);
void track_run(void *track);
void track_drop(Track *t);                  // Locked: forget the packets
void frames_drop(Player *p);                // Locked

// media_draw.c
void painter_run(void *player);
void player_room(Player *p, int w, int h);  // How large it is shown
int player_fresh(Player *p, Note *out);
double player_next(Player *p);
void player_canvas(Player *p, const Note *block);
void player_give_back(Player *p, unsigned number, unsigned place);

// media_desk.c
void desk_wake(void);                       // Something has changed that the window may want to know
