#pragma once

#include <CoreLib/Base/Base.h>
#include <functional>
#include <fstream>
#include <chrono>
#include <atomic>
#include <mutex>

BEGIN_SE()

class Console
{
public:
    using LogCallbackProc = void (DebugMessageType type, char const* message);

    virtual ~Console();
    virtual void Create();
    void Destroy();
    void OpenLogFile(std::wstring const& path);
    // Opens <dir>/<name>.log and keeps the previous one as <name>.prev.log
    void OpenRotatedLogFile(std::wstring const& dir, wchar_t const* name);
    void CloseLogFile();
    // Writes the "(previous line repeated N more times)" note of a pending repeat now
    void FlushRepeats();

    virtual void LocalPrint(DebugMessageType type, char const* msg);
    virtual void Print(DebugMessageType type, char const* msg);
    void SetColor(DebugMessageType type);

    void Clear();
    void EnableOutput(bool enabled);
    void SetLogCallback(LogCallbackProc* callback);

    inline bool WasCreated() const
    {
        return created_;
    }

    // Readable layout: a "[+12.34s]" time since start on every line, and a "[Mod Name]"
    // prefix at the start of a message shown in its own color.
    void SetPrettyOutput(bool enabled);
    // Debug-level lines (internal trace) are dropped unless enabled (VerboseLog / DeveloperMode).
    inline void SetDebugOutput(bool enabled) { debugOutput_ = enabled; }
    // Selecting text by clicking and dragging in the console window; off by default because
    // the game freezes while something is selected. Must be set before Create().
    inline void SetQuickEdit(bool enabled) { quickEdit_ = enabled; }
    // Prints a "==== Title ====" separator line (console and log file only).
    void Section(char const* title);
    inline uint32_t ErrorCount() const { return errors_.load(std::memory_order_relaxed); }
    inline uint32_t WarningCount() const { return warnings_.load(std::memory_order_relaxed); }
    // Same counts, only for lines printed by the calling thread (client and server load their
    // scripts at the same time, each on its own thread).
    static uint32_t ThreadErrorCount();
    static uint32_t ThreadWarningCount();
    double SecondsSinceStart() const;

protected:
    bool prettyOutput_{ false };
    bool debugOutput_{ true };
    bool quickEdit_{ false };
    std::atomic<uint32_t> errors_{ 0 };
    std::atomic<uint32_t> warnings_{ 0 };
    std::mutex printMutex_;
    uint64_t logSize_{ 0 };

    std::string lastMsg_;
    DebugMessageType lastType_{ DebugMessageType::Debug };
    uint32_t repeats_{ 0 };

    void EmitLocked(DebugMessageType type, char const* stamp, char const* msg, size_t tagLen);
    void FlushRepeatsLocked();
    void WriteLogLine(DebugMessageType type, char const* stamp, char const* msg);
    std::chrono::steady_clock::time_point startTime_{ std::chrono::steady_clock::now() };

    bool created_{ false };
    bool silence_{ false };
    bool inputEnabled_{ false };
    bool enabled_{ false };
    bool logToFile_{ false };
    LogCallbackProc* logCallback_{ nullptr };
    std::ofstream logFile_;
};

END_SE()
