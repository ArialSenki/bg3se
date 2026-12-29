// Standalone Timer.inl tests with fake engine services. See Tests/README.md.
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#define BEGIN_SE()
#define END_SE() }
#undef BEGIN_SE
#define BEGIN_SE() namespace test_pool {
#define BEGIN_NS(name) namespace name {
#define END_NS() }
#define se_assert assert
#define OPTICK_EVENT(...)
#define ERR(...)
#define WARN(...)
#define DECLARE_MODULE(...)
#define BEGIN_MODULE(...)
#define MODULE_FUNCTION(...)
#define END_MODULE(...)
#include <CoreLib/Base/Pool.h>
using namespace test_pool;
using std::isnan;
using STDString = std::string;
using StringView = std::string_view;
using FixedString = std::string;
template <typename T> using Vector = std::vector<T>;
template <typename K, typename V> struct HashMap : std::map<K,V> {
    void set(K k, V v){ (*this)[k]=v; }
    V* try_get(K k) { auto i=this->find(k); return i==this->end()?nullptr:&i->second; }
};
template <typename T = int> struct BitSet {
    std::map<unsigned,bool> set;
    bool operator[](unsigned index){ return set[index]; }
    void Set(unsigned i){ set[i]=true; }
    void Clear(unsigned i){ set[i]=false; }
};
struct FakeNames {
    enum { strTime, strFrozenTime, strRepeat, strPaused, strHandler, strArgs, strTimer, strGameTimers, strRealtimeTimers, strPersistentTimers, strEmpty, strValue };
} GFS;
struct ObjectVisitor {
    struct Row {
        double time{};
        float remaining{}, repeat{};
        bool paused{};
        std::string cb, args;
        std::optional<uint64_t> handle;
        bool operator==(const Row&) const = default;
    };
    bool in{};
    std::vector<Row> rows;
    std::optional<uint64_t> nextId;
    unsigned idx{};
    bool insideTimer{};
    bool IsReading(){return in;}
    void VisitCount(int,uint32_t* n){*n=rows.size();}
    bool EnterNode(int n,int){
        if(n==GFS.strTimer){
            insideTimer=true;
            if(!in)rows.emplace_back();
        }
        return true;
    }
    void ExitNode(int n){if(n==GFS.strTimer){++idx; insideTimer=false;}}
    void VisitUInt64(int n,uint64_t& t,uint64_t fallback){
        assert(n==GFS.strValue);
        auto& value=insideTimer?rows.at(idx).handle:nextId;
        if(in)t=value.value_or(fallback);else value=t;
    }
    template <class T> void transfer(T& dst, T& src){ if(in)dst=src;else src=dst; }
    void VisitDouble(int,double& t,double){ transfer(t,rows[idx].time); }
    void VisitFloat(int n,float& t,float){ transfer(t,n==GFS.strRepeat?rows[idx].repeat:rows[idx].remaining); }
    void VisitBool(int,bool& t,bool){ transfer(t,rows[idx].paused); }
    void VisitFixedString(int,std::string& t,int){ transfer(t,rows[idx].cb); }
    void VisitSTDString(int,std::string& t,std::string){ transfer(t,rows[idx].args); }
};
enum class ContextType { Server, Client, None };
struct GameTime {double Time{};};
namespace lua { struct State; namespace timer { class TimerSystem; }}
struct lua_State { lua::State* state; };
void lua_pop(lua_State*,int) {}
int lua_absindex(lua_State*,int i) { return i; }
void luaL_error(lua_State*,const char*,...) { throw std::logic_error("unexpected Lua error"); }
struct Ref {
    Ref()=default;
    Ref(lua_State*,int){}
    int Index() { return 1; }
};
struct RegistryEntry {
    std::shared_ptr<int> p;
    RegistryEntry()=default;
    RegistryEntry(std::shared_ptr<int> ref):p(ref){}
    RegistryEntry(lua_State*,int){}
    void Push(lua_State*) { ++*p; }
};
namespace json {
    struct StringifyContext { bool Beautify; };
    bool Parse(lua_State*, const std::string&) { return true; }
    std::string Stringify(lua_State*,StringifyContext&,int) { return "{}"; }
}
struct ExtensionStateBase {
    static ExtensionStateBase FromLua(lua_State*) {return {};}
    GameTime Time(){return {};}
};
struct LARGE_INTEGER { int64_t QuadPart{}; };
void QueryPerformanceCounter(LARGE_INTEGER*) {}
void QueryPerformanceFrequency(LARGE_INTEGER* value) { value->QuadPart=1000000; }
struct ContextGuardAnyThread { ContextGuardAnyThread(ContextType){} };
struct LuaVirtualPin {LuaVirtualPin(int){} operator bool()const{return true;}};
template<class Args, class Ret> struct ProtectedFunctionCaller {
    Ref ref;
    Args args;
    void Call(lua_State*,const char*){}
};
namespace lua {
struct State {
    lua_State L{this};
    timer::TimerSystem* timers{};
    std::vector<uint64_t> fired;
    ContextType GetContextType(){return ContextType::Server;}
    int GetExtensionState(){return 0;}
    auto& GetTimers(){return *timers;}
    lua_State* GetState(){return &L;}
    static State* FromLua(lua_State* L){return L->state;}
};
template <typename T>struct LuaDelegate {
    LuaDelegate()=default;
    LuaDelegate(lua_State*, Ref){}
};
struct DeferredLuaDelegateQueue {
    State& state;
    DeferredLuaDelegateQueue(State& s,const char*):state(s){}
    template<class... Ts>void CallTagged(uint64_t tag,Ts&&...){state.fired.push_back(tag);}
    void Flush(){}
    bool Cancel(uint64_t){return false;}
};
}
#include <queue>
#define private public
#include <Lua/Libs/Timer.inl>
#undef private

struct Fixture {
    lua::State s;
    lua::timer::TimerSystem timers{s,ContextType::Server};
    Fixture(){s.timers=&timers;}
};

int main(){
    int fails=0;
    auto test=[&](bool ok, const char* msg){std::cout<<(ok?"PASS ":"FAIL ")<<msg<<"\n"; if(!ok) ++fails;};
    for(bool real:{false,true}) for(bool persistent:{false,true}){
        Fixture f;
        auto& m=real?f.timers.RealtimeTimer():f.timers.GameTimer();
        m.Update(10);
        m.RegisterPersistentCallback("test",{});
        auto add=[&](float delay){return persistent?m.AddPersistent(delay,"test","{}"):m.Add(delay,{});};
        auto old=add(3600);
        f.timers.Cancel(old);
        for(int i=1;i<1024;++i) f.timers.Cancel(add(3600));
        auto h=add(1);
        std::cout<<"real="<<real<<" persistent="<<persistent<<"\n";
        test((h & 0x300000000ull)==(uint64_t(real)<<33 | uint64_t(persistent)<<32)
            && uint64_t(double(h))==h && h!=old,"generation and kind flags");
        test(!f.timers.Pause(old) && !f.timers.Resume(old) && !f.timers.Cancel(old),"old handle rejected");
        m.Update(10);
        test(m.queue_.size()==1,"1024 cancelled entries compacted");
        m.Update(11);
        test(f.s.fired==std::vector<uint64_t>{h},"live timer fired exactly once");
    }
    Fixture f;
    auto& t=f.timers.GameTimer();
    t.Update(10);
    auto h=t.Add(1,{},1);
    t.Update(20);t.Update(20);t.Update(20.9);
    test(f.s.fired.size()==1,"no double fire after jump");
    t.Update(21);
    test(f.s.fired.size()==2,"repeat at next interval");
    t.Cancel(h);
    auto paused=t.Add(2,{});
    for(int i=0;i<5000;i++){t.Pause(paused);t.Resume(paused);}
    t.Pause(paused);
    auto live=t.Add(3,{});
    t.Update(22);
    test(t.queue_.size()==1 && t.IsPaused(paused),"paused timers stay paused during compaction");
    t.Resume(paused);t.Update(25);
    test(std::count(f.s.fired.begin(),f.s.fired.end(),live)==1 && std::count(f.s.fired.begin(),f.s.fired.end(),paused)==1,"resume and other timer survive compaction");
    for(bool realtime : {false,true}) for(bool persist : {false,true}) {
        for(double now : {12.,12.5,13.,14.}) {
            Fixture z;
            auto& m = realtime ? z.timers.RealtimeTimer() : z.timers.GameTimer();
            m.Update(10);
            m.RegisterPersistentCallback("test",{});
            if(persist) m.AddPersistent(1,"test","{}",1);
            else m.Add(1,{},1);
            m.Update(now);
            m.Update(now);
            m.Update(now);
            test(z.s.fired.size()==1,"no catch-up while clock is frozen");
            m.Update(std::floor(now)+1);
            test(z.s.fired.size()==2,"repeat stays on cadence");
        }
    }

    using Manager = lua::timer::TimerManager;
    auto save = [](Manager& m) {
        ObjectVisitor visitor;
        m.SavegameVisit(&visitor);
        return visitor;
    };
    auto restore = [](Manager& m, ObjectVisitor const& data) {
        ObjectVisitor reader{true, data.rows, data.nextId};
        m.SavegameVisit(&reader);
        for (auto const& row : data.rows) m.RegisterPersistentCallback(row.cb, {});
    };
    for (bool real : {false, true}) {
        auto manager = [real](Fixture& f) -> Manager& {
            return real ? f.timers.RealtimeTimer() : f.timers.GameTimer();
        };
        auto flags = Manager::PersistentFlag | (real ? Manager::RealtimeFlag : 0);
        Fixture original;
        auto& m = manager(original);
        m.Update(10);
        auto a = m.AddPersistent(1, "A", "{}");
        auto b = m.AddPersistent(2, "B", "[]", 2);
        auto c = m.AddPersistent(3, "C", "42");
        m.Cancel(a);
        m.Pause(b);
        auto data = save(m);
        test(data.rows.size()==2 && data.rows[0].handle==b && data.rows[1].handle==c,
            "save stores the live handles across a hole");

        auto damaged = data;
        auto nan = std::numeric_limits<float>::quiet_NaN();
        damaged.rows.insert(damaged.rows.begin(),
            ObjectVisitor::Row{.remaining=nan, .cb="bad", .args="{}", .handle=b});
        damaged.rows.push_back({.remaining=nan, .paused=true, .cb="bad legacy", .args="{}"});
        Fixture recovered;
        auto& validTimers = manager(recovered);
        restore(validTimers, damaged);
        test(save(validTimers).rows==data.rows && validTimers.IsPaused(b),
            "NaN rows neither claim valid handles nor survive migration");
        validTimers.Update(10);
        validTimers.Update(13);
        test(recovered.s.fired==std::vector<uint64_t>{c} && validTimers.IsPaused(b),
            "NaN remaining time cannot block a valid deadline");

        Fixture pending;
        auto& pre = manager(pending);
        restore(pre, data);
        test(pre.IsPaused(b) && pre.Resume(b) && pre.Pause(b) && pre.Pause(c) && pre.Resume(c)
            && save(pre).rows==data.rows, "pending control and re-save preserve frozen time and identity");
        auto second = save(pre);
        test(pre.Cancel(b) && !pre.Cancel(b), "cancel before first update");
        pre.Update(100);
        pre.Update(103);
        test(pending.s.fired==std::vector<uint64_t>{c}, "only C fires with its original handle");

        for (auto snapshot : {data, second}) {
            Fixture loaded;
            auto& target = manager(loaded);
            auto early = target.AddPersistent(20, "startup", "{}");
            std::reverse(snapshot.rows.begin(), snapshot.rows.end());
            restore(target, snapshot);
            auto late = target.AddPersistent(20, "startup", "{}");
            test(early!=late && early!=b && early!=c && late!=b && late!=c
                && target.Cancel(early) && target.Cancel(late), "new timers cannot steal pending handles");
            target.Update(100);
            test(!loaded.timers.Cancel(a) && loaded.timers.IsPaused(b) && loaded.timers.Cancel(b)
                && !loaded.timers.Cancel(b), "with holes and reordered rows old B cancels only B");
            target.Update(103);
            target.Update(108);
            test(loaded.s.fired==std::vector<uint64_t>{c} && save(target).rows.empty(),
                "reordered save still dispatches C exactly once");
            Fixture fresh;
            auto& next = manager(fresh);
            restore(next, save(target));
            next.Update(1);
            auto d = next.AddPersistent(1, "D", "{}");
            test(d!=a && d!=b && d!=c && !next.Cancel(a) && !next.Cancel(b) && !next.Cancel(c),
                "empty save retires cancelled and expired IDs");
        }

        Fixture control;
        auto& resumed = manager(control);
        restore(resumed, second);
        resumed.Update(200);
        resumed.Update(203);
        test(resumed.IsPaused(b) && resumed.Resume(b) && control.s.fired==std::vector<uint64_t>{c},
            "without cancellation C fires and B stays paused");
        resumed.Update(205);
        resumed.Update(207);
        test(control.s.fired==std::vector<uint64_t>{c,b,b} && resumed.Cancel(b),
            "resume and repeat use the restored handle");

        Fixture active;
        auto& current = manager(active);
        current.Update(1);
        auto first = current.AddPersistent(20, "before", "{}");
        auto other = current.AddPersistent(20, "other", "{}");
        restore(current, data);
        test(first!=a && other!=b && !current.Cancel(a) && current.IsPaused(b)
            && current.Cancel(other) && current.Cancel(first), "pre-load timers in a running manager keep distinct IDs");
        current.Update(100);
        current.Update(103);
        test(current.IsPaused(b) && active.s.fired==std::vector<uint64_t>{c},
            "restored deadlines start at the next update in an active manager");

        ObjectVisitor mixed;
        auto high = flags | (1ull << 34) | 9;
        mixed.rows = {
            {.remaining=1, .cb="legacy", .args="{}"},
            {.remaining=2, .paused=true, .cb="valid", .args="[]", .handle=high},
            {.remaining=3, .cb="duplicate", .args="{}", .handle=high},
            {.remaining=4, .cb="wrong clock", .args="{}", .handle=high ^ Manager::RealtimeFlag},
            {.remaining=5, .cb="ephemeral", .args="{}", .handle=high ^ Manager::PersistentFlag},
            {.remaining=6, .cb="overflow", .args="{}", .handle=high | (1ull << 53)}
        };
        Fixture migrated;
        auto& dest = manager(migrated);
        restore(dest, mixed);
        auto converted = save(dest);
        bool valid = converted.rows.size()==mixed.rows.size();
        std::map<uint64_t, std::string> handles;
        for (auto const& row : converted.rows) {
            auto id = row.handle.value_or(0);
            valid &= (id & (Manager::RealtimeFlag | Manager::PersistentFlag)) == flags
                && id < (1ull << 53) && handles.emplace(id, row.cb).second;
        }
        test(valid && handles[high]=="valid" && dest.IsPaused(high)
            && !dest.Cancel(flags | 9) && !dest.Cancel(high | (1ull << 53)),
            "keep every legacy row, reject aliases and preserve the high generation");
        Fixture reloaded;
        auto& after = manager(reloaded);
        restore(after, converted);
        test(save(after).rows==converted.rows, "migrated handles survive a second load");
        after.Update(300);
        after.Update(310);
        test(reloaded.s.fired.size()==5 && handles[reloaded.s.fired.front()]=="legacy"
            && after.IsPaused(high), "legacy timer fires normally without disturbing paused timer");
    }

    return fails?1:0;
}
