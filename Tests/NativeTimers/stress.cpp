// Standalone Timer.inl tests with fake engine services. See Tests/README.md.
#include <algorithm>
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
    enum { strTime, strFrozenTime, strRepeat, strPaused, strHandler, strArgs, strTimer, strGameTimers, strRealtimeTimers, strPersistentTimers, strEmpty };
} GFS;
struct ObjectVisitor {
    struct Row {
        double time{};
        float remaining{}, repeat{};
        bool paused{};
        std::string cb, args;
        bool operator==(const Row&) const = default;
    };
    bool in{};
    std::vector<Row> rows;
    unsigned idx{};
    bool IsReading(){return in;}
    void VisitCount(int,uint32_t* n){*n=rows.size();}
    bool EnterNode(int n,int){ if(n==GFS.strTimer && !in)rows.emplace_back();return true; }
    void ExitNode(int n){if(n==GFS.strTimer)++idx;}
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

    return fails?1:0;
}
