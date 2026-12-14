#include <stdafx.h>
#include <Extender/ScriptExtender.h>
#include <Extender/Shared/ExtensionState.h>
#include <Extender/Shared/API.h>
#include <Extender/Version.h>
#include <fstream>
#include <CoreLib/JsonLibs.h>

namespace bg3se
{
    std::unordered_set<std::string_view> ExtensionStateBase::sAllFeatureFlags = {
        "Osiris",
        "Lua",
        "Preprocessor"
    };

    char const* sContextNames[] = {
        "Uninitialized",
        "Game",
        "Load"
    };

    static_assert(std::size(sContextNames) == (unsigned)ExtensionStateContext::Max + 1);

    char const* ContextToString(ExtensionStateContext ctx)
    {
        return sContextNames[(unsigned)ctx];
    }

    ExtensionStateBase& ExtensionStateBase::FromLua(lua_State* L)
    {
        return lua::State::FromLua(L)->GetExtensionState();
    }

    ExtensionStateBase::ExtensionStateBase(ContextType context)
        : contextType_(context),
        entityHelpers_(context == ContextType::Server ? (ecs::EntitySystemHelpersBase&)gExtender->GetServer().GetEntityHelpers() : gExtender->GetClient().GetEntityHelpers()),
        userVariables_(context, entityHelpers_),
        modVariables_(context)
    {}

    ExtensionStateBase::~ExtensionStateBase()
    {}

    void ExtensionStateBase::Reset()
    {
        time_t tm;
        OsiRng.seed(time(&tm));
    }

    void ExtensionStateBase::LoadConfigs()
    {
        auto modManager = GetModManager();
        if (modManager == nullptr) {
            OsiErrorS("Mod manager not available");
            return;
        }

        unsigned numConfigs{ 0 };
        // One row per Script Extender mod; printed as a single table below
        std::vector<std::tuple<STDString, int32_t, std::string>> modRows;
        for (auto const& mod : modManager->LoadOrderedModules) {
            auto dir = mod.Info.Directory;
            auto configFile = "Mods/" + dir + "/ScriptExtender/Config.json";
            auto reader = GetStaticSymbols().MakeFileReader(configFile, PathRootType::Data);

            if (reader.IsLoaded()) {
                ExtensionModConfig config;
                if (LoadConfig(mod, reader.ToString(), config)) {
                    std::stringstream featureFlags;
                    for (auto const & flag : config.FeatureFlags) {
                        featureFlags << flag << " ";
                    }

                    modRows.push_back({ mod.Info.Name, (int32_t)config.MinimumVersion, featureFlags.str() });

                    if (config.MinimumVersion == 0) {
                        OsiError("Module '" << mod.Info.Name << ":");
                        OsiError("Specifying RequiredVersion in ScriptExtender/Config.json is mandatory.");
                        continue;
                    }

                    if (config.ModTable.empty()) {
                        OsiError("Module '" << mod.Info.Name << ":");
                        OsiError("Module must specify a ModTable in ScriptExtender/Config.json.");
                        continue;
                    }

                    if (config.MinimumVersion > CurrentVersion) {
                        OsiError("Module '" << mod.Info.Name << " is targeting version v" << config.MinimumVersion << " that's more recent than the current version!");
                    }

                    if (config.MinimumVersion != 0 && config.MinimumVersion > MergedConfig.MinimumVersion) {
                        MergedConfig.MinimumVersion = config.MinimumVersion;
                        HighestVersionMod = &mod;
                    }

                    for (auto const & flag : config.FeatureFlags) {
                        MergedConfig.FeatureFlags.insert(flag);
                    }

                    numConfigs++;

                    modConfigs_.insert(std::make_pair(mod.Info.ModuleUUIDString.GetString(), config));
                }
            }
        }

        // The list is the same in every load context; print it only when it changes
        // (client and server load on their own threads)
        static std::mutex lastModListLock;
        static std::string lastModListKey;
        std::string modListKey;
        for (auto const& row : modRows) {
            modListKey += std::get<0>(row).c_str();
            modListKey += '|';
        }

        bool listChanged;
        {
            std::lock_guard<std::mutex> lock(lastModListLock);
            listChanged = (modListKey != lastModListKey);
            if (listChanged) {
                lastModListKey = modListKey;
            }
        }

        if (listChanged) {
            auto console = gCoreLibPlatformInterface.GlobalConsole;
            char title[64];
            sprintf_s(title, "Script Extender mods (%d)", (int)modRows.size());
            console->Section(title);
            INFO("  %-48s %-5s %s", "Mod", "SE", "Features");
            for (auto const& row : modRows) {
                INFO("  %-48s v%-4d %s", std::get<0>(row).c_str(), std::get<1>(row), std::get<2>(row).c_str());
            }
        } else if (!modRows.empty()) {
            INFO("Same %d Script Extender mods as before", (int)modRows.size());
        }

        if (numConfigs > 0) {
            std::stringstream featureFlags;
            for (auto const & flag : MergedConfig.FeatureFlags) {
                featureFlags << flag << " ";
            }

            DEBUG("Merged config: SE v%d; flags: %s",
                MergedConfig.MinimumVersion, featureFlags.str().c_str());
        }

        if (CurrentVersion < MergedConfig.MinimumVersion && HighestVersionMod != nullptr) {
            std::stringstream msg;
            msg << "Module \"" << HighestVersionMod->Info.Name << "\" requires extension version "
                << MergedConfig.MinimumVersion << "; current version is v" << CurrentVersion;
            gExtender->GetLibraryManager().ShowStartupError(msg.str().c_str(), false, true);
        }
    }

    using namespace rapidjson;

    bool LoadModConfig(Module const& mod, Document& json, ExtensionModConfig& config);

    bool ExtensionStateBase::LoadConfig(Module const & mod, STDString const & configText, ExtensionModConfig & config)
    {
        // Some editors save a UTF-8 BOM, which the parser doesn't accept
        auto text = configText.c_str();
        if (configText.starts_with("\xEF\xBB\xBF")) text += 3;

        Document root;
        if (root.Parse(text).HasParseError() || !root.IsObject()) {
            OsiError("Unable to parse configuration for mod '" << mod.Info.Name << "'");
            return false;
        }

        return LoadModConfig(mod, root, config);
    }

    std::optional<int32_t> GetConfigInt(Value const& node, std::string_view const& key)
    {
        auto v = node.FindMember(key.data());
        if (v != node.MemberEnd()) {
            if (v->value.IsInt()) {
                return v->value.GetInt();
            } else {
                OsiError("Config option '" << key << "' should be an integer.");
            }
        }

        return {};
    }

    std::optional<STDString> GetConfigString(Value const& node, std::string_view const& key)
    {
        auto v = node.FindMember(key.data());
        if (v != node.MemberEnd()) {
            if (v->value.IsString()) {
                return v->value.GetString();
            } else {
                OsiError("Config option '" << key << "' should be a string.");
            }
        }

        return {};
    }

    bool LoadModConfig(Module const & mod, Document& json, ExtensionModConfig & config)
    {
        auto version = GetConfigInt(json, "RequiredVersion");
        if (version) {
            config.MinimumVersion = (uint32_t)*version;
        }

        auto modTable = GetConfigString(json, "ModTable");
        if (modTable) {
            config.ModTable = *modTable;
        }

        auto featureFlags = json.FindMember("FeatureFlags");
        if (featureFlags != json.MemberEnd() && featureFlags->value.IsArray()) {
            for (auto const & flag : featureFlags->value.GetArray()) {
                if (flag.IsString()) {
                    auto flagStr = flag.GetString();
                    if (ExtensionStateBase::sAllFeatureFlags.find(flagStr) != ExtensionStateBase::sAllFeatureFlags.end()) {
                        config.FeatureFlags.insert(STDString(flagStr));
                    } else {
                        ERR("Feature flag '%s' not supported!", flagStr);
                    }
                } else {
                    ERR("Garbage found in FeatureFlags array");
                }
            }
        }

        return true;
    }

    bool ExtensionStateBase::HasFeatureFlag(char const * flag) const
    {
        return MergedConfig.FeatureFlags.find(flag) != MergedConfig.FeatureFlags.end();
    }

    void ExtensionStateBase::OnGameSessionLoading()
    {
        modVariables_.OnSessionLoading();

        LuaVirtualPin lua(*this);
        if (lua) {
            lua->OnGameSessionLoading();
        }
    }

    void ExtensionStateBase::OnGameSessionLoaded()
    {
        LuaVirtualPin lua(*this);
        if (lua) {
            lua->OnGameSessionLoaded();
        }
    }

    void ExtensionStateBase::OnModuleLoadStarted()
    {
        lua::EmptyEventParams params;
        ThrowEvent<ModuleLoadStartedEvent>(params);
    }

    void ExtensionStateBase::OnStatsStructureLoaded()
    {
        lua::EmptyEventParams evt;
        ThrowEvent<StatsStructureLoadedEvent>(evt);
    }

    void ExtensionStateBase::OnStatsLoaded()
    {
        lua::EmptyEventParams params;
        ThrowEvent<StatsLoadedEvent>(params);
    }

    void ExtensionStateBase::OnModuleResume()
    {
        lua::EmptyEventParams params;
        ThrowEvent<ModuleResumeEvent>(params);
    }

    void ExtensionStateBase::OnResetCompleted()
    {
        lua::EmptyEventParams params;
        ThrowEvent<ResetCompletedEvent>(params);
    }

    void ExtensionStateBase::OnUpdate(GameTime const& time)
    {
        time_ = time;

        LuaVirtualPin lua(*this);
        if (lua) {
            lua->OnUpdate(time);
        }

        userVariables_.Update();
        modVariables_.Update();
    }


    void ExtensionStateBase::IncLuaRefs()
    {
        luaMutex_.lock();
        if (++luaRefs_ == 1) {
            se_assert(owningThread_ == 0);
            owningThread_ = GetCurrentThreadId();
        } else {
            se_assert(owningThread_ == GetCurrentThreadId());
        }
    }

    void ExtensionStateBase::DecLuaRefs(bool releaseVm)
    {
        se_assert(luaRefs_ > 0);
        se_assert(owningThread_ == GetCurrentThreadId());
        if (--luaRefs_ == 0) {
            owningThread_ = 0;
        }

        if (luaRefs_ == 0 && LuaPendingDelete && releaseVm) {
            LuaResetInternal();
        }

        luaMutex_.unlock();
    }

    void ExtensionStateBase::RequestLuaReset(ExtensionStateContext nextContext, bool startup)
    {
        nextContext_ = nextContext;
        RequestLuaReset(startup);
    }

    void ExtensionStateBase::RequestLuaReset(bool startup)
    {
        if (LuaPendingDelete) {
            OsiWarn("State delete is already pending!");
        }

        LuaPendingDelete = true;
        if (startup) {
            LuaPendingStartup = true;
        }

        if (luaRefs_ == 0) {
            LuaResetInternal();
        } else {
            OsiWarn("Lua state deletion deferred (" << luaRefs_ << " references still alive)");
        }
    }

    void ExtensionStateBase::AddPostResetCallback(PostResetCallback callback)
    {
        luaPostResetCallbacks_.push_back(callback);
    }

    std::optional<STDString> ExtensionStateBase::ResolveModScriptPath(StringView modNameGuid, StringView fileName)
    {
        auto mod = GetModManager()->FindModByNameGuid(modNameGuid.data());
        if (mod == nullptr) {
            OsiError("Mod does not exist or is not loaded: " << modNameGuid);
            return {};
        }

        return ResolveModScriptPath(*mod, fileName);
    }

    STDString ExtensionStateBase::ResolveModScriptPath(Module const& mod, StringView fileName)
    {
        STDString path("Mods/");
        path += mod.Info.Directory;
        path += "/ScriptExtender/Lua/";
        path += fileName;
        return path;
    }

    std::optional<int> ExtensionStateBase::LuaLoadGameFile(FileReaderPin & reader, StringView scriptName, int globalsIdx)
    {
        if (!reader.IsLoaded()) {
            OsiErrorS("Attempted to load script from invalid file reader");
            return {};
        }

        LuaVirtualPin lua(*this);
        if (!lua) {
            OsiErrorS("Called when the Lua VM has not been initialized!");
            return {};
        }

        return lua->LoadScript(reader.ToString(), scriptName, globalsIdx);
    }

    std::optional<int> ExtensionStateBase::LuaLoadGameFile(StringView path, StringView scriptName,
        bool warnOnError, int globalsIdx)
    {
        auto fullPath = GetAndValidatePath(path, PathRootType::Data);
        if (!fullPath) {
            OsiError("Attempted to include file with invalid path: '" << path << "'");
            return {};
        }

        auto reader = GetStaticSymbols().MakeFileReaderAbsolute(*fullPath);
        if (!reader.IsLoaded()) {
            if (warnOnError) {
                OsiError("Script file could not be opened: " << path);
            }
            return {};
        }

        return LuaLoadGameFile(reader, scriptName.empty() ? path : scriptName, globalsIdx);
    }

    std::optional<int> ExtensionStateBase::LuaLoadModScript(StringView modNameGuid, StringView fileName,
        bool warnOnError, int globalsIdx)
    {
        auto mod = GetModManager()->FindModByNameGuid(modNameGuid.data());
        if (mod == nullptr) {
            OsiError("Mod does not exist or is not loaded: " << modNameGuid);
            return {};
        }

        auto path = ResolveModScriptPath(*mod, fileName);

        STDString scriptName = mod->Info.Directory;
        if (scriptName.length() > 37) {
            // Strip GUID from end of dir
            scriptName = scriptName.substr(0, scriptName.length() - 37);
        }
        scriptName += "/";
        scriptName += fileName;

        return LuaLoadGameFile(path, scriptName, warnOnError, globalsIdx);
    }

    std::optional<int> ExtensionStateBase::LuaLoadBuiltinFile(StringView path, bool warnOnError, int globalsIdx)
    {
        auto file = gExtender->GetLuaBuiltinBundle().GetResource(path);
        if (!file) {
            if (warnOnError) {
                OsiError("Builtin Lua script file could not be opened: " << path);
            }
            return {};
        }

        LuaVirtualPin lua(*this);
        if (!lua) {
            OsiErrorS("Called when the Lua VM has not been initialized!");
            return {};
        }

        auto scriptName = STDString("builtin://");
        scriptName += path;
        return lua->LoadScript(*file, scriptName, globalsIdx);
    }

    std::optional<int> ExtensionStateBase::LuaLoadFile(StringView path, StringView scriptName,
        bool warnOnError, int globalsIdx)
    {
        if (path.starts_with("builtin://")) {
            return LuaLoadBuiltinFile(path.substr(10), warnOnError, globalsIdx);
        } else {
            return LuaLoadGameFile(path, scriptName, warnOnError, globalsIdx);
        }
    }

    void ExtensionStateBase::LuaResetInternal()
    {
        OPTICK_EVENT(Optick::Category::IO);
        // Make sure that we won't get destroyed during startup/shutdown
        IncLuaRefs();

        if (GetContextType() == ContextType::Server) {
            gExtender->GetClient().UpdateServerProgress("Lua Init");
        } else {
            gExtender->GetClient().UpdateClientProgress("Lua Init");
        }

        se_assert(LuaPendingDelete);
        se_assert(luaRefs_ == 1);

        LuaPendingDelete = false;

        // Destroy previous instance first to make sure that no dangling
        // references are made to the old state while constructing the new
        ShutdownLuaState();
        DEBUG("LUA VM reset");
        InitializeLuaState();
        gExtender->GetExternalAPI().OnLuaStateEvent(GetContextType(), bg3api::APILuaStateEvent::Loading, GetLua()->GetState());

        if (LuaPendingStartup) {
            LuaPendingStartup = false;
            BootstrapLua();
            gExtender->GetExternalAPI().OnLuaStateEvent(GetContextType(), bg3api::APILuaStateEvent::Loaded, GetLua()->GetState());
        }

        for (auto const& cb : luaPostResetCallbacks_) {
            cb();
        }

        luaPostResetCallbacks_.clear();

        // Prevent Lua state deletion during startup; it would most likely lead to an infinite delete loop
        if (LuaPendingDelete) {
            LuaPendingDelete = false;
            OsiError("Lua state deletion requested during startup? Weird");
        }

        DecLuaRefs(false);
    }

    void ExtensionStateBase::BootstrapLua()
    {
        OPTICK_EVENT(Optick::Category::IO);
        LuaVirtualPin lua(*this);
        if (!lua) {
            OsiErrorS("Called when the Lua VM has not been initialized!");
            return;
        }

        auto modManager = GetModManager();
        if (modManager == nullptr) {
            OsiErrorS("Could not bootstrap Lua modules - mod manager not available");
            return;
        }

        lua::Restriction restriction(*lua, lua::RestrictionFlag::All);

        auto console = gCoreLibPlatformInterface.GlobalConsole;
        bool isClient = gExtender->GetClient().IsInContext();
        bool isGameContext = (context_ == ExtensionStateContext::Game);
        if (isGameContext) {
            console->Section(isClient ? "Mod scripts (client)" : "Mod scripts (server)");
        }

        auto errorsBefore = Console::ThreadErrorCount();
        auto warningsBefore = Console::ThreadWarningCount();
        PerfTimer totalTimer;
        std::vector<std::pair<STDString, long long>> scriptTimes;

        for (auto const& mod : modManager->LoadOrderedModules) {
            auto configIt = modConfigs_.find(mod.Info.ModuleUUIDString);
            if (configIt != modConfigs_.end()) {
                auto const & config = configIt->second;
                if (config.FeatureFlags.find("Lua") != config.FeatureFlags.end()) {
                    if (gExtender->GetClient().IsInContext()) {
                        gExtender->GetClient().UpdateClientProgress(mod.Info.Name);
                    } else {
                        gExtender->GetClient().UpdateServerProgress(mod.Info.Name);
                    }

                    if (context_ == ExtensionStateContext::Game) {
                        PerfTimer modTimer;
                        LuaLoadGameBootstrap(config, mod);
                        scriptTimes.push_back({ mod.Info.Name, modTimer.time() });
                    } else if (context_ == ExtensionStateContext::Load) {
                        LuaLoadPreinitBootstrap(config, mod);
                    } else {
                        ERR("Bootstrap request with Uninitialized extension context?");
                    }
                }
            }
        }

        lua->FinishStartup();

        if (isGameContext && !scriptTimes.empty()) {
            std::sort(scriptTimes.begin(), scriptTimes.end(), [](auto const& a, auto const& b) { return a.second > b.second; });
            console->Section(isClient ? "Load summary (client)" : "Load summary (server)");
            INFO("  Scripts loaded: %d mods in %.2f s", (int)scriptTimes.size(), totalTimer.time() / 1000000.0);
            std::string slowest;
            for (size_t i = 0; i < scriptTimes.size() && i < 3; i++) {
                char seconds[32];
                sprintf_s(seconds, " (%.2f s)", scriptTimes[i].second / 1000000.0);
                if (i > 0) slowest += ", ";
                slowest += scriptTimes[i].first.c_str();
                slowest += seconds;
            }
            INFO("  Slowest: %s", slowest.c_str());
            // Only this thread's lines: the other context loads its scripts at the same time
            auto errors = Console::ThreadErrorCount() - errorsBefore;
            auto warnings = Console::ThreadWarningCount() - warningsBefore;
            auto totalErrors = console->ErrorCount();
            auto totalWarnings = console->WarningCount();
            if (errors > 0) {
                ERR("  Errors while loading scripts: %d (see above)", (int)errors);
            } else {
                INFO("  Errors while loading scripts: 0");
            }
            INFO("  Warnings while loading scripts: %d; since game start: %d errors, %d warnings, %.1f s",
                (int)warnings, (int)totalErrors, (int)totalWarnings, console->SecondsSinceStart());
        }
    }

    void ExtensionStateBase::LuaLoadGameBootstrap(ExtensionModConfig const& config, Module const& mod)
    {
        auto bootstrapFileName = GetBootstrapFileName();
        auto const& sym = GetStaticSymbols();

        auto bootstrapPath = ResolveModScriptPath(mod, bootstrapFileName);
        if (!bootstrapPath.empty() && sym.FileExists(bootstrapPath)) {
            LuaVirtualPin lua(*this);
            auto L = lua->GetState();
            lua::push(L, mod.Info.ModuleUUIDString);
            lua_setglobal(L, "ModuleUUID");

            DEBUG("Loading bootstrap script: %s", bootstrapPath.c_str());
            PerfTimer timer;
            lua->LoadBootstrap(bootstrapFileName, config.ModTable);
            auto took = timer.time();
            if (PERF_SHOULD_REPORT(Load, took)) {
                PERF_REPORT(Load, took, "Loading %s for mod %s took %lld ms", bootstrapFileName, mod.Info.Name.c_str(), took / 1000);
            }

            lua::push(L, nullptr);
            lua_setglobal(L, "ModuleUUID");
        }
    }

    void ExtensionStateBase::LuaLoadPreinitBootstrap(ExtensionModConfig const& config, Module const& mod)
    {
        auto bootstrapFileName = "BootstrapModule.lua";
        auto const& sym = GetStaticSymbols();

        auto path = ResolveModScriptPath(mod, bootstrapFileName);
        if (!sym.FileExists(path)) {
            return;
        }

        LuaVirtualPin lua(*this);
        auto L = lua->GetState();
        lua::push(L, mod.Info.ModuleUUID);
        lua_setglobal(L, "ModuleUUID");

        OsiMsg("Loading preinit bootstrap script: " << path);
        PerfTimer timer;
        lua->LoadBootstrap(bootstrapFileName, config.ModTable);
        auto took = timer.time();
        if (PERF_SHOULD_REPORT(Load, took)) {
            PERF_REPORT(Load, took, "Loading %s for mod %s took %lld ms", bootstrapFileName, mod.Info.Name.c_str(), took / 1000);
        }

        lua::push(L, nullptr);
        lua_setglobal(L, "ModuleUUID");
    }

    ExtensionStateBase* GetCurrentExtensionState()
    {
        return gExtender->GetCurrentExtensionState();
    }
}
