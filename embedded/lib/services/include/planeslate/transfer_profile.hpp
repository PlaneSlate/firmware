#pragma once
#include <chrono>
#include <cstdint>
#include <cstddef>
#include <functional>
namespace planeslate {
enum class TransferPhase : unsigned {idle,receiving,verifying,activating,complete,failed,cancelled};
struct TransferProgress {TransferPhase phase=TransferPhase::idle;std::size_t received=0,total=0;unsigned checked=0,files=0;};
using TransferProgressSink=std::function<void(const TransferProgress&)>;
struct TransferProfile {
    std::uint64_t write_us=0, sync_us=0, flush_us=0, fsync_us=0, verify_us=0, boundary_us=0;
    std::size_t writes=0, bytes=0, files=0;
};
inline std::uint64_t transfer_clock(){
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
}
