// The Linux half of single_win.c. Linux desktops decide themselves which window is in front.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

void artery_single_allow(uint32_t pid) { (void)pid; }
void artery_single_front(void) {}
void artery_single_say(const uint8_t *text, size_t n) { fprintf(stderr, "artery: %.*s\n", (int)n, (const char *)text); }
