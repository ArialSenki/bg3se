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
    if (type == DebugMessageType::Debug && !debugOutput_) return;

    char stamp[32]{ 0 };
    if (prettyOutput_ && msg[0] != 0) {
        sprintf_s(stamp, "[+%7.2fs] ", SecondsSinceStart());
    }

    // Length of a leading "[Mod Name]" tag, if any
    size_t tagLen = 0;
    if (prettyOutput_ && msg[0] == '[') {
        auto end = static_cast<char const*>(memchr(msg, ']', strnlen(msg, 80)));
        if (end != nullptr) {
            tagLen = end - msg + 1;
        }
    }

    // Client, server and game threads print at the same time
    std::lock_guard<std::mutex> lock(printMutex_);

    // The same line again (a mod error firing every frame, say) is counted instead of printed;
    // the count is shown once another line comes.
    if (prettyOutput_) {
        if (msg[0] != 0 && type == lastType_ && lastMsg_ == msg) {
            // A line repeating without end still shows its count now and then
            if (++repeats_ >= 1000) {
                FlushRepeatsLocked();
            }
            return;
        }

        FlushRepeatsLocked();
        lastMsg_ = msg;
        lastType_ = type;
    }

    EmitLocked(type, stamp, msg, tagLen);
}

void Console::FlushRepeatsLocked()
{
    if (repeats_ == 0) return;

    char stamp[32];
    sprintf_s(stamp, "[+%7.2fs] ", SecondsSinceStart());
    char note[64];
    sprintf_s(note, "  (previous line repeated %u more time%s)", repeats_, repeats_ == 1 ? "" : "s");
    repeats_ = 0;
    EmitLocked(DebugMessageType::Debug, stamp, note, 0);
}

void Console::EmitLocked(DebugMessageType type, char const* stamp, char const* msg, size_t tagLen)
{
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
        std::cout << (msg + tagLen) << '\n';
        std::cout.flush();
        SetColor(DebugMessageType::Debug);
    }

    if (logToFile_) {
        WriteLogLine(type, stamp, msg);
    }
}

void Console::WriteLogLine(DebugMessageType type, char const* stamp, char const* msg)
{
    static constexpr uint64_t MaxLogSize = 64 * 1024 * 1024;
    if (logSize_ >= MaxLogSize) return;

    std::string line;
    auto msgLen = strlen(msg);
    line.reserve(msgLen + 32);
    if (prettyOutput_) {
        line += stamp;
        // The console shows errors and warnings in color; the file marks them with a word
        if (type == DebugMessageType::Error) {
            line += "ERROR ";
        } else if (type == DebugMessageType::Warning) {
            line += "WARN  ";
        }
    }

    // Mods color their own lines with VT sequences ("\x1b[...m"); they are noise in a file.
    if (memchr(msg, '\x1b', msgLen) == nullptr) {
        line.append(msg, msgLen);
    } else {
        for (char const* p = msg; *p; ) {
            if (p[0] == '\x1b' && p[1] == '[') {
                p += 2;
                while (*p && !(*p >= 0x40 && *p <= 0x7e)) p++;
                if (*p) p++;
            } else {
                line += *p++;
            }
        }
    }

    line += "\r\n";
    logSize_ += line.size();
    if (logSize_ >= MaxLogSize) {
        line += "(log file reached 64 MB; further lines are only shown in the console)\r\n";
    }

    logFile_.write(line.data(), line.size());
    logFile_.flush();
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

namespace
{
    thread_local uint32_t tThreadErrors{ 0 };
    thread_local uint32_t tThreadWarnings{ 0 };
}

uint32_t Console::ThreadErrorCount()
{
    return tThreadErrors;
}

uint32_t Console::ThreadWarningCount()
{
    return tThreadWarnings;
}

void Console::Print(DebugMessageType type, char const* msg)
{
    if (type == DebugMessageType::Error) {
        errors_.fetch_add(1, std::memory_order_relaxed);
        tThreadErrors++;
    } else if (type == DebugMessageType::Warning) {
        warnings_.fetch_add(1, std::memory_order_relaxed);
        tThreadWarnings++;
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

    // A click in the console window starts a selection (QuickEdit) and, while it
    // lasts, every write to the console blocks: the game's start froze until the
    // user pressed Esc. Selecting stays possible from the window menu (Edit > Mark), and
    // the ConsoleQuickEdit setting turns QuickEdit back on.
    // A launcher may have started the game with its std handles redirected (pipes); AllocConsole
    // keeps those, so the mode changes, colors and console input would go to the pipe.
    // Point the std handles at the new console in that case.
    DWORD probeMode = 0;
    if (!GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &probeMode)) {
        auto conIn = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (conIn != INVALID_HANDLE_VALUE) SetStdHandle(STD_INPUT_HANDLE, conIn);
    }
    if (!GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &probeMode)) {
        auto conOut = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (conOut != INVALID_HANDLE_VALUE) SetStdHandle(STD_OUTPUT_HANDLE, conOut);
    }

    auto hStdin = GetStdHandle(STD_INPUT_HANDLE);
    DWORD inputMode = 0;
    if (GetConsoleMode(hStdin, &inputMode)) {
        // Without QuickEdit, mouse input would send the wheel to the input buffer
        // instead of scrolling the window; the console only reads lines.
        inputMode = (inputMode & ~(ENABLE_QUICK_EDIT_MODE | ENABLE_MOUSE_INPUT)) | ENABLE_EXTENDED_FLAGS;
        if (quickEdit_) {
            inputMode |= ENABLE_QUICK_EDIT_MODE;
        }
        SetConsoleMode(hStdin, inputMode);
    }

    auto hStdout = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleMode(hStdout, ENABLE_PROCESSED_OUTPUT | ENABLE_WRAP_AT_EOL_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    // Disable Ctrl+C handling
    SetConsoleCtrlHandler(NULL, TRUE);

    CONSOLE_FONT_INFOEX cfi{};
    cfi.cbSize = sizeof(cfi);
    // Windows Terminal can refuse the query; then the font is left alone
    bool haveFont = GetCurrentConsoleFontEx(hStdout, FALSE, &cfi) != FALSE;

    // Change to a more readable font if user has one of the default eyesore fonts
    if (haveFont && (wcscmp(cfi.FaceName, L"Terminal") == 0 || wcscmp(cfi.FaceName, L"Courier New") == 0 || (cfi.FontFamily & TMPF_VECTOR) == 0)) {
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

void Console::FlushRepeats()
{
    // try_lock: also called from the crash handler, where the crashed thread may hold the lock
    if (printMutex_.try_lock()) {
        FlushRepeatsLocked();
        printMutex_.unlock();
    }
}

void Console::OpenLogFile(std::wstring const& path)
{
    std::lock_guard<std::mutex> lock(printMutex_);
    FlushRepeatsLocked();
    if (logToFile_) {
        logFile_.close();
        logToFile_ = false;
    }

    logFile_.rdbuf()->pubsetbuf(0, 0);
    logFile_.open(path.c_str(), std::ios::binary | std::ios::out | std::ios::app);
    if (logFile_.good()) {
        logToFile_ = true;
        logSize_ = 0;
    }
}

void Console::OpenRotatedLogFile(std::wstring const& dir, wchar_t const* name)
{
    // name.log for this start, name.prev.log for the previous one. If the old file can't be
    // moved (another game instance has it open), this start writes to name.<pid>.log.
    auto logPath = dir + L"\\" + name + L".log";
    auto prevPath = dir + L"\\" + name + L".prev.log";
    if (!MoveFileExW(logPath.c_str(), prevPath.c_str(), MOVEFILE_REPLACE_EXISTING)
        && GetLastError() != ERROR_FILE_NOT_FOUND) {
        logPath = dir + L"\\" + name + L"." + std::to_wstring(GetCurrentProcessId()) + L".log";
    }

    OpenLogFile(logPath);
}

void Console::CloseLogFile()
{
    std::lock_guard<std::mutex> lock(printMutex_);
    if (!logToFile_) return;

    FlushRepeatsLocked();
    logFile_.close();
    logToFile_ = false;
}


END_SE()
