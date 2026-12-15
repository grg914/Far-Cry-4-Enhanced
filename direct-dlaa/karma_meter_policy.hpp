#pragma once
// Pass 288: the HUD karma meter's rank loop (FC64 0x12c2b10), modelled so the
// mod can keep it finite. Pure functions, shared with the portable test.
//
// What the game does when the karma popup is off (meter slot 9, FC64
// 0x12e7240, returned false), with points p (unsigned, +0x144), rank r
// (+0x154), change d and the rank table T (cumulative, count n):
//     if r >= n: nothing
//     p += d                      (unsigned: a loss larger than p wraps)
//     s = step(r)
//     while p >= s: r += 1; p -= s; s = step(r)
// step(r) (FC64 0x144ced0) is 0 for r >= n, else T[r] - T[r-1] (T[0] for
// r = 0), negative read as 0. The loop ends only at a rank whose step is
// larger than what is left, so it never ends when p wrapped (huge) or when p
// reaches the sum of the steps left (no rank past the last).
//
// The fix keeps the loop's own arithmetic and only chooses the points the
// meter holds before the add, so that after it p is in [0, remaining - 1]:
// a loss below 0 shows an empty bar of the current rank, a gain past the
// last rank shows a full bar. The real karma (elsewhere in the game) is not
// touched.
#include <cstdint>

namespace fc4karma {

inline uint32_t step(const int32_t* table, uint32_t count, uint32_t rank) noexcept {
    if (!table || rank >= count) return 0;
    const int64_t s = rank ? int64_t(table[rank]) - int64_t(table[rank - 1]) : int64_t(table[rank]);
    return s > 0 ? (s > 0x7fffffff ? 0x7fffffffu : uint32_t(s)) : 0u;
}

// Sum of the steps from `rank` to the last rank.
inline int64_t remaining(const int32_t* table, uint32_t count, uint32_t rank) noexcept {
    int64_t sum = 0;
    for (uint32_t r = rank; r < count && r < 4096; ++r) sum += step(table, count, r);
    return sum;
}

enum class Action { none, setPoints, skip };
struct Decision { Action action{Action::none}; uint32_t points{}; int64_t target{}; };

// `points` and `rank` as the meter holds them before the game's add.
inline Decision decide(uint32_t points, int32_t delta, uint32_t rank, const int32_t* table, uint32_t count) noexcept {
    Decision d;
    if (!table || !count || count > 4096 || rank >= count) return d;  // the game skips the loop itself
    const int64_t left = remaining(table, count, rank);
    if (left <= 0) { d.action = Action::skip; return d; }              // no step left: no points can end it
    // A meter already broken (points read as a wrapped negative) counts as 0.
    const int64_t before = points >= 0x80000000u ? 0 : int64_t(points);
    int64_t after = before + int64_t(delta);
    if (after < 0) after = 0;
    if (after > left - 1) after = left - 1;
    d.target = after;
    const uint32_t store = uint32_t(uint64_t(after) - uint64_t(int64_t(delta)));  // the game's add gives `after` back
    if (store != points) { d.action = Action::setPoints; d.points = store; }
    return d;
}

// The game's loop with an iteration cap: false if it would not end.
inline bool simulate(uint32_t points, int32_t delta, uint32_t rank, const int32_t* table, uint32_t count,
                     uint32_t* outPoints = nullptr, uint32_t* outRank = nullptr, uint64_t cap = 1u << 16) noexcept {
    if (rank < count) {
        uint32_t p = points + uint32_t(delta);
        uint32_t s = step(table, count, rank);
        uint64_t n = 0;
        while (p >= s) {
            if (++n > cap) return false;
            ++rank; p -= s; s = step(table, count, rank);
        }
        points = p;
    }
    if (outPoints) *outPoints = points;
    if (outRank) *outRank = rank;
    return true;
}

} // namespace fc4karma
