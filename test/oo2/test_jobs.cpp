/**
 * @file test_jobs.cpp
 * @brief OOGS's jobs (gs/gsj.h, oogs issue 23, step G1 of the oocs wiki's "OODOS threads and OOGS jobs") on the
 * emulated OO-2's dual-816 card, under OODOS 2.17 at oogs's OODOS_PIN (oodos's test/oo2 rig): the design's tests 16
 * to 20, a view drawn in parts by gsr_cols_at the same on one CPU and two, each part run once, gsj_wait returning
 * only after the last part, parts on one locked surface meeting a new height together, and gsj_close leaving the
 * game's own threads; and the measurement. By GSJ.816 and GSJH.816 (progs/gsj.c) linked with oogs.lib.
 * @copyright Copyright (c) 2026 Jefferson J. Hunt (MIT)
 *
 * Kit oo2/0.16 (the dual-816 card; its video card's firmware is 1.1, as oo2/0.15's), CPU 1 on unless a case says,
 * booted from OOGS's card to the main screen's shell. No case uses time: where the test must hold a thread, the thread
 * spins in its own code on a byte (a hold) that the test writes through the emulator's memory, and the test waits on
 * what the program says, on its bytes, or on a kernel record's state, with a bound only so that a fault ends it. The
 * emulator runs the two CPUs cycle by cycle (ooe-6502's interleave), so a race at one cycle can show.
 */

#include "kernel_rig.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

using namespace oodos_rig;

namespace
{
    const std::string GS_CARD = OOGS_CARD;
    const std::string KIT_16 = OOGS_OO2_KIT_16;
    const std::string OLD_CARD = OOGS_OLDCARD, OLD_KIT = OOGS_OLD_KIT;
    // kernel.inc's at OODOS_PIN (oodos's test_oo2_threads's): a record's fields, its states and flags, TH_WAIT's tag
    // (26 from OODOS 2.18, whose WQ_AP, the OO-AP's lock, comes before it; 25 in 2.17).
    constexpr unsigned PR_ID = 2, PR_STATE = 3, PR_FLAGS = 5, PR_WAITQ = 58, K_PROCS = 64;
    constexpr uint8_t PS_RUNNING = 1, PS_READY = 3, PS_SLEEP = 4, PF_THREAD = 0x08, WQ_ADDR = 26;
    constexpr unsigned FRAMES = 30, PARTS = 8, ROUNDS = 20, GSJ_PARTS = 64;

    /// Kit oo2/0.16 with CPU 1 as `cpu1` says, at the main screen's shell (GS's display is the main screen's).
    struct Jobs : Boot
    {
        explicit Jobs(bool cpu1 = true) : Boot(card_media(GS_CARD), KIT_16, cpu1)
        {
            REQUIRE(prompt(*this));
            main_screen = screen_log = true;
            REQUIRE(screen_ready(*this));
        }

        uint8_t at8(uint32_t a) const { return rig.peek_physical(a); }

        /// The number GSJ said after "gsj: WHAT " (the last such line), or -1 if it said none.
        long value(const std::string &what) const
        {
            const std::string key = "gsj: " + what + " ";
            const size_t at = out.rfind(key);
            if (at == std::string::npos || at + key.size() >= out.size() || out[at + key.size()] < '0' ||
                out[at + key.size()] > '9')
            {
                std::printf("  no \"%s\" and a number in:\n%s\n", key.c_str(), out.c_str());
                return -1;
            }
            return std::stol(out.substr(at + key.size()));
        }
        /// The two numbers after "gsj: WHAT " (the last such line).
        std::pair<long, long> pair(const std::string &what) const
        {
            const std::string key = "gsj: " + what + " ";
            const size_t at = out.rfind(key);
            long a = -1, b = -1;
            if (at == std::string::npos ||
                std::sscanf(out.c_str() + at + key.size(), "%ld %ld", &a, &b) != 2)
                std::printf("  no \"%s\" and two numbers in:\n%s\n", key.c_str(), out.c_str());
            return {a, b};
        }
        /// Where GSJ says its bytes are (its "GSJ: at ..." line), once it has said them.
        std::map<std::string, uint32_t> where()
        {
            const bool got = run_until(*this, [&] { return !addresses(out, "GSJ").empty(); }, 60000);
            if (!got)
                std::printf("  no \"GSJ: at\" line in:\n%s\n", out.c_str());
            REQUIRE(got);
            return addresses(out, "GSJ");
        }
        /// The byte at `a` is `v`, within the bound.
        bool byte_is(uint32_t a, uint8_t v, const char *what)
        {
            const bool ok = run_until(*this, [&] { return at8(a) == v; }, 60000);
            if (!ok)
                std::printf("  %s never %u (it is %u); GSJ said:\n%s\n", what, v, at8(a), out.c_str());
            return ok;
        }
        /// GSJ's end: "closed" and the prompt; a fault (the shell's "ended by") fails it at once.
        void closed(unsigned limit_ms = 600000)
        {
            const bool got = run_until(*this, [&] {
                return out.find("gsj: closed\r\n") != std::string::npos || out.find(": ended by") != std::string::npos;
            }, limit_ms);
            if (!got || out.find("gsj: closed\r\n") == std::string::npos)
                std::printf("  no \"gsj: closed\" in:\n%s\n", out.c_str());
            REQUIRE(got && out.find("gsj: closed\r\n") != std::string::npos);
            REQUIRE(prompt(*this));
            CHECK(out.find("GSJ: exit code") == std::string::npos);
        }
        /// The live thread records (not the main one) of the program whose main record is `main`.
        unsigned threads_of(uint32_t main) const
        {
            unsigned n = 0;
            const uint8_t id = at8(main + PR_ID);
            for (unsigned i = 1; i <= K_PROCS; ++i)
            {
                const uint32_t r = record(*this, i);
                const uint8_t st = at8(r + PR_STATE);
                n += r != main && at8(r + PR_ID) == id && (at8(r + PR_FLAGS) & PF_THREAD) &&
                     (st == PS_RUNNING || st == PS_READY || st == PS_SLEEP);
            }
            return n;
        }
    };

    /// GSJ view's frames, booted with CPU 1 as `cpu1` says: the frames' sums, in order, and the CPUs it said.
    std::vector<long> frames(bool cpu1, long &cpus)
    {
        Jobs m(cpu1);
        command(m, "GSJ view");
        m.closed();
        cpus = m.value("cpus");
        CHECK(m.value("errors") == 0);
        std::vector<long> sums;
        for (unsigned k = 0; k < FRAMES; ++k)
        {
            const std::string key = "gsj: frame " + std::to_string(k) + " ";
            const size_t at = m.out.find(key);
            sums.push_back(at == std::string::npos ? -1 : std::stol(m.out.substr(at + key.size())));
        }
        return sums;
    }
} // namespace

// 16. Guards parts missed, run twice or run differently on two CPUs: the same 30 frames drawn in 8 parts by
// gsr_cols_at, with CPU 1 on (a worker) and off (gsj_wait runs every part in turn).
TEST(jobs_give_the_same_frames_on_one_and_two_cpus)
{
    long cpus2 = 0, cpus1 = 0;
    const std::vector<long> two = frames(true, cpus2);
    const std::vector<long> one = frames(false, cpus1);
    CHECK(cpus2 == 2);
    CHECK(cpus1 == 1);
    unsigned differ = 0;
    for (unsigned k = 0; k < FRAMES; ++k)
    {
        CHECK(two[k] > 0);          // drawn: a frame of 0s sums to 0
        if (two[k] != one[k])
            std::printf("  frame %u: %ld on two CPUs, %ld on one\n", k, two[k], one[k]);
        CHECK(two[k] == one[k]);
        differ += k && two[k] != two[k - 1];
    }
    CHECK(differ > 0);              // the frames aren't one frame 30 times
}

// 17. Guards a claim that lets two take a part, or none, and a batch on the stack that can't sleep (RT-9): 20 rounds
// of 64 parts, each adding 1 to its own byte, a local batch, on one CPU and two.
TEST(each_part_runs_once)
{
    for (const bool cpu1 : {true, false})
    {
        Jobs m(cpu1);
        command(m, "GSJ parts");
        const auto a = m.where();
        CHECK(a.at("batch") < 0x10000);     // a local: on the main thread's stack, in bank 0
        m.closed();
        CHECK(m.value("cpus") == (cpu1 ? 2 : 1));
        CHECK(m.value("parts ones") == long(ROUNDS * GSJ_PARTS));
        CHECK(m.value("parts others") == 0);
        CHECK(m.out.find("gsj: not done") == std::string::npos);
    }
}

// 18. Guards a join that returns early: a worker's part held, the main thread runs the others and sleeps in TH_WAIT
// (its record asleep on WQ_ADDR) with the sample's done byte 0; released, gsj_wait returns with every part's byte set.
TEST(wait_returns_only_after_every_part)
{
    Jobs m;
    command(m, "GSJ wait");
    const auto a = m.where();
    REQUIRE(m.value("cpus") == 2);
    CHECK(a.at("batch") < 0x10000);
    REQUIRE(m.byte_is(a.at("stage"), 1, "the worker's part's stage"));
    uint32_t main = 0;
    const bool asleep = run_until(m, [&] {
        main = program(m, "GSJ");
        return main && m.at8(main + PR_STATE) == PS_SLEEP && m.word(main + PR_WAITQ) == WQ_ADDR;
    }, 60000);
    if (!asleep)
        std::printf("  GSJ's main record never asleep on WQ_ADDR; it said:\n%s\n", m.out.c_str());
    REQUIRE(asleep);
    CHECK(m.at8(a.at("done")) == 0);
    unsigned set = 0;
    for (unsigned p = 0; p < PARTS; ++p)
        set += m.at8(a.at("parts") + p);
    CHECK(set == PARTS - 1);                // every part but the held one
    CHECK(m.out.find("gsj: wait parts") == std::string::npos);
    m.rig.poke_physical(a.at("go"), 1);
    m.closed();
    CHECK(m.value("wait parts") == long(PARTS));
    CHECK(m.at8(a.at("done")) == 1);
}

// 19. Guards jobs breaking the surface table's counts (RT-7), a half-made scaler entry used on the other CPU, and a
// scaler made twice (RT-8): 8 parts into one locked GSS_BANK surface, parts 0 and 1 meeting the same new height; the
// first to read its entry's bank held between the walk's two reads while part 1 makes it, then released.
TEST(parts_on_one_locked_surface)
{
    Jobs m;
    command(m, "GSJH lock");
    const auto a = m.where();
    REQUIRE(m.value("cpus") == 2);
    const uint32_t hold = a.at("hold");
    REQUIRE(m.byte_is(hold + 2, 0x80, "the walk's hold"));     // a part held, its entry's first read done
    CHECK(m.at8(a.at("parts") + 1) == 0);
    m.rig.poke_physical(a.at("p1go"), 1);                        // part 1: makes the height and draws
    REQUIRE(m.byte_is(a.at("parts") + 1, 1, "part 1's byte"));
    CHECK(m.at8(a.at("parts") + 0) == 0);                        // part 0 still held
    m.rig.poke_physical(hold + 3, 1);
    m.closed();
    CHECK(m.value("errors") == 0);
    const long heights = m.value("lock heights");
    if (heights != 5)
        std::printf("  %ld heights made, not 5:\n%s\n", heights, m.out.c_str());
    CHECK(heights == 5);                    // the four made before and the new one, once
    CHECK(m.value("lock heights1") == 5);
    const auto before = m.pair("lock before"), after = m.pair("lock after");
    CHECK(before.first == 1);
    CHECK(after == before);                 // the surface's locks and address as the main thread left them
    const long sum = m.value("lock sum");
    CHECK(sum > 0);
    CHECK(sum == m.value("lock sum1"));     // the frame the main thread alone draws
}

// 20. Guards gsj_close waiting for, or collecting, threads that aren't its own (RT2-1): the game's own thread spins on
// its hold through gsj_open, a batch and gsj_close; gsj_close returns while it runs, and the game's thrd_join of it
// gets its code once it is released.
TEST(gsj_close_leaves_the_games_own_threads)
{
    Jobs m;
    command(m, "GSJ close");
    const auto a = m.where();
    REQUIRE(m.byte_is(a.at("stage"), 1, "the game's thread's stage"));
    const bool back = m.until("gsj: close returned\r\n", 120000);
    if (!back)
        std::printf("  gsj_close never returned; GSJ said:\n%s\n", m.out.c_str());
    REQUIRE(back);
    CHECK(m.value("cpus") == 2);
    // The whole "close game" line, to its end, before its value is read (oogs issue 31: run 147 read it half come)
    REQUIRE(m.until("gsj: close game ", 120000));
    REQUIRE(m.until("\r\n", 120000));
    CHECK(m.value("close game") == 1);
    const uint32_t main = program(m, "GSJ");
    REQUIRE(main != 0);
    CHECK(m.threads_of(main) == 1);         // the game's, still alive; gsj_'s worker joined
    CHECK(m.out.find("gsj: close code") == std::string::npos);
    m.rig.poke_physical(a.at("go"), 1);
    m.closed();
    CHECK(m.value("close code") == 42);
    CHECK(m.out.find("gsj: close no join") == std::string::npos);
}

// (oogs issue 31, R30-1) Guards a batch begun again while still out, after a game polled it with gsj_done: without
// gsj_begin's wait, the next gsj_go runs its parts on the caller and then again on the workers, and `left` wraps, so
// gsj_wait sleeps for ever. A part run twice sets GSJ's byte `twice`, which ends the wait at once.
TEST(gsj_begin_on_a_batch_still_out_waits_for_it)
{
    Jobs m;
    command(m, "GSJ again");
    const auto a = m.where();
    const uint32_t twice = a.at("twice");
    const bool end = run_until(m, [&] {
        return m.at8(twice) || m.out.find("gsj: closed\r\n") != std::string::npos ||
               m.out.find(": ended by") != std::string::npos;
    }, 600000);
    if (!end || m.at8(twice))
        std::printf("  twice %u; GSJ said:\n%s\n", m.at8(twice), m.out.c_str());
    REQUIRE(m.at8(twice) == 0);
    m.closed();
    CHECK(m.value("cpus") == 2);
    CHECK(m.value("again ones") == long(2 * PARTS));
    CHECK(m.value("again others") == 0);
}

// (oogs issue 31, R30-2) Guards a game on an OODOS before 2.17 stopping on gsj_open's error instead of running every
// part on one CPU: OODOS 2.16's released card (the assets site's, at test/oo2/oodos-2.16-card.pin, with GSJ.816
// added), two CPUs, no thread calls. On COM1: the 2.16 kernel's labels aren't the rig's, so not its main screen.
TEST(gsj_open_on_an_oodos_without_threads_starts_none)
{
    Boot m(card_media(OLD_CARD), OLD_KIT, true);
    REQUIRE(prompt(m));
    command(m, "GSJ old");
    const bool got = run_until(m, [&] {
        return m.out.find("gsj: closed\r\n") != std::string::npos || m.out.find(": ended by") != std::string::npos;
    }, 120000);
    if (!got || m.out.find("gsj: closed\r\n") == std::string::npos)
        std::printf("  no \"gsj: closed\" in:\n%s\n", m.out.c_str());
    const bool two = m.out.find("gsj: old os cpus 2\r\n") != std::string::npos;
    if (!two)
        std::printf("  OODOS 2.16 didn't say two CPUs:\n%s\n", m.out.c_str());
    REQUIRE(two);                           // (else gsj_open(0) asks for no worker, and this tests nothing)
    const bool ok = m.out.find("gsj: old open 0\r\n") != std::string::npos;
    if (!ok)
        std::printf("  gsj_open(0) wasn't GS_OK:\n%s\n", m.out.c_str());
    CHECK(ok);                              // GS_OK, no worker
    CHECK(m.out.find("gsj: cpus 1\r\n") != std::string::npos);
    CHECK(m.out.find("gsj: old ones 8\r\n") != std::string::npos);
    REQUIRE(got);
}

// The sample's speedup on two CPUs (OODOS_MEASURE=1): the view's 30 frames drawn by the main thread alone and by the
// jobs, every height made first. Printed, checked by nothing.
MEASURE(jobs_speedup_measured)
{
    Jobs m;
    command(m, "GSJ speed");
    m.closed(1200000);
    const long one = m.value("time one ms"), jobs = m.value("time jobs ms");
    std::printf("  cpus %ld: 30 frames of 160 posts in 8 parts: one thread %ld ms, jobs %ld ms", m.value("cpus"), one,
                jobs);
    if (one > 0 && jobs > 0)
        std::printf(", %.2f times", double(one) / double(jobs));
    std::printf(" (at %u Hz)\n", static_cast<unsigned>(m.rig.cpu_hz()));
}

// (oogs issue 31, R30-4) A worker's stack (OODOS_MEASURE=1): how deep GS's deepest path in a part goes, gsr_cols_at
// making every height of the view's first frame (the makers' lock, MEM_ALLOC, the scaler's emit). The worker's
// record's stack (PR_STACK, PR_STKSZ) filled with a pattern below the held part's local, its guard word left; the part
// released; the lowest byte changed found. Printed, checked by nothing.
MEASURE(worker_stack_measured)
{
    constexpr unsigned PR_STACK = 6, PR_STKSZ = 8;
    constexpr uint8_t FILL = 0xA5;
    Jobs m;
    command(m, "GSJ stack");
    const auto a = m.where();
    REQUIRE(m.value("cpus") == 2);
    REQUIRE(m.byte_is(a.at("stage"), 1, "the worker's part's stage"));
    const uint32_t main = program(m, "GSJ");
    REQUIRE(main != 0);
    uint32_t rec = 0;
    const uint8_t id = m.at8(main + PR_ID);
    for (unsigned i = 1; i <= K_PROCS && !rec; ++i)
    {
        const uint32_t r = record(m, i);
        if (r != main && m.at8(r + PR_ID) == id && (m.at8(r + PR_FLAGS) & PF_THREAD))
            rec = r;
    }
    REQUIRE(rec != 0);
    const uint32_t lo = m.word(rec + PR_STACK), size = m.word(rec + PR_STKSZ), top = lo + size;
    const uint32_t sp = m.at8(a.at("sp")) | m.at8(a.at("sp") + 1) << 8 | m.at8(a.at("sp") + 2) << 16;
    std::printf("  the worker's stack: %06X to %06X (%u bytes); the held part's local at %06X\n", unsigned(lo),
                unsigned(top), unsigned(size), unsigned(sp));
    REQUIRE(sp > lo + 64);
    REQUIRE(sp < top);
    for (uint32_t p = lo + 2; p < sp - 32; ++p)     // (lo, lo + 1: the kernel's guard word)
        m.rig.poke_physical(p, FILL);
    m.rig.poke_physical(a.at("go"), 1);
    REQUIRE(m.byte_is(a.at("stage"), 2, "the main thread's stage"));
    uint32_t deepest = lo + 2;
    while (deepest < sp - 32 && m.at8(deepest) == FILL)
        ++deepest;
    std::printf("  used: %u bytes at the part's start (the worker's loop and take), %u at the deepest (gsr_cols_at "
                "making heights), %u of %u left\n", unsigned(top - sp), unsigned(top - deepest),
                unsigned(deepest - lo), unsigned(size));
    m.rig.poke_physical(a.at("go2"), 1);
    m.closed();
    CHECK(m.value("errors") == 0);
}

int main()
{
    std::printf("the test API %s, kit %s\n", ooe::test_api::version_string().c_str(), KIT_16.c_str());
    return oodos_test::run_all();
}
