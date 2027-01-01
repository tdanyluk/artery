#include <windows.h>

#include <shellapi.h>

#include "failure.h"
#include "install.h"
#include "names.h"
#include "payload.h"
#include "registration.h"
#include "window.h"

namespace {

struct Options {
    std::filesystem::path folder; // --folder <path>
    bool quiet = false;           // --quiet: no window and no question
};

Options readOptions()
{
    Options options;
    int count = 0;
    wchar_t **words = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; i < count; ++i) {
        if (!lstrcmpiW(words[i], L"--quiet"))
            options.quiet = true;
        else if (!lstrcmpiW(words[i], L"--folder") && i + 1 < count)
            options.folder = words[++i];
    }
    LocalFree(words);
    return options;
}

std::filesystem::path myFolder()
{
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, ARRAYSIZE(self));
    return std::filesystem::path(self).parent_path();
}

int runQuietly(const std::function<void(const Report &)> &job)
try {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    job({[](const std::wstring &) {}, [](double) {}});
    return 0;
} catch (const Failure &) {
    return 1;
}

// Runs the job behind the window. If it fails, the window says why and stays.
void runIn(Window &window, bool &good, const std::function<void(const Report &)> &job)
{
    window.setProgress(0);
    window.work([&window, &good, job] {
        try {
            job({[&](const std::wstring &text) { window.say(text); }, [&](double share) { window.setProgress(share); }});
            good = true;
            window.closeSoon();
        } catch (const Failure &failure) {
            window.setProgress(-1);
            window.say(failure.text, {{L"Close", [&window] { window.closeSoon(); }}});
        }
    });
}

int setup(const Options &options)
{
    std::filesystem::path folder = options.folder.empty() ? installedFolder() : options.folder;
    const auto job = [&folder](const Report &report) {
        folder = install(folder, report);
        report.step(L"Opening Artery…");
        openApp(folder);
    };
    bool good = false;
    if (options.quiet) {
        good = runQuietly(job) == 0;
    } else {
        Window window(kName);
        window.say(L"Installing…");
        runIn(window, good, job);
        window.show();
    }
    if (good)
        removeOldVersion(folder); // the app is open already
    return good ? 0 : 1;
}

int removal(const Options &options)
{
    const std::filesystem::path folder = myFolder();
    if (!std::filesystem::exists(folder / kFileList))
        return 1; // it isn't in an installed folder
    const auto job = [folder](const Report &report) { uninstall(folder, report); };
    if (options.quiet)
        return runQuietly(job);
    bool good = false;
    Window window(kName);
    window.say(L"Remove Artery from this PC? Your settings and favorites stay.",
               {{L"Remove", [&] { runIn(window, good, job); }}, {L"Cancel", [&] { window.closeSoon(); }}});
    window.show();
    return good ? 0 : 1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    SetCurrentDirectoryW(std::filesystem::temp_directory_path().c_str()); // or its own folder couldn't be removed
    const HANDLE onlyOne = CreateMutexW(nullptr, TRUE, kUninstallKey + ARRAYSIZE(UNINSTALL_KEYS) - 1);
    if (!onlyOne || GetLastError() == ERROR_ALREADY_EXISTS)
        return 1; // another one is at work
    const Options options = readOptions();
    return Payload::exists() ? setup(options) : removal(options);
}
