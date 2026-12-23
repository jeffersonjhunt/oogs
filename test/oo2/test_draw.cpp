/**
 * @file test_draw.cpp
 * @brief OOGS's G2 on the emulated OO-2, under OODOS at oogs's OODOS_PIN (oodos's test/oo2 rig): draw lists (fills,
 * outlines, lines, copies, blits of 8-bit and 1-bit pictures, text), a list's room and its refusals, sprites with
 * their banks and animation, tile layers with a world scrolled across the card's map, and fonts, by GSG.816
 * (progs/gsg.c) linked with oogs.lib.
 * @copyright Copyright (c) 2026 Jefferson J. Hunt (MIT)
 *
 * GSG is on the card's /System/Commands, typed at the shell on the USB keyboard. It says each step as "gsg: ..." and,
 * where the test looks, waits for a key: the test then reads what was drawn from the card's memory (the surface's
 * bytes, compared whole with what the commands should make), or the screen once it shows the frame (shown_frame: the
 * machine quiet, the card idle, two frames on). Every wait is on a condition: a line said, a frame drawn. Text is
 * checked against the font's own glyphs, read from the card.
 */

#include "kernel_rig.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "os.h"

using namespace oodos_rig;

namespace
{
    const std::string GS_CARD = OOGS_CARD;
    constexpr uint8_t VIDEO_MODULE = 9;
    constexpr uint16_t K_H_FONT = 0x200, K_H_TEXT = 0x42; // the console's font and text (test_oo2_video's)
    constexpr unsigned W = 640, H = 480;
    // gsg.c's colours, entries 1-4, and entry 0 (the console's black).
    constexpr uint16_t BLACK = 0x0000, RED = 0x0F00, GREEN = 0x00F0, BLUE = 0x000F, YELLOW = 0x0FF0;
    const uint16_t ENTRY[5] = {BLACK, RED, GREEN, BLUE, YELLOW};
    // GS's own error (gs.h); OODOS's, E_BADARG and E_FULL, are os.h's.
    constexpr long GS_STATE = 130;
    const std::string ABC = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcd";

    uint32_t rgba(uint16_t c)
    {
        const uint32_t r = (c >> 8) & 15, g = (c >> 4) & 15, b = c & 15;
        return 0xFF000000u | (b * 17) << 16 | (g * 17) << 8 | r * 17;
    }

    /// A picture of bytes, as a surface holds it: w x h, rows packed.
    struct Picture
    {
        unsigned w, h;
        std::vector<uint8_t> px;
        Picture(unsigned w_, unsigned h_, uint8_t v = 0) : w(w_), h(h_), px(size_t(w_) * h_, v) {}
        void set(long x, long y, uint8_t v)
        {
            if (x >= 0 && y >= 0 && x < long(w) && y < long(h))
                px[size_t(y) * w + size_t(x)] = v;
        }
        uint8_t at(unsigned x, unsigned y) const { return px[size_t(y) * w + x]; }
        void fill(long x, long y, long fw, long fh, uint8_t v)
        {
            for (long j = y; j < y + fh; ++j)
                for (long i = x; i < x + fw; ++i)
                    set(i, j, v);
        }
    };

    /// The kit booted from OOGS's card to the shell's prompt.
    struct Gs : Boot
    {
        Gs() : Boot(card_media(GS_CARD), KIT)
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

        /// The number GSG said after "gsg: WHAT " (its first time), or -1 if it said none.
        long value(const std::string &what) const
        {
            const std::string key = "gsg: " + what + " ";
            const size_t at = out.find(key);
            if (at == std::string::npos)
            {
                std::printf("  no \"%s\" in:\n%s\n", key.c_str(), out.c_str());
                return -1;
            }
            return std::stol(out.substr(at + key.size()));
        }
        /// The number GSG said after "gsg: WHAT " the n-th time (from 0).
        long value_n(const std::string &what, unsigned n) const
        {
            const std::string key = "gsg: " + what + " ";
            size_t at = out.find(key);
            for (; at != std::string::npos && n; --n)
                at = out.find(key, at + 1);
            if (at == std::string::npos)
                return -1;
            return std::stol(out.substr(at + key.size()));
        }
        /// The screen showing what GSG drew, then the pixel at (x, y) is `c`.
        bool pixel(unsigned x, unsigned y, uint16_t c) const
        {
            const unsigned w = rig.session().video_width();
            const uint32_t *f = rig.session().video_frame();
            REQUIRE(f != nullptr);
            const uint32_t got = f[y * w + x];
            if (got != rgba(c))
                std::printf("  pixel (%u, %u) is %08X, not %08X ($%04X)\n", x, y, got, rgba(c), c);
            return got == rgba(c);
        }
        /// Surface `handle`'s bytes, w x h, from the card's memory, the same as `want`.
        bool surface_is(long handle, const Picture &want) const
        {
            REQUIRE(handle > 0);
            const std::vector<uint8_t> got = card().handle_read(uint16_t(handle), 0, uint32_t(want.px.size()));
            REQUIRE(got.size() == want.px.size());
            unsigned wrong = 0;
            for (size_t i = 0; i < got.size(); ++i)
                if (got[i] != want.px[i] && ++wrong <= 8)
                    std::printf("  (%zu, %zu) is %u, not %u\n", i % want.w, i / want.w, got[i], want.px[i]);
            if (wrong)
                std::printf("  %u bytes differ\n", wrong);
            return wrong == 0;
        }
        /// The font `handle`'s 4,096 bytes, glyph c at c x 16.
        std::vector<uint8_t> font(uint16_t handle) const
        {
            std::vector<uint8_t> f = card().handle_read(handle, 0, 4096);
            REQUIRE(f.size() == 4096);
            return f;
        }
        /// GSG ran `line` to `last` said and waits for a key.
        void run(const std::string &line, const std::string &last)
        {
            command(*this, "GSG " + line);
            REQUIRE(until("gsg: " + last + "\r\n"));
            REQUIRE(settle(*this));
        }
        /// GSG's line `next` after a key, then the screen as drawn.
        void key_then(const std::string &next)
        {
            REQUIRE(rig.type_usb("X"));
            REQUIRE(until("gsg: " + next + "\r\n"));
            REQUIRE(shown_frame(*this));
        }
        /// GSG's end: "closed", the prompt, the console's screen back, with only the kernel's handles.
        void closed()
        {
            REQUIRE(rig.type_usb("X"));
            REQUIRE(until("gsg: closed\r\n"));
            REQUIRE(prompt(*this));
            REQUIRE(shown_frame(*this));
            CHECK(card().handles() == kernel_handles);
            CHECK(peek16(0x11) == K_H_TEXT);
            CHECK(peek16(0x13) == K_H_FONT);
            CHECK(out.find("GSG: exit code") == std::string::npos);
        }
    };

    /// Text as DRAWTEXT draws it, 8 across a character, `h` lines, from glyphs 16 bytes apart.
    void text(Picture &p, long x, long y, const std::vector<uint8_t> &font, const std::string &s, uint8_t fg,
              int bg, unsigned h = 16)
    {
        for (size_t k = 0; k < s.size(); ++k)
            for (unsigned row = 0; row < h; ++row)
            {
                const uint8_t bits = font[uint8_t(s[k]) * 16u + row];
                for (unsigned col = 0; col < 8; ++col)
                {
                    if (bits & (0x80 >> col))
                        p.set(x + long(k) * 8 + col, y + row, fg);
                    else if (bg >= 0)
                        p.set(x + long(k) * 8 + col, y + row, uint8_t(bg));
                }
            }
    }
} // namespace

// ---- draw lists ------------------------------------------------------------------------------------------------------

// Fills (clipped at every edge), an outline, a line and text, in one list: the frame byte for byte as they make it.
TEST(a_list_of_fills_an_outline_a_line_and_text_draws_the_frame_exactly)
{
    Gs m;
    m.run("list", "list");
    CHECK(m.value("left") == 0); // the list emptied by the submit
    Picture p(W, H);
    p.fill(100, 50, 40, 20, 1);
    p.fill(200, 50, 30, 1, 2);
    p.fill(200, 69, 30, 1, 2);
    p.fill(200, 51, 1, 18, 2);
    p.fill(229, 51, 1, 18, 2);
    for (long i = 0; i < 40; ++i)
        p.set(300 + i, 50 + i, 3);
    p.fill(0, 0, 20, 20, 4);
    p.fill(630, 470, 10, 10, 4);
    const std::vector<uint8_t> f = m.font(K_H_FONT);
    text(p, 400, 50, f, "Hi!", 4, 1);
    p.fill(400, 80, 24, 16, 2);
    text(p, 400, 80, f, "Hi!", 4, -1);
    CHECK(m.surface_is(m.value("frame"), p));
    REQUIRE(shown_frame(m));
    CHECK(m.pixel(110, 60, RED));
    CHECK(m.pixel(5, 5, YELLOW));
    m.closed();
}

// An 8-bit picture copied whole, keyed, in part, clipped on each side, XORed and copied within the frame; a 1-bit one
// expanded onto colours, and onto nothing with the key: Wolfenstein 3D's screens' pictures.
TEST(eight_bit_pictures_copy_key_clip_and_xor_and_one_bit_ones_expand)
{
    Gs m;
    m.run("blit", "blit");
    auto pic = [](unsigned x, unsigned y) { return uint8_t((x + y) % 7 ? 5 + (3 * x + y) % 10 : 0); };
    const uint8_t ones[16] = {0xF0, 0xF0, 0x0F, 0x0F, 0xF0, 0xF0, 0x0F, 0x0F,
                              0xF0, 0xF0, 0x0F, 0x0F, 0xF0, 0xF0, 0x0F, 0x0F};
    auto bit = [&](unsigned x, unsigned y) { return (ones[y * 2 + x / 8] >> (7 - x % 8)) & 1; };
    Picture p(W, H, 1);
    for (unsigned y = 0; y < 32; ++y)
        for (unsigned x = 0; x < 32; ++x)
        {
            p.set(100 + x, 100 + y, pic(x, y));
            if (pic(x, y))
                p.set(200 + x, 100 + y, pic(x, y));
            if (x < 16 && y < 16)
                p.set(300 + x, 100 + y, pic(8 + x, 8 + y));
            p.set(long(x) - 8, 200 + y, pic(x, y));
            p.set(620 + x, 470 + y, pic(x, y));
            p.set(500 + x, 100 + y, uint8_t(1 ^ pic(x, y)));
            p.set(100 + x, 300 + y, pic(x, y));
        }
    for (unsigned y = 0; y < 8; ++y)
        for (unsigned x = 0; x < 16; ++x)
        {
            p.set(400 + x, 100 + y, bit(x, y) ? 2 : 3);
            if (bit(x, y))
                p.set(400 + x, 120 + y, 2);
        }
    CHECK(m.surface_is(m.value("frame"), p));
    m.closed();
}

// A list of the program's that fills is sent and goes on; a GSL_KEEP one refuses the command that doesn't fit, keeps
// what it has through the submit, and draws it again when sent again.
TEST(a_full_list_is_sent_and_goes_on_and_a_kept_one_refuses_and_is_sent_again)
{
    Gs m;
    m.run("full", "full");
    CHECK(m.value("keep full") == long(E_FULL));
    CHECK(m.value("keep at") == 4); // 64 bytes: four fills of 14
    CHECK(m.value("keep submit") == long(E_FULL));
    CHECK(m.value("keep count") == 4);
    CHECK(m.value("again") == 0);
    Picture p(W, H);
    for (long i = 0; i < 20; ++i)
        p.fill(i * 10, 400, 8, 8, 2);
    for (long i = 0; i < 4; ++i)
        p.fill(i * 10, 420, 8, 8, 3);
    CHECK(m.surface_is(m.value("frame"), p));
    m.closed();
}

// What a list refuses, and how a submit reports it: a queue call's error kept for the submit, the commands still
// drawn; the card's refusal stopping the list there.
TEST(a_list_keeps_its_first_error_for_the_submit_and_stops_where_the_card_refuses)
{
    Gs m;
    m.run("refusals", "refusals");
    CHECK(m.value("no display") == GS_STATE);
    CHECK(m.value("locked") == GS_STATE);
    CHECK(m.value("flags") == long(E_BADARG));
    CHECK(m.value("first") == GS_STATE);
    CHECK(m.value("refused") == long(E_BADARG)); // an I8 picture to an I4 surface: the card's format refusal
    CHECK(m.value("queued") == GS_STATE);
    CHECK(m.value("kept") == GS_STATE);
    Picture p(W, H);
    p.fill(0, 0, 10, 10, 1);  // before the refusal
    p.fill(40, 0, 10, 10, 3); // the list with a refused queue call, drawn
    CHECK(m.surface_is(m.value("frame"), p)); // (20, 0), after the refusal: not drawn
    m.closed();
}

// 300 characters in an installed font: sent as the card takes them, two commands, each glyph where it belongs.
TEST(text_longer_than_a_command_holds_is_drawn_whole_in_an_opened_font)
{
    Gs m;
    m.run("text", "text");
    CHECK(m.value("commands") > 1); // more than one command's characters
    CHECK(m.value("width") == 2400);
    CHECK(m.value("font width") == 8);
    CHECK(m.value("font height") == 16);
    const long handle = m.value("font");
    CHECK(handle >= 0x200);
    CHECK(handle <= 0x27F);
    std::string s;
    for (unsigned i = 0; i < 300; ++i)
        s += char(32 + i % 95);
    Picture p(2400, 16);
    text(p, 0, 0, m.font(uint16_t(handle)), s, 1, 2);
    CHECK(m.surface_is(m.value("surface"), p));
    m.closed();
}

// ---- sprites ---------------------------------------------------------------------------------------------------------

// Two banks (8 bits and 4), sent at the flip; a flip of the image, an animation moved on and ended, a sprite part off
// the left edge, and both hidden: each on the screen.
TEST(sprites_from_banks_show_flip_animate_cross_the_edge_and_hide)
{
    Gs m;
    m.run("sprites", "sprites");
    CHECK(m.value("step") == 1);
    REQUIRE(shown_frame(m));
    // Sprite 0, 16 x 16 at (50, 40) in 320 x 240's units: the screen's (100, 80) to (131, 111).
    CHECK(m.pixel(104, 84, RED));
    CHECK(m.pixel(124, 84, GREEN));
    CHECK(m.pixel(96, 84, BLACK));
    CHECK(m.pixel(104, 113, BLACK));
    CHECK(m.pixel(204, 84, BLUE)); // sprite 1, 8 x 8 at 4 bits: (200, 80) to (215, 95)
    CHECK(m.pixel(220, 84, BLACK));

    m.key_then("flipped");
    CHECK(m.pixel(104, 84, GREEN));
    CHECK(m.pixel(124, 84, RED));

    m.key_then("animated"); // five frames at two each: image 2, blue and yellow, turned
    CHECK(m.value_n("playing", 0) == 1);
    CHECK(m.pixel(104, 84, YELLOW));
    CHECK(m.pixel(124, 84, BLUE));

    m.key_then("ended"); // past the last: image 3 kept, yellow and red, turned
    CHECK(m.value_n("playing", 1) == 0);
    CHECK(m.pixel(104, 84, RED));
    CHECK(m.pixel(124, 84, YELLOW));

    m.key_then("edge"); // x -8: its right half on the screen's left edge, the image's left half (turned)
    CHECK(m.pixel(4, 84, YELLOW));
    CHECK(m.pixel(20, 84, BLACK));
    CHECK(m.pixel(104, 84, BLACK));

    m.key_then("hidden");
    CHECK(m.pixel(4, 84, BLACK));
    CHECK(m.pixel(204, 84, BLACK));
    m.closed();
}

// ---- tiles -----------------------------------------------------------------------------------------------------------

// A world larger than the card's map both ways, viewed from many places (a step of under two tiles, a long move within
// the map, back up and left, jumps, steps down past the map's 64th row and back, a diagonal step, past the world's
// edges): every 16th pixel of the screen its tile's colour.
TEST(a_tile_world_scrolls_across_the_cards_map_and_shows_the_right_tiles_everywhere)
{
    Gs m;
    m.run("tiles", "tile put");
    REQUIRE(shown_frame(m));
    CHECK(m.pixel(4, 4, GREEN));
    CHECK(m.pixel(20, 4, BLACK));
    constexpr unsigned WW = 100, WH = 150;
    const unsigned views[11][2] = {{0, 0},    {12, 0},   {300, 100}, {40, 20},  {700, 150}, {40, 500},
                                   {40, 540}, {40, 620}, {40, 520},  {64, 560}, {700, 960}};
    for (const auto &v : views)
    {
        m.key_then("view " + std::to_string(v[0]) + " " + std::to_string(v[1]));
        unsigned wrong = 0;
        for (unsigned sy = 3; sy < H; sy += 16)
            for (unsigned sx = 5; sx < W; sx += 16)
            {
                const unsigned wx = v[0] + sx / 2, wy = v[1] + sy / 2, c = wx / 8, r = wy / 8;
                const unsigned entry = c < WW && r < WH ? 1 + (c + 2 * r) % 3 : 0;
                wrong += !m.pixel(sx, sy, ENTRY[entry]);
                if (wrong > 8)
                    break;
            }
        CHECK(wrong == 0);
    }
    m.closed();
}

// ---- what G2 forgets, and refuses -------------------------------------------------------------------------------------

// A list's target freed and its record reused, records' lengths, a tile layer made twice, and gs_shutdown then gs_init:
// G2 drops what it held, and gives back every surface it made.
TEST(g2_forgets_freed_surfaces_and_everything_at_shutdown_and_keeps_the_length_rule)
{
    Gs m;
    m.run("stale", "stale");
    CHECK(m.value("same record") == 1);
    CHECK(m.value("stale target") == GS_STATE);
    CHECK(m.value("long len") == 0);
    CHECK(m.value("long filled") == m.value("list size"));
    CHECK(m.value("short len") == long(E_BADARG));
    CHECK(m.value("too small") == long(E_BADARG));
    CHECK(m.value("font len") == long(E_BADARG));
    CHECK(m.value("font cell") == long(E_UNSUPP));
    CHECK(m.value("anim len") == long(E_BADARG));
    CHECK(m.value("tiles again") == GS_STATE);
    CHECK(m.value("layer 0") == GS_STATE); // the frame buffer's layer
    CHECK(m.value("replaced") == long(E_BADARG));
    CHECK(m.value("new") == 0);
    CHECK(m.value("after fill") == GS_STATE);
    CHECK(m.value("after load") == long(E_BADARG)); // the banks forgotten
    CHECK(m.value("after tiles") == long(E_BADARG));
    m.closed(); // every handle back: the replaced map freed too
}

// A surface locked after a list names it: the submit sends nothing, not even the commands before it.
TEST(a_list_naming_a_surface_locked_since_it_was_queued_sends_nothing)
{
    Gs m;
    m.run("late", "late");
    CHECK(m.value("late") == GS_STATE);
    CHECK(m.value("after") == 0);
    Picture p(W, H);
    p.fill(20, 0, 10, 10, 2);
    CHECK(m.surface_is(m.value("frame"), p));
    m.closed();
}

// The display given back and taken again: the sprite table sent whole again once the images are named again.
TEST(sprites_show_again_after_the_display_is_given_back_and_taken_again)
{
    Gs m;
    m.run("reopen", "shown");
    REQUIRE(shown_frame(m));
    CHECK(m.pixel(104, 84, BLUE));
    m.key_then("again");
    CHECK(m.value("load closed") == GS_STATE);
    CHECK(m.pixel(104, 84, BLUE));
    CHECK(m.pixel(96, 84, BLACK));
    m.closed();
}

// The smallest list: text cut into commands that fit it, and a blit, all drawn.
TEST(the_smallest_list_draws_long_text_and_a_blit)
{
    Gs m;
    m.run("small", "small");
    const uint8_t ones[16] = {0xF0, 0xF0, 0x0F, 0x0F, 0xF0, 0xF0, 0x0F, 0x0F,
                              0xF0, 0xF0, 0x0F, 0x0F, 0xF0, 0xF0, 0x0F, 0x0F};
    Picture p(W, H);
    text(p, 10, 10, m.font(K_H_FONT), ABC, 2, 3);
    for (unsigned y = 0; y < 8; ++y)
        for (unsigned x = 0; x < 16; ++x)
            p.set(10 + x, 40 + y, (ones[y * 2 + x / 8] >> (7 - x % 8)) & 1 ? 2 : 3);
    CHECK(m.surface_is(m.value("frame"), p));
    m.closed();
}

int main()
{
    std::printf("the test API %s, kit %s\n", ooe::test_api::version_string().c_str(), KIT.c_str());
    return oodos_test::run_all();
}
