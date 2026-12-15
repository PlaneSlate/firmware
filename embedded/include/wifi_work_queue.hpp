#pragma once
#include <array>
#include <atomic>
#include <memory>
#include <cstddef>
#include <cstdint>
namespace planeslate {
template<unsigned Kinds> class WifiRetryWindow {
    std::array<std::uint32_t,Kinds> until_{};
    std::array<bool,Kinds> cooling_{};
public:
    bool ready(unsigned kind,std::uint32_t now) const {
        return !cooling_[kind]||static_cast<std::int32_t>(now-until_[kind])>=0;
    }
    void complete(unsigned kind,bool success,std::uint32_t now){
        cooling_[kind]=!success;until_[kind]=now+30000;
    }
};
// One UI producer and one radio consumer. No wait, unbounded backlog or locks.
// A command remains pending while the radio executes it, not just until dequeue.
template<class T, unsigned Kinds, unsigned Capacity=8> class WifiWorkQueue {
    static_assert(Kinds>0&&Kinds<=32&&Capacity>0,"Bounded command kinds and capacity required");
    std::array<std::unique_ptr<T>,Capacity+1> slots_{};
    std::atomic<unsigned> head_{0},tail_{0},pending_{0};
public:
    bool pending(unsigned kind) const { return (pending_.load()&(1u<<kind))!=0; }
    bool push(unsigned kind,std::unique_ptr<T> item) {
        if(kind>=Kinds||!item)return false;
        const unsigned bit=1u<<kind;
        if(pending_.fetch_or(bit)&bit)return false;
        const auto head=head_.load(std::memory_order_relaxed),next=(head+1)%(Capacity+1);
        if(next==tail_.load(std::memory_order_acquire)){pending_.fetch_and(~bit);return false;}
        slots_[head]=std::move(item);head_.store(next,std::memory_order_release);return true;
    }
    std::unique_ptr<T> pop() {
        const auto tail=tail_.load(std::memory_order_relaxed);
        if(tail==head_.load(std::memory_order_acquire))return {};
        auto result=std::move(slots_[tail]);tail_.store((tail+1)%(Capacity+1),std::memory_order_release);return result;
    }
    void finish(unsigned kind){pending_.fetch_and(~(1u<<kind));}
};
}
