#include <stdafx.h>

#include <DbgHelp.h>
#include <psapi.h>
#include <Extender/ScriptExtender.h>
#include <Extender/Client/ExtensionStateClient.h>
#include <Extender/Server/ExtensionStateServer.h>
#include <Extender/Shared/ExtensionState.h>
#include <Extender/Shared/API.h>
#include <Extender/Version.h>
#include <Osiris/Shared/NodeHooks.h>
#include <resource.h>

#include <vector>
#include <mutex>
#include <string>
#include <iostream>
#include <fstream>
#include <iomanip>

#undef DEBUG_CRASH_REPORTER
#define ALLOW_DEBUG_CRASH_REPORTING

#if defined(DEBUG_CRASH_REPORTER)
#define CRASHDBG(...) INFO(__VA_ARGS__)
#else
#define CRASHDBG(...)
#endif

BEGIN_SE()

extern char const* BuildDate;

std::atomic<uint32_t> gDisableCrashReportingCount{ 0 };

std::unordered_set<void const *> gRegisteredTrampolines;

struct ExcludedSymbol
{
    void * Ptr;
    std::size_t Size;
};

// Symbols that will be excluded from being reported.
// Wrapper frames are included in the stack trace for any server/client worker thread crash,
// so we have to filter them to make sure that we don't receive a report for every (unrelated) game crash.
static const ExcludedSymbol ExcludedSymbols[] = {
    {&bg3se::NodeVMTWrapper::s_WrappedInsertTuple, 0x180},
    {&bg3se::NodeVMTWrapper::s_WrappedDeleteTuple, 0x180},
    {&bg3se::NodeVMTWrapper::s_WrappedCallQuery, 0x180},
    {&bg3se::CustomFunctionInjector::StaticCallWrapper, 0x120},
    {&bg3se::CustomFunctionInjector::StaticQueryWrapper, 0x120},
    {&bg3se::OsirisWrappers::CallWrapper, 0x120},
    {&bg3se::OsirisWrappers::QueryWrapper, 0x120},
    {&bg3se::OsirisWrappers::ErrorWrapper, 0x120},
    {&bg3se::OsirisWrappers::AssertWrapper, 0x120},
};

class BacktraceDumper
{
public:
    // Show at most 12 lines to keep the crash message box readable
#if !defined(DEBUG_CRASH_REPORTER)
    static constexpr unsigned MaxBacktraceLines = 12;
    static constexpr unsigned MaxLuaDisplayBacktraceLines = 12;
#else
    static constexpr unsigned MaxBacktraceLines = 32;
    static constexpr unsigned MaxLuaDisplayBacktraceLines = 32;
#endif
    static constexpr unsigned MaxLuaFullBacktraceLines = 200;

    void* Backtrace[32]{ nullptr };
    WORD BacktraceSize{ 0 };
    DWORD CrashThreadId{ 0 };

    void Initialize()
    {
        MODULEINFO moduleInfo;
        auto hEoCApp = gExtender->GetLibraryManager().GetAppHandle();
        if (hEoCApp != NULL) {
            if (GetModuleInformation(GetCurrentProcess(), hEoCApp, &moduleInfo, sizeof(moduleInfo))) {
                eocAppStart_ = (uint8_t*)moduleInfo.lpBaseOfDll;
            }
        }

        moduleHandles_.reserve(0x100);
        modules_.reserve(0x100);
    }

    void __forceinline SnapshotThread()
    {
        CrashThreadId = GetCurrentThreadId();
        BacktraceSize = CaptureStackBackTrace(2, (DWORD)std::size(Backtrace), Backtrace, NULL);
    }

    bool TryGetFunctionName(std::stringstream& ss, uint8_t* bt, bool isFirst)
    {
        char moduleName[0x100];

        bool found{ false };
        for (auto i = 0; i < modules_.size(); i++) {
            auto const& mod = modules_[i];
            if (bt >= mod.lpBaseOfDll && bt <= (uint8_t*)mod.lpBaseOfDll + mod.SizeOfImage) {
                DWORD length = GetModuleBaseNameA(GetCurrentProcess(), moduleHandles_[i], moduleName, sizeof(moduleName) - 1);
                if (length) {
                    moduleName[length] = 0;

                    // Remove ntdll/kernelbase error handler frames from the top of the stack
                    if (isFirst && (_stricmp(moduleName, "ntdll.dll") == 0 || _stricmp(moduleName, "kernelbase.dll") == 0)) {
                        return false;
                    }

                    auto base = (mod.lpBaseOfDll == eocAppStart_) ? 0x140000000 : 0x180000000;
                    auto relativeAddr = (uint8_t*)bt - (uint8_t*)mod.lpBaseOfDll + base;
                    ss << moduleName << "!0x" << std::hex << (uint64_t)relativeAddr;
                    found = true;
                    break;
                }
            }
        }

        if (!found) {
            ss << "Unknown!0x" << std::hex << std::setfill('0') << std::setw(16) << (uint64_t)bt;
        }

        ss << std::endl;
        return true;
    }

    std::string DumpBacktrace()
    {
        DWORD cbNeeded{ 0 };
        EnumProcessModules(GetCurrentProcess(), NULL, 0, &cbNeeded);

        moduleHandles_.resize(cbNeeded / sizeof(HMODULE));
        EnumProcessModules(GetCurrentProcess(), moduleHandles_.data(), (DWORD)moduleHandles_.size() * sizeof(HMODULE), &cbNeeded);

        modules_.resize(moduleHandles_.size());
        for (std::size_t i = 0; i < modules_.size(); i++) {
            GetModuleInformation(GetCurrentProcess(), moduleHandles_[i], modules_.data() + i, sizeof(MODULEINFO));
        }

        std::stringstream backtrace;

        unsigned lines{ 0 };
        for (auto i = 0; i < BacktraceSize; i++) {
            auto bt = Backtrace[i];
            if (TryGetFunctionName(backtrace, (uint8_t*)bt, backtrace.str().empty())) {
                if (lines++ >= MaxBacktraceLines) {
                    backtrace << "(...)" << std::endl;
                    break;
                }
            }
        }

        CRASHDBG("Backtrace:\r\n%s\r\n", backtrace.str().c_str());
        return backtrace.str();
    }

    std::pair<std::string, std::string> DumpLuaBacktrace(ExtensionStateBase& state)
    {
        auto lua = state.GetLua();
        if (!lua || !lua->GetState()) {
            return { std::string(), std::string() };
        }

        auto L = lua->GetState();

        lua_Debug ar;
        std::stringstream bt;
        std::string fullTrace;
        std::string displayTrace;

        unsigned lines{ 0 };
        for (int i = 0;; i++) {
            memset(&ar, 0, sizeof(ar));
            if (lua_getstack(L, i, &ar) == 0) {
                break;
            }

            std::string frame;
            lua_getinfo(L, "fnuSl", &ar);

            if (ar.source) {
                if (ar.source[0] == '=') {
                    bt << "[C++ code]";
                } else {
                    bt << ar.source;
                }
            } else {
                bt << "(unknown)";
            }

            if (ar.currentline > 0) {
                bt << ":" << std::to_string(ar.currentline);
            }

            if (ar.name) {
                bt << " " << ar.name;
            }

            bt << std::endl;

            if (lines++ == MaxLuaDisplayBacktraceLines) {
                displayTrace = bt.str();
                displayTrace += "(...)\r\n";
            }

            if (lines++ == MaxLuaDisplayBacktraceLines) {
                bt << "(...)" << std::endl;
                fullTrace = bt.str();
                break;
            }
        }

        if (displayTrace.empty()) {
            displayTrace = bt.str();
        }

        if (fullTrace.empty()) {
            fullTrace = bt.str();
        }

        CRASHDBG("Lua Backtrace:\r\n%s\r\n", fullTrace.c_str());
        return { fullTrace, displayTrace };
    }

    std::pair<std::string, std::string> DumpLuaBacktrace()
    {
        if (gExtender->GetServer().HasExtensionState() && gExtender->GetServer().GetExtensionState().GetOwningThread() == CrashThreadId) {
            return DumpLuaBacktrace(gExtender->GetServer().GetExtensionState());
        }

        if (gExtender->GetClient().HasExtensionState() && gExtender->GetClient().GetExtensionState().GetOwningThread() == CrashThreadId) {
            return DumpLuaBacktrace(gExtender->GetClient().GetExtensionState());
        }

        return { std::string(), std::string() };
    }

    std::string DumpModuleList()
    {
        auto modManager = GetStaticSymbols().GetModManagerClient();
        if (!modManager) {
            return {};
        }

        std::string mods;
        for (auto const& mod : modManager->LoadOrderedModules) {
            mods += mod.Info.ModuleUUIDString.GetStringView();
            mods += "\t";
            mods += mod.Info.Name;
            mods += "\t";
            mods += std::to_string(mod.Info.ModVersion.Major()) + "."
                + std::to_string(mod.Info.ModVersion.Minor()) + "."
                + std::to_string(mod.Info.ModVersion.Revision()) + "."
                + std::to_string(mod.Info.ModVersion.Build());
            mods += "\r\n";
        }

        return mods;
    }

private:
    std::vector<HMODULE> moduleHandles_;
    std::vector<MODULEINFO> modules_;
    uint8_t* eocAppStart_{ nullptr };
};

// Writes a minidump and a text report next to the extender's log after a crash in the extender.
// Nothing is uploaded anywhere; the player is told where the files are.
class CrashReporter
{
public:
    struct CrashReporterThreadParams
    {
        _EXCEPTION_POINTERS * ExceptionInfo;
        DWORD ThreadId;
    };

    static bool Initialized;
    static LPTOP_LEVEL_EXCEPTION_FILTER PrevExceptionFilter;
    static std::terminate_handler PrevTerminateHandler;
    static BacktraceDumper Dumper;
    static std::wstring MiniDumpPath;
    static std::string Backtrace;
    static std::string LuaFullBacktrace;
    static std::string LuaDisplayBacktrace;
    static std::string ModuleList;
    static std::string ErrorLog;
    // The client and server threads log warnings and errors at the same time
    static std::mutex ErrorLogLock;

    static void OnLogMessage(DebugMessageType type, char const* msg)
    {
        if (!Initialized) return;
        if (type != DebugMessageType::Warning && type != DebugMessageType::Error) return;
        std::lock_guard lock(ErrorLogLock);
        if (ErrorLog.size() > 0x10000) return;

        ErrorLog += msg;
        ErrorLog += "\r\n";
    }

    static void Initialize()
    {
        if (Initialized) return;

        if (MiniDumpPath.empty()) {
            MiniDumpPath = MakeMiniDumpPath();
            INFO("Crash dumps are written to '%s'", ToStdUTF8(MiniDumpPath).c_str());
        }

        gRegisteredTrampolines.insert(ResolveRealFunctionAddress(&CrashReporter::IsExtensionRelatedCrash));
        gRegisteredTrampolines.insert(ResolveRealFunctionAddress(&CrashReporter::OnUnhandledException));
        PrevExceptionFilter = SetUnhandledExceptionFilter(&OnUnhandledException);
        PrevTerminateHandler = std::set_terminate(&OnTerminate);

        if (gCoreLibPlatformInterface.GlobalConsole) {
            gCoreLibPlatformInterface.GlobalConsole->SetLogCallback(&OnLogMessage);
        }

        ErrorLog.reserve(0x10000);
        Dumper.Initialize();
        Initialized = true;
        CRASHDBG("Enabled crash reporting");
    }

    static void Shutdown()
    {
        if (!Initialized) return;

        if (gCoreLibPlatformInterface.GlobalConsole) {
            gCoreLibPlatformInterface.GlobalConsole->SetLogCallback(nullptr);
        }

        SetUnhandledExceptionFilter(PrevExceptionFilter);
        std::set_terminate(PrevTerminateHandler);
        PrevExceptionFilter = nullptr;
        PrevTerminateHandler = nullptr;
        Initialized = false;
        CRASHDBG("Disabled crash reporting");
    }

    // %LOCALAPPDATA%\BG3ScriptExtender\LastCrash.dmp, next to Extender.log; %TEMP% if that isn't available.
    // Each crash replaces the previous dump, so they don't pile up.
    static std::wstring MakeMiniDumpPath()
    {
        wchar_t localAppData[MAX_PATH];
        auto len = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            std::wstring dir = std::wstring(localAppData) + L"\\BG3ScriptExtender";
            CreateDirectoryW(dir.c_str(), NULL);
            return dir + L"\\LastCrash.dmp";
        }

        std::wstring tempPath;
        DWORD tempPathLen = GetTempPathW(0, NULL);
        tempPath.resize(tempPathLen);
        GetTempPathW(tempPathLen, tempPath.data());
        tempPath.resize(tempPathLen - 1);
        return tempPath + L"BG3SE-LastCrash.dmp";
    }

    static BOOL WINAPI MinidumpFilter(PVOID CallbackParam, PMINIDUMP_CALLBACK_INPUT CallbackInput,
        PMINIDUMP_CALLBACK_OUTPUT CallbackOutput)
    {
        switch (CallbackInput->CallbackType) {
        case IncludeModuleCallback:
        case ThreadCallback:
        case ThreadExCallback:
            return TRUE;

        case IncludeThreadCallback:
            // We don't want to include information about the minidump writing
            // thread, as that's not of interest to the caller
            if (CallbackInput->IncludeThread.ThreadId == GetCurrentThreadId()) {
                return FALSE;
            } else {
                return TRUE;
            }

        case ModuleCallback:
            if (!(CallbackOutput->ModuleWriteFlags & ModuleReferencedByMemory)) {
                CallbackOutput->ModuleWriteFlags &= ~ModuleWriteModule;
            }

            return TRUE;

        case MemoryCallback:
        case CancelCallback:
        default:
            return FALSE;
        }
    }

    static bool CreateMiniDump(CrashReporterThreadParams * params, std::wstring const & dumpPath)
    {
        HANDLE dumpFile = CreateFileW(dumpPath.c_str(), GENERIC_WRITE, FILE_SHARE_WRITE, NULL, CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL, NULL);
        if (dumpFile == INVALID_HANDLE_VALUE) return false;

        _MINIDUMP_EXCEPTION_INFORMATION dumpExcInfo;
        dumpExcInfo.ThreadId = params->ThreadId;
        dumpExcInfo.ExceptionPointers = params->ExceptionInfo;
        dumpExcInfo.ClientPointers = FALSE;

        PMINIDUMP_EXCEPTION_INFORMATION pExcInfo{ nullptr };
        if (params->ExceptionInfo != nullptr) {
            pExcInfo = &dumpExcInfo;
        }

        // Set up the callback to be called by the minidump writer.  This allows us to
        // filter out information that we may not care about.
        MINIDUMP_CALLBACK_INFORMATION callback = { 0 };
        callback.CallbackParam = nullptr;
        callback.CallbackRoutine = MinidumpFilter;

        auto flags = (MINIDUMP_TYPE)(MiniDumpWithIndirectlyReferencedMemory
            | MiniDumpScanMemory);
        bool written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(),
            dumpFile, flags, pExcInfo, NULL, NULL);
        CloseHandle(dumpFile);
        return written;
    }

    // Inspects the current stack to check whether the extension DLL
    // is present in any of the frames. If it is, the crash may be extension related.
    // If no extension frames are present, we skip error reporting.
    // noinline needed to ensure that the error handler stack is always 2 levels deep
    static __declspec(noinline) bool IsExtensionRelatedCrash(_EXCEPTION_POINTERS* exceptionInfo)
    {
        if (exceptionInfo != nullptr
            && exceptionInfo->ExceptionRecord->ExceptionCode == 0xC00000FD
            && !gExtender->GetConfig().ForceCrashReporting) {
            // Osiris is riddled with various stack overflow issues, skip reporting those
            return false;
        }

        CRASHDBG("IsExtensionRelatedCrash() - checking frames");
        if (gDisableCrashReportingCount > 0 && !gExtender->GetConfig().ForceCrashReporting) {
            CRASHDBG("gDisableCrashReportingCount > 0 --> false");
            return false;
        }

        void * moduleStart, * moduleEnd;
        MODULEINFO moduleInfo;
        if (!GetModuleInformation(GetCurrentProcess(), gCoreLibPlatformInterface.ThisModule, &moduleInfo, sizeof(moduleInfo))) {
            CRASHDBG("No module info found for extender --> false");
            return false;
        }

        moduleStart = moduleInfo.lpBaseOfDll;
        moduleEnd = (uint8_t *)moduleStart + moduleInfo.SizeOfImage;

        Dumper.SnapshotThread();

        // We need to collect backtrace even if ForceCrashReporting is set
        if (gExtender->GetConfig().ForceCrashReporting) {
            CRASHDBG("ForceCrashReporting --> true");
            return true;
        }

        for (auto i = 0; i < Dumper.BacktraceSize; i++) {
            if (Dumper.Backtrace[i] >= moduleStart && Dumper.Backtrace[i] < moduleEnd) {
                bool excluded = false;

                // Only exclude crashes where the IP itself is not in a trampoline
                if (i > 0) {
                    // Exclude trampolines from crash reporting to make sure that we don't send reports for
                    // BG3 code thats below a trampoline
                    for (auto const & sym : ExcludedSymbols) {
                        if (Dumper.Backtrace[i] >= sym.Ptr && Dumper.Backtrace[i] < (uint8_t *)sym.Ptr + sym.Size) {
                            excluded = true;
                            CRASHDBG("Exclude %p: Whitelisted region (%p .. %p)", Dumper.Backtrace[i], sym.Ptr, (uint8_t*)sym.Ptr + sym.Size);
                            break;
                        }
                    }

                    for (auto const& trampoline : gRegisteredTrampolines) {
                        if (Dumper.Backtrace[i] >= trampoline && Dumper.Backtrace[i] < (uint8_t*)trampoline + 0x120) {
                            excluded = true;
                            CRASHDBG("Exclude %p: Whitelisted trampoline (%p .. %p)", Dumper.Backtrace[i], trampoline, (uint8_t*)trampoline + 0x120);
                            break;
                        }
                    }
                }

                if (!excluded) {
                    CRASHDBG("Frame %p in extender --> true", Dumper.Backtrace[i]);
                    return true;
                }
            } else {
                CRASHDBG("Exclude %p: Not in extender module", Dumper.Backtrace[i]);
            }
        }

        CRASHDBG("No eligible frames found --> false");
        return false;
    }

    static void TryDumpLuaBacktraceInternal()
    {
        auto traces = Dumper.DumpLuaBacktrace();
        LuaDisplayBacktrace = traces.second;
        LuaFullBacktrace = traces.first;
    }

    static bool TryDumpLuaBacktrace()
    {
        __try {
            TryDumpLuaBacktraceInternal();
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    static void TryDumpModuleListInternal()
    {
        ModuleList = Dumper.DumpModuleList();
    }

    static bool TryDumpModuleList()
    {
        __try {
            TryDumpModuleListInternal();
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ModuleList.clear();
            return false;
        }
    }

    // Text report next to the dump: versions, native and Lua backtrace, load order and the
    // warnings/errors logged before the crash.
    static std::wstring CreateReportFile(std::wstring const& dumpPath, bool dumpWritten)
    {
        std::string report = "Script Extender crash report\r\n"
            "Unofficial Fork of Norbyte's SE. Report it at https://github.com/ArialSenki/bg3se/issues, not to Norbyte.\r\n\r\n";
        report += "Extender version: " RES_DLL_VERSION_STRING " (" SE_BUILD_CHANNEL "), built on ";
        report += BuildDate;
        report += "\r\n";

        auto const& ver = gExtender->GetGameVersion();
        report += "Game version: " + std::to_string(ver.Major) + "."
            + std::to_string(ver.Minor) + "."
            + std::to_string(ver.Revision) + "."
            + std::to_string(ver.Build) + "\r\n";

        auto startTime = gExtender->GetStartTime();
        if (startTime) {
            report += "Session length: " + std::to_string((GetTickCount64() - startTime) / 1000) + " s\r\n";
        }

        report += "Minidump: ";
        report += dumpWritten ? ToStdUTF8(dumpPath) : "(could not be written)";
        report += "\r\n\r\nBacktrace:\r\n";
        report += Backtrace;

        if (!LuaFullBacktrace.empty()) {
            report += "\r\nLua backtrace:\r\n";
            report += LuaFullBacktrace;
        }

        if (!ModuleList.empty()) {
            report += "\r\nLoaded mods:\r\n";
            report += ModuleList;
        }

        {
            // try_lock: the crashing thread may be the one holding it
            std::unique_lock lock(ErrorLogLock, std::try_to_lock);
            if (lock.owns_lock() && !ErrorLog.empty()) {
                report += "\r\nWarnings and errors before the crash:\r\n";
                report += ErrorLog;
            }
        }

        auto reportPath = dumpPath;
        auto ext = reportPath.find_last_of(L'.');
        if (ext != std::wstring::npos) {
            reportPath.resize(ext);
        }
        reportPath += L".txt";

        std::ofstream f(reportPath.c_str(), std::ios::out | std::ios::binary);
        if (!f.good()) {
            return {};
        }

        f.write(report.data(), report.size());
        return reportPath;
    }

    static inline std::atomic<DWORD> ReportOwner{ 0 };
    static inline std::atomic<DWORD> ReporterThreadId{ 0 };

    static inline std::atomic<bool> ShowingCrashDialog{ false };
    static constexpr DWORD ReportTimeoutMs = 120000;
    static constexpr DWORD DialogGraceMs = 600000;

    static void ShowCrashMessage(std::wstring const& dumpPath, bool dumpWritten, std::wstring const& reportPath)
    {
        std::wstring msg = L"Baldur's Gate 3 crashed in the Script Extender (Unofficial Fork).\r\n"
            L"Report it at github.com/ArialSenki/bg3se/issues, not to Norbyte.\r\n\r\n";
        if (!reportPath.empty()) {
            msg += L"Report: " + reportPath + L"\r\n";
        }
        if (dumpWritten) {
            msg += L"Minidump: " + dumpPath + L"\r\n";
        }

        msg += L"\r\nBacktrace:\r\n" + FromUTF8(Backtrace);
        if (!LuaDisplayBacktrace.empty()) {
            msg += L"\r\nLua backtrace:\r\n" + FromUTF8(LuaDisplayBacktrace);
        }

        // In exclusive fullscreen the box can stay hidden behind the game, which then looks frozen
        EnumWindows([](HWND hwnd, LPARAM) -> BOOL {
            DWORD pid{ 0 };
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid == GetCurrentProcessId() && IsWindowVisible(hwnd)) {
                ShowWindowAsync(hwnd, 6 /* SW_MINIMIZE (not declared in this build) */);
            }
            return TRUE;
        }, 0);

        ShowingCrashDialog.store(true);
        MessageBoxW(NULL, msg.c_str(), L"Script Extender crash", MB_OK | MB_ICONERROR | MB_SYSTEMMODAL | MB_SETFOREGROUND | MB_TOPMOST);
    }

    static DWORD WINAPI CrashReporterThread(LPVOID userData)
    {
        ReporterThreadId = GetCurrentThreadId();
        auto params = (CrashReporterThreadParams *)userData;
        gCoreLibPlatformInterface.GlobalConsole->FlushRepeats();
        auto dumpPath = MiniDumpPath.empty() ? MakeMiniDumpPath() : MiniDumpPath;
        bool dumpWritten = CreateMiniDump(params, dumpPath);

        Backtrace = Dumper.DumpBacktrace();
        TryDumpLuaBacktrace();
        TryDumpModuleList();

        auto reportPath = CreateReportFile(dumpPath, dumpWritten);
        ShowCrashMessage(dumpPath, dumpWritten, reportPath);

        // Not ExitProcess: DLL detach would run shutdown code with locks still held by the
        // faulting thread and could hang the game after the box is closed.
        TerminateProcess(GetCurrentProcess(), 1);
        return 0;
    }

    // Set by the first crash before its snapshot is taken, so a second crash on another thread
    // can't overwrite the first one's backtrace and Lua thread while the report is written.
    // Returns true when this thread must not go on with its own report.
    static bool EnterReport()
    {
        auto const tid = GetCurrentThreadId();
        for (;;) {
            DWORD owner{ 0 };
            if (ReportOwner.compare_exchange_strong(owner, tid)) {
                return false;
            }

            if (tid == ReporterThreadId.load()) {
                TerminateProcess(GetCurrentProcess(), 1);
                return true;
            }

            if (tid == owner) {
                return true;
            }

            // The first filter may decline the exception and release the snapshot.
            // Avoid locks or allocations in the exception handler.
            Sleep(1);
        }
    }

    static void LaunchCrashReporterThread(_EXCEPTION_POINTERS * exceptionInfo)
    {
        CrashReporterThreadParams params;
        params.ExceptionInfo = exceptionInfo;
        params.ThreadId = GetCurrentThreadId();

        // Run crash reporter in a separate thread to ensure that
        // we succeed if the stack is corrupted
        auto reporter = CreateThread(NULL, 0, &CrashReporterThread, &params, 0, nullptr);
        if (reporter != NULL) {
            // Keep params and the exception record alive until the reporter exits.
            // Never unwind the exception stack while the reporter can still use it.
            // A completed report may be waiting for the user to dismiss its dialog.
            if (WaitForSingleObject(reporter, ReportTimeoutMs) == WAIT_TIMEOUT
                && ShowingCrashDialog.load()) {
                WaitForSingleObject(reporter, DialogGraceMs);
            }
            CloseHandle(reporter);
        }

        // Thread creation failed or the reporter exited without ending the process.
        TerminateProcess(GetCurrentProcess(), 1);
        // Keep the exception record alive even if termination fails.
        __fastfail(FAST_FAIL_FATAL_APP_EXIT);
    }

    static bool ShouldReportCrashes()
    {
        return !gExtender->GetExternalAPI().WasActivated();
    }

    static LONG OnUnhandledException(_EXCEPTION_POINTERS * exceptionInfo)
    {
        if (EnterReport()) {
            return EXCEPTION_CONTINUE_SEARCH;
        }

        if (ShouldReportCrashes() && IsExtensionRelatedCrash(exceptionInfo)) {
            LaunchCrashReporterThread(exceptionInfo);
            return EXCEPTION_EXECUTE_HANDLER;
        } else if (PrevExceptionFilter != nullptr) {
#if defined(DEBUG_CRASH_REPORTER)
            MessageBoxW(NULL, L"OnUnhandledException: Nothing to report - PrevExceptionFilter", L"", MB_OK | MB_APPLMODAL);
#endif
            ReportOwner = 0;
            return PrevExceptionFilter(exceptionInfo);
        } else {
#if defined(DEBUG_CRASH_REPORTER)
            MessageBoxW(NULL, L"OnUnhandledException: Nothing to report", L"", MB_OK | MB_APPLMODAL);
#endif
            ReportOwner = 0;
            return EXCEPTION_CONTINUE_SEARCH;
        }
    }

    static void OnTerminate()
    {
        if (EnterReport()) {
            return;
        }

        if (IsExtensionRelatedCrash(nullptr)) {
            LaunchCrashReporterThread(nullptr);
        } else {
#if defined(DEBUG_CRASH_REPORTER)
            MessageBoxW(NULL, L"OnTerminate: Nothing to report", L"", MB_OK | MB_APPLMODAL);
#endif
            ReportOwner = 0;
            if (PrevTerminateHandler) {
                PrevTerminateHandler();
            }
        }
    }
};

bool CrashReporter::Initialized{ false };
LPTOP_LEVEL_EXCEPTION_FILTER CrashReporter::PrevExceptionFilter{ nullptr };
std::terminate_handler CrashReporter::PrevTerminateHandler{ nullptr };
BacktraceDumper CrashReporter::Dumper;
std::wstring CrashReporter::MiniDumpPath;
std::string CrashReporter::Backtrace;
std::string CrashReporter::LuaFullBacktrace;
std::string CrashReporter::LuaDisplayBacktrace;
std::string CrashReporter::ModuleList;
std::string CrashReporter::ErrorLog;
std::mutex CrashReporter::ErrorLogLock;

void InitCrashReporting()
{
    CrashReporter::Initialize();
}

void ShutdownCrashReporting()
{
    CrashReporter::Shutdown();
}

LONG HandleGuardedException(DWORD code, EXCEPTION_POINTERS* info)
{
    if (CrashReporter::Initialized || code == 0xE06D7363L /* STATUS_CPP_EH_EXCEPTION */) {
#if defined(DEBUG_CRASH_REPORTER) || defined(ALLOW_DEBUG_CRASH_REPORTING) || !defined(_DEBUG)
        return CrashReporter::OnUnhandledException(info);
#else
        DebugBreak();
        return EXCEPTION_CONTINUE_SEARCH;
#endif
    } else {
        return EXCEPTION_CONTINUE_SEARCH;
    }
}

END_SE()
