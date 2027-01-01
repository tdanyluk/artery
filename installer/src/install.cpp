#include "install.h"

#include "failure.h"
#include "names.h"
#include "payload.h"
#include "registration.h"
#include "running_app.h"

#include <fstream>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Both inside the app's folder, so on the same drive: moving files is then only a change of names
constexpr wchar_t kNew[] = L".setup-new", kOld[] = L".setup-old";
constexpr int kTries = 100, kPauseMs = 100; // a virus scanner may still look at a file
constexpr DWORD kOpenMs = 10'000;

// Moves that can be taken back
class Moves {
public:
    ~Moves()
    {
        if (kept_)
            return;
        for (auto i = done_.rbegin(); i != done_.rend(); ++i)
            MoveFileExW(i->second.c_str(), i->first.c_str(), 0);
    }
    void move(const fs::path &from, const fs::path &to)
    {
        for (int i = 0; !MoveFileExW(from.c_str(), to.c_str(), 0); ++i) {
            const DWORD error = GetLastError();
            if (i == kTries)
                fail(L"This is still in use: " + from.wstring(), error);
            Sleep(kPauseMs);
        }
        done_.emplace_back(from, to);
    }
    void keep() { kept_ = true; }

private:
    std::vector<std::pair<fs::path, fs::path>> done_;
    bool kept_ = false;
};

bool isUsers(const fs::path &name)
{
    for (const wchar_t *trace : kTraces) if (name == trace) return true;
    return name == kSettings || name == kTabs || name == kCache;
}

std::vector<fs::path> namesIn(const fs::path &folder)
{
    std::vector<fs::path> names;
    for (const auto &entry : fs::directory_iterator(folder))
        if (const fs::path name = entry.path().filename(); name != kNew && name != kOld && !isUsers(name))
            names.push_back(name);
    return names;
}

// Only then is everything in the folder ours
bool isInstalledIn(const fs::path &folder)
{
    return fs::exists(folder / kApp) && fs::exists(folder / kUninstaller);
}

void exchange(const fs::path &folder)
{
    const bool ours = isInstalledIn(folder);
    fs::create_directory(folder / kOld);
    Moves moves;
    for (const fs::path &name : namesIn(folder))
        if (ours || fs::exists(folder / kNew / name))
            moves.move(folder / name, folder / kOld / name);
    for (const fs::path &name : namesIn(folder / kNew))
        moves.move(folder / kNew / name, folder / name);
    moves.keep();
}

void removeAll(const fs::path &folder)
{
    std::error_code ignored; // the next setup file tries again
    fs::remove_all(folder, ignored);
}

std::vector<fs::path> installedFiles(const fs::path &folder)
{
    std::ifstream list(folder / kFileList, std::ios::binary);
    std::vector<fs::path> files;
    for (std::string line; std::getline(list, line);)
        if (!line.empty())
            files.emplace_back(std::u8string(line.begin(), line.end()));
    return files;
}

// A running program can't be deleted, but it can be moved
void moveAwayMyself()
{
    wchar_t self[MAX_PATH], temp[MAX_PATH];
    GetModuleFileNameW(nullptr, self, ARRAYSIZE(self));
    GetTempPathW(ARRAYSIZE(temp), temp);
    const std::wstring name = L"artery-uninstall-" + std::to_wstring(GetCurrentProcessId()) + L".exe";
    MoveFileExW(self, (fs::path(temp) / name).c_str(), MOVEFILE_REPLACE_EXISTING);
}

} // namespace

fs::path install(const fs::path &wanted, const Report &report)
try {
    fs::path folder = wanted;
    const Payload payload;
    fs::create_directories(folder);
    removeAll(folder / kNew);
    removeAll(folder / kOld);
    report.step(L"Installing…");
    try {
        payload.unpackTo(folder / kNew, [&](uint64_t done) { report.progress(double(done) / double(payload.size())); });
        report.step(L"Closing the running version…");
        closeRunningApp(folder);
        report.step(L"Finishing…");
        folder = wanted;
        exchange(folder);
    } catch (...) {
        removeAll(folder / kNew);
        if (folder != wanted)
            MoveFileExW(folder.c_str(), wanted.c_str(), 0);
        throw;
    }
    removeAll(folder / kNew);
    registerApp(folder, payload.size());
    return folder;
} catch (const fs::filesystem_error &error) {
    fail(L"The folder can't be used: " + error.path1().wstring(), DWORD(error.code().value()));
}

void openApp(const fs::path &folder)
{
#ifdef SETUP_TEST // the app itself would use the data of the installed one
    std::ofstream(folder / L"opened.txt") << "opened";
#else
    std::wstring command = L'"' + (folder / kApp).wstring() + L'"';
    STARTUPINFOW start{.cb = sizeof start};
    PROCESS_INFORMATION process{};
    AllowSetForegroundWindow(ASFW_ANY);
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, folder.c_str(), &start, &process))
        fail(L"Artery is installed, but it can't be opened.");
    WaitForInputIdle(process.hProcess, kOpenMs);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
#endif
}

void removeOldVersion(const fs::path &folder) { removeAll(folder / kOld); }

// What sites kept. In the cache only what the browser wrote there
void removeTraces(const fs::path &folder)
{
    std::error_code ignored;
    for (const wchar_t *name : kTraces) fs::remove(folder / name, ignored);
    std::vector<fs::path> answers;
    for (fs::directory_iterator at(folder / kCache, ignored), end; !ignored && at != end; at.increment(ignored))
        if (at->path().extension() == kAnswer) answers.push_back(at->path());
    for (const fs::path &answer : answers) fs::remove(answer, ignored);
    RemoveDirectoryW((folder / kCache).c_str());
}

void uninstall(const fs::path &folder, const Report &report)
{
    report.step(L"Closing Artery…");
    closeRunningApp(folder);
    report.step(L"Removing…");
    const std::vector<fs::path> files = installedFiles(folder);
    moveAwayMyself();
    std::error_code ignored;
    for (size_t i = 0; i < files.size(); ++i) {
        fs::remove(folder / files[i], ignored);
        report.progress(double(i + 1) / double(files.size()));
    }
    fs::remove(folder / kFileList, ignored);
    removeTraces(folder);
    removeAll(folder / kNew);
    removeAll(folder / kOld);
    // Folders that are empty now, from the inside out; what isn't ours stays
    for (const fs::path &file : files)
        for (fs::path inner = file.parent_path(); !inner.empty(); inner = inner.parent_path())
            RemoveDirectoryW((folder / inner).c_str());
    RemoveDirectoryW(folder.c_str());
    unregisterApp();
}
