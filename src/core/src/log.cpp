// SPDX-License-Identifier: Apache-2.0
//
// The logging facade's state: the installed sink and the level threshold (frost/core/log.hpp).

#include "frost/core/log.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace frost::log {
namespace {

// constinit: no dynamic initialisation (startup hygiene, PLAN.md 2.1).
// g_sinkLock is a constinit reader-writer lock (bit 31 = writer active/draining, bits 0..30 =
// active readers) so setSink() drains all in-flight writeRecord()/flush() calls before returning
// the previous sink, preventing shutdown UAF without dynamic static initialization.
constexpr std::uint32_t kWriterBit = std::uint32_t{1} << 31;
constinit std::atomic<ISink*> g_sink{nullptr};
constinit std::atomic<std::uint32_t> g_sinkLock{0};
constinit std::atomic<Level> g_level{Level::Info};
constinit thread_local bool t_inSink = false;

struct SinkReadGuard {
    bool acquired = false;
    ISink* sink = nullptr;

    SinkReadGuard() noexcept {
        if (t_inSink) {
            return;
        }
        std::uint32_t state = g_sinkLock.load(std::memory_order_relaxed);
        for (;;) {
            if ((state & kWriterBit) != 0) {
                g_sinkLock.wait(state, std::memory_order_relaxed);
                state = g_sinkLock.load(std::memory_order_relaxed);
                continue;
            }
            if (g_sinkLock.compare_exchange_weak(state, state + 1, std::memory_order_acquire,
                                                 std::memory_order_relaxed)) {
                acquired = true;
                t_inSink = true;
                sink = g_sink.load(std::memory_order_acquire);
                return;
            }
        }
    }

    ~SinkReadGuard() {
        if (acquired) {
            t_inSink = false;
            const std::uint32_t prev = g_sinkLock.fetch_sub(1, std::memory_order_release);
            if (prev == (kWriterBit | 1U)) {
                g_sinkLock.notify_all();
            }
        }
    }
    SinkReadGuard(const SinkReadGuard&) = delete;
    SinkReadGuard& operator=(const SinkReadGuard&) = delete;
};

constexpr std::array<std::string_view, 7> kNames{"trace", "debug", "info", "warn", "error", "critical", "off"};

[[nodiscard]] char lower(char c) noexcept { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

[[nodiscard]] bool equalsIgnoringCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lower(a[i]) != lower(b[i])) {
            return false;
        }
    }
    return true;
}

} // namespace

std::string_view toString(Level level) noexcept {
    const auto index = static_cast<std::size_t>(level);
    return index < kNames.size() ? kNames[index] : std::string_view("?");
}

bool parseLevel(std::string_view text, Level& out) noexcept {
    for (std::size_t i = 0; i < kNames.size(); ++i) {
        if (equalsIgnoringCase(text, kNames[i])) {
            out = static_cast<Level>(i);
            return true;
        }
    }
    if (equalsIgnoringCase(text, "warning")) {
        out = Level::Warn;
        return true;
    }
    return false;
}

ISink* setSink(ISink* sink) noexcept {
    // Acquire exclusive writer access so no new readers enter while draining previous callers.
    std::uint32_t state = g_sinkLock.load(std::memory_order_relaxed);
    for (;;) {
        if ((state & kWriterBit) != 0) {
            g_sinkLock.wait(state, std::memory_order_relaxed);
            state = g_sinkLock.load(std::memory_order_relaxed);
            continue;
        }
        if (g_sinkLock.compare_exchange_weak(state, state | kWriterBit, std::memory_order_acq_rel,
                                             std::memory_order_relaxed)) {
            break;
        }
    }
    ISink* const previous = g_sink.exchange(sink, std::memory_order_acq_rel);
    // Drain all readers that acquired before the writer bit was set.
    state = g_sinkLock.load(std::memory_order_acquire);
    while ((state & ~kWriterBit) != 0) {
        g_sinkLock.wait(state, std::memory_order_acquire);
        state = g_sinkLock.load(std::memory_order_acquire);
    }
    g_sinkLock.fetch_and(~kWriterBit, std::memory_order_release);
    g_sinkLock.notify_all();
    return previous;
}

void setLevel(Level level) noexcept { g_level.store(level, std::memory_order_relaxed); }

Level level() noexcept { return g_level.load(std::memory_order_relaxed); }

bool enabled(Level level) noexcept {
    // Budget: B5. Level::Off is never enabled, even with the threshold at Off.
    return level != Level::Off && level >= g_level.load(std::memory_order_relaxed);
}

void writeRecord(Level level, std::string_view category, std::string_view message) noexcept {
    if (!enabled(level)) {
        return;
    }
    const SinkReadGuard guard;
    if (guard.sink != nullptr) {
        guard.sink->write(level, category, message);
    }
}

void flush() noexcept {
    const SinkReadGuard guard;
    if (guard.sink != nullptr) {
        guard.sink->flush();
    }
}

} // namespace frost::log
