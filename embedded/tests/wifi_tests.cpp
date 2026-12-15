#include "wifi_work_queue.hpp"
#include "hosted_rpc_guard.hpp"
#include <vector>
#include <cstdlib>
#define CHECK(condition) do { if(!(condition)) std::abort(); } while(false)
#include <thread>
#include <chrono>
#include <iostream>
struct Command {unsigned kind;unsigned generation;};
int main(){
 // A shared unkeyed response queue must have at most one synchronous owner.
 planeslate::HostedRpcGate<> gate;std::atomic<unsigned> inside{0},peak{0},finished{0};
 auto run=[&](unsigned identity){for(unsigned n=0;n<1000;++n){auto response=gate.transact([&]{auto active=++inside;auto old=peak.load();while(old<active&&!peak.compare_exchange_weak(old,active)){};std::this_thread::yield();CHECK(inside==1);--inside;return identity;});CHECK(response==identity);++finished;}};
 std::thread peer(run,1),radio_calls(run,2),events(run,3);peer.join();radio_calls.join();events.join();CHECK(finished==3000&&peak==1&&inside==0);
 CHECK(gate.transact([]{return -1;})==-1);CHECK(gate.transact([]{return static_cast<void*>(nullptr);})==nullptr);CHECK(gate.transact([]{return 7;})==7);
 planeslate::HostedRadioRecovery recovery;
 CHECK(!recovery.due(100000,false,false,false,1,0,3));
 CHECK(!recovery.due(100000,true,true,false,1,0,3));
 CHECK(!recovery.due(59000,true,false,false,1,0,3));
 CHECK(!recovery.due(100000,true,false,false,1,0,2));
 CHECK(!recovery.due(100000,true,false,true,1,0,3));
 CHECK(recovery.due(100000,true,false,false,1,0,3)==1);
 CHECK(!recovery.due(200000,true,false,false,1,0,3));
 planeslate::HostedRadioRecovery stalled;
 CHECK(!stalled.due(90000,true,false,false,1,1,0));
 CHECK(!stalled.due(90001,true,false,true,1,1,0));
 CHECK(stalled.due(90001,true,false,false,1,1,0)==2);
 planeslate::HostedRadioRecovery router;
 CHECK(!router.due(10000000,true,false,false,9999999,0,0));
 CHECK(!planeslate::hosted_station_activity_recent(59999,0));
 CHECK(!planeslate::hosted_station_activity_recent(59999,60000));
 CHECK(planeslate::hosted_station_activity_recent(99999,40000));
 CHECK(!planeslate::hosted_station_activity_recent(100000,40000));

 planeslate::HostedPeerLoss loss;
 for(unsigned i=0;i<6;++i)CHECK(!loss.confirmed(1,false,false));
 for(unsigned i=0;i<6;++i)CHECK(!loss.confirmed(1,true,true));
 CHECK(!loss.confirmed(1,true,false));CHECK(!loss.confirmed(1,true,false));
 CHECK(!loss.confirmed(2,true,false));CHECK(!loss.confirmed(2,true,false));
 CHECK(!loss.confirmed(2,false,false));
 CHECK(!loss.confirmed(2,true,false));CHECK(!loss.confirmed(2,true,false));
 CHECK(loss.confirmed(2,true,false));
 CHECK(!loss.confirmed(0,true,false));

 planeslate::WifiRetryWindow<2> retry;
 CHECK(retry.ready(0,0));retry.complete(0,false,100);
 CHECK(!retry.ready(0,30099));CHECK(retry.ready(0,30100));CHECK(retry.ready(1,100));
 retry.complete(0,false,0xfffffff0u);CHECK(!retry.ready(0,100));CHECK(retry.ready(0,29984));
 retry.complete(0,true,100);CHECK(retry.ready(0,100));
 planeslate::WifiWorkQueue<Command,16,2> q;
 auto push=[&](unsigned kind,unsigned generation){return q.push(kind,std::make_unique<Command>(Command{kind,generation}));};
 CHECK(push(0,10));CHECK(push(1,11));CHECK(!push(2,12));CHECK(!q.pending(2));
 auto a=q.pop();CHECK(a&&a->generation==10);CHECK(!push(0,99));q.finish(0);
 CHECK(push(2,12));auto b=q.pop();CHECK(b->kind==1);q.finish(1);auto c=q.pop();CHECK(c->kind==2);q.finish(2);CHECK(!q.pop());
 CHECK(push(3,30));std::atomic<bool> entered{false},release{false};
 std::thread radio([&]{auto command=q.pop();CHECK(command&&command->kind==3);entered=true;while(!release.load())std::this_thread::yield();q.finish(command->kind);});
 while(!entered.load())std::this_thread::yield();
 unsigned touch_ticks=0;for(unsigned i=0;i<100000;++i){CHECK(!push(3,i));++touch_ticks;}
 CHECK(touch_ticks==100000);CHECK(q.pending(3));release=true;radio.join();CHECK(!q.pending(3));CHECK(push(3,31));q.pop();q.finish(3);
 // Stress actual SPSC ownership and payload visibility, including ring wrap.
 planeslate::WifiWorkQueue<Command,1,2> stream;constexpr unsigned total=50000;
 std::thread consumer([&]{for(unsigned i=0;i<total;){if(auto command=stream.pop()){CHECK(command->generation==i++);stream.finish(0);}else std::this_thread::yield();}});
 for(unsigned i=0;i<total;){if(stream.push(0,std::make_unique<Command>(Command{0,i})))++i;else std::this_thread::yield();}consumer.join();
 std::cout<<"1 wifi simulation passed: 3000 serialized peer/radio/SDK calls, failure unlock, control and data path recovery, confirmed association loss, protected radio, 100000 responsive UI ticks, bounded backlog, deduplication, FIFO, overflow recovery, 50000 concurrent payloads\n";
}
