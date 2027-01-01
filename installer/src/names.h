#pragma once

// What makes it Artery for Windows. The ids stay the same for good, so that a new setup file replaces an older version.
#define UNINSTALL_KEYS L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\"
#ifdef SETUP_TEST
inline constexpr wchar_t kName[] = L"Artery Test";
inline constexpr wchar_t kUninstallKey[] = UNINSTALL_KEYS L"{92EE6F29-BACA-4443-A06E-306EC718A476}";
#else
inline constexpr wchar_t kName[] = L"Artery";
inline constexpr wchar_t kUninstallKey[] = UNINSTALL_KEYS L"{BE20B6D6-5436-491E-A1E9-1C8950EB9ED3}";
#endif
inline constexpr wchar_t kApp[] = L"Artery.exe", kUninstaller[] = L"uninstall.exe";
// The user's, next to the program: updating leaves them all, removing takes what sites keep, as cookies sign in without a password
inline constexpr wchar_t kSettings[] = L"settings.json", kTabs[] = L"tabs.json";
// What else belongs to sites and the running program
inline constexpr const wchar_t *kTraces[] = {L"cookies.dat", L"cookies.dat.pages", L"cookies.dat.databases", L"artery.lock"};
inline constexpr wchar_t kCache[] = L"cache", kAnswer[] = L".response";
// What Windows knows the process for sound and video as: app/media_box.h
inline constexpr wchar_t kMediaContainer[] = L"Artery.Media";
inline constexpr wchar_t kFileList[] = L"uninstall.txt"; // every installed file, one per line, UTF-8
