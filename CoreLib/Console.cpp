#include "stdafx.h"
#include <CoreLib/Console.h>
#include <iostream>

BEGIN_SE()


Console::~Console()
{
    Destroy();
}

void Console::SetColor(DebugMessageType type)
{
    WORD wAttributes = 0;
    switch (type) {
    case DebugMessageType::Error:
        wAttributes = FOREGROUND_RED | FOREGROUND_INTENSITY;
        break;

    case DebugMessageType::Warning:
        wAttributes = FOREGROUND_RED | FOREGROUND_GREEN;
        break;

    case DebugMessageType::Osiris:
        wAttributes = FOREGROUND_INTENSITY | FOREGROUND_GREEN | FOREGROUND_BLUE;
        break;

    case DebugMessageType::Info:
        wAttributes = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY;
        break;

    case DebugMessageType::Debug:
    default:
        wAttributes = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
        break;
    }

    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(hConsole, wAttributes);
}

double Console::SecondsSinceStart() const
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime_).count();
}

void Console::SetPrettyOutput(bool enabled)
{
    prettyOutput_ = enabled;
}

void Console::LocalPrint(DebugMessageType type, char const* msg)
{
    char stamp[32]{ 0 };
    if (prettyOutput_ && msg[0] != 0) {
        sprintf_s(stamp, "[+%7.2fs] ", SecondsSinceStart());
    }

    // Length of a leading "[Mod Name]" tag, if any
    size_t tagLen = 0;
    if (prettyOutput_ && msg[0] == '[') {
        auto end = strchr(msg, ']');
        if (end != nullptr && end - msg < 80) {
            tagLen = end - msg + 1;
        }
    }

    if (enabled_ && (!inputEnabled_ || !silence_)) {
        OutputDebugStringA(msg);
        OutputDebugStringA("\r\n");

        HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
        if (prettyOutput_) {
            SetConsoleTextAttribute(hConsole, FOREGROUND_INTENSITY);
            std::cout << stamp;
            std::cout.flush();
        }

        if (tagLen > 0) {
            SetConsoleTextAttribute(hConsole, FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
            std::cout.write(msg, tagLen);
            std::cout.flush();
        }

        SetColor(type);
        std::cout << (msg + tagLen) << std::endl;
        std::cout.flush();
        SetColor(DebugMessageType::Debug);
    }

    if (logToFile_) {
        if (prettyOutput_) {
            logFile_.write(stamp, strlen(stamp));
        }
        // Mods color their own lines with VT sequences ("\x1b[...m"); they are noise in a file.
        std::string plain;
        plain.reserve(strlen(msg));
        for (char const* p = msg; *p; ) {
            if (p[0] == '\x1b' && p[1] == '[') {
                p += 2;
                while (*p && !(*p >= 0x40 && *p <= 0x7e)) p++;
                if (*p) p++;
            } else {
                plain += *p++;
            }
        }
        logFile_.write(plain.data(), plain.size());
        logFile_.write("\r\n", 2);
        logFile_.flush();
    }
}

void Console::Section(char const* title)
{
    std::string line = "==== ";
    line += title;
    line += " ";
    if (line.size() < 70) {
        line.append(70 - line.size(), '=');
    }

    LocalPrint(DebugMessageType::Info, "");
    LocalPrint(DebugMessageType::Osiris, line.c_str());
}

void Console::Print(DebugMessageType type, char const* msg)
{
    if (type == DebugMessageType::Error) {
        errors_++;
    } else if (type == DebugMessageType::Warning) {
        warnings_++;
    }

    LocalPrint(type, msg);

    if (logCallback_) {
        logCallback_(type, msg);
    }
}

void Console::Clear()
{
    // Clear screen, move cursor to top-left and clear scrollback
    std::cout << "\x1b[2J" "\x1b[H" "\x1b[3J";
}

void Console::EnableOutput(bool enabled)
{
    enabled_ = enabled;
}

void Console::SetLogCallback(LogCallbackProc* callback)
{
    logCallback_ = callback;
}

void Console::Create()
{
    if (created_) return;

    AllocConsole();

    if (IsValidCodePage(CP_UTF8)) {
        SetConsoleCP(CP_UTF8);
        SetConsoleOutputCP(CP_UTF8);
    }

    auto hStdout = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleMode(hStdout, ENABLE_PROCESSED_OUTPUT | ENABLE_WRAP_AT_EOL_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    // Disable Ctrl+C handling
    SetConsoleCtrlHandler(NULL, TRUE);

    CONSOLE_FONT_INFOEX cfi;
    cfi.cbSize = sizeof(cfi);
    GetCurrentConsoleFontEx(hStdout, FALSE, &cfi);

    // Change to a more readable font if user has one of the default eyesore fonts
    if (wcscmp(cfi.FaceName, L"Terminal") == 0 || wcscmp(cfi.FaceName, L"Courier New") || (cfi.FontFamily & TMPF_VECTOR) == 0) {
        cfi.cbSize = sizeof(cfi);
        cfi.nFont = 0;
        cfi.dwFontSize.X = 0;
        cfi.dwFontSize.Y = 14;
        cfi.FontFamily = FF_MODERN | TMPF_VECTOR | TMPF_TRUETYPE;
        cfi.FontWeight = FW_NORMAL;
        wcscpy_s(cfi.FaceName, L"Lucida Console");
        SetCurrentConsoleFontEx(hStdout, FALSE, &cfi);
    }

    FILE * outputStream;
    freopen_s(&outputStream, "CONOUT$", "w", stdout);
    FILE* inputStream;
    freopen_s(&inputStream, "CONIN$", "r", stdin);
    created_ = true;
}

void Console::Destroy()
{
    if (!created_) return;

    FreeConsole();
    created_ = false;
}

void Console::OpenLogFile(std::wstring const& path)
{
    if (logToFile_) {
        CloseLogFile();
    }

    logFile_.rdbuf()->pubsetbuf(0, 0);
    logFile_.open(path.c_str(), std::ios::binary | std::ios::out | std::ios::app);
    if (!logFile_.good()) {
        ERR("Failed to open log file '%s'", ToStdUTF8(path).c_str());
    } else {
        logToFile_ = true;
    }
}

void Console::CloseLogFile()
{
    if (!logToFile_) return;

    logFile_.close();
    logToFile_ = false;
}


END_SE()
