// What this program and the programs it started use: memory and processor time. The Linux half of processes_win.c.
#include <dirent.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { MOST = 256, ALL = 8192 };
typedef struct { int id, parent; double seconds; } Process;

int artery_cores(void) { return (int)sysconf(_SC_NPROCESSORS_ONLN); }

// The program's name stands in brackets and may hold anything, so reading starts after the last one.
static int look(int id, Process *p) {
    char path[64], line[1024];
    unsigned long user = 0, kernel = 0;
    snprintf(path, sizeof path, "/proc/%d/stat", id);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char *rest = fgets(line, sizeof line, f) ? strrchr(line, ')') : NULL;
    fclose(f);
    *p = (Process){ .id = id };
    if (!rest || sscanf(rest + 1, " %*c %d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &p->parent, &user, &kernel) != 3) return 0;
    p->seconds = (double)(user + kernel) / (double)sysconf(_SC_CLK_TCK);
    return 1;
}

// The MB that are this process's alone, in RAM or swapped out.
static double own_mb(int id) {
    char path[64], line[256];
    long kb = 0, more;
    snprintf(path, sizeof path, "/proc/%d/status", id);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    while (fgets(line, sizeof line, f))
        if (sscanf(line, "RssAnon: %ld", &more) == 1 || sscanf(line, "VmSwap: %ld", &more) == 1) kb += more;
    fclose(f);
    return (double)kb / 1024.0;
}

static int everything(Process *all) {
    DIR *d = opendir("/proc");
    int n = 0;
    if (!d) return 0;
    for (struct dirent *e; n < ALL && (e = readdir(d));) if (atoi(e->d_name) > 0) n += look(atoi(e->d_name), &all[n]);
    closedir(d);
    return n;
}

// Writes the number, the MB and the processor seconds of each process: this one first, then everything below it.
int artery_processes(double *out, size_t room) {
    static Process all[ALL];
    Process ours[MOST];
    int count = everything(all), n = look(getpid(), &ours[0]);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < count && n < MOST; k++) if (all[k].parent == ours[i].id) ours[n++] = all[k];
    if ((size_t)n * 3 > room) n = (int)(room / 3);
    for (int i = 0; i < n; i++) {
        double *row = out + i * 3;
        row[0] = ours[i].id; row[1] = own_mb(ours[i].id); row[2] = ours[i].seconds;
    }
    return n;
}

// The MB of RAM that are free for programs.
double artery_free_mb(void) {
    char line[256];
    long kb = -1;
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return 1e9;
    while (kb < 0 && fgets(line, sizeof line, f)) sscanf(line, "MemAvailable: %ld", &kb);
    fclose(f);
    return kb < 0 ? 1e9 : (double)kb / 1024.0;
}

// Linux moves the memory of a resting program out by itself when it needs some. Only what is free already goes back here.
int artery_rest(void) { return malloc_trim(0); }
