#pragma once

#include <filesystem>

// Closes the app that runs from this folder, as Windows does before an update, and waits for its helper programs.
void closeRunningApp(const std::filesystem::path &folder);
