/**
 * @file test_ap.cpp
 * @brief OOGS's OO-AP jobs (gs/gsa.h, oogs issue 17, step G5d of the oocs wiki's "oogs-g5-plan") on the emulated
 * OO-2 with the OO-AP fitted (the test API's set_ooap), under OODOS at oogs's OODOS_PIN (2.18's group $15 interface
 * 2), by GSA.APP (progs/gsa.c, with ooap's example overlay, EXAMPLE.MC, and BAD.MC beside it) linked with oogs.lib;
 * and gs_caps with no card, and on OODOS 2.16's released card (GSA.816 added to it).
 * @copyright Copyright (c) 2026 Jefferson J. Hunt (MIT)
 *
 * Booted to the shell on COM1. Every result is compared by content, the values with a model of the jobs computed
 * here; no case uses time: GSA's holds are bytes the test writes through the emulator's memory once it has read what
 * it reads, and every wait is for what GSA says, with a bound only so that a fault ends it.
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
    const std::string OLD_CARD = OOGS_OLDCARD, OLD_KIT = OOGS_OLD_KIT;
    // The OO-AP's block (module 5) and its protocol registers (oodos's test_oo2_ooap's).
    constexpr uint32_t OOAP = 0xF85000, DP_FWVER = 0x08A, DP_FEATURES = 0x098, CONTROL = 0x03;
    constexpr uint8_t MODULE = 5;
    // gs.h's caps and errors; the card's statuses (the host contract's, and the device protocol's).
    constexpr long GSC_OOAP = 0x0400, GSC2_APJOB = 0x0002;
    constexpr long GSERR_BADARG = 2, GSERR_IO = 9, GSERR_UNSUPP = 0x17, GSERR_NODEV = 0x18, GSERR_INIT = 0x81,
                   GSERR_STATE = 0x82;
    constexpr long E_NOUCODE = 0x45, DP_E_HANDLE = 3, DP_E_DATA = 6, UR_CRC = 5, NONE = 0xFFFF;
    constexpr long APF_CARD = 1, APF_HELD = 2, APF_MINE = 4;
    constexpr unsigned BIG = 8192;

    /// The kit booted from OOGS's card (or `card` on `kit`), with the OO-AP fitted or not, at COM1's shell.
    struct Ap : Boot
    {
        explicit Ap(bool ooap = true, const std::string &card = GS_CARD, const std::string &kit = KIT)
            : Boot(card_media(card), kit)
        {
            if (ooap)
            {
                rig.set_ooap(true);
                if (!rig.load_kit(kit) || !rig.insert_sd(card_media(card)) || !rig.add_labels(LABELS))
                {
                    std::printf("  %s\n", rig.error().c_str());
                    REQUIRE(false);
                }
            }
            REQUIRE(prompt(*this));
        }

        /// The card's register, as the CPU reads it.
        uint8_t reg(uint32_t offset) const { return rig.peek_cpu(OOAP + offset); }
        /// The kernel's holder of the card (ooap.s's ap_own: its process ID, 0 none).
        uint8_t owner() const
        {
            const auto a = rig.label_long("ap_own");
            if (!a)
                std::printf("  no label ap_own\n");
            REQUIRE(a.has_value());
            return rig.peek_physical(*a);
        }

        /// GSA `line` run to its "closed" line and the prompt.
        void run(const std::string &line)
        {
            command(*this, "GSA " + line);
            closed();
        }
        /// GSA's end: "closed"; its end by a failed step (the shell's "exit code") or a fault ("ended by") fails it at
        /// once.
        void closed()
        {
            const bool got = run_until(*this, [&] {
                return out.find("gsa: closed\r\n") != std::string::npos ||
                       out.find(": ended by") != std::string::npos || out.find("GSA: exit code") != std::string::npos;
            }, 600000);
            if (!got || out.find("gsa: closed\r\n") == std::string::npos)
                std::printf("  no \"gsa: closed\" in:\n%s\n", out.c_str());
            REQUIRE(got && out.find("gsa: closed\r\n") != std::string::npos);
            REQUIRE(prompt(*this));
        }

        /// The numbers after "gsa: WHAT " (the last such line), or none if it said none.
        std::vector<long> values(const std::string &what) const
        {
            const std::string key = "gsa: " + what + " ";
            const size_t at = out.rfind(key);
            std::vector<long> v;
            if (at == std::string::npos)
            {
                std::printf("  no \"%s\" in:\n%s\n", key.c_str(), out.c_str());
                return v;
            }
            const size_t end = out.find("\r\n", at);
            const std::string rest = out.substr(at + key.size(), end - at - key.size());
            size_t i = 0;
            while (i < rest.size())
            {
                size_t j = rest.find(' ', i);
                if (j == std::string::npos)
                    j = rest.size();
                if (j > i)
                {
                    const std::string w = rest.substr(i, j - i);
                    char *e = nullptr;
                    const long n = std::strtol(w.c_str(), &e, 10);
                    if (*e)
                    {
                        std::printf("  \"%s\" isn't a number in \"%s\"\n", w.c_str(), rest.c_str());
                        return {};
                    }
                    v.push_back(n);
                }
                i = j + 1;
            }
            return v;
        }
        long value(const std::string &what) const
        {
            const auto v = values(what);
            return v.size() == 1 ? v[0] : -1;
        }
        /// A batch's line: its answer, status, done, first and index.
        std::vector<long> batch(const std::string &what) const { return values(what); }

        /// GSA has said the whole line "gsa: WHAT ..." (its end too: a line said before a hold may still be on its way
        /// out of COM1 when the stage byte is set), within the bound.
        bool said(const std::string &what)
        {
            const std::string key = "gsa: " + what + " ";
            const bool ok = run_until(*this, [&] {
                const size_t at = out.find(key);
                return at != std::string::npos && out.find("\r\n", at) != std::string::npos;
            }, 120000);
            if (!ok)
                std::printf("  no whole line \"%s...\" in:\n%s\n", key.c_str(), out.c_str());
            return ok;
        }
        /// GSA's stage byte is `n` (its hold), within the bound.
        bool stage_is(const std::map<std::string, uint32_t> &a, uint8_t n)
        {
            const bool ok = run_until(*this, [&] { return rig.peek_physical(a.at("stage")) == n; }, 120000);
            if (!ok)
                std::printf("  GSA's stage never %u; it said:\n%s\n", n, out.c_str());
            return ok;
        }
    };

    std::vector<long> line(long e, long status, long done, long first, long index)
    {
        return {e, status, done, first, index};
    }
} // namespace

// R14-7 (G5a's review): ap_fw and ap_features with an OO-AP fitted, against the card's own registers: the major in
// the high byte, DP_FEATURES' byte 0 low and byte 2 high; and GSC2_APJOB set, gsa_open taking the card.
TEST(gs_caps_reads_the_oo_aps_firmware_and_features_with_one_fitted)
{
    Ap m;
    m.run("caps");
    const long fw = m.reg(DP_FWVER) << 8 | m.reg(DP_FWVER + 1);
    const long features = m.reg(DP_FEATURES) | m.reg(DP_FEATURES + 2) << 8;
    REQUIRE(fw != 0);
    CHECK(m.reg(DP_FWVER) != m.reg(DP_FWVER + 1));          // (so a swap would show)
    CHECK(m.value("ap fw") == fw);
    CHECK(m.value("ap features") == features);
    CHECK(!!(m.value("flags") & GSC_OOAP));
    CHECK(!!(m.value("flags2") & GSC2_APJOB));
    CHECK(m.value("open") == 0);
}

// GSC2_APJOB needs OODOS 2.18's interface as well as a card: on OODOS 2.16 with the card fitted (GSC_OOAP set, so the
// case tests the interface check) it is clear and gsa_open is GS_E_UNSUPP; with no card, clear and GS_E_NODEV.
TEST(gsc2_apjob_clear_and_gsa_open_refused_on_oodos_2_16_and_with_no_card)
{
    {
        Ap m(true, OLD_CARD, OLD_KIT);
        command(m, "GSA caps");
        m.closed();
        REQUIRE(!!(m.value("flags") & GSC_OOAP));           // (else this tests nothing)
        CHECK(!(m.value("flags2") & GSC2_APJOB));
        CHECK(m.value("open") == GSERR_UNSUPP);
    }
    {
        Ap m(false);
        m.run("caps");
        CHECK(!(m.value("flags") & GSC_OOAP));
        CHECK(!(m.value("flags2") & GSC2_APJOB));
        CHECK(m.value("ap fw") == 0);
        CHECK(m.value("open") == GSERR_NODEV);
    }
}

// One batch: A and B written into the handle before the jobs, two VADDs in INT32 (the first with a first element not
// 0, a negative stride and two rows with a pitch; the second reading the first's D), and the second's D read after:
// every value against the model, and the batch's results from its last record.
TEST(a_batch_writes_runs_and_reads_back_built_in_jobs)
{
    Ap m;
    m.run("batch");
    std::vector<long> h(256, 0);
    for (unsigned i = 0; i < 32; ++i)
    {
        h[i] = 7 * i + 3;
        h[32 + i] = 1000 - 13 * long(i);
    }
    for (unsigned r = 0; r < 2; ++r)
        for (unsigned k = 0; k < 8; ++k)
            h[100 + 8 * r + k] = h[2 + 10 * r + k] + h[63 - 8 * r - k];
    for (unsigned k = 0; k < 16; ++k)
        h[200 + k] = h[100 + k] + h[5 + 2 * k];
    CHECK(m.batch("batch") == line(0, 0, 16, NONE, 1));
    unsigned same = 0;
    for (unsigned k = 0; k < 16; ++k)
    {
        const std::string key = "gsa: d " + std::to_string(k) + " " + std::to_string(h[200 + k]) + "\r\n";
        if (m.out.find(key) != std::string::npos)
            ++same;
        else
            std::printf("  D(%u) isn't %ld\n", 200 + k, h[200 + k]);
    }
    CHECK(same == 16);
}

// The overlay by its name from GSA.APP: $81 IADD unknown before the load (NOUCODE), D = A + B after it.
TEST(an_overlay_from_the_programs_own_bundle_runs_its_operation)
{
    Ap m;
    m.run("overlay");
    CHECK(m.batch("before") == line(0, E_NOUCODE, 0, NONE, 0));
    CHECK(m.values("load") == std::vector<long>({0, 0}));
    CHECK(m.batch("iadd") == line(0, 0, 8, NONE, 0));
    unsigned same = 0;
    for (unsigned i = 0; i < 8; ++i)
        same += m.out.find("gsa: d " + std::to_string(i) + " " + std::to_string((5 * i + 1) + (100 * i + 7)) +
                           "\r\n") != std::string::npos;
    CHECK(same == 8);
}

// BAD.MC after EXAMPLE.MC: refused (GS_E_BADARG), the card's status in why's low byte (DP_E_DATA) and its reason in
// the high (5, the CRC); the bank left empty, so IADD is NOUCODE, not the old overlay's answer.
TEST(a_damaged_overlay_is_refused_with_the_cards_status_and_reason)
{
    Ap m;
    m.run("bad");
    CHECK(m.values("bad") == std::vector<long>({GSERR_BADARG, DP_E_DATA | UR_CRC << 8}));
    CHECK(m.batch("after") == line(0, E_NOUCODE, 0, NONE, 0));
}

// Two batches sent without waiting, the first an overlay's job over 8192 elements: each gets its own results, the
// first's kept although OODOS drops a batch's results when the next is sent.
TEST(a_second_go_keeps_the_first_batchs_results)
{
    Ap m;
    m.run("go");
    CHECK(m.value("go 1") == 0);
    CHECK(m.value("go 2") == 0);
    CHECK(m.batch("second") == line(0, 0, 5, NONE, 0));
    CHECK(m.batch("first") == line(0, 0, BIG, NONE, 0));
}

// gsa_done asked until 1, then gsa_wait: the same results both times, and gsa_done 1 again.
TEST(gsa_done_then_gsa_wait_give_the_same_results)
{
    Ap m;
    m.run("done");
    CHECK(m.batch("polled") == line(0, 0, BIG, NONE, 0));
    CHECK(m.batch("wait") == line(0, 0, BIG, NONE, 0));
    CHECK(m.value("done again") == 1);
}

// The card given back by gsa_close and by gs_shutdown when GS took it (AP_INFO's flags, and the kernel's holder, 0),
// and left held by both when the program took it itself (ooap_open), until its own ooap_close.
TEST(gsa_close_and_gs_shutdown_give_the_card_back_but_not_one_the_program_holds)
{
    Ap m;
    command(m, "GSA close");
    const auto a = [&] {
        REQUIRE(run_until(m, [&] { return !addresses(m.out, "GSA").empty(); }, 60000));
        return addresses(m.out, "GSA");
    }();
    REQUIRE(m.stage_is(a, 1));
    REQUIRE(m.said("held 1"));
    CHECK(m.value("held 1") == APF_CARD);
    CHECK(m.owner() == 0);
    m.rig.poke_physical(a.at("go"), 1);
    REQUIRE(m.stage_is(a, 2));
    REQUIRE(m.said("held 2"));
    CHECK(m.value("held 2") == APF_CARD);
    CHECK(m.owner() == 0);
    m.rig.poke_physical(a.at("go"), 2);
    REQUIRE(m.stage_is(a, 3));
    REQUIRE(m.said("held 3"));
    CHECK(m.value("close 3 held") == (APF_CARD | APF_HELD | APF_MINE));
    CHECK(m.value("held 3") == (APF_CARD | APF_HELD | APF_MINE));
    CHECK(m.owner() != 0);
    m.rig.poke_physical(a.at("go"), 3);
    m.closed();
    CHECK(m.value("held 4") == APF_CARD);
}

// (oogs pull request 39's review) A card that stops answering: held through the test API (its CONTROL's RUN cleared,
// the model's overlay job halted between microcycles, no REPLY) before a batch is sent, gsa_wait returns GS_E_IO once
// OODOS's wait for the batch runs out (the kernel's 10 s, the emulated machine's), not polling for ever. Then the card
// is let go and GSA ends.
TEST(gsa_wait_on_a_card_that_stops_answering_returns_gs_e_io)
{
    Ap m;
    command(m, "GSA wedge");
    const auto a = [&] {
        REQUIRE(run_until(m, [&] { return !addresses(m.out, "GSA").empty(); }, 60000));
        return addresses(m.out, "GSA");
    }();
    REQUIRE(m.stage_is(a, 1));
    ooe::emu::DpCard *card = m.rig.dp_card(MODULE);
    REQUIRE(card != nullptr);
    card->write(CONTROL, 0x00);                             // RUN clear: the card holds its answer
    m.rig.poke_physical(a.at("go"), 1);
    const bool back = run_until(m, [&] { return m.rig.peek_physical(a.at("stage")) == 2; }, 120000);
    if (!back)
        std::printf("  gsa_wait never returned; GSA said:\n%s\n", m.out.c_str());
    card->write(CONTROL, 0x02);                             // let go: RUN again
    REQUIRE(back);
    REQUIRE(m.said("wedge wait"));
    CHECK(m.value("wedge wait") == GSERR_IO);
    m.rig.poke_physical(a.at("go"), 2);
    m.closed();
}

// The refusals: GS's own before OODOS is asked, and a job the card refuses (a handle that doesn't exist) not an
// error: the call 0, the card's status DP_E_HANDLE, nothing done.
TEST(the_gsa_calls_refuse_what_they_should)
{
    Ap m;
    m.run("checks");
    CHECK(m.value("open before init") == GSERR_INIT);
    CHECK(m.value("run before open") == GSERR_STATE);
    CHECK(m.value("go before open") == GSERR_STATE);
    CHECK(m.value("load before open") == GSERR_STATE);
    CHECK(m.value("close before open") == GSERR_STATE);
    CHECK(m.value("open twice") == GSERR_STATE);
    CHECK(m.value("n 0") == GSERR_BADARG);
    CHECK(m.value("n 17") == GSERR_BADARG);
    CHECK(m.value("len") == GSERR_BADARG);
    CHECK(m.batch("no handle") == line(0, DP_E_HANDLE, 0, NONE, 0));
    CHECK(m.value("close twice") == GSERR_STATE);
}

int main()
{
    std::printf("the test API %s, kit %s\n", ooe::test_api::version_string().c_str(), KIT.c_str());
    return oodos_test::run_all();
}
