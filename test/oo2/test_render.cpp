/**
 * @file test_render.cpp
 * @brief OOGS's G5a on the emulated OO-2, under OODOS at oogs's OODOS_PIN (oodos's test/oo2 rig): scaled columns drawn
 * by gsr_cols, in software, into a GSS_BANK surface through the aperture and into a frame in memory, each frame
 * compared byte for byte with the same scene drawn on the host by gsr_col_ref (the library's own src/gsr_ref.c, built
 * into this test); gsr_cols's refusals; and the measurement. By GSR.816 (progs/gsr.c) linked with oogs.lib.
 * @copyright Copyright (c) 2026 Jefferson J. Hunt (MIT)
 *
 * The scenes are progs/gsr_scene.h's, which GSR.816 and this test both build: 11 fixed (far, mid and close walls, the
 * edge heights, posts of every width and at both edges, a view in the surface's second bank, two horizons off the
 * view's middle, one view drawn as two strips, a texture across a bank line, and memory run out part way) and 8
 * seeded, the seed GSR_SEED's (1 if unset), in both targets, views inside them, other texture heights and hmax, and
 * placements. Each texel is distinct and none is 0, the frame's
 * background, so a wrong texel, a pixel drawn out of place or one not drawn shows; and each frame's drawn pixels are
 * counted against the heights the scene asks for, so a comparison that compares nothing fails. Every wait is on a
 * condition: a line said. The measurement (OODOS_MEASURE=1) prints the machine's times and checks none of them.
 * The surface is a frame buffer of 320 x 200, its 240 rows (76,800 bytes) from a bank's start: the video card's
 * firmware 1.1, kit oo2/0.15.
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
#include "gsr_rscene.h"
#include "os.h"

using namespace oodos_rig;

namespace
{
    const std::string GS_CARD = OOGS_CARD;
    const std::string KIT_15 = OOGS_OO2_KIT_15;
    constexpr uint8_t VIDEO_MODULE = 9;
    constexpr uint16_t K_H_FONT = 0x200, K_H_TEXT = 0x42; // the console's font and text (test_oo2_video's)
    constexpr long GSE_BADARG = 2, GSE_NOMEM = 3, GSE_FULL = 5, GSE_UNSUPP = 0x17, GSE_STATE = 0x82; // gs.h's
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

    /// The texture GSR fills for texh: bytes / texh columns of texh texels each.
    std::vector<uint8_t> texture(unsigned texh, uint32_t bytes)
    {
        std::vector<uint8_t> t(bytes);
        for (unsigned c = 0; c < bytes / texh; ++c)
            for (unsigned i = 0; i < texh; ++i)
                t[c * texh + i] = sc_texel(static_cast<uint16_t>(i), static_cast<uint16_t>(c));
        return t;
    }

    /// The view's rows a post of even height h covers, placed as gsr_view says: top (rule - h) / 2 - row0 (rule 0 the
    /// view's height), C++'s division toward zero as the rule's.
    unsigned long covered(long vh, long rule, long row0, long h)
    {
        const long top = ((rule ? rule : vh) - h) / 2 - row0;
        const long a = std::max(top, 0L), b = std::min(top + h, vh);
        return b > a ? static_cast<unsigned long>(b - a) : 0;
    }

    /// Scene k drawn on the host: the frame (the surface's bytes, or the memory frame's bank), the pixels its
    /// heights draw (the rows the tallest post over each view column covers: every post of a view is centred on one
    /// row, so a shorter one lies within a taller), and the heights drawn. A scene GSR draws in two strips is drawn
    /// here as the one view.
    struct Expect
    {
        std::vector<uint8_t> frame;
        unsigned long drawn = 0;
        std::set<unsigned> heights;
        unsigned posts = 0;
    };

    Expect twin(unsigned k, uint32_t s, uint32_t surface_bytes)
    {
        const sc_view &v = sc_views[k];
        const unsigned pitch = v.ram ? v.pitch : 320;
        const unsigned base = (v.ram && v.skip ? SC_RAMSKIP : 0) + v.y0 * pitch + v.x0;
        const std::vector<uint8_t> tex = texture(v.texh, sc_texbytes(&v));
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
                gsr_col_ref(&e.frame[base + x], pitch, &tex[p.tex], v.texh, h, v.height, v.rule, v.row0);
                last[x] = std::max(last[x], h);
            }
        }
        for (unsigned h : last)
            if (h)
                e.drawn += covered(v.height, v.rule, v.row0, h);
        e.posts = n;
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

    /// The set's centring for an even h, stated here: (rule - h) / 2 - row0, rule 0 the view's height.
    long centred(const sc_view &v, long h)
    {
        return ((v.rule ? long(v.rule) : long(v.height)) - h) / 2 - long(v.row0);
    }

    /// Run scene k drawn on the host by gsr_run_ref (and scene 0's walls after by gsr_col_ref), and the pixels the
    /// runs and walls cover, counted apart from the references: each run's rows (t0 h) / texh to (t1 h) / texh, at
    /// top + row, in its rows y0 to y1 of the view and in the view's columns.
    Expect rtwin(unsigned k, uint32_t s, uint32_t surface_bytes)
    {
        const sc_view &v = rs_views[k];
        const unsigned pitch = v.ram ? v.pitch : 320;
        const unsigned base = (v.ram && v.skip ? SC_RAMSKIP : 0) + v.y0 * pitch + v.x0;
        const std::vector<uint8_t> tex = texture(v.texh, sc_texbytes(&v));
        std::vector<gsr_run> runs(RS_MAXRUNS);
        const unsigned n = rs_runs(static_cast<uint16_t>(k), s, runs.data());
        std::vector<uint8_t> covered(size_t(v.width) * v.height, 0);
        Expect e;
        e.frame.assign(v.ram ? 65536 : surface_bytes, 0);
        auto even = [&](unsigned h) {
            h &= ~1u;
            return h == 0 ? 2u : h > v.hmax ? unsigned(v.hmax) : h;
        };
        for (unsigned i = 0; i < n; ++i)
        {
            const gsr_run &r = runs[i];
            const unsigned h = even(r.h);
            const long top = r.top == GSR_TOP_SET ? centred(v, h) : long(r.top);
            const long from = std::max<long>(r.x, 0), to = std::min<long>(long(r.x) + r.w, v.width);
            if (from < to && r.t0 < r.t1)
                e.heights.insert(h);
            for (long x = from; x < to; ++x)
            {
                gsr_run_ref(&e.frame[base + x], pitch, &tex[r.tex], v.texh, h, v.height, int(top), r.t0, r.t1, r.y0,
                            r.y1);
                for (long row = long(r.t0) * h / v.texh; row < long(r.t1) * h / v.texh; ++row)
                    if (top + row >= std::max<long>(r.y0, 0) && top + row < std::min<long>(r.y1, v.height))
                        covered[size_t(top + row) * v.width + x] = 1;
            }
        }
        if (k == 0)
        {
            std::vector<gsr_col> walls(320);
            rs_walls(walls.data(), v.texh, static_cast<uint16_t>(sc_texbytes(&v) / v.texh));
            const long top = centred(v, RS_WALLH);
            for (const gsr_col &c : walls)
            {
                gsr_col_ref(&e.frame[base + c.x], pitch, &tex[c.tex], v.texh, c.h, v.height, v.rule, v.row0);
                for (long row = std::max(top, 0L); row < std::min(top + long(RS_WALLH), long(v.height)); ++row)
                    covered[size_t(row) * v.width + c.x] = 1;
            }
        }
        for (uint8_t c : covered)
            e.drawn += c;
        e.posts = n;
        return e;
    }
} // namespace

// Every run scene drawn by gsr_runs, in the surface (its first bank and its second) or in a frame in memory, the same
// byte for byte as gsr_run_ref draws it on the host, every pixel outside the runs left at the background, and the
// pixels drawn as many as the runs cover: sprites at the set's centring, several runs a column, objects standing on a
// road line (some taller than the view, the plain way), a weapon over a view, a texture's columns either side of its
// bank line, a placed set, the edges (off both sides, above and below the view, t0 = t1, heights 0, 1 and past hmax),
// and seeded scenes; a run table made for each height drawn; and walls drawn after the runs by the same scalers whole.
TEST(runs_drawn_by_gsr_runs_are_the_references_in_a_surface_and_in_memory)
{
    const uint32_t s = seed();
    std::printf("  GSR_SEED %u\n", static_cast<unsigned>(s));
    Gs m;
    command(m, "GSR runs " + std::to_string(s));
    long ram = 0, surface = 0, bytes = 0;
    for (unsigned k = 0; k < RS_COUNT; ++k)
    {
        REQUIRE(m.until("gsr: run scene " + std::to_string(k) + "\r\n", 120000));
        REQUIRE(settle(m));
        if (k == 0)
        {
            ram = m.value("ram");
            surface = m.value("surface");
            bytes = m.value("surface bytes");
            REQUIRE(ram > 0);
            REQUIRE(surface > 0);
            REQUIRE(bytes > 65536);
            CHECK(m.value("big") % 65536 == 0);
        }
        const std::string ks = std::to_string(k);
        CHECK(m.value("runs drawn " + ks) == 0);
        const Expect e = rtwin(k, s, static_cast<uint32_t>(bytes));
        CHECK(m.value("runs posts " + ks) == long(e.posts));
        CHECK(m.value("runs tables " + ks) == long(e.heights.size()));
        if (k == 0)
            CHECK(m.value("walls " + ks) == 0);
        std::vector<uint8_t> got;
        if (rs_views[k].ram)
        {
            got.resize(65536);
            for (uint32_t i = 0; i < got.size(); ++i)
                got[i] = m.rig.peek_physical(static_cast<uint32_t>(ram) + i);
        }
        else
        {
            got = m.card().handle_read(static_cast<uint16_t>(surface), 0, static_cast<uint32_t>(bytes));
        }
        CHECK(frame_is(got, e, 100 + k));
        REQUIRE(m.rig.type_usb("X"));
    }
    m.closed();
}

// Every scene drawn by gsr_cols, in the surface through the aperture (in its first bank or its second) or in a frame
// in memory, the same byte for byte as gsr_col_ref draws it on the host (the bytes outside the view and between the
// posts untouched), the drawn pixels as many as the heights make; a scaler made only for each height drawn, and
// gsr_info's posts every post. A view drawn as two strips is the whole view drawn at once; a texture's columns either
// side of its bank line are drawn from both banks; and with OODOS's memory run out, gsr_cols says GS_E_NOMEM having
// drawn nothing, and with it given back draws the whole scene.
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
            REQUIRE(bytes > 65536);                     // the scene in its second bank has one
            CHECK(m.value("big") % 65536 == 0);         // the big texture at a bank's start: its line at 64 KB
        }
        const std::string ks = std::to_string(k);
        if (sc_views[k].hog)
        {
            CHECK(m.value("nomem " + ks) == GSE_NOMEM);
            CHECK(m.value("nomem posts " + ks) == 0);
        }
        CHECK(m.value("drawn " + ks) == 0);
        const Expect e = twin(k, s, static_cast<uint32_t>(bytes));
        CHECK(m.value("heights " + ks) == long(e.heights.size()));
        CHECK(m.value("posts " + ks) == long(e.posts));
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
// in its model of the 65816 against gsr_col_ref (make test-host): every even height to 512, at eight shapes (three
// of them placed off the view's middle).
TEST(the_scalers_made_in_assembly_are_the_ones_the_host_check_runs)
{
    Gs m;
    command(m, "GSR gen");
    REQUIRE(m.until("gsr: closed\r\n", 600000));
    CHECK(m.value("gen made") == 8 * 256);
    CHECK(m.value("gen bytes") > 0);
    CHECK(m.value("gen differ") == 0);
    REQUIRE(prompt(m));
}

// gsr_open's, gsr_tex_open's and gsr_cols's refusals; the posts before a bad texture column drawn and none after, and
// gsr_info's count of them; a view in a surface's second bank drawn there, and one across its bank line refused; a
// texture across a bank line, a column across it refused and the columns either side drawn; the placement's limits
// and a record without it; the path (no card yet); a set's memory given back by gsr_close and by gs_shutdown; 8 sets
// at most; a surface target with no display held, and one freed since; and the caps' G5 fields.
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
    for (const char *w : { "short len", "rule over", "row0 over", "both targets", "no target", "crosses a bank",
                           "pitch short", "hmax odd", "hmax over", "hmax 0", "texh 0", "texh over", "width 0",
                           "outside surface", "surface across banks", "not bank", "surface pitch", "tex 0 bytes",
                           "tex over the addresses", "tex null", "across a bank line", "posts 0", "tex past",
                           "tex high", "wrong set", "wrong tex", "path 3", "closed set", "close again", "info closed",
                           "tex closed", "tex close again", "set after shutdown", "tex after shutdown" })
    {
        if (m.value(w) != GSE_BADARG)
            std::printf("  \"%s\" is %ld\n", w, m.value(w));
        CHECK(m.value(w) == GSE_BADARG);
    }
    CHECK(m.value("len to texh") == 0);            // a record without the placement: rule and row0 taken as 0
    CHECK(m.value("placement most") == 0);
    CHECK(m.value("surface bank 1") == 0);         // a view in the surface's second bank
    CHECK(m.value("bank 1 drawn") == 0);
    CHECK(m.value("bank 1 top") == 1);             // the post's top at the view's row 0, the surface's row 205
    CHECK(m.value("bank 1 pixels") == 34);
    CHECK(m.value("bank 0 pixels") == 0);          // nothing in the first bank
    CHECK(m.value("tex to the top") == 0);         // a texture ending at the 24-bit addresses' end
    CHECK(m.value("across posts") == 2);           // the columns either side of the line drawn, none after
    CHECK(m.value("bank 0 last") == 1);
    CHECK(m.value("bank 1 first") == 1);
    CHECK(m.value("after across") == 0);
    CHECK(m.value("n 0") == 0);
    CHECK(m.value("before drawn") != 0);           // the post before the bad one drawn
    CHECK(m.value("after drawn") == 0);            // and none after it
    CHECK(m.value("past posts") == 1);             // gsr_info's posts: the one before
    CHECK(m.value("good posts") == 1);
    CHECK(m.value("info short") == 1);             // a record without posts filled to its len
    // gsr_runs's refusals and edges
    CHECK(m.value("runs n 0") == 0);
    CHECK(m.value("runs none") == GSE_BADARG);
    CHECK(m.value("runs t1 over") == GSE_BADARG);
    CHECK(m.value("runs t1 posts") == 1);          // the run before the bad one
    CHECK(m.value("runs before drawn") == 100);    // drawn whole
    CHECK(m.value("runs after drawn") == 0);       // and none after
    CHECK(m.value("runs t0 over t1") == GSE_BADARG);
    CHECK(m.value("runs t0 t1 equal") == 0);
    CHECK(m.value("runs equal drawn") == 0);
    CHECK(m.value("runs tex past") == GSE_BADARG);
    CHECK(m.value("runs wrong set") == GSE_BADARG);
    CHECK(m.value("runs placed") == 0);
    CHECK(m.value("runs placed first") == 1);      // texel 16 at row 10 + 25
    CHECK(m.value("runs placed last") == 1);       // texel 31 at row 10 + 49
    CHECK(m.value("runs placed pixels") == 25);
    CHECK(m.value("runs tables") == 1);            // one height drawn as runs
    CHECK(m.value("runs table bytes") == 1);
    CHECK(m.value("runs tables made") == 40);
    CHECK(m.value("runs given back") == 1);
    // memory run out, the set's blocks full: a run at a height made drawn, the next one's table (or its scaler too)
    // not made, GS_E_NOMEM; and with the memory back the same runs drawn
    CHECK(m.value("runs nomem fill") == GSE_NOMEM);
    CHECK(m.value("runs nomem filled") == 1);       // some run of the 98 had no room
    CHECK(m.value("runs nomem") == GSE_NOMEM);
    CHECK(m.value("runs nomem posts") == 1);
    CHECK(m.value("runs nomem first") == 100);
    CHECK(m.value("runs nomem second") == 0);
    CHECK(m.value("runs nomem tables") == 1);       // no table made
    CHECK(m.value("runs nomem scaler") == GSE_NOMEM);
    CHECK(m.value("runs nomem scaler posts") == 1);
    CHECK(m.value("runs nomem scaler first") == 100);
    CHECK(m.value("runs nomem scaler second") == 0);
    CHECK(m.value("runs nomem heights") == 1);      // no scaler made
    CHECK(m.value("runs after nomem") == 0);
    CHECK(m.value("runs after nomem posts") == 3);
    CHECK(m.value("runs after nomem tables") == 2);
    CHECK(m.value("runs after nomem heights") == 1);
    CHECK(m.value("runs after nomem pixels") == 100 + m.value("runs nomem second h") + 200);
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
