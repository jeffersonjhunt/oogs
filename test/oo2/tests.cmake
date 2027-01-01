# OOGS's tests on OODOS, for oodos's test/oo2/CMakeLists.txt to include (its OODOS_OUTSIDE): `make test-oo2` runs them
# (test/README.md). From the rig: its headers, the kernel's card, the card builder's SYSCARD_ARGS and SYSCARD_DEPS, and
# the kits. From this repository: OOGS_SRC (its tree) and OOGS_OOCC (the oocc that built build/oogs.lib, which links
# GST.816 too).
set(GS_TEST "${CMAKE_CURRENT_LIST_DIR}")
set(GS_BUILD "${CMAKE_CURRENT_BINARY_DIR}/oogs-test")
set(GS_LIB "${OOGS_SRC}/build/oogs.lib")
file(MAKE_DIRECTORY "${GS_BUILD}")
if(NOT EXISTS "${OOGS_OOCC}/bin/cl65")
    message(FATAL_ERROR "OOGS_OOCC names no oocc: run the tests by `make test-oo2`")
endif()

# GST.816, the test program (progs/gst.c), linked with oogs.lib by cl65 -t oodos -O; a warning fails it.
file(GLOB GS_HEADERS CONFIGURE_DEPENDS "${OOGS_SRC}/include/*.h" "${OOGS_SRC}/include/gs/*.h")
add_custom_command(
    OUTPUT "${GS_BUILD}/GST.816"
    COMMAND sh -c "\"$0\" -t oodos -O -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$4\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GST.816" "${GS_TEST}/progs/gst.c" "${GS_LIB}"
    DEPENDS "${GS_TEST}/progs/gst.c" "${GS_LIB}" ${GS_HEADERS}
    COMMENT "GST.816, OOGS's test program, with oogs.lib"
    VERBATIM)

# GSG.816, G2's drawing test program (progs/gsg.c), linked the same way.
add_custom_command(
    OUTPUT "${GS_BUILD}/GSG.816"
    COMMAND sh -c "\"$0\" -t oodos -O -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$4\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GSG.816" "${GS_TEST}/progs/gsg.c" "${GS_LIB}"
    DEPENDS "${GS_TEST}/progs/gsg.c" "${GS_LIB}" ${GS_HEADERS}
    COMMENT "GSG.816, OOGS's drawing test program, with oogs.lib"
    VERBATIM)

# GSX.816, G3's transfers' test program (progs/gsx.c), linked the same way.
add_custom_command(
    OUTPUT "${GS_BUILD}/GSX.816"
    COMMAND sh -c "\"$0\" -t oodos -O -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$4\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GSX.816" "${GS_TEST}/progs/gsx.c" "${GS_LIB}"
    DEPENDS "${GS_TEST}/progs/gsx.c" "${GS_LIB}" ${GS_HEADERS}
    COMMENT "GSX.816, OOGS's transfers' test program, with oogs.lib"
    VERBATIM)

# G3's files (mkdata.py), for SYSTEM:/GS.
set(GS_DATA_FILES PAT64.I8 PAT64B.I8 BIG.I8 SHORT.I8)
set(GS_DATA "${GS_BUILD}/data")
list(TRANSFORM GS_DATA_FILES PREPEND "${GS_DATA}/" OUTPUT_VARIABLE GS_DATA_PATHS)
add_custom_command(
    OUTPUT ${GS_DATA_PATHS}
    COMMAND "${Python3_EXECUTABLE}" -I "${GS_TEST}/mkdata.py" "${GS_DATA}"
    DEPENDS "${GS_TEST}/mkdata.py"
    COMMENT "G3's test files"
    VERBATIM)
set(GS_DATA_ARGS)
foreach(f ${GS_DATA_FILES})
    list(APPEND GS_DATA_ARGS --data "GS/${f}=${GS_DATA}/${f}")
endforeach()

# GSN.816, G4's sound test program (progs/gsn.c), linked the same way; and its files for loads from a file
# (mkbig.py): GSNBIG.SMP, a sample of 144 KB, and GSNSTRM.RAW, a stream's.
add_custom_command(
    OUTPUT "${GS_BUILD}/GSN.816"
    COMMAND sh -c "\"$0\" -t oodos -O -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$4\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GSN.816" "${GS_TEST}/progs/gsn.c" "${GS_LIB}"
    DEPENDS "${GS_TEST}/progs/gsn.c" "${GS_LIB}" ${GS_HEADERS}
    COMMENT "GSN.816, OOGS's sound test program, with oogs.lib"
    VERBATIM)
add_custom_command(
    OUTPUT "${GS_BUILD}/GSNBIG.SMP" "${GS_BUILD}/GSNSTRM.RAW"
    COMMAND "${Python3_EXECUTABLE}" -I "${GS_TEST}/mkbig.py" big "${GS_BUILD}/GSNBIG.SMP"
    COMMAND "${Python3_EXECUTABLE}" -I "${GS_TEST}/mkbig.py" stream "${GS_BUILD}/GSNSTRM.RAW"
    DEPENDS "${GS_TEST}/mkbig.py"
    COMMENT "GSNBIG.SMP and GSNSTRM.RAW, GSN's sample of 144 KB and its stream's file"
    VERBATIM)

# (oogs issue 37) GSF.816, the fixed point's test program (progs/gsf.c, with progs/gsf_cases.h), linked the same way;
# and GSFM.816, the same built with cl65 -muldiv and linked with oogs-muldiv.lib, the library built so (the Makefile).
set(GS_LIB_MD "${OOGS_SRC}/build/oogs-muldiv.lib")
add_custom_command(
    OUTPUT "${GS_BUILD}/GSF.816"
    COMMAND sh -c "\"$0\" -t oodos -O -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$4\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GSF.816" "${GS_TEST}/progs/gsf.c" "${GS_LIB}"
    DEPENDS "${GS_TEST}/progs/gsf.c" "${GS_TEST}/progs/gsf_cases.h" "${GS_LIB}" ${GS_HEADERS}
    COMMENT "GSF.816, OOGS's fixed point's test program, with oogs.lib"
    VERBATIM)
add_custom_command(
    OUTPUT "${GS_BUILD}/GSFM.816"
    COMMAND sh -c "\"$0\" -t oodos -O -muldiv -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$4\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GSFM.816" "${GS_TEST}/progs/gsf.c" "${GS_LIB_MD}"
    DEPENDS "${GS_TEST}/progs/gsf.c" "${GS_TEST}/progs/gsf_cases.h" "${GS_LIB_MD}" ${GS_HEADERS}
    COMMENT "GSFM.816, OOGS's fixed point's test program built with -muldiv, with oogs-muldiv.lib"
    VERBATIM)

# GSR.816, G5a's and G5b's test program for columns and runs (progs/gsr.c, with progs/gsr_scene.h and gsr_rscene.h),
# linked the same way.
add_custom_command(
    OUTPUT "${GS_BUILD}/GSR.816"
    COMMAND sh -c "\"$0\" -t oodos -O -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$4\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GSR.816" "${GS_TEST}/progs/gsr.c" "${GS_LIB}"
    DEPENDS "${GS_TEST}/progs/gsr.c" "${GS_TEST}/progs/gsr_scene.h" "${GS_TEST}/progs/gsr_rscene.h" "${GS_LIB}"
            ${GS_HEADERS}
    COMMENT "GSR.816, OOGS's scaled columns' test program, with oogs.lib"
    VERBATIM)

# GSJ.816, G1's jobs sample and test program (progs/gsj.c, oogs issue 23), linked the same way; and GSJH.816, the
# same with GSJ_HOLD, linked with the post walk built with GSR_HOLD (src/gsr_col.s: test 19's hold between its two
# reads of a scaler's entry), which ld65 takes before oogs.lib's. The hold is never in oogs.lib.
add_custom_command(
    OUTPUT "${GS_BUILD}/GSJ.816"
    COMMAND sh -c "\"$0\" -t oodos -O -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$4\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GSJ.816" "${GS_TEST}/progs/gsj.c" "${GS_LIB}"
    DEPENDS "${GS_TEST}/progs/gsj.c" "${GS_LIB}" ${GS_HEADERS}
    COMMENT "GSJ.816, OOGS's jobs sample, with oogs.lib"
    VERBATIM)
add_custom_command(
    OUTPUT "${GS_BUILD}/GSJH.816"
    COMMAND sh -c "\"$0\" -t oodos -O --asm-define GSR_HOLD -c -o \"$2.hold.o\" \"$5\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; \"$0\" -t oodos -O -DGSJ_HOLD -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$2.hold.o\" \"$4\" 2>> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GSJH.816" "${GS_TEST}/progs/gsj.c" "${GS_LIB}"
            "${OOGS_SRC}/src/gsr_col.s"
    DEPENDS "${GS_TEST}/progs/gsj.c" "${OOGS_SRC}/src/gsr_col.s" "${GS_LIB}" ${GS_HEADERS}
    COMMENT "GSJH.816, the jobs sample with the walk's hold (test 19)"
    VERBATIM)

# GSA.APP, G5d's OO-AP jobs' test program (progs/gsa.c, oogs issue 17), a bundle: COMMAND.816, linked the same way,
# with EXAMPLE.MC beside it, ooap's own example overlay (the emulator's copy at its pin, as oodos's tests take it), and
# BAD.MC, the same with one byte changed (mkbad.py). GSA.816, the same program alone, goes on OODOS 2.16's card.
load_cache("${ooe-6502_DIR}" READ_WITH_PREFIX GS_OOE_ CMAKE_HOME_DIRECTORY) # (the emulator's source)
set(GS_EXAMPLE_MC "${GS_OOE_CMAKE_HOME_DIRECTORY}/test/host/ooap_traces/example.mc")
set(GS_APP "${GS_BUILD}/GSA.APP")
add_custom_command(
    OUTPUT "${GS_BUILD}/GSA.816"
    COMMAND sh -c "\"$0\" -t oodos -O -I \"$1\" -o \"$2\" -m \"$2.map\" \"$3\" \"$4\" 2> \"$2.warn\" || { cat \"$2.warn\"; exit 1; }; if [ -s \"$2.warn\" ]; then cat \"$2.warn\"; exit 1; fi"
            "${OOGS_OOCC}/bin/cl65" "${OOGS_SRC}/include" "${GS_BUILD}/GSA.816" "${GS_TEST}/progs/gsa.c" "${GS_LIB}"
    DEPENDS "${GS_TEST}/progs/gsa.c" "${GS_LIB}" ${GS_HEADERS}
    COMMENT "GSA.816, OOGS's OO-AP jobs' test program, with oogs.lib"
    VERBATIM)
add_custom_command(
    OUTPUT "${GS_APP}/COMMAND.816" "${GS_APP}/EXAMPLE.MC" "${GS_APP}/BAD.MC"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${GS_APP}"
    COMMAND ${CMAKE_COMMAND} -E copy "${GS_BUILD}/GSA.816" "${GS_APP}/COMMAND.816"
    COMMAND ${CMAKE_COMMAND} -E copy "${GS_EXAMPLE_MC}" "${GS_APP}/EXAMPLE.MC"
    COMMAND "${Python3_EXECUTABLE}" -I "${GS_TEST}/mkbad.py" "${GS_EXAMPLE_MC}" "${GS_APP}/BAD.MC"
    DEPENDS "${GS_BUILD}/GSA.816" "${GS_EXAMPLE_MC}" "${GS_TEST}/mkbad.py"
    COMMENT "GSA.APP: GSA.816 as COMMAND.816, EXAMPLE.MC and BAD.MC"
    VERBATIM)

# The card: the shell, GST.816, GSG.816, GSX.816, GSN.816, GSR.816, GSJ.816 and GSJH.816 in /System/Commands, G3's
# files in /GS and GSN's in SYSTEM.OOF's root; SYSTEM.OOF of 4 MB for them.
add_custom_command(
    OUTPUT "${GS_BUILD}/card.img"
    COMMAND "${Python3_EXECUTABLE}" -I "${MKSYSCARD}" ${SYSCARD_ARGS} --command "GST.816=${GS_BUILD}/GST.816"
            --command "GSG.816=${GS_BUILD}/GSG.816" --command "GSX.816=${GS_BUILD}/GSX.816"
            --command "GSF.816=${GS_BUILD}/GSF.816" --command "GSFM.816=${GS_BUILD}/GSFM.816"
            --command "GSN.816=${GS_BUILD}/GSN.816" --command "GSR.816=${GS_BUILD}/GSR.816"
            --command "GSJ.816=${GS_BUILD}/GSJ.816" --command "GSJH.816=${GS_BUILD}/GSJH.816"
            --command "GSA.APP=${GS_APP}" ${GS_DATA_ARGS}
            --data "GSNBIG.SMP=${GS_BUILD}/GSNBIG.SMP" --data "GSNSTRM.RAW=${GS_BUILD}/GSNSTRM.RAW"
            --size 4M "${GS_BUILD}/card.img"
    DEPENDS ${SYSCARD_DEPS} "${GS_BUILD}/GST.816" "${GS_BUILD}/GSG.816" "${GS_BUILD}/GSX.816" ${GS_DATA_PATHS}
            "${GS_BUILD}/GSF.816" "${GS_BUILD}/GSFM.816"
            "${GS_BUILD}/GSN.816" "${GS_BUILD}/GSNBIG.SMP" "${GS_BUILD}/GSNSTRM.RAW" "${GS_BUILD}/GSR.816"
            "${GS_BUILD}/GSJ.816" "${GS_BUILD}/GSJH.816" "${GS_APP}/COMMAND.816" "${GS_APP}/EXAMPLE.MC"
            "${GS_APP}/BAD.MC"
    COMMENT "OOGS's tests' card: the shell, GST.816 to GSJH.816, GSA.APP, G3's files and GSN's"
    VERBATIM)
add_custom_target(gs_card DEPENDS "${GS_BUILD}/card.img")

# (oogs issue 31) OODOS 2.16's released card, the last without threads, from the assets site at its pin
# (oodos-2.16-card.pin: its key, the .img.gz's sha256, the image's and its kit, as oocc's card pins are), with GSJ.816
# added to its /System/Commands by mkold.py: gsj_ on an OODOS that has no thread calls. Fetched once into the build
# folder, checked against the pin's sum.
file(READ "${GS_TEST}/oodos-2.16-card.pin" GS_OLD_PIN)
string(REGEX MATCH "^([^ ]+) ([0-9a-f]+) ([0-9a-f]+) (oo2/[0-9.]+)" GS_OLD_OK "${GS_OLD_PIN}")
if(NOT GS_OLD_OK)
    message(FATAL_ERROR "oodos-2.16-card.pin: not a card's pin")
endif()
set(GS_OLD_GZ "${GS_BUILD}/oodos-2.16.img.gz")
string(REPLACE "oo2/" "" GS_OLD_KIT "${CMAKE_MATCH_4}")
set(GS_OLD_KIT "${OO2_KITS}/${GS_OLD_KIT}")
file(DOWNLOAD "https://assets.oneoffendeavors.com/${CMAKE_MATCH_1}" "${GS_OLD_GZ}"
     EXPECTED_HASH SHA256=${CMAKE_MATCH_2} STATUS GS_OLD_GOT)
list(GET GS_OLD_GOT 0 GS_OLD_CODE)
if(NOT GS_OLD_CODE EQUAL 0)
    message(FATAL_ERROR "OODOS 2.16's card from the assets site: ${GS_OLD_GOT}")
endif()
add_custom_command(
    OUTPUT "${GS_BUILD}/oldcard.img"
    COMMAND "${Python3_EXECUTABLE}" -I "${GS_TEST}/mkold.py" "${GS_TEST}/oodos-2.16-card.pin" "${GS_OLD_GZ}"
            $<TARGET_FILE:oofs.tool> "${OODOS_ROOT}/tools/mkcard.py" "${GS_BUILD}/oldcard.img"
            "GSJ.816=${GS_BUILD}/GSJ.816" "GSA.816=${GS_BUILD}/GSA.816"
    DEPENDS "${GS_TEST}/mkold.py" "${GS_TEST}/oodos-2.16-card.pin" "${GS_OLD_GZ}" oofs.tool "${GS_BUILD}/GSJ.816"
            "${GS_BUILD}/GSA.816"
    COMMENT "OODOS 2.16's released card with GSJ.816 and GSA.816 (oogs issues 31, 17)"
    VERBATIM)
add_custom_target(gs_oldcard DEPENDS "${GS_BUILD}/oldcard.img")
add_dependencies(gs_card oo2_card oo2_oofsbin oo2_progs)
add_custom_target(gs_tests)

# The tests, by the rig's oo2_progtest: test_NAME.cpp as the test gs_NAME (in n shares, gs_NAME_KofN, each given its
# share as OODOS_SHARE). CARDS gs_card: each waits for OOGS's card alone (the kernel, OOFS.BIN, the shell), not the
# rig's own cards, which no test here boots and whose CP/M images need cpmtools.
set(GS_DEFS CARDS gs_card OOGS_CARD="${GS_BUILD}/card.img" OOGS_OO2_KIT_15="${OO2_KIT_15}"
    OOGS_OO2_KIT_16="${OO2_KIT_16}")
oo2_progtest(gs_core SHARES 3 SOURCE "${GS_TEST}/test_core.cpp" ${GS_DEFS})
oo2_progtest(gs_draw SHARES 3 SOURCE "${GS_TEST}/test_draw.cpp" ${GS_DEFS})
oo2_progtest(gs_xfer SOURCE "${GS_TEST}/test_xfer.cpp" ${GS_DEFS})
oo2_progtest(gs_sound SHARES 3 SOURCE "${GS_TEST}/test_sound.cpp" ${GS_DEFS})
# G5a's: the host's twin of every scene is gsr_col_ref, from the library's own src/gsr_ref.c, built into the test.
oo2_progtest(gs_render SOURCE "${GS_TEST}/test_render.cpp" ${GS_DEFS})
target_sources(test_gs_render PRIVATE "${OOGS_SRC}/src/gsr_ref.c")
target_include_directories(test_gs_render PRIVATE "${OOGS_SRC}/include" "${OOGS_SRC}/src" "${GS_TEST}/progs")
# (oogs issue 37) The fixed point: GSF.816 on the rig's kit, GSFM.816 on kit oo2/0.17, the first with the
# NorthBridge's multiply and divide unit (chipset revision 7). The operands from progs/gsf_cases.h, built in.
oo2_progtest(gs_fixed SOURCE "${GS_TEST}/test_fixed.cpp" ${GS_DEFS} OOGS_OO2_KIT_17="${OO2_KITS}/0.17")
target_include_directories(test_gs_fixed PRIVATE "${GS_TEST}/progs")
add_dependencies(gs_tests test_gs_fixed)
# G1's jobs (oogs issue 23): on kit oo2/0.16, the dual-816 card, CPU 1 on and off.
oo2_progtest(gs_jobs SOURCE "${GS_TEST}/test_jobs.cpp" ${GS_DEFS} OOGS_OLDCARD="${GS_BUILD}/oldcard.img"
             OOGS_OLD_KIT="${GS_OLD_KIT}")
add_dependencies(test_gs_jobs gs_oldcard)
# G5d's OO-AP jobs (oogs issue 17): the kit with the OO-AP fitted (and without), and OODOS 2.16's card.
oo2_progtest(gs_ap SOURCE "${GS_TEST}/test_ap.cpp" ${GS_DEFS} OOGS_OLDCARD="${GS_BUILD}/oldcard.img"
             OOGS_OLD_KIT="${GS_OLD_KIT}")
add_dependencies(test_gs_ap gs_oldcard)
foreach(t core draw xfer sound render jobs ap)
    add_dependencies(gs_tests test_gs_${t})
endforeach()
