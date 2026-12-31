#pragma once

#include <filesystem>
#include <functional>
#include <string>

struct Report {
    std::function<void(const std::wstring &)> step; // for the user
    std::function<void(double)> progress;           // 0 to 1
};

// Unpacks next to the installed version while that still runs, then changes them in a moment. If anything goes
// wrong, the installed version stays. Throws Failure.
void install(const std::filesystem::path &folder, const Report &report);

void openApp(const std::filesystem::path &folder); // returns once its window can be used
void removeOldVersion(const std::filesystem::path &folder);

// Removes what was installed. The user's settings and favorites stay.
void uninstall(const std::filesystem::path &folder, const Report &report);
