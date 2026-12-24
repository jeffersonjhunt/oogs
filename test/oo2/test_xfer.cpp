/**
 * @file test_xfer.cpp
 * @brief OOGS's G3 on the emulated OO-2, under OODOS at oogs's OODOS_PIN (oodos's test/oo2 rig): rectangles moved by
 * DMA (VID_WRITE, VID_READ) and through the aperture, the path chosen or forced, and surfaces loaded from files by
 * DMA (VID_FLOAD), by GSX.816 (progs/gsx.c) linked with oogs.lib; and the measurement of the three ways a 64 KB
 * surface reaches the card.
 * @copyright Copyright (c) 2026 Jefferson J. Hunt (MIT)
 *
 * GSX is on the card's /System/Commands, its files (mkdata.py's) in SYSTEM:/GS. It says each step as "gsx: ..." and
 * waits for a key where the test reads the card's memory: each surface's bytes are compared whole with what was sent.
 * Every wait is on a condition: a line said. The measurement (OODOS_MEASURE=1) prints the machine's times GSX says,
 * and checks nothing of them.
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
    constexpr long GS_STATE = 130; // GS's own (gs.h); OODOS's E_BADARG and E_NOTFOUND are os.h's

    /// Each byte i of mkdata.py's files, and of the memory gsx.c fills: PAT(i).
    uint8_t pat(uint32_t i) { return static_cast<uint8_t>(i + (i >> 8) * 3 + (i >> 16) * 7); }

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

        /// The number GSX said after "gsx: WHAT " (the first such line with a number there), or -1 if it said none.
        long value(const std::string &what) const
        {
            const std::string key = "gsx: " + what + " ";
            for (size_t at = out.find(key); at != std::string::npos; at = out.find(key, at + 1))
            {
                const char c = at + key.size() < out.size() ? out[at + key.size()] : 0;
                if (c >= '0' && c <= '9')
                    return std::stol(out.substr(at + key.size()));
            }
            std::printf("  no \"%s\" and a number in:\n%s\n", key.c_str(), out.c_str());
            return -1;
        }
        /// GSX ran `line` to `last` said, and waits for a key.
        void run(const std::string &line, const std::string &last)
        {
            command(*this, "GSX " + line);
            REQUIRE(until("gsx: " + last + "\r\n", 60000));
            REQUIRE(settle(*this));
        }
        /// Surface `handle`'s first want.size() bytes, from the card's memory, the same as `want`.
        bool surface_is(long handle, const std::vector<uint8_t> &want) const
        {
            REQUIRE(handle > 0);
            const std::vector<uint8_t> got =
                card().handle_read(static_cast<uint16_t>(handle), 0, static_cast<uint32_t>(want.size()));
            REQUIRE(got.size() == want.size());
            unsigned wrong = 0;
            for (size_t i = 0; i < got.size(); ++i)
                if (got[i] != want[i] && ++wrong <= 8)
                    std::printf("  byte %zu is %u, not %u\n", i, got[i], want[i]);
            if (wrong)
                std::printf("  %u bytes differ\n", wrong);
            return wrong == 0;
        }
        /// GSX's end: "closed", the prompt, with only the kernel's handles on the card.
        void closed()
        {
            REQUIRE(rig.type_usb("X"));
            REQUIRE(until("gsx: closed\r\n"));
            REQUIRE(prompt(*this));
            REQUIRE(shown_frame(*this));
            CHECK(card().handles() == kernel_handles);
            CHECK(peek16(0x11) == K_H_TEXT);
            CHECK(peek16(0x13) == K_H_FONT);
            CHECK(out.find("GSX: exit code") == std::string::npos);
        }
    };

    /// n bytes of PAT(i) ^ x.
    std::vector<uint8_t> pattern(size_t n, uint8_t x = 0)
    {
        std::vector<uint8_t> v(n);
        for (size_t i = 0; i < n; ++i)
            v[i] = pat(static_cast<uint32_t>(i)) ^ x;
        return v;
    }
} // namespace

// ---- from memory ----------------------------------------------------------------------------------------------------

// A 256 x 256 surface by each path, forced: by DMA (a mapped surface out of the aperture after) and through the
// aperture (mapped after), each read back the same and the card's bytes what was sent; GST_AUTO takes DMA for the
// whole surface and the aperture for a small block; DMA from rows apart in memory; a locked surface refused by
// GST_DMA and read by GST_AUTO through the aperture after DMA, the bytes what was sent and the lock kept; rows apart
// by GST_AUTO, long ones by DMA and short ones through the aperture, read back by DMA at the pitch; memory in the
// aperture moved through it. (The card's refusal of rectangles, GS's fall back to the aperture, can't be had on the
// rig: every kit's video card has them. test/README.md says so.)
TEST(rectangles_move_by_dma_and_through_the_aperture_and_read_back_the_same)
{
    Gs m;
    m.run("mem", "mem");
    REQUIRE(m.value("rect") == 1); // OODOS's VID_WRITE and VID_READ (video interface 6)
    CHECK(m.value("dma premapped") == 1);
    CHECK(m.value("dma up") == 0);
    CHECK(m.value("dma mapped") == 0); // the card took it out of the aperture
    CHECK(m.value("dma down") == 0);
    CHECK(m.value("dma differ") == 0);
    CHECK(m.value("ap up") == 0);
    CHECK(m.value("ap mapped") == 1);
    CHECK(m.value("ap down") == 0);
    CHECK(m.value("ap differ") == 0);
    CHECK(m.value("auto premapped") == 1);
    CHECK(m.value("auto up") == 0);
    CHECK(m.value("auto mapped") == 0);  // DMA: the card took it out of the aperture
    CHECK(m.value("small up") == 0);
    CHECK(m.value("small mapped") == 1); // 32 bytes: the aperture
    CHECK(m.value("pitch up") == 0);
    CHECK(m.value("locked dma") == GS_STATE);
    CHECK(m.value("locked auto") == 0);
    CHECK(m.value("locked differ") == 0); // read through the aperture after DMA: what was sent
    CHECK(m.value("lock kept") == 1);
    CHECK(m.value("rows premapped") == 1);
    CHECK(m.value("rows up") == 0);
    CHECK(m.value("rows mapped") == 0);       // rows of 1,024 apart: GST_AUTO's DMA, a call a row
    CHECK(m.value("short rows up") == 0);
    CHECK(m.value("short rows mapped") == 1); // rows of 128 apart: the aperture
    CHECK(m.value("rows down") == 0);
    CHECK(m.value("rows differ") == 0);       // VID_READ a row at a time, the gaps between untouched
    CHECK(m.value("from aperture") == 1);
    CHECK(m.value("aperture up") == 0);
    CHECK(m.value("aperture mapped") == 1);   // memory in the aperture: the aperture path
    CHECK(m.value("path 3") == E_BADARG);

    CHECK(m.surface_is(m.value("a"), pattern(65536)));
    CHECK(m.surface_is(m.value("b"), pattern(65536, 0x55)));
    std::vector<uint8_t> c = pattern(65536, 0xAA);
    for (unsigned y = 16; y < 20; ++y)
        for (unsigned x = 16; x < 24; ++x)
            c[y * 256 + x] = 0x11;
    for (unsigned k = 0; k < 8; ++k)
        for (unsigned j = 0; j < 128; ++j)
            c[(100 + k) * 256 + 64 + j] = pat(512 * k + j);
    CHECK(m.surface_is(m.value("c"), c));
    std::vector<uint8_t> d(1024 * 16, 0);
    for (unsigned y = 0; y < 16; ++y)
        for (unsigned x = 0; x < (y < 8 ? 1024u : 128u); ++x)
            d[y * 1024 + x] = pat(2048 * y + x);
    CHECK(m.surface_is(m.value("d"), d));
    CHECK(m.surface_is(m.value("e"), pattern(65536))); // A's bytes, from its aperture address
    m.closed();
}

// ---- from files -----------------------------------------------------------------------------------------------------

// A surface loaded whole by its file's path; runs of bytes at offsets, from an open handle (its position moving on)
// and from a byte of a file by path; and the refusals, each before any byte moves: a closed handle, a short file, a
// surface too small (by OODOS and by GS), a locked surface, a file not there.
TEST(surfaces_load_from_files_whole_and_at_offsets_and_the_refusals_move_nothing)
{
    Gs m;
    m.run("file", "file");
    CHECK(m.value("path premapped") == 1);
    CHECK(m.value("path") == 0);
    CHECK(m.value("path loaded") == 65536);
    CHECK(m.value("path mapped") == 0);
    CHECK(m.value("offset") == 0);
    CHECK(m.value("offset loaded") == 2048);
    CHECK(m.value("next") == 0);
    CHECK(m.value("next loaded") == 512);
    CHECK(m.value("at") == 0);
    CHECK(m.value("at loaded") == 1000);
    CHECK(m.value("closed handle") == E_NOTFOUND);
    CHECK(m.value("short length") == E_BADARG);
    CHECK(m.value("short at") == E_BADARG);
    CHECK(m.value("small rest") == E_BADARG);
    CHECK(m.value("small length") == E_BADARG);
    CHECK(m.value("locked") == GS_STATE);
    CHECK(m.value("missing") == E_NOTFOUND);

    const std::vector<uint8_t> file = pattern(65536);
    CHECK(m.surface_is(m.value("p"), file));
    std::vector<uint8_t> q(65536, 0);
    std::copy(file.begin(), file.begin() + 2048, q.begin() + 100 * 256);
    std::copy(file.begin() + 2048, file.begin() + 2560, q.begin());
    std::copy(file.begin() + 60000, file.begin() + 61000, q.begin() + 200 * 256);
    CHECK(m.surface_is(m.value("q"), q));
    CHECK(m.surface_is(m.value("t"), std::vector<uint8_t>(64 * 64, 0))); // nothing moved by the refusals
    m.closed();
}

// A 640 x 480 surface (300 KB) from a file, with every byte of memory the program could have taken: the bytes go from
// the file to the card without passing through the program.
TEST(a_file_larger_than_the_programs_free_memory_loads_into_a_surface)
{
    Gs m;
    m.run("big", "big done");
    const long free_bytes = m.value("free");
    std::printf("  the program took %ld bytes; %ld free after\n", m.value("taken"), free_bytes);
    CHECK(free_bytes >= 0);
    CHECK(free_bytes < 640 * 480);
    CHECK(m.value("big") == 0);
    CHECK(m.value("big loaded") == 640 * 480);
    CHECK(m.surface_is(m.value("s"), pattern(640 * 480)));
    m.closed();
}

// ---- the measurement ----------------------------------------------------------------------------------------------

// A 64 KB surface (256 x 256 I8) three ways, in the machine's time, and small rectangles by DMA and the aperture: a
// measurement (OODOS_MEASURE=1), printed, never a guard. GSX's own clock (TM_MS) is the machine's.
MEASURE(a_64_kb_surface_by_vid_fload_by_fs_read_and_vid_write_and_through_the_aperture_measured)
{
    Gs m;
    command(m, "GSX bench");
    REQUIRE(m.until("gsx: closed\r\n", 600000));
    std::printf("  at %u Hz\n", static_cast<unsigned>(m.rig.cpu_hz()));
    for (size_t at = m.out.find("gsx: time "); at != std::string::npos; at = m.out.find("gsx: time ", at + 1))
    {
        const size_t end = m.out.find("\r\n", at);
        std::printf("  %s\n", m.out.substr(at + 10, end - at - 10).c_str());
    }
    REQUIRE(prompt(m));
}

int main()
{
    std::printf("the test API %s, kit %s\n", ooe::test_api::version_string().c_str(), KIT.c_str());
    return oodos_test::run_all();
}
