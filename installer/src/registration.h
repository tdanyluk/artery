#pragma once

#include <cstdint>
#include <filesystem>

// What Windows knows about the installed app: the start menu, and the list of installed apps.
void registerApp(const std::filesystem::path &folder, uint64_t size);
void unregisterApp();
std::filesystem::path installedFolder(); // where it is, or where it belongs
