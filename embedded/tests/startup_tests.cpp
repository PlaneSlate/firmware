#include "local_network_startup.hpp"
#include "wifi_work_queue.hpp"
#include <atomic>
#include <thread>
#include <cstdlib>
#include <iostream>
static unsigned checks=0;
#define CHECK(x) do {++checks;if(!(x)){std::cerr<<"Failed startup line "<<__LINE__<<"\n";std::exit(1);}}while(false)
int main(){
 planeslate::LocalNetworkStartup startup;unsigned initializes=0,sockets=0,radio=0,data=0;
 auto services=[&]{CHECK(startup.ready());++sockets;++radio;++data;};
 CHECK(!startup.ready());
 if(startup.start([&]{++initializes;return false;}))services();
 CHECK(initializes==1);CHECK(!startup.ready());CHECK(sockets==0&&radio==0&&data==0);
 if(startup.start([&]{++initializes;return true;}))services();
 CHECK(startup.ready());CHECK(initializes==2);CHECK(sockets==1&&radio==1&&data==1);
 CHECK(startup.start([&]{++initializes;return false;}));CHECK(initializes==2);
 // Delayed initialization cannot publish the ready state before its mailbox exists.
 planeslate::LocalNetworkStartup delayed;std::atomic<bool> entered{false},release{false};bool result=false;
 std::thread initialize([&]{result=delayed.start([&]{entered=true;while(!release.load())std::this_thread::yield();return true;});});
 while(!entered.load())std::this_thread::yield();CHECK(!delayed.ready());release=true;initialize.join();CHECK(result&&delayed.ready());
 // A stuck hosted radio does not delay local sockets after successful initialization.
 planeslate::WifiWorkQueue<unsigned,1> queue;CHECK(queue.push(0,std::make_unique<unsigned>(7)));
 entered=false;release=false;
 std::thread worker([&]{auto command=queue.pop();if(!command||*command!=7)std::abort();entered=true;while(!release.load())std::this_thread::yield();queue.finish(0);});
 while(!entered.load())std::this_thread::yield();
 for(unsigned i=0;i<100000;++i){CHECK(startup.ready());++sockets;}
 CHECK(queue.pending(0));release=true;worker.join();CHECK(!queue.pending(0));
 std::cout<<checks<<" local network startup checks passed\n";
}
