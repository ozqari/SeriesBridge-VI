#pragma once
// Console frame-clock math (portable; the waitable-timer thread is not here).
//
// Clock facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/hle/d3d12x/frame.rs, GPL-2.0-only —
// independent implementation of the observed rules, no code copied;
// semantics as observed on Fortnite):
//   Slots 78-81: SetFrameIntervalX (e.g. 16 667 us), ScheduleFrameEventX
//     (type 0 origin, 1/2 further points; UNSCHEDULE flag 1), WaitFrameEventX
//     (WAIT_ALL 1, TOKEN_ON_TIMEOUT 2; hands a token at the origin),
//     PresentX names the flipped token, GetFrameStatisticsX reports
//     origin/flip times. Tokens start at 1; TOKEN_MASK keeps 48 bits.
//   parse_interval_override: trim; empty -> none; "uncapped"/"off"
//     (ASCII case-insensitive) -> 0; else u32 parse.
//   effective_clock_interval_us(requested, override): requested 0 -> none;
//     no override -> requested; override 0 -> none (uncapped); else
//     min(override, requested), at least 1000 us.
//   interval_valid(len_us, high_refresh): 8333 +/-9 and 25000 +/-25 need a
//     >= 119/120 Hz display; else 16667 +/-16, 33333 +/-34, 50000 +/-49,
//     66667 +/-67 (60/30/20/15 Hz with title rounding).
//   next_deadline(base, interval, offset, after): first = base + offset;
//     after < first -> first; else first + ((after-first)/interval+1)*interval;
//     interval <= 0 -> int64 max. ORIGIN_SEMAPHORE_MAX = 4 pending origins.
// Ancillary handle block: { u32 count; HANDLE* list @8; i32* signaled @0x10 }.
// Return codes: S_OK 0, S_FALSE 1, STARTED_CLOCK 0x10000000,
// E_FAIL 0x80004005, E_INVALIDARG 0x80070057.

#include <cstdint>
#include <optional>
#include <string>

namespace sb::frame {

inline constexpr int kTypes = 3;
inline constexpr int kOriginSemaphoreMax = 4;
inline constexpr std::uint32_t kWaitAll = 1;
inline constexpr std::uint32_t kTokenOnTimeout = 2;
inline constexpr std::uint32_t kUnschedule = 1;
inline constexpr std::uint64_t kTokenMask = 0xFFFF'FFFF'FFFFull;
inline constexpr std::uint64_t kFirstToken = 1;
inline constexpr std::int32_t kStartedClock = 0x10000000;
inline constexpr std::int32_t kEFail =
    static_cast<std::int32_t>(0x80004005u);
inline constexpr std::int32_t kEInvalidArg =
    static_cast<std::int32_t>(0x80070057u);

[[nodiscard]] std::optional<std::uint32_t> parse_interval_override(
    const std::string& raw);
[[nodiscard]] std::optional<std::uint32_t> effective_clock_interval_us(
    std::uint32_t requested_us, std::optional<std::uint32_t> override_us);
[[nodiscard]] bool interval_valid(std::uint32_t len_us, bool high_refresh);
[[nodiscard]] std::int64_t next_deadline(std::int64_t base,
                                         std::int64_t interval,
                                         std::int64_t offset,
                                         std::int64_t after);

}  // namespace sb::frame
