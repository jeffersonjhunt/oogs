/**
 * @file test_fixed.cpp
 * @brief OOGS's fixed point (gs/gsf.h, oogs issue 37) on the emulated OO-2, under OODOS at oogs's OODOS_PIN (oodos's
 * test/oo2 rig): gsf_mul's and gsf_div's answers against id Software's FixedMul and FixedDiv, computed here in 64-bit
 * arithmetic, in both of GS's builds: GSF.816 linked with oogs.lib (oocc's helpers) on the rig's kit, and GSFM.816,
 * built with cl65 -muldiv and linked with oogs-muldiv.lib (the NorthBridge's unit), on kit oo2/0.17, the first with
 * the unit (chipset revision 7). Both by progs/gsf.c.
 * @copyright Copyright (c) 2026 Jefferson J. Hunt (MIT)
 *
 * The operands are progs/gsf_cases.h's, made here the same way: every pair of its edges, then seeded pairs (the seed
 * said; OODOS_SEED picks another), a quarter of them on the clamp's line. The program holds after each round of its
 * arrays until the test has read them and written its go byte, so every wait is on a condition: a line said. The
 * measurement (OODOS_MEASURE=1) prints each call's cycles, taken from the machine's own clock, and checks none.
 */

#include "kernel_rig.h"

#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <string>

#include "gsf_cases.h"

using namespace oodos_rig;

namespace
{
    const std::string GS_CARD = OOGS_CARD;
    const std::string KIT_17 = OOGS_OO2_KIT_17;
    constexpr unsigned N = 1024;     // gsf.c's GSF_N: a round's pairs
    constexpr unsigned ROUNDS = 8;   // the edges' 1,225 pairs and 6,967 seeded
    constexpr int32_t MIN = INT32_MIN, MAX = INT32_MAX;

    /// id's FixedMul: the 64-bit product shifted right 16 (an arithmetic shift: the floor), its low 32 bits.
    int32_t fixed_mul(int32_t a, int32_t b)
    {
        return static_cast<int32_t>(static_cast<uint32_t>(static_cast<uint64_t>((int64_t{a} * b) >> 16)));
    }
    /// id's FixedDiv: its clamp on abs() as its C has it (abs(INT_MIN) is INT_MIN, so it is negative), then
    /// (a << 16) / b, toward 0. Where id's has no answer (DOOM stops: a is INT_MIN and b is 0, or the quotient is
    /// outside 32 bits), gs/gsf.h gives the clamp's.
    int32_t fixed_div(int32_t a, int32_t b)
    {
        const auto cabs = [](int32_t x) { return x < 0 ? static_cast<int32_t>(0u - static_cast<uint32_t>(x)) : x; };
        const int32_t clamp = (a ^ b) < 0 ? MIN : MAX;
        if ((cabs(a) >> 14) >= cabs(b) || b == 0)
            return clamp;
        const int64_t q = int64_t{a} * 65536 / b;
        return q < MIN || q > MAX ? clamp : static_cast<int32_t>(q);
    }

    struct Fixed : Boot
    {
        explicit Fixed(const std::string &kit) : Boot(card_media(GS_CARD), kit) { REQUIRE(prompt(*this)); }
        uint32_t at32(uint32_t a) const
        {
            return rig.peek_physical(a) | uint32_t{rig.peek_physical(a + 1)} << 8 |
                   uint32_t{rig.peek_physical(a + 2)} << 16 | uint32_t{rig.peek_physical(a + 3)} << 24;
        }
    };

    /// `prog` (GSF or GSFM) on `kit`, its stream from `seed`: every answer checked, the first few wrong said. The
    /// pairs checked, or 0 if the run didn't end.
    unsigned long exact(const std::string &prog, const std::string &kit, uint32_t seed, unsigned long &wrong)
    {
        Fixed m(kit);
        const auto at = start_at(m, prog + " run " + std::to_string(seed) + " " + std::to_string(ROUNDS), "GSF");
        const unsigned long edges = GSF_EDGES * GSF_EDGES;
        uint32_t s = seed;
        unsigned long k = 0;
        wrong = 0;
        for (unsigned r = 1; r <= ROUNDS; ++r)
        {
            if (!m.until("gsf: round " + std::to_string(r) + "\r\n", 120000))
                return 0;
            for (unsigned i = 0; i < N; ++i, ++k)
            {
                uint32_t a, b;
                if (k < edges)
                {
                    a = gsf_edges[k / GSF_EDGES];
                    b = gsf_edges[k % GSF_EDGES];
                }
                else
                    gsf_pair(&s, &a, &b);
                const uint32_t ga = m.at32(at.at("a") + 4 * i), gb = m.at32(at.at("b") + 4 * i);
                const int32_t x = static_cast<int32_t>(a), y = static_cast<int32_t>(b);
                const int32_t gm = static_cast<int32_t>(m.at32(at.at("m") + 4 * i));
                const int32_t gd = static_cast<int32_t>(m.at32(at.at("d") + 4 * i));
                if (ga != a || gb != b)
                {
                    if (++wrong <= 10)
                        std::printf("  %s: pair %lu is %08" PRIX32 " %08" PRIX32 ", not %08" PRIX32 " %08" PRIX32 "\n",
                                    prog.c_str(), k, ga, gb, a, b);
                    continue;
                }
                if (gm != fixed_mul(x, y) && ++wrong <= 10)
                    std::printf("  %s: gsf_mul(%" PRId32 ", %" PRId32 ") is %" PRId32 ", not %" PRId32 "\n",
                                prog.c_str(), x, y, gm, fixed_mul(x, y));
                if (gd != fixed_div(x, y) && ++wrong <= 10)
                    std::printf("  %s: gsf_div(%" PRId32 ", %" PRId32 ") is %" PRId32 ", not %" PRId32 "\n",
                                prog.c_str(), x, y, gd, fixed_div(x, y));
            }
            m.rig.poke_physical(at.at("go"), static_cast<uint8_t>(r));
        }
        if (!m.until("gsf: done\r\n", 60000) || !prompt(m))
            return 0;
        CHECK(m.out.find("GSF: exit code") == std::string::npos);
        return k;
    }

    /// The measurement of `prog` on `kit`: each call's cycles, the empty call's taken off.
    void measured(const std::string &prog, const std::string &kit)
    {
        Fixed m(kit);
        command(m, prog + " time 16");
        REQUIRE(m.until("gsf: timed\r\n", 1200000));
        const double hz = m.rig.cpu_hz();
        double none = 0;
        std::printf("  %s, kit %s, at %u Hz\n", prog.c_str(), kit.c_str(), static_cast<unsigned>(hz));
        for (const char *what : {"none", "mul", "div"})
        {
            const std::string key = std::string("gsf: time ") + what + " calls ";
            const size_t at = m.out.find(key);
            unsigned long calls = 0, ms = 0;
            REQUIRE(at != std::string::npos);
            REQUIRE(std::sscanf(m.out.c_str() + at + key.size(), "%lu ms %lu", &calls, &ms) == 2);
            const double cyc = ms * hz / 1000.0 / calls;
            if (std::string(what) == "none")
                none = cyc;
            else
                std::printf("  gsf_%s: %7.0f cycles a call (%7.0f with the loop's)\n", what, cyc - none, cyc);
        }
        REQUIRE(prompt(m));
    }
} // namespace

// Guards the service's answer differing from id's FixedMul or FixedDiv (the clamp, negatives, the floor), in either
// build: oogs.lib's by oocc's helpers, and oogs-muldiv.lib's on the NorthBridge's unit (kit oo2/0.17).
TEST(gsf_mul_div_exact)
{
    const uint32_t seed = oodos_test::seed(1);
    for (const auto &[prog, kit] : {std::pair<std::string, std::string>{"GSF", KIT},
                                    std::pair<std::string, std::string>{"GSFM", KIT_17}})
    {
        unsigned long wrong = 0;
        const unsigned long n = exact(prog, kit, seed ? seed : 1, wrong);
        std::printf("  %s on %s: %lu pairs, %lu wrong\n", prog.c_str(), kit.c_str(), n, wrong);
        CHECK(n == ROUNDS * N);
        CHECK(wrong == 0);
    }
}

// The machine's cycles for a call of each, in each build: a measurement (OODOS_MEASURE=1), printed, never a guard.
MEASURE(gsf_calls_measured)
{
    measured("GSF", KIT);
    measured("GSFM", KIT_17);
}

int main()
{
    std::printf("the test API %s, kits %s and %s\n", ooe::test_api::version_string().c_str(), KIT.c_str(),
                KIT_17.c_str());
    return oodos_test::run_all();
}
