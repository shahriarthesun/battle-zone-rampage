#pragma once
// Small, fast, seedable PRNG (xoshiro128**). Used by the simulation so that
// matches are reproducible from a seed (tests rely on this).

#include <cstdint>

namespace bzr {

class Rng {
public:
    explicit Rng(std::uint64_t seed = 0x9E3779B97F4A7C15ull) { reseed(seed); }

    void reseed(std::uint64_t seed) {
        // splitmix64 to expand the seed
        for (auto& s : m_s) {
            seed += 0x9E3779B97F4A7C15ull;
            std::uint64_t z = seed;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            s = static_cast<std::uint32_t>((z ^ (z >> 31)) & 0xFFFFFFFFu);
        }
        if ((m_s[0] | m_s[1] | m_s[2] | m_s[3]) == 0) m_s[0] = 1;
    }

    std::uint32_t next() {
        const std::uint32_t result = rotl(m_s[1] * 5, 7) * 9;
        const std::uint32_t t = m_s[1] << 9;
        m_s[2] ^= m_s[0];
        m_s[3] ^= m_s[1];
        m_s[1] ^= m_s[2];
        m_s[0] ^= m_s[3];
        m_s[2] ^= t;
        m_s[3] = rotl(m_s[3], 11);
        return result;
    }

    // [0, 1)
    float uniform() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * uniform(); }
    // [lo, hi] inclusive
    int rangeInt(int lo, int hi) {
        if (hi <= lo) return lo;
        const auto span = static_cast<std::uint32_t>(hi - lo + 1);
        return lo + static_cast<int>(next() % span);
    }
    bool chance(float p) { return uniform() < p; }

private:
    static std::uint32_t rotl(std::uint32_t x, int k) { return (x << k) | (x >> (32 - k)); }
    std::uint32_t m_s[4]{};
};

}  // namespace bzr
