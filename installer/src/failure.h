#pragma once

#include <windows.h>

#include <stdexcept>
#include <string>

// Something went wrong. The text is for the user.
struct Failure {
    std::wstring text;
};

inline std::wstring windowsMessage(DWORD code)
{
    wchar_t text[512] = L"";
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, text, ARRAYSIZE(text), nullptr);
    std::wstring message = text;
    while (!message.empty() && iswspace(message.back()))
        message.pop_back();
    return message;
}

[[noreturn]] inline void fail(const std::wstring &what, DWORD code = GetLastError())
{
    throw Failure{what + L"\n" + windowsMessage(code)};
}
