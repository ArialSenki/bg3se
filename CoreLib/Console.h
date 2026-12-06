#pragma once

#include <CoreLib/Base/Base.h>
#include <functional>
#include <fstream>
#include <chrono>

BEGIN_SE()

class Console
{
public:
    using LogCallbackProc = void (DebugMessageType type, char const* message);

    virtual ~Console();
    virtual void Create();
    void Destroy();
    void OpenLogFile(std::wstring const& path);
    void CloseLogFile();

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
    // Prints a "==== Title ====" separator line (console and log file only).
    void Section(char const* title);
    inline uint32_t ErrorCount() const { return errors_; }
    inline uint32_t WarningCount() const { return warnings_; }
    double SecondsSinceStart() const;

protected:
    bool prettyOutput_{ false };
    uint32_t errors_{ 0 };
    uint32_t warnings_{ 0 };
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
