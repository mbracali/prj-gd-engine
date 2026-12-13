#pragma once

#include <cstdint>
#include <deque>

// The engine's script generator (stage.md 2.2): three 32-bit words (x, a, c).
// Generator A serves GetRandomValue, random_range (op 0x30) and the camera
// filter; generator B random_range2 (op 0x38). Both are seeded with
// kStartSeed at start-up.
class ScriptRandom {
public:
    static constexpr uint32_t kStartSeed = 107482099;

    explicit ScriptRandom(uint32_t s = kStartSeed) { seed(s); }
    void seed(uint32_t s) { x_ = s, a_ = 314159265u, c_ = 178453311u; }

    // One draw for a range of n values: a value in [0, n - 1].
    // The battle picks a revision 2 tape records (tapes.md "Random column
    // revisions": `gen:<value>@attack`, `gen:<value>@string`).
    enum class Pick { Attack, String };
    // One battle pick: a replay's recorded value of that kind first (the
    // line's next unused one), else a draw.
    int32_t pick(Pick kind, int32_t n) {
        std::deque<int32_t>& f = kind == Pick::Attack ? feedAttack_ : feedString_;
        if (!f.empty()) {
            const int32_t v = f.front();
            f.pop_front();
            return v;
        }
        return draw(n);
    }
    bool fed(Pick kind) const { return !(kind == Pick::Attack ? feedAttack_ : feedString_).empty(); }

    int32_t draw(int32_t n) {
        x_ = a_ * x_ + c_;
        a_ = (a_ ^ x_) + uint32_t(int32_t(x_) >> 4);
        c_ = c_ + uint32_t(int32_t(x_) >> 3) - 269488144u;
        // ((x AND 65535) x n) as a signed 32-bit product, shifted right by 16.
        return int32_t((x_ & 0xFFFFu) * uint32_t(n)) >> 16;
    }

    // The three words (GetRandomSeeds / SetRandomSeeds keep them).
    void state(uint32_t& x, uint32_t& a, uint32_t& c) const { x = x_, a = a_, c = c_; }
    void setState(uint32_t x, uint32_t a, uint32_t c) { x_ = x, a_ = a, c_ = c; }
    // --replay: the values the next picks of each kind return (one line's
    // `gen` values; the unused ones are dropped when the next line's are set).
    void setFeed(std::deque<int32_t> attack, std::deque<int32_t> string) {
        feedAttack_ = std::move(attack), feedString_ = std::move(string);
    }

private:
    uint32_t x_ = 0, a_ = 0, c_ = 0;
    std::deque<int32_t> feedAttack_, feedString_;
};
