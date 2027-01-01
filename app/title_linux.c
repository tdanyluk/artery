// The title bar is the desktop's on Linux: no colour and no entries of ours. The settings offer the same.
#include <stdint.h>

int artery_title_bar(uint32_t back, uint32_t text) { (void)back; (void)text; return 0; }
int artery_title_chosen(void) { return 0; }
void artery_title_aside(void) {}
void artery_title_quiet(void) {}
void artery_title_opened(void) {}
void artery_title_tick(int i, int on) { (void)i; (void)on; }
