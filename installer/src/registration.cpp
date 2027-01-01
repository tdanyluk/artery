#include "registration.h"

#include "failure.h"
#include "names.h"

#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <userenv.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {

std::filesystem::path knownFolder(REFKNOWNFOLDERID id)
{
    PWSTR path = nullptr;
    const HRESULT result = SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &path);
    const std::filesystem::path folder = path ? path : L"";
    CoTaskMemFree(path);
    if (FAILED(result))
        fail(L"A folder of Windows is missing.", DWORD(result));
    return folder;
}

std::filesystem::path shortcut(const wchar_t *name) { return knownFolder(FOLDERID_Programs) / (std::wstring(name) + L".lnk"); }

// A private window for an agent: app/agents.blood.
std::wstring agentsName() { return std::wstring(kName) + L" for agents"; }

void createShortcut(const std::filesystem::path &program, const wchar_t *name, const wchar_t *arguments)
{
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    HRESULT result = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link));
    if (SUCCEEDED(result))
        result = link->SetPath(program.c_str());
    if (SUCCEEDED(result))
        result = link->SetArguments(arguments);
    if (SUCCEEDED(result))
        result = link->SetWorkingDirectory(program.parent_path().c_str());
    if (SUCCEEDED(result))
        result = link.As(&file);
    if (SUCCEEDED(result))
        result = file->Save(shortcut(name).c_str(), TRUE);
    if (FAILED(result))
        fail(L"The start menu entry can't be created.", DWORD(result));
}

void setText(const wchar_t *name, const std::wstring &value)
{
    RegSetKeyValueW(HKEY_CURRENT_USER, kUninstallKey, name, REG_SZ, value.c_str(), DWORD((value.size() + 1) * sizeof(wchar_t)));
}

void setNumber(const wchar_t *name, DWORD value)
{
    RegSetKeyValueW(HKEY_CURRENT_USER, kUninstallKey, name, REG_DWORD, &value, sizeof value);
}

} // namespace

void registerApp(const std::filesystem::path &folder, uint64_t size)
{
    createShortcut(folder / kApp, kName, L"");
    createShortcut(folder / kApp, agentsName().c_str(), L"--agents");
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallKey);
    const std::wstring uninstall = L'"' + (folder / kUninstaller).wstring() + L'"';
    setText(L"DisplayName", kName);
    setText(L"DisplayVersion", SETUP_VERSION);
    setText(L"Publisher", L"Artery");
    setText(L"DisplayIcon", (folder / kApp).wstring());
    setText(L"InstallLocation", folder.wstring());
    setText(L"UninstallString", uninstall);
    setText(L"QuietUninstallString", uninstall + L" --quiet");
    setNumber(L"EstimatedSize", DWORD(size / 1024));
    setNumber(L"NoModify", 1);
    setNumber(L"NoRepair", 1);
}

void unregisterApp()
{
#ifndef SETUP_TEST // the installed one's
    DeleteAppContainerProfile(kMediaContainer);
#endif
    DeleteFileW(shortcut(kName).c_str());
    DeleteFileW(shortcut(agentsName().c_str()).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallKey);
}

std::filesystem::path installedFolder()
{
    wchar_t path[MAX_PATH] = L"";
    DWORD size = sizeof path;
    if (RegGetValueW(HKEY_CURRENT_USER, kUninstallKey, L"InstallLocation", RRF_RT_REG_SZ, nullptr, path, &size) == ERROR_SUCCESS && *path) {
        return path;
    }
    return knownFolder(FOLDERID_LocalAppData) / L"Programs" / kName;
}
