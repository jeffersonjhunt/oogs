/**
 * @file test_core.cpp
 * @brief OOGS's G1 on the emulated OO-2, under OODOS at oogs's OODOS_PIN (oodos's test/oo2 rig): the core and the caps,
 * the display (modes, frame buffers and the flip, palettes and fades, the two layers), surfaces locked through the
 * aperture, transfers, input and the frame clock, by GST.816 (progs/gst.c) linked with oogs.lib.
 * @copyright Copyright (c) 2026 Jefferson J. Hunt (MIT)
 *
 * GST is on the card's /System/Commands, typed at the shell on the USB keyboard. It says each step as "gst: ..." on its
 * terminal (kept in the terminal's cells while GS holds the display) and, where the test looks, waits for a key: the
 * test then checks the frame's pixels once the screen shows what was drawn (shown_frame: the machine quiet, the card
 * idle, two frames on), the card's registers or its memory. Every wait is on a condition: a line said, a frame drawn.
 * The caps are checked against the card's own registers, not against figures written here.
 */

#include "kernel_rig.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "os.h"

using namespace oodos_rig;

namespace
{
    const std::string GS_CARD = OOGS_CARD;
    const std::string KIT_15 = OOGS_OO2_KIT_15;
    constexpr uint8_t VIDEO_MODULE = 9;
    constexpr uint16_t K_H_FONT = 0x200, K_H_TEXT = 0x42; // the console's font and text (test_oo2_video's)
    // gst.c's colours, entries 1-4, and entry 0 (the console's black, the cleared buffers' colour).
    constexpr uint16_t BLACK = 0x0000, RED = 0x0F00, GREEN = 0x00F0, BLUE = 0x000F, YELLOW = 0x0FF0;
    // GS's errors (gs.h).
    constexpr long GSERR_BADARG = 2, GSERR_APERTURE = 25, GSERR_VERSION = 128, GSERR_INIT = 129, GSERR_STATE = 130,
                   GSERR_NOMODE = 131, GSERR_FORMAT = 132;
    // USB HID usages.
    constexpr uint8_t KEY_A = 0x04, ENTER = 0x28, ESCAPE = 0x29;

    uint32_t rgba(uint16_t c)
    {
        const uint32_t r = (c >> 8) & 15, g = (c >> 4) & 15, b = c & 15;
        return 0xFF000000u | (b * 17) << 16 | (g * 17) << 8 | r * 17;
    }

    size_t count(const std::string &o, const std::string &s)
    {
        size_t n = 0;
        for (size_t at = o.find(s); at != std::string::npos; at = o.find(s, at + 1))
            ++n;
        return n;
    }

    /// The kit booted from OOGS's card to the shell's prompt, GST typed on the USB keyboard.
    struct Gs : Boot
    {
        explicit Gs(const std::string &kit = KIT) : Boot(card_media(GS_CARD), kit)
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

        /// The number GST said after "gst: WHAT " (the first such line with a number there), or -1 if it said none.
        long value(const std::string &what) const
        {
            const std::string key = "gst: " + what + " ";
            for (size_t at = out.find(key); at != std::string::npos; at = out.find(key, at + 1))
            {
                const char c = at + key.size() < out.size() ? out[at + key.size()] : 0;
                if ((c >= '0' && c <= '9') || c == '-')
                    return std::stol(out.substr(at + key.size()));
            }
            std::printf("  no \"%s\" and a number in:\n%s\n", key.c_str(), out.c_str());
            return -1;
        }
        /// GST said `line`, whole.
        bool has(const std::string &line) const
        {
            const bool got = out.find("gst: " + line + "\r\n") != std::string::npos;
            if (!got)
                std::printf("  no line \"gst: %s\" in:\n%s\n", line.c_str(), out.c_str());
            return got;
        }
        /// The screen showing what GST drew, then the pixel at (x, y) is `c`.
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
        /// GST's line `next` after a key, then the screen as drawn.
        void key_then(const std::string &next)
        {
            REQUIRE(rig.type_usb("X"));
            REQUIRE(until("gst: " + next + "\r\n"));
            REQUIRE(shown_frame(*this));
        }
        /// A key, for GST's last step: then closed().
        void key() { REQUIRE(rig.type_usb("X")); }
        /// GST ran `line` to `last` said, the screen as drawn.
        void run(const std::string &line, const std::string &last)
        {
            command(*this, "GST " + line);
            REQUIRE(until("gst: " + last + "\r\n"));
            REQUIRE(shown_frame(*this));
        }
        /// GST's end: "closed", the prompt, and the console's screen as the kernel keeps it, with only its handles.
        void closed()
        {
            REQUIRE(until("gst: closed\r\n"));
            REQUIRE(prompt(*this));
            REQUIRE(shown_frame(*this));
            CHECK(card().handles() == kernel_handles);
            CHECK(card().peek(0x00) == 0x03); // CTRL: the display and layer 0
            CHECK(peek16(0x11) == K_H_TEXT);
            CHECK(peek16(0x13) == K_H_FONT);
            CHECK(out.find("GST: exit code") == std::string::npos); // 0: nothing said
        }
    };
} // namespace

// ---- the core -------------------------------------------------------------------------------------------------------

// gs_init's caps against the card's own registers and OODOS's versions; the record versioned by its length.
TEST(gs_init_reads_the_caps_from_the_cards_and_fills_as_much_as_the_record_has_room_for)
{
    Gs m;
    command(m, "GST caps");
    m.closed();
    CHECK(m.value("version refused") == GSERR_VERSION);
    CHECK(m.value("len") == m.value("sizeof")); // the whole record, as GST was built with it
    CHECK(m.value("version") == 1);
    CHECK(m.value("os") == (OODOS_OS_MAJOR << 8 | OODOS_OS_MINOR));
    CHECK(m.value("vid iface") == OS_IFACE_VID);
    CHECK(m.value("in iface") == OS_IFACE_IN);
    CHECK(m.value("tm iface") == OS_IFACE_TM);
    namespace dp = ooe::emu::dp;
    ooe::emu::DpCard &c = m.card();
    CHECK(m.value("fw") == (c.peek(dp::FWVER) << 8 | c.peek(dp::FWVER + 1)));
    const unsigned features = c.peek(dp::FEATURES) | c.peek(dp::FEATURES + 2) << 8;
    CHECK(m.value("features") == static_cast<long>(features));
    CHECK(m.value("mem") == static_cast<long>(m.peek16(dp::MEMSIZE)));
    CHECK(m.value("ap") == 0xF00000);
    CHECK(m.value("apsize") == 0x80000);
    CHECK(m.value("modes") >= 2); // the OO-2's card: 640 x 480 and 800 x 600
    // Each feature bit as its cap; the video card up, the USB card's input and IN_WAIT.
    const long flags = m.value("flags");
    const unsigned f = features >> 8;
    CHECK(!!(flags & 0x0001));
    CHECK(!!(flags & 0x0002) == !!(f & 0x01)); // DRAW
    CHECK(!!(flags & 0x0004) == !!(f & 0x08)); // MODES
    CHECK(!!(flags & 0x0008) == !!(f & 0x10)); // CURSOR
    CHECK(!!(flags & 0x0010) == !!(f & 0x20)); // POINTER
    CHECK(!!(flags & 0x0020) == !!(f & 0x40)); // WIDE256
    CHECK(!!(flags & 0x0040) == !!(f & 0x80)); // BANK
    CHECK(!!(flags & 0x0080) == (OS_IFACE_VID >= 6)); // RECT
    CHECK(!!(flags & 0x0100));
    CHECK(!!(flags & 0x0200) == (OS_IFACE_IN >= 4));
    CHECK(!(flags & 0x0800)); // no vertical blank events yet
    CHECK(m.value("same") == 1);
    CHECK(m.value("again") == GSERR_INIT);
    CHECK(m.value("small") == 4);
    CHECK(m.value("small version") == 1);
    CHECK(m.value("small untouched") == 1);
}

TEST(the_calls_refuse_what_they_should)
{
    Gs m;
    command(m, "GST checks");
    m.closed();
    CHECK(m.value("pace before") == GSERR_INIT);
    CHECK(m.value("buffers") == GSERR_STATE);
    CHECK(m.value("nomode") == GSERR_NOMODE);
    CHECK(m.value("format") == GSERR_FORMAT);
    CHECK(m.value("layer len") == GSERR_BADARG);
    CHECK(m.value("edge") == GSERR_BADARG);
    CHECK(m.value("unlock") == GSERR_STATE);
    CHECK(m.value("free frame") == GSERR_STATE);
    CHECK(m.value("init again") == 0);
}

// The surfaces GS made and the program left after gsd_close: freed at gs_shutdown, while the program goes on (GS
// takes the display back for the moment to free them), so the card has only the kernel's handles before GST ends.
// And the frame buffers freed by a mode change: layer 0 turned off and naming nothing, so a surface made after, here
// with the freed buffer's handle, isn't shown.
TEST(freed_buffers_leave_layer_0_empty_and_gs_shutdown_frees_what_gsd_close_left)
{
    Gs m;
    m.run("frees", "remade");
    CHECK(m.value("same handle") == 1); // (the case the layer's emptying guards)
    CHECK((m.card().peek(0x00) & 0x02) == 0); // CTRL: layer 0 off
    CHECK(m.peek16(0x11) == 0);               // layer 0's map: nothing
    m.key_then("shut");
    CHECK(m.card().handles() == m.kernel_handles);
    m.key();
    m.closed();
}

// ---- the display ----------------------------------------------------------------------------------------------------

// Two buffers: what is drawn into the back shows after the flip, and the buffers turn.
TEST(two_buffers_flip_the_back_onto_the_screen_and_turn)
{
    Gs m;
    m.run("flip", "flip 1");
    long front = -1, b = -1;
    const size_t at = m.out.find("gst: buffers front ");
    REQUIRE(at != std::string::npos);
    REQUIRE(std::sscanf(m.out.c_str() + at, "gst: buffers front %ld back %ld", &front, &b) == 2);
    CHECK(front != b);
    CHECK(m.has("buffers front " + std::to_string(front) + " back " + std::to_string(b) + " frame 0"));
    CHECK(m.has("flipped 1 front " + std::to_string(b) + " back " + std::to_string(front) + " frame 1"));
    CHECK(m.card().handles() == m.kernel_handles + 4); // the two buffers, the program's palette and sprite table
    CHECK(m.peek16(0x11) == static_cast<unsigned>(b)); // layer 0's MAP: the buffer flipped to
    CHECK(m.pixel(110, 60, RED));
    CHECK(m.pixel(310, 210, BLACK));

    m.key_then("flip 2");
    CHECK(m.has("flipped 2 front " + std::to_string(front) + " back " + std::to_string(b) + " frame 2"));
    CHECK(m.peek16(0x11) == static_cast<unsigned>(front));
    CHECK(m.pixel(310, 210, GREEN));
    CHECK(m.pixel(110, 60, BLACK)); // the first buffer, cleared, has only the green
    m.key();
    m.closed();
}

TEST(the_palette_set_from_24_bits_read_back_and_faded)
{
    Gs m;
    m.run("palette", "palette set");
    CHECK(m.value("one") == 1);
    CHECK(m.pixel(105, 55, RED));
    CHECK(m.pixel(185, 55, GREEN));
    CHECK(m.pixel(265, 55, BLUE));
    CHECK(m.pixel(345, 55, YELLOW));

    m.key_then("palette24");
    CHECK(m.pixel(105, 55, 0x0888)); // 128 of 255 is 8 of 15

    m.key_then("fade half");
    CHECK(m.value("palget") == 0x0888); // (said after the key)
    CHECK(m.value("palget rest") == 1);
    CHECK(m.pixel(105, 55, 0x0800)); // 15 half way to 0, rounded: 8
    CHECK(m.pixel(185, 55, 0x0080));
    CHECK(m.pixel(265, 55, 0x0008));
    CHECK(m.pixel(345, 55, 0x0880));

    m.key_then("fade black");
    CHECK(m.pixel(105, 55, BLACK));
    CHECK(m.pixel(345, 55, BLACK));
    m.key_then("layer 1");
    CHECK(m.pixel(105, 55, RED)); // faded back
    CHECK(m.pixel(203, 305, RED)); // layer 1's mono block over the frame's entry 0
    CHECK(m.pixel(195, 305, BLACK));
    m.key_then("scrolled");
    CHECK(m.pixel(195, 305, RED)); // 8 to the left
    CHECK(m.pixel(203, 305, BLACK));
    m.key_then("hidden");
    CHECK(m.pixel(195, 305, BLACK));
    m.key();
    m.closed();
}

// The card's modes: 800 x 600 with its buffers, then 640 x 480, the buffers made again.
TEST(a_mode_change_frees_the_buffers_and_both_modes_draw)
{
    Gs m;
    m.run("modes", "big");
    CHECK(m.rig.session().video_width() == 800);
    CHECK(m.rig.session().video_height() == 600);
    CHECK(m.value("big buffers") == 2);
    CHECK(m.peek16(0x11) == static_cast<unsigned>(m.value("big front"))); // layer 0 shows the front buffer
    CHECK(m.pixel(790, 590, BLACK)); // cleared, the whole 800 x 600
    m.key_then("small");
    CHECK(m.value("freed") == 1);
    CHECK(m.rig.session().video_width() == 640);
    CHECK(m.pixel(630, 470, BLUE));
    CHECK(m.pixel(600, 470, BLACK));
    m.key();
    m.closed();
}

// DOOM's and Wolfenstein 3D's 320 x 200: bitmap 256 WIDE in a bank where the card has it (firmware 1.1, kit 0.15).
TEST(a_320_by_200_frame_is_bitmap_256_wide_in_a_bank_and_refused_on_a_card_without)
{
    {
        Gs m;
        command(m, "GST wide");
        m.closed();
        CHECK(m.value("wide refused") == GSERR_FORMAT);
    }
    REQUIRE(std::filesystem::exists(KIT_15 + "/MANIFEST"));
    Gs m(KIT_15);
    m.run("wide", "wide");
    CHECK(m.value("config") == (3 | 8));
    CHECK(m.value("width") == 320);
    CHECK(m.value("height") == 240);
    CHECK(m.value("bank") == 1);
    CHECK(m.value("low") == 0);
    for (unsigned y : {0u, 200u, 398u})
    {
        CHECK(m.pixel(0, y, RED));
        CHECK(m.pixel(1, y + 1, RED));
        CHECK(m.pixel(2, y, BLACK));
        CHECK(m.pixel(320, y, GREEN));
        CHECK(m.pixel(638, y, BLUE));
        CHECK(m.pixel(639, y + 1, BLUE));
    }
    CHECK(m.pixel(0, 400, BLACK)); // rows 200-239, cleared
    m.key();
    m.closed();
    command(m, "GST caps");
    m.closed();
    CHECK((m.value("flags") & 0x0060) == 0x0060); // WIDE256 and BANK
}

// ---- surfaces and transfers ---------------------------------------------------------------------------------------

// Two surfaces too big for the aperture together: GS unmaps the one not locked to lock the other, and refuses while
// both are wanted; a pattern uploaded across a bank lands on the card as it was, and comes back the same.
TEST(gs_makes_aperture_room_by_unmapping_and_moves_rows_across_a_bank)
{
    Gs m;
    command(m, "GST lock");
    REQUIRE(m.until("gst: locked\r\n"));
    REQUIRE(settle(m));
    CHECK(m.value("a locked") == 1);
    CHECK(m.value("a kept") == 1);
    CHECK(m.value("a unmapped") == 1);
    CHECK(m.value("lock a with b") == GSERR_APERTURE);
    CHECK(m.value("pitch") == 640);
    CHECK(m.value("rows same") == 1);
    CHECK(m.value("pitch same") == 1);
    const long b = m.value("b");
    REQUIRE(b > 0);
    const std::vector<uint8_t> got = m.card().handle_read(static_cast<uint16_t>(b), 100 * 640, 6 * 640);
    REQUIRE(got.size() == 6 * 640);
    unsigned wrong = 0;
    for (unsigned i = 0; i < got.size(); ++i)
        wrong += got[i] != static_cast<uint8_t>((i % 640) * 5 + 1);
    CHECK(wrong == 0);
    const std::vector<uint8_t> row99 = m.card().handle_read(static_cast<uint16_t>(b), 99 * 640, 640);
    REQUIRE(row99.size() == 640);
    CHECK(std::count(row99.begin(), row99.end(), 0) == 640); // the row before, untouched
    m.key();
    m.closed();
}

// ---- input and timing ----------------------------------------------------------------------------------------------

// Keys and the mouse: each event as it came, and the state area read by plain loads at Enter.
TEST(input_gives_events_and_keeps_the_keys_held_and_the_mouse_in_its_area)
{
    Gs m;
    command(m, "GST input");
    REQUIRE(m.until("gst: input ready\r\n"));
    auto ats = [&](size_t n) { return run_until(m, [&] { return count(m.out, "gst: at ") >= n; }, 15000); };

    REQUIRE(m.rig.usb_key(KEY_A, true));
    REQUIRE(m.until("gst: key 4 down char 97\r\n"));
    REQUIRE(m.rig.usb_key(ENTER, true));
    REQUIRE(ats(1));
    CHECK(m.has("held 4 40"));
    CHECK(m.has("at 320 240 0"));
    REQUIRE(m.rig.usb_key(ENTER, false));
    REQUIRE(m.rig.usb_key(KEY_A, false));
    REQUIRE(m.until("gst: key 4 up\r\n"));

    REQUIRE(m.rig.session().usb() != nullptr);
    m.rig.session().usb()->mouse_move(5, -3);
    REQUIRE(m.until("gst: mouse 1005 997 0\r\n"));
    m.rig.session().usb()->mouse_buttons(1);
    REQUIRE(m.until("gst: mouse 1000 1000 1\r\n"));
    REQUIRE(m.rig.usb_key(ENTER, true));
    REQUIRE(ats(2));
    CHECK(m.has("held 40"));
    CHECK(m.has("at 325 237 1"));
    REQUIRE(m.rig.usb_key(ENTER, false));

    for (size_t i = 1; i <= 3; ++i) // past the screen's corner: kept at 0, 0
    {
        m.rig.session().usb()->mouse_move(-127, -127);
        REQUIRE(run_until(m, [&] { return count(m.out, "gst: mouse 873 873 1\r\n") >= i; }, 15000));
    }
    REQUIRE(m.rig.usb_key(ENTER, true));
    REQUIRE(ats(3));
    CHECK(m.has("at 0 0 1"));
    REQUIRE(m.rig.usb_key(ENTER, false));

    REQUIRE(m.rig.usb_key(ESCAPE, true));
    REQUIRE(m.rig.usb_key(ESCAPE, false));
    REQUIRE(m.until("gst: owner 0\r\n"));
    m.closed();
}

// Paced at 35 frames a second: the frames counted, and eight flips take at least eight frames' time less the one
// vertical blank the first waited for. The times are said, a measurement; only that floor is checked.
TEST(a_paced_flip_keeps_the_frame_rate_and_the_frames_are_counted)
{
    Gs m;
    command(m, "GST pace");
    REQUIRE(m.until("gst: frames"));
    m.closed();
    CHECK(m.value("frames") == 9);
    long total = 0;
    for (size_t at = m.out.find("gst: took "); at != std::string::npos; at = m.out.find("gst: took ", at + 1))
        total += std::stol(m.out.substr(at + 10));
    std::printf("  eight paced flips took %ld ms\n", total);
    CHECK(total >= 8 * 1000 / 35 - 17);
}

int main()
{
    std::printf("the test API %s, kit %s\n", ooe::test_api::version_string().c_str(), KIT.c_str());
    return oodos_test::run_all();
}
