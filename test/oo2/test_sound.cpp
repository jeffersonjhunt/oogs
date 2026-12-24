/**
 * @file test_sound.cpp
 * @brief OOGS's G4 on the emulated OO-2, under OODOS at oogs's OODOS_PIN (oodos's test/oo2 rig): sound, by GSN.816
 * (progs/gsn.c) linked with oogs.lib. Effects heard, their volume and pan in the card's output; a MOD played,
 * paused, resumed and stopped; a stream fed chunk by chunk as the card asks, played in order; a sample larger than
 * the program's memory loaded from a file by DMA; the card held by one program at a time.
 * @copyright Copyright (c) 2026 Jefferson J. Hunt (MIT)
 *
 * GSN is on the card's /System/Commands, typed at the main screen's shell on the USB keyboard (the input device, by
 * which the card's events come, is the main screen's). It says each step as "gsn: ..." and, where the test listens,
 * waits for a key. The card's output is the test API's tap (SoundFw::set_tap: signed 16-bit frames at 48 kHz, left
 * then right) and a stream's own frames (set_stream_tap). Every wait is on a condition: a line said, so many frames
 * of the card's output taken.
 */

#include "kernel_rig.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "dp_sound.h"
#include "os.h"

using namespace oodos_rig;

namespace
{
    const std::string GS_CARD = OOGS_CARD;
    constexpr uint8_t SOUND_MODULE = 0xA;
    constexpr uint8_t SRC_MOD = ooe::emu::SoundFw::SRC_MOD, SRC_EFFECTS = ooe::emu::SoundFw::SRC_EFFECTS;
    constexpr uint16_t DP_MEMSIZE = 0x090; // the protocol's registers: the card's memory in 64 KB units,
    constexpr uint16_t DP_IEN = 0x0A3;     //   its interrupts (EVT, bit 0, on while a program takes its events)
    constexpr unsigned HEARD = 100; // a voice heard at all: silence is 0
    constexpr unsigned LOUD = 1000; // the MOD's square heard (+-64 of 127 at unity)
    constexpr size_t FRAMES = 4800; // the card's output listened to at each step: 100 ms of it at 48 kHz
    // GS's own errors (gs.h).
    constexpr long GS_STATE = 130, GS_HELD = 133;
    // gsn.c's.
    constexpr uint32_t BIG = 147456, BIG_LOOP = BIG - 16384, STRM = 22528;
    constexpr unsigned CHUNK = 4096, CHUNKS = 6;

    /// mkbig.py's GSNBIG.SMP: byte i.
    uint8_t big(uint32_t i)
    {
        if (i >= BIG_LOOP)
            return (i & 16) ? 0x40 : 0xC0;
        return static_cast<uint8_t>(i ^ (i >> 8) ^ (i >> 16));
    }

    /// The loudest sample on each side.
    struct Peaks
    {
        unsigned left = 0, right = 0;
        unsigned both() const { return std::max(left, right); }
    };

    /// The kit booted from OOGS's card to the main screen's shell.
    struct Snd : Boot
    {
        Snd() : Boot(card_media(GS_CARD))
        {
            REQUIRE(prompt(*this));
            main_screen = screen_log = true;
            REQUIRE(screen_ready(*this));
        }

        ooe::emu::DpCard &card() const
        {
            ooe::emu::DpCard *c = rig.dp_card(SOUND_MODULE);
            REQUIRE(c != nullptr);
            return *c;
        }
        ooe::emu::SoundFw &fw() const
        {
            auto *s = dynamic_cast<ooe::emu::DpSound *>(&card());
            REQUIRE(s != nullptr);
            return s->firmware();
        }
        /// The card's output (or `source`'s alone) until FRAMES frames have come: each side's loudest sample.
        Peaks listen(uint8_t source = ooe::emu::SoundFw::TAP_OUT)
        {
            std::vector<int16_t> t;
            fw().set_tap(true, source);
            const bool got = run_until(
                *this,
                [&]
                {
                    const std::vector<int16_t> more = fw().take_tap();
                    t.insert(t.end(), more.begin(), more.end());
                    return t.size() >= 2 * FRAMES;
                },
                10000);
            fw().set_tap(false);
            if (!got)
                std::printf("  the tap took %zu frames, not %zu\n", t.size() / 2, FRAMES);
            REQUIRE(got);
            Peaks p;
            for (size_t i = 0; i + 1 < t.size(); i += 2)
            {
                p.left = std::max<unsigned>(p.left, t[i] < 0 ? -t[i] : t[i]);
                p.right = std::max<unsigned>(p.right, t[i + 1] < 0 ? -t[i + 1] : t[i + 1]);
            }
            return p;
        }
        /// GSN said `line`, whole.
        bool has(const std::string &line) const
        {
            const bool got = out.find("gsn: " + line + "\r\n") != std::string::npos;
            if (!got)
                std::printf("  no line \"gsn: %s\" in:\n%s\n", line.c_str(), out.c_str());
            return got;
        }
        /// The number GSN said last after "gsn: WHAT ".
        long value(const std::string &what) const
        {
            const size_t at = out.rfind("gsn: " + what + " ");
            if (at == std::string::npos)
            {
                std::printf("  no \"gsn: %s\" in:\n%s\n", what.c_str(), out.c_str());
                return -1;
            }
            return std::stol(out.substr(at + 6 + what.size()));
        }
        void run(const std::string &word, const std::string &first, unsigned limit_ms = 30000)
        {
            command(*this, "GSN " + word);
            REQUIRE(until("gsn: " + first + "\r\n", limit_ms));
        }
        /// A key, then GSN's line `next`.
        void key_then(const std::string &next, unsigned limit_ms = 30000)
        {
            REQUIRE(rig.type_usb("X"));
            REQUIRE(until("gsn: " + next + "\r\n", limit_ms));
        }
        /// A key, for GSN's last step: then closed().
        void key() { REQUIRE(rig.type_usb("X")); }
        /// GSN's end: "closed", the prompt, the card given back with nothing of GSN's on it.
        void closed(unsigned limit_ms = 30000)
        {
            REQUIRE(until("gsn: closed\r\n", limit_ms));
            REQUIRE(prompt(*this));
            CHECK(card().handles() == 0);
            CHECK(out.find("GSN: exit code") == std::string::npos);
        }
    };
} // namespace

// ---- effects --------------------------------------------------------------------------------------------------------

// A looped sample played on a voice is heard; its pan moves it between the ears, its volume scales it; a one-shot's
// end comes back as the card's event (gsn_playing 0 by VOICE_DONE, waited for asleep).
TEST(an_effect_is_heard_and_its_pan_and_volume_change_the_cards_output)
{
    Snd m;
    m.run("effects", "centre");
    CHECK(m.has("events 1"));
    CHECK(m.card().peek(DP_IEN) == 1); // the card's events asked for: its EVT interrupt on
    CHECK(m.has("playing 1"));
    const Peaks centre = m.listen();
    CHECK(centre.left > HEARD);
    CHECK(centre.right > HEARD);
    m.key_then("left");
    const Peaks left = m.listen();
    CHECK(left.left > HEARD);
    CHECK(left.right * 4 < left.left);
    m.key_then("right");
    const Peaks right = m.listen();
    CHECK(right.right > HEARD);
    CHECK(right.left * 4 < right.right);
    m.key_then("quiet");
    const Peaks quiet = m.listen();
    CHECK(quiet.both() > 0);
    CHECK(quiet.both() * 2 < centre.both());
    m.key_then("one-shot done 1", 60000);
    CHECK(m.has("stopped playing 0"));
    m.closed();
    CHECK(m.listen().both() == 0);
}

// ---- music ----------------------------------------------------------------------------------------------------------

TEST(music_starts_pauses_resumes_and_stops)
{
    Snd m;
    using MP = ooe::emu::ModPlayer;
    m.run("music", "music playing");
    CHECK(m.value("state") == 1);
    CHECK(m.fw().mod_player().state() == MP::PLAYING);
    CHECK(m.listen(SRC_MOD).both() > LOUD);
    m.key_then("music paused");
    CHECK(m.value("state") == 2);
    CHECK(m.fw().mod_player().state() == MP::PAUSED);
    CHECK(m.listen(SRC_MOD).both() < HEARD);
    m.key_then("music resumed");
    CHECK(m.value("state") == 1);
    CHECK(m.fw().mod_player().state() == MP::PLAYING);
    CHECK(m.listen(SRC_MOD).both() > LOUD);
    m.key_then("music volume");
    CHECK(m.fw().mix_level(SRC_MOD) == 0);
    CHECK(m.listen().both() < HEARD);
    m.key_then("music stopped");
    CHECK(m.value("state") == 0);
    CHECK(m.fw().mod_player().state() == MP::STOPPED);
    CHECK(m.fw().mix_level(SRC_MOD) == 255);
    m.key();
    m.closed();
}

// ---- streams --------------------------------------------------------------------------------------------------------

namespace
{
    /// GSN's stream ran to its end (`word` its step): its own frames are the chunks' samples, `bytes` of them, every
    /// one in the order sent (chunk k's 1000 x (k + 1)), and no chunk came short of what the card asked for.
    void stream_plays(const std::string &word, unsigned chunks, size_t bytes, Snd &m)
    {
        m.fw().set_stream_tap(true);
        command(m, "GSN " + word);
        REQUIRE(m.until("gsn: stream ended 1\r\n", 60000));
        m.closed();
        CHECK(m.has("chunks " + std::to_string(chunks)));
        CHECK(m.out.find("room short") == std::string::npos);
        const std::vector<int16_t> t = m.fw().take_stream_tap();
        const size_t per = CHUNK / 2; // 16-bit mono: a frame each two bytes, given to both sides
        CHECK(t.size() == bytes); // (two sides of a frame of two bytes)
        size_t wrong = 0;
        for (size_t i = 0; i + 1 < t.size(); i += 2)
        {
            const int16_t want = static_cast<int16_t>(1000 * (i / 2 / per + 1));
            if (t[i] != want || t[i + 1] != want)
            {
                if (!wrong)
                    std::printf("  frame %zu is %d, %d, not %d\n", i / 2, t[i], t[i + 1], want);
                ++wrong;
            }
        }
        CHECK(wrong == 0);
    }
} // namespace

// Six chunks, each sent when the card asks (its NEED, by the input queue): played in the order sent.
TEST(a_stream_asks_for_its_chunks_and_plays_them_in_order)
{
    Snd m;
    stream_plays("stream", CHUNKS, size_t(CHUNK) * CHUNKS, m);
    CHECK(m.has("events 1"));
}

// The same with no input device open: the polled mode, the card's state read at each poll, no events asked for.
TEST(a_stream_plays_in_order_in_the_polled_mode)
{
    Snd m;
    stream_plays("stream polled", CHUNKS, size_t(CHUNK) * CHUNKS, m);
    CHECK(m.has("events 0"));
    CHECK(m.card().peek(DP_IEN) == 0); // no one listening
}

// From a file by gsn_stream_ffeed, five chunks and a half: the last chunk what remains, then the end.
TEST(a_stream_fed_from_a_file_with_a_short_last_chunk_plays_it_all)
{
    Snd m;
    stream_plays("fstream", (STRM + CHUNK - 1) / CHUNK, STRM, m);
    CHECK(m.has("left 0"));
    CHECK(m.has("over room 2")); // GS_E_BADARG
    CHECK(m.has("need after refusal 1"));
    CHECK(m.out.find("ffeed got") == std::string::npos);
}

// Across the modes: two chunks with the card's events, gsi_close (the console has its keys again), two polled,
// gsi_open, two with events again. No need is lost at either change: every chunk plays, in order.
TEST(a_stream_goes_on_across_the_modes_at_gsi_close_and_gsi_open)
{
    Snd m;
    m.fw().set_stream_tap(true);
    command(m, "GSN switch");
    REQUIRE(m.until("gsn: console keys\r\n", 60000));
    CHECK(m.has("closed events 0"));
    CHECK(m.card().peek(DP_IEN) == 0); // the device given back: no one listening
    REQUIRE(m.rig.type_usb("X"));      // the console's key, as CON_IN reads it
    REQUIRE(m.until("gsn: opened events 1\r\n", 60000));
    REQUIRE(m.until("gsn: stream ended 1\r\n", 60000));
    m.closed();
    CHECK(m.has("chunks " + std::to_string(CHUNKS)));
    const std::vector<int16_t> t = m.fw().take_stream_tap();
    const size_t per = CHUNK / 2;
    CHECK(t.size() == size_t(CHUNK) * CHUNKS);
    size_t wrong = 0;
    for (size_t i = 0; i + 1 < t.size(); i += 2)
        if (t[i] != static_cast<int16_t>(1000 * (i / 2 / per + 1)))
            ++wrong;
    CHECK(wrong == 0);
}

// ---- a load from a file ---------------------------------------------------------------------------------------------

// GSNBIG.SMP, 144 KB, more than two of the program's banks and far more than any buffer GSN has, loaded by
// gsn_sample_fload (OODOS's SND_FLOAD: its own buffer, the card's DMA): the card holds it byte for byte, and its loop
// (the last 16 KB) is heard.
TEST(a_sample_larger_than_the_programs_memory_loads_from_a_file)
{
    Snd m;
    m.run("big", "big playing", 120000);
    CHECK(m.has("big kb " + std::to_string(BIG / 1024)));
    CHECK(m.has("big at end 1"));
    const long h = m.value("big handle");
    REQUIRE(h >= 0x100);
    std::vector<uint8_t> want(BIG);
    for (uint32_t i = 0; i < BIG; ++i)
        want[i] = big(i);
    CHECK(m.card().handle_read(static_cast<uint16_t>(h), 0, BIG) == want);
    CHECK(m.listen(SRC_EFFECTS).both() > HEARD);
    m.key();
    m.closed();
}

// ---- the card's events beside the program's input ------------------------------------------------------------------

// The program's input device carries the card's events: they come to gsn and to gsi_event.
TEST(the_cards_events_come_with_the_programs_input)
{
    Snd m;
    command(m, "GSN shared");
    REQUIRE(m.until("gsn: closed\r\n", 60000));
    REQUIRE(prompt(m));
    CHECK(m.has("events 0")); // (before gsi_open: polled)
    CHECK(m.has("input events 1"));
    CHECK(m.has("input event 1"));
    CHECK(m.has("input playing 0"));
    CHECK(m.card().handles() == 0);
    CHECK(m.card().peek(DP_IEN) == 0); // no one listening
}

// Keys and the mouse while GS holds the card: gsn_wait reads the events waiting, but the area changes only at
// gsi_poll (G1's contract), and gsi_event gives key A's press, then its release.
TEST(keys_and_the_mouse_change_only_at_gsi_poll_while_the_card_is_held)
{
    Snd m;
    constexpr uint8_t KEY_A = 0x04, ESCAPE = 0x29;
    m.run("keys", "keys ready");
    REQUIRE(m.rig.usb_key(KEY_A, true));
    REQUIRE(m.until("gsn: event down\r\n"));
    m.rig.session().usb()->mouse_move(5, -3);
    REQUIRE(m.until("gsn: mouse before poll 320 after 325\r\n"));
    REQUIRE(m.rig.usb_key(KEY_A, false));
    REQUIRE(m.until("gsn: event up\r\n"));
    REQUIRE(m.rig.usb_key(ESCAPE, true));
    m.rig.usb_key(ESCAPE, false);
    m.closed();
    CHECK(m.has("held before poll 0 after 1"));
    CHECK(m.has("held before poll 1 after 0"));
}

// ---- the card, one program at a time --------------------------------------------------------------------------------

TEST(the_card_already_held_is_gs_e_held_and_gs_shutdown_gives_it_back)
{
    Snd m;
    m.run("held", "closed");
    REQUIRE(prompt(m));
    CHECK(m.has("caps sound 1"));
    CHECK(m.value("caps snd iface") >= 3);
    CHECK(m.has("caps snd mem " + std::to_string(m.card().peek(DP_MEMSIZE) | m.card().peek(DP_MEMSIZE + 1) << 8)));
    CHECK(m.has("caps snd mod 1"));
    CHECK(m.has("caps snd free 1"));
    CHECK(m.has("open 0"));
    CHECK(m.has("again " + std::to_string(GS_STATE)));
    CHECK(m.has("child open " + std::to_string(GS_HELD))); // the holder's child: another program
    CHECK(m.has("child code 0"));
    CHECK(m.has("shutdown 0"));
    CHECK(m.has("after flags " + std::to_string(SNF_CARD))); // no one holds it
    CHECK(m.has("close after " + std::to_string(GS_STATE)));
    CHECK(m.card().handles() == 0);
}

int main()
{
    std::printf("the test API %s, kit %s\n", ooe::test_api::version_string().c_str(), KIT.c_str());
    return oodos_test::run_all();
}
