#pragma once
#include <atomic>
#include <cstdint>
#include <cstddef>

namespace planeslate::esp::mini_diag {
// Numeric, allocation-free observations. No coordinates, URLs, keys or identifiers.
enum class Lane : unsigned { main, touch, peer, data, network, selection, handoff, count };
enum class Phase : unsigned { idle, setup, ui, live, navigation, poll, status, contacts,
    acknowledge, peer_query, storage, update, traffic, tracking, overview, reports,
    queued, request, dns, connect, tls, response, body, complete,
    update_open, update_available, update_read, update_write, update_verify, update_cleanup, count };
enum class Counter : unsigned { polls, status_error, data_error, ack_error, ready,
    no_ready, pressed, released, invalid_contacts, jobs, completed, drops, count };
struct Observation { std::uint32_t phase, since, sequence, stack; };
struct State {
    struct Slot {
        std::atomic<std::uint32_t> phase{0}, since{0}, sequence{0}, stack{0};
    };
    Slot lanes[static_cast<unsigned>(Lane::count)];
    std::atomic<std::uint32_t> counters[static_cast<unsigned>(Counter::count)]{};
    std::atomic<std::uint32_t> last_i2c{0}, last_frame{0}, flags{0};
    void mark(Lane lane,Phase phase,std::uint32_t now,std::uint32_t stack=0) {
        auto& s=lanes[static_cast<unsigned>(lane)];
        s.since.store(now,std::memory_order_relaxed);
        s.phase.store(static_cast<unsigned>(phase),std::memory_order_relaxed);
        if(stack)s.stack.store(stack,std::memory_order_relaxed);
        s.sequence.fetch_add(1,std::memory_order_relaxed);
    }
    Observation read(Lane lane) const {
        const auto& s=lanes[static_cast<unsigned>(lane)];
        return {s.phase.load(std::memory_order_relaxed),s.since.load(std::memory_order_relaxed),
            s.sequence.load(std::memory_order_relaxed),s.stack.load(std::memory_order_relaxed)};
    }
    void add(Counter counter) { counters[static_cast<unsigned>(counter)].fetch_add(1,std::memory_order_relaxed); }
};
#if (defined(PLANESLATE_MINI_DIAGNOSTICS) && defined(PLANESLATE_MINI)) || (defined(PLANESLATE_PLUS_DIAGNOSTICS) && defined(PLANESLATE_PLUS))
static_assert(std::atomic<std::uint32_t>::is_always_lock_free,"Diagnostics must not acquire application locks");
#endif
constexpr std::uint32_t age(std::uint32_t now,std::uint32_t since){return now-since;}
}
