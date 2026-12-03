#include "startup_thread_owner.hpp"
#include <cassert>
#include <thread>
#include <atomic>
using namespace fc4;
int main(){
    StartupThreadOwner owner;
    assert(!owner.owns(0)&&!owner.owns(1));
    assert(!owner.initialize(0)&&owner.initialize(1)&&!owner.initialize(2));
    assert(owner.owns(1)&&!owner.owns(2));
    assert(!owner.transfer(2,3,true,true));
    assert(!owner.transfer(1,0,true,true));
    assert(!owner.transfer(1,1,true,true));
    assert(!owner.transfer(1,2,false,true));
    assert(!owner.transfer(1,2,true,false));
    int initializedSessionValue=0;
    std::atomic<bool> waiting{false};
    std::thread render([&](){
        assert(!owner.owns(2));
        waiting.store(true,std::memory_order_release);
        while(!owner.owns(2))std::this_thread::yield();
        assert(initializedSessionValue==12345);
        assert(!owner.owns(1)&&!owner.transfer(2,3,true,true));
        initializedSessionValue=67890;
    });
    while(!waiting.load(std::memory_order_acquire))std::this_thread::yield();
    initializedSessionValue=12345;
    assert(owner.transfer(1,2,true,true));
    assert(!owner.owns(1));
    render.join();
    assert(initializedSessionValue==67890&&owner.owns(2));
}
