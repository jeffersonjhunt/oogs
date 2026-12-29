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

# The card: the shell, GST.816, GSG.816, GSX.816, GSN.816 and GSR.816 in /System/Commands, G3's files in /GS and
# GSN's in SYSTEM.OOF's root; SYSTEM.OOF of 4 MB for them.
add_custom_command(
    OUTPUT "${GS_BUILD}/card.img"
    COMMAND "${Python3_EXECUTABLE}" -I "${MKSYSCARD}" ${SYSCARD_ARGS} --command "GST.816=${GS_BUILD}/GST.816"
            --command "GSG.816=${GS_BUILD}/GSG.816" --command "GSX.816=${GS_BUILD}/GSX.816"
            --command "GSN.816=${GS_BUILD}/GSN.816" --command "GSR.816=${GS_BUILD}/GSR.816" ${GS_DATA_ARGS}
            --data "GSNBIG.SMP=${GS_BUILD}/GSNBIG.SMP" --data "GSNSTRM.RAW=${GS_BUILD}/GSNSTRM.RAW"
            --size 4M "${GS_BUILD}/card.img"
    DEPENDS ${SYSCARD_DEPS} "${GS_BUILD}/GST.816" "${GS_BUILD}/GSG.816" "${GS_BUILD}/GSX.816" ${GS_DATA_PATHS}
            "${GS_BUILD}/GSN.816" "${GS_BUILD}/GSNBIG.SMP" "${GS_BUILD}/GSNSTRM.RAW" "${GS_BUILD}/GSR.816"
    COMMENT "OOGS's tests' card: the shell, GST.816, GSG.816, GSX.816, GSN.816, GSR.816, G3's files and GSN's"
    VERBATIM)
add_custom_target(gs_card DEPENDS "${GS_BUILD}/card.img")
add_dependencies(gs_card oo2_card oo2_oofsbin oo2_progs)
add_custom_target(gs_tests)

# gs_test(NAME [SHARES n]): test_NAME.cpp, as the test gs_NAME (in n shares, gs_NAME_KofN, each given its share as
# OODOS_SHARE). It is the rig's oo2_progtest but for what it waits for: OOGS's card alone (gs_card: the kernel,
# OOFS.BIN, the shell), not the rig's own cards (oo2_cards), which no test here boots and whose CP/M images are made
# by cpmtools in Docker: a job on the fleet's runner has no Docker. OODOS_PROGCARD is named for kernel_rig.h, which
# says it; the file is not made here.
function(gs_test name)
    cmake_parse_arguments(PARSE_ARGV 1 P "" "SHARES" "")
    add_executable(test_gs_${name} "${GS_TEST}/test_${name}.cpp")
    add_dependencies(test_gs_${name} gs_card)
    target_link_libraries(test_gs_${name} PRIVATE ooe::test_api)
    target_include_directories(test_gs_${name} PRIVATE "${OODOS_ROOT}/oodos2/include" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(test_gs_${name} PRIVATE -Wall -Wextra)
    target_compile_definitions(test_gs_${name} PRIVATE OODOS_OO2_KIT="${OO2_KIT}"
                               OODOS_CARD="${CMAKE_CURRENT_BINARY_DIR}/card.img"
                               OODOS_BOOT_LBL="${KERNEL_BUILD}/BOOT.lbl"
                               OODOS_PROGCARD="${CMAKE_CURRENT_BINARY_DIR}/progcard.img"
                               OOGS_CARD="${GS_BUILD}/card.img" OOGS_OO2_KIT_15="${OO2_KIT_15}")
    if(P_SHARES)
        foreach(k RANGE 1 ${P_SHARES})
            add_test(NAME gs_${name}_${k}of${P_SHARES} COMMAND test_gs_${name})
            set_tests_properties(gs_${name}_${k}of${P_SHARES} PROPERTIES ENVIRONMENT "OODOS_SHARE=${k}/${P_SHARES}")
        endforeach()
    else()
        add_test(NAME gs_${name} COMMAND test_gs_${name})
    endif()
    add_dependencies(gs_tests test_gs_${name})
endfunction()
gs_test(core SHARES 3)
gs_test(draw SHARES 3)
gs_test(xfer)
gs_test(sound SHARES 3)
# G5a's: the host's twin of every scene is gsr_col_ref, from the library's own src/gsr_ref.c, built into the test.
gs_test(render)
target_sources(test_gs_render PRIVATE "${OOGS_SRC}/src/gsr_ref.c")
target_include_directories(test_gs_render PRIVATE "${OOGS_SRC}/include" "${OOGS_SRC}/src" "${GS_TEST}/progs")
