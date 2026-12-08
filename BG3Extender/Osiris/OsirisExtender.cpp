#include "stdafx.h"
#include <Osiris/OsirisExtender.h>
#include <Extender/Shared/ExtensionHelpers.h>
#include <Extender/ScriptExtender.h>
#include <Extender/Server/ExtensionStateServer.h>
#include <iomanip>

namespace bg3se
{

OsirisExtender::OsirisExtender(ExtenderConfig & config)
    : config_(config), 
    injector_(wrappers_, customFunctions_),
    functionLibrary_(*this)
{}


OsirisExtender::~OsirisExtender()
{
    Shutdown();
}

void OsirisExtender::Initialize()
{
    if (initialized_) return;

    wrappers_.Initialize();

    wrappers_.RegisterDivFunctions.SetPreHook(&OsirisExtender::OnRegisterDIVFunctions, this);
    wrappers_.InitGame.SetPreHook(&OsirisExtender::OnInitGame, this);
    wrappers_.Error.SetPreHook(&OsirisExtender::OnError, this);
    wrappers_.Assert.SetPreHook(&OsirisExtender::OnAssert, this);
    wrappers_.Compile.SetWrapper(&OsirisExtender::CompileWrapper, this);
    wrappers_.Load.SetPostHook(&OsirisExtender::OnAfterOsirisLoad, this);
    wrappers_.Merge.SetWrapper(&OsirisExtender::MergeWrapper, this);
    wrappers_.Event.SetWrapper(&OsirisExtender::OnEvent, this);

    injector_.Initialize();
    functionLibrary_.Register();
    initialized_ = true;
}

void OsirisExtender::Shutdown()
{
    if (!initialized_) return;

    wrappers_.Shutdown();
    initialized_ = false;
}

void OsirisExtender::OnBaseModuleLoadedServer()
{
    customFunctions_.ClearDynamicEntries();
}

void OsirisExtender::HookNodeVMTs()
{
    if (wrappers_.ResolveNodeVMTs()) {
        nodeVmtWrappers_.reset();
        nodeVmtWrappers_ = std::make_unique<NodeVMTWrappers>(wrappers_.VMTs);
    }
}

void OsirisExtender::LogError(std::string_view msg)
{
    if (storyLoaded_) {
        std::string log = "[Osiris] {E} ";
        log += msg;
        wrappers_.AssertOriginal(false, log.c_str(), false);
    }
}

void OsirisExtender::LogWarning(std::string_view msg)
{
    if (storyLoaded_) {
        std::string log = "[Osiris] {W} ";
        log += msg;
        wrappers_.AssertOriginal(false, log.c_str(), false);
    }
}

void OsirisExtender::LogMessage(std::string_view msg)
{
    if (storyLoaded_) {
        std::string log = "[Osiris] ";
        log += msg;
        wrappers_.AssertOriginal(false, log.c_str(), false);
    }
}

void OsirisExtender::RestartLogging(std::wstring const & Type)
{
    DebugFlag NewFlags = (DebugFlag)((*wrappers_.Globals.DebugFlags & 0x0000ffff) | (config_.DebugFlags & 0xffff0000));

    if (logFilename_.empty() || logType_ != Type) {
        logFilename_ = gExtender->MakeLogFilePath(Type, L"log");
        logType_ = Type;

        if (!logFilename_.empty()) {
            DEBUG("ScriptExtender::RestartLogging: Starting %s debug logging.\r\n"
                "\tPath=%s", ToStdUTF8(Type).c_str(), ToStdUTF8(logFilename_).c_str());
        }
    }

    wrappers_.CloseLogFile.CallOriginal(dynamicGlobals_.OsirisObject);

    if (!logFilename_.empty()) {
        *wrappers_.Globals.DebugFlags = NewFlags;
        wrappers_.OpenLogFile.CallOriginal(dynamicGlobals_.OsirisObject, logFilename_.c_str(), std::iostream::app);
    }
}

void OsirisExtender::OnRegisterDIVFunctions(void * Osiris, DivFunctions * Functions)
{
    wrappers_.RegisterDIVFunctionsPreHook(Osiris, Functions);

    storyLoaded_ = false;
    dynamicGlobals_.OsirisObject = Osiris;

    if (config_.EnableLogging) {
        RestartLogging(L"Osiris Runtime");
    }
}

void OsirisExtender::OnInitGame(void * Osiris)
{
    DEBUG("OsirisExtender::OnInitGame()");
}

void OsirisExtender::OnError(char const * Message)
{
    ERR("Osiris Error: %s", Message);
}

void OsirisExtender::OnAssert(bool Successful, char const * Message, bool Unknown2)
{
    if (!Successful) {
        WARN("Osiris Assert: %s", Message);
    }
}

bool OsirisExtender::CompileWrapper(bool (* next)(void *, wchar_t const *, wchar_t const *), void * Osiris, wchar_t const * Path, wchar_t const * Mode)
{
    if (!config_.ExtendStory) {
        return next(Osiris, Path, Mode);
    }

    DEBUG("OsirisExtender::CompileWrapper: Starting compilation of '%s'", ToStdUTF8(Path).c_str());
    auto OriginalFlags = *wrappers_.Globals.DebugFlags;
    std::wstring storyPath;

    customFunctions_.PreProcessStory(Path);

    if (config_.LogCompile || config_.LogFailedCompile) {
        if (!config_.LogCompile) {
            *wrappers_.Globals.DebugFlags = (DebugFlag)(OriginalFlags & ~DebugFlag::DF_CompileTrace);
        }

        RestartLogging(L"Compile");

        if (config_.LogCompile) {
            storyPath = gExtender->MakeLogFilePath(L"Compile", L"div");
            CopyFileW(Path, storyPath.c_str(), TRUE);
        }
    }

    auto ret = next(Osiris, Path, Mode);

    if (ret) {
        DEBUG("ScriptExtender::CompileWrapper: Success.");
    } else {
        ERR("ScriptExtender::CompileWrapper: Compilation FAILED.");
    }

    if (config_.LogCompile || config_.LogFailedCompile) {
        *wrappers_.Globals.DebugFlags = OriginalFlags;
        wrappers_.CloseLogFile.CallOriginal(dynamicGlobals_.OsirisObject);

        if (ret) {
            if (config_.LogCompile) {
                DeleteFileW(storyPath.c_str());
            } else if (!logFilename_.empty()) {
                DeleteFileW(logFilename_.c_str());
            }
        }
    }

    return ret;
}

void OsirisExtender::OnAfterOsirisLoad(void * Osiris, void * Buf, int retval)
{
    std::lock_guard _(storyLoadLock_);

    storyLoaded_ = true; 
    INFO("Osiris story loaded: %d nodes", (*wrappers_.Globals.Nodes)->Db.Size);

    if (gExtender->GetServer().HasExtensionState()) {
        gExtender->GetServer().GetExtensionState().StoryLoaded();
    }
}

bool OsirisExtender::MergeWrapper(bool (*next)(void*, wchar_t*), void * Osiris, wchar_t * Src)
{
    DEBUG("ScriptExtender::MergeWrapper() - Started merge");

    auto cli = GetEoCClient();
    auto srv = GetEoCServer();

    if (gExtender->GetServer().HasExtensionState()) {
        gExtender->GetServer().GetExtensionState().StorySetMerging(true);
    }

    bool retval = next(Osiris, Src);

    if (gExtender->GetServer().HasExtensionState()) {
        gExtender->GetServer().GetExtensionState().StorySetMerging(false);
        gExtender->GetServer().GetExtensionState().StoryLoaded();
    }

    DEBUG("ScriptExtender::MergeWrapper() - Finished merge");
    return retval;
}

ReturnCode OsirisExtender::OnEvent(ReturnCode(*next)(void*, uint32_t, OsiArgumentDesc*), void* self, uint32_t functionId, OsiArgumentDesc* args)
{
    auto fun = (*wrappers_.Globals.Functions)->FindById(functionId);
    if (fun && osirisCallbacksAttachment_ != nullptr) {
        osirisCallbacksAttachment_->EventPreHook(*fun, args);
    }

    auto ret = next(self, functionId, args);

    if (fun && osirisCallbacksAttachment_ != nullptr) {
        osirisCallbacksAttachment_->EventPostHook(*fun, args);
    }

    return ret;
}

void OsirisExtender::InitRuntimeLogging()
{
    if (!config_.LogRuntime) return;

    auto path = gExtender->MakeLogFilePath(L"Extender Runtime", L"log");
    gCoreLibPlatformInterface.GlobalConsole->OpenLogFile(path);
    DEBUG("Extender runtime log written to '%s'", ToStdUTF8(path).c_str());
}

void OsirisExtender::BindCallbackManager(esv::lua::OsirisCallbackManager* mgr)
{
    osirisCallbacksAttachment_ = mgr;
    if (nodeVmtWrappers_) {
        nodeVmtWrappers_->OsirisCallbacksAttachment = mgr;
    }
}

}
