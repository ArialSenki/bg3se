#include <Lua/Libs/Timer.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>

/// <lua_module>Timer</lua_module>
BEGIN_NS(lua::timer)

void TimerManager::BaseTimer::SavegameVisit(ObjectVisitor* visitor)
{
    visitor->VisitDouble(GFS.strTime, Time, .0);
    visitor->VisitFloat(GFS.strFrozenTime, FrozenTime, .0f);
    visitor->VisitFloat(GFS.strRepeat, Repeat, .0f);
    visitor->VisitBool(GFS.strPaused, Paused, false);
}

void TimerManager::BaseTimer::Start(double time, float repeat)
{
    Time = time;
    FrozenTime = .0f;
    Repeat = repeat;
    Paused = false;
    InvokeId = 0;
}

void TimerManager::BaseTimer::Pause(double time)
{
    se_assert(!Paused);
    FrozenTime = (float)std::max(Time - time, .0);
    Time = .0f;
    Paused = true;
}

void TimerManager::BaseTimer::Resume(double time)
{
    se_assert(Paused);
    Time = time + FrozenTime;
    FrozenTime = .0f;
    Paused = false;
    InvokeId++;
}

void TimerManager::PersistentTimer::SavegameVisit(ObjectVisitor* visitor)
{
    BaseTimer::SavegameVisit(visitor);
    visitor->VisitUInt64(GFS.strValue, Handle, 0);
    visitor->VisitFixedString(GFS.strHandler, Callback, GFS.strEmpty);
    visitor->VisitSTDString(GFS.strArgs, ArgsJson, STDString{});
}

void TimerManager::PersistentTimer::FreezeBeforeSave(double time)
{
    if (!Paused && !PendingRestore) {
        FrozenTime = (float)std::max(Time - time, .0);
        Time = .0f;
    }
}

void TimerManager::PersistentTimer::UnfreezeAfterRestore(double time)
{
    PendingRestore = false;
    if (!Paused) {
        Time = time + FrozenTime;
        FrozenTime = .0f;
    }
}

TimerManager::TimerManager(State& state, lua::DeferredLuaDelegateQueue& queue, uint64_t handleFlags)
    : state_(state), eventQueue_(queue), handleFlags_(handleFlags)
{}

TimerHandle TimerManager::Add(float delta, Ref callback, float repeat)
{
    uint64_t id;
    auto timer = ephemeralTimers_.Add(id);
    timer->Start(lastUpdate_ + delta, repeat);
    timer->Callback = LuaDelegate<void(TimerHandle)>(state_.GetState(), callback);
    timer->Handle = TimerHandle{ PackId(id) | handleFlags_ };

    QueueTimer(*timer);
    return timer->Handle;
}

TimerHandle TimerManager::AddPersistent(float delta, FixedString const& callback, StringView argsJson, float repeat)
{
    auto handle = AllocatePersistentHandle();
    auto& timer = persistentTimers_[handle];
    timer.Start(lastUpdate_ + delta, repeat);
    timer.Callback = callback;
    timer.ArgsJson = argsJson;
    timer.Handle = handle;

    QueueTimer(timer);
    return handle;
}

TimerHandle TimerManager::AllocatePersistentHandle()
{
    // Scripts can schedule timers before loading a save, even after an update.
    // Share a sequence across Lua resets and seed it once per process. A save
    // can advance the sequence if the system clock moved backwards.
    using namespace std::chrono;
    static std::atomic<uint64_t> sequence{ static_cast<uint64_t>(
        duration_cast<microseconds>(system_clock::now().time_since_epoch()).count()) & PersistentIdMask };
    for (;;) {
        auto current = sequence.load(std::memory_order_relaxed);
        auto id = std::max(current, nextPersistentId_);
        auto next = (id + 1) & PersistentIdMask;
        if (sequence.compare_exchange_weak(current, next, std::memory_order_relaxed)) {
            nextPersistentId_ = next;
            auto handle = PackId(id) | handleFlags_ | PersistentFlag;
            if (!persistentTimers_.contains(handle)) return handle;
        }
    }
}

void TimerManager::RestorePersistent(PersistentTimer&& timer)
{
    timer.PendingRestore = true;
    pendingRestore_.push_back(timer.Handle);
    persistentTimers_.emplace(timer.Handle, std::move(timer));
}

void TimerManager::RegisterPersistentCallback(FixedString const& name, Ref callback)
{
    persistentCallbacks_.set(name, LuaDelegate<void(RegistryEntry, TimerHandle)>(state_.GetState(), callback));
}

TimerManager::BaseTimer* TimerManager::Find(TimerHandle handle)
{
    if (handle >> 53 || (handle & RealtimeFlag) != handleFlags_) return nullptr;
    if (handle & PersistentFlag) {
        auto it = persistentTimers_.find(handle);
        return it == persistentTimers_.end() ? nullptr : &it->second;
    } else {
        return ephemeralTimers_.Find(PoolId(handle));
    }
}

bool TimerManager::Cancel(TimerHandle handle)
{
    auto timer = Find(handle);
    if (!timer) return false;
    if (!timer->Paused && !timer->PendingRestore) ++invalidated_;
    if (handle & PersistentFlag) {
        return persistentTimers_.erase(handle) != 0;
    } else {
        return ephemeralTimers_.Free(PoolId(handle));
    }
}

bool TimerManager::Pause(TimerHandle handle)
{
    auto timer = Find(handle);

    if (timer) {
        if (timer->PendingRestore) {
            timer->Paused = true;
        } else if (!timer->Paused) {
            timer->Pause(lastUpdate_);
            ++invalidated_;
        }
        return true;
    } else {
        return false;
    }
}

bool TimerManager::Resume(TimerHandle handle)
{
    auto timer = Find(handle);

    if (timer) {
        if (timer->PendingRestore) {
            timer->Paused = false;
        } else if (timer->Paused) {
            timer->Resume(lastUpdate_);
            QueueTimer(*timer);
        }
        return true;
    } else {
        return false;
    }
}

bool TimerManager::IsPaused(TimerHandle handle)
{
    auto timer = Find(handle);
    return timer && timer->Paused;
}

void TimerManager::OffsetTimers(double time)
{
    queue_ = {};
    invalidated_ = 0;

    auto offset = [&](BaseTimer& timer) {
        if (!timer.Paused) {
            timer.Time += time;
            QueueTimer(timer);
        }
    };

    uint32_t index{ 0 };
    while (auto timer = ephemeralTimers_.Next(index)) {
        offset(*timer);
    }

    for (auto& [handle, timer] : persistentTimers_) {
        if (!timer.PendingRestore) offset(timer);
    }
}

void TimerManager::Update(double time)
{
    if (!updated_) {
        // The current time wasn't known until now, so timers added before this
        // (eg. while loading scripts) were started at time 0
        updated_ = true;
        OffsetTimers(time);
    }

    // Long delays can leave cancelled or paused entries in the heap for
    // hours. Rebuild only after substantial churn, never inside a callback.
    if (invalidated_ >= 128 && invalidated_ > queue_.size() / 2) {
        OffsetTimers(0.0);
    }

    lastUpdate_ = time;

    for (auto handle : pendingRestore_) {
        auto timer = static_cast<PersistentTimer*>(Find(handle));
        if (timer && timer->PendingRestore) {
            timer->UnfreezeAfterRestore(lastUpdate_);
            if (!timer->Paused) QueueTimer(*timer);
        }
    }

    pendingRestore_.clear();

    while (!queue_.empty() && queue_.top().Time <= time) {
        TimerQueueEntry entry = queue_.top();
        queue_.pop();

        FireTimer(entry);
    }

    for (auto handle : pendingRepeat_) {
        auto timer = Find(handle);
        if (timer) {
            QueueTimer(*timer);
        }
    }
    pendingRepeat_.clear();
}

void TimerManager::FireTimer(TimerQueueEntry const& entry)
{
    if (entry.Handle & PersistentFlag) {
        auto timer = static_cast<PersistentTimer*>(Find(entry.Handle));
        if (timer != nullptr && entry.Matches(*timer)) {
            auto callback = persistentCallbacks_.try_get(timer->Callback);
            if (callback) {
                auto L = state_.GetState();
                if (json::Parse(L, timer->ArgsJson)) {
                    RegistryEntry args(L, -1);
                    lua_pop(L, 1);
                    eventQueue_.CallTagged(entry.Handle, *callback, std::move(args), entry.Handle);
                } else {
                    ERR("Unable to parse persistent timer payload for '%s'!", timer->Callback.GetString());
                }
            } else {
                WARN("Tried to fire persistent timer '%s' but it has no callback registered!", timer->Callback.GetString());
            }
            
            RepeatOrReleaseTimer(*timer);
        } else if (invalidated_ > 0) {
            --invalidated_;
        }
    } else {
        auto timer = ephemeralTimers_.Find(PoolId(entry.Handle));
        if (timer != nullptr && entry.Matches(*timer)) {
            eventQueue_.CallTagged(entry.Handle, timer->Callback, entry.Handle);
            RepeatOrReleaseTimer(*timer);
        } else if (invalidated_ > 0) {
            --invalidated_;
        }
    }
}

void TimerManager::RepeatOrReleaseTimer(BaseTimer& timer)
{
    if (timer.Repeat > 0.0f) {
        timer.Time += timer.Repeat;
        // Keep the original cadence after short stalls, but never queue a
        // repeat for a deadline the current update has already reached.
        if (timer.Time <= lastUpdate_) {
            auto lag = lastUpdate_ - timer.Time;
            if (lag > 2.0 * timer.Repeat) {
                timer.Time = lastUpdate_ + timer.Repeat;
            } else {
                timer.Time += (std::floor(lag / timer.Repeat) + 1.0) * timer.Repeat;
            }

            // A sub-ULP interval can round back to the current timestamp.
            if (timer.Time <= lastUpdate_) {
                timer.Time = std::nextafter(lastUpdate_, std::numeric_limits<double>::infinity());
            }
        }
        pendingRepeat_.push_back(timer.Handle);
    } else {
        if (timer.Handle & PersistentFlag) {
            persistentTimers_.erase(timer.Handle);
        } else {
            ephemeralTimers_.Free(PoolId(timer.Handle));
        }
    }
}

void TimerManager::QueueTimer(BaseTimer const& timer)
{
    se_assert(!timer.Paused);
    queue_.push(TimerQueueEntry{
        .Time = timer.Time,
        .Handle = timer.Handle,
        .InvokeId = timer.InvokeId
    });
}

void TimerManager::SavegameVisit(ObjectVisitor* visitor)
{
    // Keep retired IDs retired even when the last timer was cancelled.
    uint64_t nextId = nextPersistentId_;
    visitor->VisitUInt64(GFS.strValue, nextId, 0);
    if (visitor->IsReading()) {
        if (nextId <= PersistentIdMask) nextPersistentId_ = std::max(nextPersistentId_, nextId);
        Array<PersistentTimer> unassigned;
        uint32_t numVars{ 0 };
        visitor->VisitCount(GFS.strTimer, &numVars);

        for (uint32_t i = 0; i < numVars; i++) {
            if (visitor->EnterNode(GFS.strTimer, GFS.strEmpty)) {
                PersistentTimer timer;
                timer.SavegameVisit(visitor);
                visitor->ExitNode(GFS.strTimer);

                // A NaN deadline at the top of the heap blocks every later timer.
                if (std::isnan(timer.FrozenTime)) {
                    WARN("Skipping persistent timer with NaN remaining time");
                    continue;
                }

                auto handle = timer.Handle;
                if (handle >> 53 || (handle & (PersistentFlag | RealtimeFlag)) != (PersistentFlag | handleFlags_)
                    || persistentTimers_.contains(handle)) {
                    if (handle != 0) WARN("Invalid or duplicate persistent timer handle, assigning a new handle");
                    unassigned.push_back(std::move(timer));
                } else {
                    auto id = PoolId(handle);
                    if (id < PersistentIdMask) nextPersistentId_ = std::max(nextPersistentId_, id + 1);
                    RestorePersistent(std::move(timer));
                }
            }
        }

        // Reserve every valid handle before migrating old saves without IDs.
        for (auto& timer : unassigned) {
            timer.Handle = AllocatePersistentHandle();
            RestorePersistent(std::move(timer));
        }
    } else {
        for (auto const& [handle, timer] : persistentTimers_) {
            if (visitor->EnterNode(GFS.strTimer, GFS.strEmpty)) {
                auto saveTimer = timer;
                saveTimer.FreezeBeforeSave(lastUpdate_);
                saveTimer.SavegameVisit(visitor);
                visitor->ExitNode(GFS.strTimer);
            }
        }
    }
}


TimerSystem::TimerSystem(State& state, ContextType context)
    : realtime_(state, eventQueue_, TimerManager::RealtimeFlag),
    game_(state, eventQueue_, 0),
    contextType_(context),
    eventQueue_(state, "Timer event")
{}

void TimerSystem::Update(double time)
{
    OPTICK_EVENT();
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    realtime_.Update(std::chrono::duration<double>(now).count());
    game_.Update(time);
    eventQueue_.Flush();
}

bool TimerSystem::Cancel(TimerHandle handle)
{
    // The timer may have expired in this update without its callback being called yet
    bool cancelled = eventQueue_.Cancel(handle);

    if (handle & TimerManager::RealtimeFlag) {
        return realtime_.Cancel(handle) || cancelled;
    } else {
        return game_.Cancel(handle) || cancelled;
    }
}

bool TimerSystem::Pause(TimerHandle handle)
{
    if (handle & TimerManager::RealtimeFlag) {
        return realtime_.Pause(handle);
    } else {
        return game_.Pause(handle);
    }
}

bool TimerSystem::Resume(TimerHandle handle)
{
    if (handle & TimerManager::RealtimeFlag) {
        return realtime_.Resume(handle);
    } else {
        return game_.Resume(handle);
    }
}

bool TimerSystem::IsPaused(TimerHandle handle)
{
    if (handle & TimerManager::RealtimeFlag) {
        return realtime_.IsPaused(handle);
    } else {
        return game_.IsPaused(handle);
    }
}

void TimerSystem::SavegameVisit(ObjectVisitor* visitor)
{
    if (visitor->EnterNode(GFS.strPersistentTimers, GFS.strEmpty)) {
        if (visitor->EnterNode(GFS.strGameTimers, GFS.strEmpty)) {
            game_.SavegameVisit(visitor);
            visitor->ExitNode(GFS.strGameTimers);
        }
        
        if (visitor->EnterNode(GFS.strRealtimeTimers, GFS.strEmpty)) {
            realtime_.SavegameVisit(visitor);
            visitor->ExitNode(GFS.strRealtimeTimers);
        }

        visitor->ExitNode(GFS.strPersistentTimers);
    }
}


TimerHandle WaitFor(lua_State* L, float delay, Ref callback, std::optional<float> repeat)
{
    auto state = State::FromLua(L);

    if (isnan(delay) || delay < .0f) {
        delay = .0f;
    }

    if (repeat && (isnan(*repeat) || *repeat < .0f)) {
        *repeat = .0f;
    }

    return state->GetTimers().GameTimer().Add(delay / 1000.0f, callback, repeat ? (*repeat / 1000.0f) : 0.0f);
}

TimerHandle WaitForPersistent(lua_State* L, float delay, FixedString callback, Ref args, std::optional<float> repeat)
{
    auto state = State::FromLua(L);

    if (!state->GetTimers().SupportsPersistence()) {
        luaL_error(L, "Persistent timers are only supported on the server");
    }

    if (isnan(delay) || delay < .0f) {
        delay = .0f;
    }

    if (repeat && (isnan(*repeat) || *repeat < .0f)) {
        *repeat = .0f;
    }

    json::StringifyContext ctx;
    ctx.Beautify = false;
    // Stringify throws on values it can't save (functions, deep or cyclic tables); a C++
    // exception escaping here reached Lua's catch(...) without an error message.
    STDString str;
    try {
        str = json::Stringify(L, ctx, args.Index());
    } catch (std::runtime_error& e) {
        luaL_error(L, "%s", e.what());
    }
    return state->GetTimers().GameTimer().AddPersistent(delay / 1000.0f, callback, str, repeat ? (*repeat / 1000.0f) : 0.0f);
}

TimerHandle WaitForRealtime(lua_State* L, float delay, Ref callback, std::optional<float> repeat)
{
    auto state = State::FromLua(L);

    if (isnan(delay) || delay < .0f) {
        delay = .0f;
    }

    if (repeat && (isnan(*repeat) || *repeat < .0f)) {
        *repeat = .0f;
    }

    return state->GetTimers().RealtimeTimer().Add(delay / 1000.0f, callback, repeat ? (*repeat / 1000.0f) : 0.0f);
}

void RegisterPersistentHandler(lua_State* L, FixedString name, Ref callback)
{
    return State::FromLua(L)->GetTimers().GameTimer().RegisterPersistentCallback(name, callback);
}

bool Pause(lua_State* L, TimerHandle handle)
{
    return State::FromLua(L)->GetTimers().Pause(handle);
}

bool Resume(lua_State* L, TimerHandle handle)
{
    return State::FromLua(L)->GetTimers().Resume(handle);
}

bool IsPaused(lua_State* L, TimerHandle handle)
{
    return State::FromLua(L)->GetTimers().IsPaused(handle);
}

bool Cancel(lua_State* L, TimerHandle handle)
{
    return State::FromLua(L)->GetTimers().Cancel(handle);
}

int64_t MonotonicTime()
{
    using namespace std::chrono;
    return (int64_t)time_point_cast<milliseconds>(steady_clock::now()).time_since_epoch().count();
}

// Keep a reference for game start to reduce precision loss caused by casting an uint64 to double
LARGE_INTEGER AppStartCounter;

double MicrosecTime()
{
    LARGE_INTEGER perf, freq;
    QueryPerformanceCounter(&perf);
    QueryPerformanceFrequency(&freq);

    return (perf.QuadPart - AppStartCounter.QuadPart) / (double(freq.QuadPart) / 1000000.0);
}

double GameTime(lua_State* L)
{
    return ExtensionStateBase::FromLua(L).Time().Time;
}

int64_t ClockEpoch(lua_State* L)
{
    using namespace std::chrono;
    auto now = system_clock::now().time_since_epoch();
    return duration_cast<std::chrono::seconds>(now).count();
}

STDString ClockTime(lua_State* L)
{
    using namespace std::chrono;
    auto now = system_clock::now();
    return std::format("{0:%F} {0:%T}", now).c_str();
}

void RegisterTimerLib()
{
    QueryPerformanceCounter(&AppStartCounter);

    DECLARE_MODULE(Timer, Both)
    BEGIN_MODULE()
    MODULE_FUNCTION(MonotonicTime)
    MODULE_FUNCTION(MicrosecTime)
    MODULE_FUNCTION(GameTime)
    MODULE_FUNCTION(ClockEpoch)
    MODULE_FUNCTION(ClockTime)

    MODULE_FUNCTION(WaitFor)
    MODULE_FUNCTION(WaitForPersistent)
    MODULE_FUNCTION(WaitForRealtime)
    MODULE_FUNCTION(RegisterPersistentHandler)
    MODULE_FUNCTION(Pause)
    MODULE_FUNCTION(Resume)
    MODULE_FUNCTION(IsPaused)
    MODULE_FUNCTION(Cancel)
    END_MODULE()
}

END_NS()
