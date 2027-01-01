// The media process may read nothing of the user's, so Windows would not let it load FFmpeg either: Artery lies in the
// user's own folder. The folder `ffmpeg`, and nothing else, gets an entry that lets the box read it.
#include "media_box_win.h"
#include <aclapi.h>
#include <stdio.h>

enum { READ = FILE_GENERIC_READ | FILE_GENERIC_EXECUTE };

static int may_read(const WCHAR *path, PSID who) {
    PSECURITY_DESCRIPTOR d = NULL;
    PACL list = NULL;
    int found = 0;
    if (GetNamedSecurityInfoW(path, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, &list, NULL, &d)) return 0;
    if (!list) found = 1;
    for (DWORD i = 0; list && i < list->AceCount && !found; i++) {
        ACCESS_ALLOWED_ACE *a;
        if (!GetAce(list, i, (void **)&a) || a->Header.AceType != ACCESS_ALLOWED_ACE_TYPE) continue;
        found = (a->Mask & READ) == READ && EqualSid(&a->SidStart, who);
    }
    LocalFree(d);
    return found;
}

// A new version's files may have come without what the folder says.
static int all_readable(const WCHAR *folder, PSID who) {
    WCHAR path[MAX_PATH + 300];
    WIN32_FIND_DATAW f;
    if (!may_read(folder, who)) return 0;
    swprintf(path, MAX_PATH + 300, L"%ls\\*.dll", folder);
    HANDLE all = FindFirstFileW(path, &f);
    if (all == INVALID_HANDLE_VALUE) return 1;
    int good = 1;
    do {
        swprintf(path, MAX_PATH + 300, L"%ls\\%ls", folder, f.cFileName);
        good = may_read(path, who);
    } while (good && FindNextFileW(all, &f));
    FindClose(all);
    return good;
}

int box_grant(PSID who) {
    WCHAR folder[MAX_PATH];
    PSECURITY_DESCRIPTOR d = NULL;
    PACL old = NULL, list = NULL;
    if (!ffmpeg_folder(folder, MAX_PATH)) return 0;
    if (all_readable(folder, who)) return 1;
    EXPLICIT_ACCESSW one = { READ, GRANT_ACCESS, SUB_CONTAINERS_AND_OBJECTS_INHERIT, { NULL, NO_MULTIPLE_TRUSTEE, TRUSTEE_IS_SID, TRUSTEE_IS_UNKNOWN, who } };
    int good = !GetNamedSecurityInfoW(folder, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, &old, NULL, &d)
        && !SetEntriesInAclW(1, &one, old, &list)
        && !SetNamedSecurityInfoW(folder, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, list, NULL);
    if (list) LocalFree(list);
    if (d) LocalFree(d);
    return good;
}
