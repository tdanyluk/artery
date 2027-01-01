// Between the Windows parts of the player.
#pragma once
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00      // Windows 10
#undef NTDDI_VERSION
#define NTDDI_VERSION 0x0A000006
#include <winsock2.h>
#include <windows.h>

int ffmpeg_folder(WCHAR *path, DWORD room);             // media_win.c
int box_grant(PSID who);                                // media_grant_win.c: `who` may read FFmpeg's files
void home_hooks(void *avformat);                        // media_home_win.c
