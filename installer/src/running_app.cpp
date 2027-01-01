#include "running_app.h"

#include "failure.h"
#include "names.h"

#include <restartmanager.h>
#include <tlhelp32.h>

#include <vector>

namespace {

constexpr int kHelpersMs = 10'000, kStepMs = 50;

void askToClose(const std::filesystem::path &program)
{
    DWORD session = 0;
    wchar_t key[CCH_RM_SESSION_KEY + 1] = L"";
    if (RmStartSession(&session, 0, key) != ERROR_SUCCESS)
        return;
    const wchar_t *files[] = {program.c_str()};
    if (RmRegisterResources(session, 1, files, 0, nullptr, 0, nullptr) == ERROR_SUCCESS)
        RmShutdown(session, RmForceShutdown, nullptr); // forced only if it doesn't answer
    RmEndSession(session);
}

bool isInside(const std::filesystem::path &folder, HANDLE process)
{
    wchar_t path[32768];
    DWORD length = ARRAYSIZE(path);
    if (!QueryFullProcessImageNameW(process, 0, path, &length))
        return false;
    const std::wstring start = folder.wstring() + L'\\';
    return length > start.size() && CompareStringOrdinal(path, int(start.size()), start.c_str(), int(start.size()), TRUE) == CSTR_EQUAL;
}

// Handles of the programs in the folder, but not this one
std::vector<HANDLE> programsIn(const std::filesystem::path &folder)
{
    std::vector<HANDLE> found;
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{.dwSize = sizeof entry};
    for (BOOL more = Process32FirstW(all, &entry); more; more = Process32NextW(all, &entry)) {
        if (entry.th32ProcessID == GetCurrentProcessId())
            continue;
        const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, entry.th32ProcessID);
        if (process && isInside(folder, process))
            found.push_back(process);
        else if (process)
            CloseHandle(process);
    }
    CloseHandle(all);
    return found;
}

} // namespace

void closeRunningApp(const std::filesystem::path &folder)
{
    const std::filesystem::path program = folder / kApp;
    if (!std::filesystem::exists(program))
        return;
    std::vector<HANDLE> programs = programsIn(folder);
    if (programs.empty())
        return;
    askToClose(program);
    const ULONGLONG end = GetTickCount64() + kHelpersMs;
    for (HANDLE program : programs) {
        const ULONGLONG now = GetTickCount64();
        if (WaitForSingleObject(program, now < end ? DWORD(end - now) : 0) == WAIT_TIMEOUT)
            TerminateProcess(program, 1);
        WaitForSingleObject(program, kStepMs);
        CloseHandle(program);
    }
}
