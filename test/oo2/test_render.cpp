/**
 * @file test_render.cpp
 * @brief OOGS's G5a on the emulated OO-2, under OODOS at oogs's OODOS_PIN (oodos's test/oo2 rig): scaled columns drawn
 * by gsr_cols, in software, into a GSS_BANK surface through the aperture and into a frame in memory, each frame
 * compared byte for byte with the same scene drawn on the host by gsr_col_ref (the library's own src/gsr_ref.c, built
 * into this test); gsr_cols's refusals; and the measurement. By GSR.816 (progs/gsr.c) linked with oogs.lib.
 * @copyright Copyright (c) 2026 Jefferson J. Hunt (MIT)
 *
 * The scenes are progs/gsr_scene.h's, which GSR.816 and this test both build: 5 fixed (far, mid and close walls, the
 * edge heights, posts of every width and at both edges) and 8 seeded, the seed GSR_SEED's (1 if unset), in both
 * targets, views inside them, and other texture heights and hmax. Each texel is distinct and none is 0, the frame's
 * background, so a wrong texel, a pixel drawn out of place or one not drawn shows; and each frame's drawn pixels are
 * counted against the heights the scene asks for, so a comparison that compares nothing fails. Every wait is on a
 * condition: a line said. The measurement (OODOS_MEASURE=1) prints the machine's times and checks none of them.
 * The surface is a frame buffer of 320 x 200 held in one bank: the video card's firmware 1.1, kit oo2/0.15.
 */

#include "kernel_rig.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

extern "C" {
#include "gs.h"
}
#include "gsr_scene.h"
#include "os.h"

using namespace oodos_rig;

namespace
{
    const std::string GS_CARD = OOGS_CARD;
    const std::string KIT_15 = OOGS_OO2_KIT_15;
    constexpr uint8_t VIDEO_MODULE = 9;
    constexpr uint16_t K_H_FONT = 0x200, K_H_TEXT = 0x42; // the console's font and text (test_oo2_video's)
    constexpr long GSE_BADARG = 2, GSE_FULL = 5, GSE_UNSUPP = 0x17, GSE_STATE = 0x82; // gs.h's
    constexpr uint32_t SURFACE_BYTES = 320 * 200; // at least: a 200-row frame buffer is made the layer's 240

    uint32_t seed()
    {
        const char *s = std::getenv("GSR_SEED");
        return s && *s ? static_cast<uint32_t>(std::strtoul(s, nullptr, 10)) : 1u;
    }

    struct Gs : Boot
    {
        Gs() : Boot(card_media(GS_CARD), KIT_15)
        {
            REQUIRE(prompt(*this));
            main_screen = screen_log = true;
            REQUIRE(screen_ready(*this));
            kernel_handles = card().handles();
        }
        unsigned kernel_handles = 0;

        ooe::emu::DpCard &card() const
        {
            ooe::emu::DpCard *c = rig.dp_card(VIDEO_MODULE);
            REQUIRE(c != nullptr);
            return *c;
        }
        unsigned peek16(uint16_t at) const { return card().peek(at) | card().peek(at + 1) << 8; }

        /// The number GSR said after "gsr: WHAT " (the first such line with a number there), or -1 if it said none.
        long value(const std::string &what) const
        {
            const std::string key = "gsr: " + what + " ";
            for (size_t at = out.find(key); at != std::string::npos; at = out.find(key, at + 1))
            {
                const char c = at + key.size() < out.size() ? out[at + key.size()] : 0;
                if (c >= '0' && c <= '9')
                    return std::stol(out.substr(at + key.size()));
            }
            std::printf("  no \"%s\" and a number in:\n%s\n", key.c_str(), out.c_str());
            return -1;
        }
        /// GSR's end: "closed", the prompt, with only the kernel's handles on the card.
        void closed()
        {
            REQUIRE(until("gsr: closed\r\n", 60000));
            REQUIRE(prompt(*this));
            REQUIRE(shown_frame(*this));
            CHECK(card().handles() == kernel_handles);
            CHECK(peek16(0x11) == K_H_TEXT);
            CHECK(peek16(0x13) == K_H_FONT);
            CHECK(out.find("GSR: exit code") == std::string::npos);
        }
    };

    /// The texture GSR fills for texh: SC_TEXBYTES / texh columns of texh texels each.
    std::vector<uint8_t> texture(unsigned texh)
    {
        std::vector<uint8_t> t(SC_TEXBYTES);
        for (unsigned c = 0; c < SC_TEXBYTES / texh; ++c)
            for (unsigned i = 0; i < texh; ++i)
                t[c * texh + i] = sc_texel(static_cast<uint16_t>(i), static_cast<uint16_t>(c));
        return t;
    }

    /// Scene k drawn on the host: the frame (the surface's bytes, or the memory frame's bank), the pixels its
    /// heights draw (each view column min(h, the view's height) rows of the tallest post over it: every post is
    /// centred, so a shorter one lies within a taller), and the heights drawn.
    struct Expect
    {
        std::vector<uint8_t> frame;
        unsigned long drawn = 0;
        std::set<unsigned> heights;
    };

    Expect twin(unsigned k, uint32_t s, uint32_t surface_bytes)
    {
        const sc_view &v = sc_views[k];
        const unsigned pitch = v.ram ? v.pitch : 320;
        const unsigned base = (v.ram && v.skip ? SC_RAMSKIP : 0) + v.y0 * pitch + v.x0;
        const std::vector<uint8_t> tex = texture(v.texh);
        std::vector<gsr_col> posts(SC_MAXPOSTS);
        const unsigned n = sc_posts(static_cast<uint16_t>(k), s, posts.data());
        std::vector<unsigned> last(v.width, 0); // each column's tallest post
        Expect e;
        e.frame.assign(v.ram ? 65536 : surface_bytes, 0);
        for (unsigned i = 0; i < n; ++i)
        {
            const gsr_col &p = posts[i];
            unsigned h = p.h & ~1u;
            if (!h)
                h = 2;
            if (h > v.hmax)
                h = v.hmax;
            const long from = std::max<long>(p.x, 0), to = std::min<long>(long(p.x) + p.w, v.width);
            if (from < to)
                e.heights.insert(h);
            for (long x = from; x < to; ++x)
            {
                gsr_col_ref(&e.frame[base + x], pitch, &tex[p.tex], v.texh, h, v.height);
                last[x] = std::max(last[x], h);
            }
        }
        for (unsigned h : last)
            e.drawn += std::min(h, unsigned(v.height));
        return e;
    }

    /// `got` the same as the twin's frame, and its drawn pixels as many as the heights make, in many colours.
    bool frame_is(const std::vector<uint8_t> &got, const Expect &e, unsigned k)
    {
        REQUIRE(got.size() == e.frame.size());
        unsigned long wrong = 0, drawn = 0, want_drawn = 0;
        std::set<uint8_t> colours;
        for (size_t i = 0; i < got.size(); ++i)
        {
            if (got[i] != e.frame[i] && ++wrong <= 8)
                std::printf("  scene %u: byte %zu is %u, not %u\n", k, i, got[i], e.frame[i]);
            drawn += got[i] != 0;
            want_drawn += e.frame[i] != 0;
            if (got[i])
                colours.insert(got[i]);
        }
        if (wrong)
            std::printf("  scene %u: %lu bytes differ\n", k, wrong);
        if (drawn != e.drawn || want_drawn != e.drawn)
            std::printf("  scene %u: %lu pixels drawn, the twin %lu, the heights %lu\n", k, drawn, want_drawn, e.drawn);
        return wrong == 0 && drawn == e.drawn && want_drawn == e.drawn && e.drawn > 0 && colours.size() >= 16;
    }
} // namespace

// Every scene drawn by gsr_cols, in the surface through the aperture or in a frame in memory, the same byte for byte
// as gsr_col_ref draws it on the host (the bytes outside the view and between the posts untouched), the drawn pixels
// as many as the heights make; and a scaler made only for each height drawn.
TEST(scaled_columns_drawn_by_gsr_cols_are_the_references_in_a_surface_and_in_memory)
{
    const uint32_t s = seed();
    std::printf("  GSR_SEED %u\n", static_cast<unsigned>(s));
    Gs m;
    command(m, "GSR scenes " + std::to_string(s));
    long ram = 0, surface = 0, bytes = 0;
    for (unsigned k = 0; k < SC_COUNT; ++k)
    {
        REQUIRE(m.until("gsr: scene " + std::to_string(k) + "\r\n", 120000));
        REQUIRE(settle(m));
        if (k == 0)
        {
            ram = m.value("ram");
            surface = m.value("surface");
            bytes = m.value("surface bytes");
            REQUIRE(ram > 0);
            REQUIRE(surface > 0);
            REQUIRE(bytes >= long(SURFACE_BYTES));
        }
        const std::string ks = std::to_string(k);
        CHECK(m.value("drawn " + ks) == 0);
        const Expect e = twin(k, s, static_cast<uint32_t>(bytes));
        CHECK(m.value("heights " + ks) == long(e.heights.size()));
        CHECK(m.value("code " + ks) > 0);
        std::vector<uint8_t> got;
        if (sc_views[k].ram)
        {
            got.resize(65536);
            for (uint32_t i = 0; i < got.size(); ++i)
                got[i] = m.rig.peek_physical(static_cast<uint32_t>(ram) + i);
        }
        else
        {
            got = m.card().handle_read(static_cast<uint16_t>(surface), 0, static_cast<uint32_t>(bytes));
        }
        CHECK(frame_is(got, e, k));
        REQUIRE(m.rig.type_usb("X"));
    }
    m.closed();
}

// The library's maker of scalers, in assembly, makes the bytes its statement in C makes, which the host check runs
// in its model of the 65816 against gsr_col_ref (make test-host): every even height to 512, at five shapes.
TEST(the_scalers_made_in_assembly_are_the_ones_the_host_check_runs)
{
    Gs m;
    command(m, "GSR gen");
    REQUIRE(m.until("gsr: closed\r\n", 600000));
    CHECK(m.value("gen made") == 5 * 256);
    CHECK(m.value("gen bytes") > 0);
    CHECK(m.value("gen differ") == 0);
    REQUIRE(prompt(m));
}

// gsr_open's, gsr_tex_open's and gsr_cols's refusals; the posts before a bad texture column drawn and none after; the
// path (no card yet); a set's memory given back by gsr_close and by gs_shutdown; 8 sets at most; a surface target
// with no display held, and one freed since; and the caps' G5 fields.
TEST(gsr_refuses_what_it_cant_draw_and_gives_its_memory_back)
{
    Gs m;
    command(m, "GSR errors");
    m.closed();
    CHECK(m.value("caps len") == m.value("caps sizeof")); // the whole record, G5's fields with it
    CHECK(m.value("flags2") == 0);                 // GSC2_SCOL, GSC2_APJOB: no card or OODOS has them yet
    namespace dp = ooe::emu::dp;
    const unsigned features2 = m.card().peek(dp::FEATURES + 3) | m.card().peek(dp::FEATURES + 4) << 8;
    CHECK(m.value("features2") == long(features2)); // the card's own DP_FEATURES bytes 3 and 4
    CHECK(m.value("ap fw") == 0);                  // no OO-AP fitted
    for (const char *w : { "short len", "both targets", "no target", "crosses a bank", "pitch short", "hmax odd",
                           "hmax over", "hmax 0", "texh 0", "texh over", "width 0", "outside surface", "not bank",
                           "surface pitch", "tex 0 bytes", "tex over", "tex crosses", "tex null", "posts 0",
                           "tex past", "tex high", "wrong set", "wrong tex", "path 3", "closed set", "close again",
                           "info closed", "tex closed", "tex close again", "set after shutdown",
                           "tex after shutdown" })
        CHECK(m.value(w) == GSE_BADARG);
    CHECK(m.value("n 0") == 0);
    CHECK(m.value("before drawn") != 0);           // the post before the bad one drawn
    CHECK(m.value("after drawn") == 0);            // and none after it
    CHECK(m.value("tex last") == 0);               // the texture's last column is in it
    CHECK(m.value("last drawn") == 1);
    CHECK(m.value("path card") == GSE_UNSUPP);
    CHECK(m.value("path soft") == 0);
    CHECK(m.value("soft") == 0);
    CHECK(m.value("path auto") == 0);
    CHECK(m.value("heights made") == 1);
    CHECK(m.value("blocks") >= 2);                 // the table and the code
    CHECK(m.value("held") == 1);
    CHECK(m.value("given back") == 1);
    CHECK(m.value("sets") == 8);
    CHECK(m.value("ninth") == GSE_FULL);
    CHECK(m.value("banked") == 0);
    CHECK(m.value("banked locks") == 0);           // locked for the call alone
    CHECK(m.value("no display") == GSE_STATE);
    CHECK(m.value("display again") == 0);
    CHECK(m.value("surface freed") == GSE_STATE);
    CHECK(m.value("open at shutdown") == 1);
    CHECK(m.value("shutdown gave back") == 1);
}

// The machine's time for posts at a few heights, a full 320-wide view at mid distance in each target, a frame in
// memory sent by DMA after, and the scalers made for every height: a measurement (OODOS_MEASURE=1), printed, never a
// guard. GSR's own clock (TM_MS) is the machine's.
MEASURE(scaled_columns_measured_per_column_per_frame_and_per_scaler_made)
{
    Gs m;
    command(m, "GSR bench");
    REQUIRE(m.until("gsr: closed\r\n", 1200000));
    const double hz = m.rig.cpu_hz();
    std::printf("  at %u Hz\n", static_cast<unsigned>(hz));
    for (size_t at = m.out.find("gsr: "); at != std::string::npos; at = m.out.find("gsr: ", at + 1))
    {
        const size_t end = m.out.find("\r\n", at);
        const std::string line = m.out.substr(at + 5, end - at - 5);
        unsigned reps = 0, cols = 0, ms = 0;
        const size_t r = line.find(" reps ");
        if (line.rfind("time ", 0) == 0 && r != std::string::npos &&
            std::sscanf(line.c_str() + r, " reps %u cols %u ms %u", &reps, &cols, &ms) == 3 && reps)
        {
            const double cyc = ms * hz / 1000.0 / reps;
            std::printf("  %-18s %6.2f ms a call, %9.0f cycles", line.substr(5, r - 5).c_str(), double(ms) / reps, cyc);
            if (cols)
                std::printf(", %6.1f a column", cyc / cols);
            std::printf("\n");
        }
        else if (line.rfind("make ", 0) == 0)
        {
            std::printf("  %s\n", line.c_str());
        }
    }
    REQUIRE(prompt(m));
}

int main()
{
    std::printf("the test API %s, kit %s\n", ooe::test_api::version_string().c_str(), KIT_15.c_str());
    return oodos_test::run_all();
}
