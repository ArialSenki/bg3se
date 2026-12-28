#include <tuple>
#include <vector>
#include <functional>
#include <iostream>
#include <map>
#include <string>
#include <memory>
#include <cassert>
#include <cstdint>
#define BEGIN_NS(x) namespace x {
#define END_NS() }
#define OPTICK_D_EVENT(...)
#define OPTICK_EVENT(...)
#define WARN(...)
using STDString=std::string;
using StringView=std::string_view;
template<class T>using Array=std::vector<T>;
int countAlloc=0;
template<class T,class... A>T* GameAlloc(A&&... args){++countAlloc;return new T(std::forward<A>(args)...);}
template<class T>void GameDelete(T* obj){--countAlloc;delete obj;}
struct lua_State{};
struct LuaVirtualPin{LuaVirtualPin(int){}};
namespace lua {
struct State{int GetExtensionState(){return 1;} lua_State* GetState(){return nullptr;}};
template<class T>struct LuaDelegate;
template<class R,class...A>struct LuaDelegate<R(A...)>{
 std::function<R(A...)> f;
 explicit operator bool() const{return bool(f);}
 R Call(lua_State*,std::tuple<A...> const& a){return std::apply(f,a);}
};
#include "QueuePart.h"
#include <Lua/Shared/LuaDelegate.inl>
#include <chrono>
struct FakeClock : std::chrono::steady_clock {
 static inline time_point current{};
 static time_point now() { return current; }
};
#include "Network.h"
#include "NetPart.h"
using D=lua::LuaDelegate<void(std::string,bool)>;
int main(){
 lua::State s;
 int calls=0;
 {
  lua::net::NetworkRequestSystem n(s);
  for(int i=0;i<1000;++i){
   auto id=n.CreateRequest(D{[&](std::string p,bool b){assert(p=="ok"&&b);++calls;}});
   n.HandleReply(id,"ok",true);
   n.HandleReply(id,"again",false);
  }
  assert(calls==0);
  n.Update();
  assert(calls==1000 && countAlloc==0);
  std::cout<<"1000 unique replies plus duplicates: "<<calls<<" callbacks, "<<countAlloc<<" pending allocations\n";
 }
 {
  lua::DeferredLuaDelegateQueue q(s,"test");
  int c=0;
  using F=lua::LuaDelegate<void(int)>;
  F b{[&](int){++c;}};
  F a{[&](int){assert(q.Cancel(2));q.CallTagged(3,b,3);}};
  q.CallTagged(1,a,1); q.CallTagged(2,b,2); q.Flush();
  assert(c==0 && countAlloc==1);
  q.Flush();assert(c==1 && countAlloc==0);
  std::cout<<"cancel during flush and enqueue for next tick: PASS\n";
 }
 std::weak_ptr<int> ref;
 {
  lua::net::NetworkRequestSystem n(s);
  auto p=std::make_shared<int>(1);ref=p;
  for(int i=0;i<100;++i)n.CreateRequest(D{[p](std::string,bool){}});
  p.reset();
  for(int i=0;i<10000;++i)n.Update();
  assert(ref.use_count()==100);
  FakeClock::current+=std::chrono::seconds(599);
  n.Update();
  assert(ref.use_count()==100);
  auto late=n.CreateRequest(D{[&](std::string,bool){++calls;}});
  FakeClock::current+=std::chrono::seconds(1);
  n.Update();
  assert(ref.expired());
  n.HandleReply(late,"ok",true);
  n.Update();
  assert(calls==1001);
  auto id=n.CreateRequest(D{[&](std::string,bool){++calls;}});
  FakeClock::current+=std::chrono::minutes(10);
  n.HandleReply(id,"expired",true);
  n.Update();
  assert(calls==1001);
  n.nextRequestId_=UINT32_MAX;
  auto max=n.CreateRequest(D{});
  auto first=n.CreateRequest(D{});
  n.nextRequestId_=UINT32_MAX;
  auto second=n.CreateRequest(D{});
  assert(max==UINT32_MAX && first==1 && second==2);
  std::cout<<"timeout, staggered requests, late reply and ID wrap: PASS\n";
 }
 std::cout<<"unanswered references after teardown: "<<ref.use_count()<<"\n";
 {
  lua::net::NetworkRequestSystem n(s);
  auto p=std::make_shared<int>(1);ref=p;
  for(int i=0;i<100;++i){
   auto id=n.CreateRequest(D{[p](std::string,bool){}});
   n.HandleReply(id,"ok",true);
  }
 }
 std::cout<<"queued replies after teardown before next update: allocations="<<countAlloc<<", references="<<ref.use_count()<<"\n";
 return countAlloc || !ref.expired() ? 1 : 0;
}
