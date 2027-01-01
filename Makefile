# OOGS's build: the static library, build/oogs.lib, by OOCC (cl65 -t oodos -O, the LARGE model OODOS 2.x's programs
# use), and its tests on the emulated OO-2 (test/oo2, on oodos's test rig).
#
#   make                                       # build/oogs.lib, and every header compiled alone
#                                              # (and build/oogs-muldiv.lib: the same built with cl65 -muldiv)
#   make test-oo2 OOE_6502_BUILD=<a build>     # the tests, under OODOS on the emulated OO-2 (test/README.md)
#   make test-host                             # the host checks (test/host): the scaled column, by the host's cc,
#                                              # and every object's code in LIBCODE2
#   make gate OOE_6502_BUILD=<a build>         # all three: the repository's gate (AGENTS.md)
#
# OOCC names a built oocc (its bin/cl65 and the rest). Without it, oocc at OOCC_PIN, GS's minimum (1.17.0, the tag
# oocc-1.17.0's commit), is built once per machine and cached, by oodos's tools/toolchain/oocc.sh at OODOS_PIN.
# oocc's tools share cc65's names, so they are called by full path. A compiler warning fails the build.
BUILD      ?= build
OODOS      ?= ../oodos
OODOS_PIN  ?= ee5c080b5eeeb5685ca354da1067df5fa32c4536
OOCC_PIN   ?= 33494f91b2e624f8ea87c884cdeb20942c3f1959
OODOS_SRC   = $(abspath $(BUILD))/oodos-$(OODOS_PIN)
# The rig's build folder carries the emulator's pin (ci/ooe-6502.pin) as well as oodos's: the rig keeps the kits'
# paths in its cache, so a folder made for one emulator would boot its kits again after the pin moves.
OOE_PIN     = $(shell head -c 12 ci/ooe-6502.pin)
RIG_BUILD   = $(OODOS_SRC)-ooe-$(OOE_PIN)-build
JOBS       ?= $(shell echo $$((($$(nproc) + 1) / 2)))
ONLY       ?= ^gs_
# OODOS_CPMTOOLS=here: the rig asks for no Docker. Its CP/M images are made by cpmtools, and no gs_ test needs them:
# each waits for OOGS's card alone (test/oo2/tests.cmake). A job on the fleet's runner has no Docker.
RIG_ENV     = OODOS_CPMTOOLS=here

MODULES     = gs gsd gss gst gsi gsl gsp gsn gsr gsr_ref gsj gsa gsa_rec
ASM         = copy gsr_col gsj_rmw
HEADERS     = include/gs.h $(wildcard include/gs/*.h) src/gs_int.h src/gs_draw.h src/gsr_gen.h
OBJ         = $(MODULES:%=$(BUILD)/obj/%.o) $(ASM:%=$(BUILD)/obj/%.o) $(BUILD)/obj/gsf.o
# (oogs#37) build/oogs-muldiv.lib: every module built with cl65 -muldiv (the NorthBridge's multiply and divide unit,
# chipset revision 7), for a program built with it; gsf_md.s's fixed point on the unit in gsf.c's place. The
# assembly is the same either way. oogs.lib never touches the unit.
MD_OBJ      = $(MODULES:%=$(BUILD)/obj-muldiv/%.o) $(ASM:%=$(BUILD)/obj/%.o) $(BUILD)/obj-muldiv/gsf_md.o

all: $(BUILD)/oogs.lib $(BUILD)/oogs-muldiv.lib $(BUILD)/headers.ok

# oodos at OODOS_PIN, by git archive from OODOS (a checkout; whatever is checked out there is untouched): its
# oocc.sh, and its test rig for test-oo2.
$(OODOS_SRC)/README.md:
	mkdir -p $(@D)
	git -c safe.directory='*' -C $(OODOS) archive --format=tar $(OODOS_PIN) | tar xf - -C $(@D)

# Which oocc: the one named, or the pin's (built the first time).
$(BUILD)/oocc.txt: $(OODOS_SRC)/README.md FORCE
	@mkdir -p $(@D)
	@d='$(strip $(OOCC))'; [ -n "$$d" ] || d=$$(OOCC_PIN=$(OOCC_PIN) sh $(OODOS_SRC)/tools/toolchain/oocc.sh) || exit 1; \
	    test -x "$$d/bin/cl65" || { echo "OOCC: no oocc at $$d" >&2; exit 1; }; \
	    echo "$$d" | cmp -s - $@ || echo "$$d" > $@
CL65        = $$(cat $(BUILD)/oocc.txt)/bin/cl65
AR65        = $$(cat $(BUILD)/oocc.txt)/bin/ar65
# GS's code goes in LIBCODE2, the second library bank, so it takes nothing of the program's CODE bank nor of
# OOCLib's LIBCODE: each has a bank of its own. The .s files name the segment themselves.
CFLAGS      = -t oodos -O -I include -I src
LIBFLAGS    = --code-name LIBCODE2
# A source to an object, a warning failing it: $(call cc,SOURCE,OBJECT).
cc = $(CL65) $(CFLAGS) $(3) -c -o $(2) $(1) 2> $(2).warn || { cat $(2).warn; exit 1; }; \
     if [ -s $(2).warn ]; then cat $(2).warn; exit 1; fi

$(BUILD)/obj/%.o: src/%.c $(HEADERS) $(BUILD)/oocc.txt
	@mkdir -p $(@D)
	@echo "cl65 $<"; $(call cc,$<,$@,$(LIBFLAGS))
$(BUILD)/obj/%.o: src/%.s $(BUILD)/oocc.txt
	@mkdir -p $(@D)
	@echo "cl65 $<"; $(call cc,$<,$@)

$(BUILD)/oogs.lib: $(OBJ)
	rm -f $@
	$(AR65) r $@ $(OBJ)

$(BUILD)/obj-muldiv/%.o: src/%.c $(HEADERS) $(BUILD)/oocc.txt
	@mkdir -p $(@D)
	@echo "cl65 -muldiv $<"; $(call cc,$<,$@,-muldiv $(LIBFLAGS))
$(BUILD)/obj-muldiv/%.o: src/%.s $(BUILD)/oocc.txt
	@mkdir -p $(@D)
	@echo "cl65 $<"; $(call cc,$<,$@)
$(BUILD)/oogs-muldiv.lib: $(MD_OBJ)
	rm -f $@
	$(AR65) r $@ $(MD_OBJ)

# Each public header compiles alone, so a program may include any of them first.
$(BUILD)/headers.ok: $(HEADERS) $(BUILD)/oocc.txt
	@mkdir -p $(BUILD)/hdr
	@set -e; for h in gs.h gs/gsl.h gs/gsp.h gs/gsn.h gs/gsr.h gs/gsj.h gs/gsa.h; do printf '#include <%s>\nint main(void) { return 0; }\n' $$h > $(BUILD)/hdr/t.c; \
	    $(call cc,$(BUILD)/hdr/t.c,$(BUILD)/hdr/t.o); done
	@printf '#include <gs/gsf.h>\nint main(void) { return 0; }\n' > $(BUILD)/hdr/t.c; \
	    $(call cc,$(BUILD)/hdr/t.c,$(BUILD)/hdr/t.o)
	@touch $@

# The tests (test/README.md): on oodos's rig at OODOS_PIN, given this tree (OOGS_SRC) and this oocc (OOGS_OOCC);
# both libraries, oogs.lib and oogs-muldiv.lib (gs_fixed's programs link each).
test-oo2: $(BUILD)/oogs-muldiv.lib
test-oo2: $(BUILD)/oogs.lib
	@test -n "$(OOE_6502_BUILD)" || { echo "test-oo2: OOE_6502_BUILD names no ooe-6502 build (test/README.md)" >&2; exit 1; }
	$(RIG_ENV) cmake -S $(OODOS_SRC)/test/oo2 -B $(RIG_BUILD) -Dooe-6502_DIR=$(OOE_6502_BUILD) \
	    -DOODOS_OUTSIDE=$(CURDIR)/test/oo2/tests.cmake -DOOGS_SRC=$(CURDIR) -DOOGS_OOCC=$$(cat $(BUILD)/oocc.txt)
	$(RIG_ENV) cmake --build $(RIG_BUILD) -j $(JOBS) --target gs_tests
	ctest --test-dir $(RIG_BUILD) -j $(JOBS) --no-tests=error --output-on-failure -R '$(ONLY)'

# The host checks. test/host/gsr_check.c: every scaler gsr_ref.c makes, run in a model of the 65816, against
# gsr_col_ref and the pixel rule, by the host's C compiler (HOSTCC), C99, a warning failing it. test/host/segments.sh:
# every object in oogs.lib has its code in LIBCODE2 and none in another code segment, read by oocc's ar65 and od65.
HOSTCC     ?= cc
test-host: $(BUILD)/host/gsr_check $(BUILD)/host/gsa_check $(BUILD)/oogs.lib
	$(BUILD)/host/gsr_check
	$(BUILD)/host/gsa_check
	sh test/host/segments.sh "$$(cat $(BUILD)/oocc.txt)" $(BUILD)/oogs.lib $(BUILD)/host/segments
	sh test/host/segments.sh "$$(cat $(BUILD)/oocc.txt)" $(BUILD)/oogs-muldiv.lib $(BUILD)/host/segments-muldiv
$(BUILD)/host/gsr_check: test/host/gsr_check.c src/gsr_ref.c src/gsr_gen.h include/gs.h include/gs/gsr.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c99 -O2 -Wall -Wextra -Werror -I include -I src -o $@ test/host/gsr_check.c src/gsr_ref.c
# test/host/gsa_check.c: gsa_pack's record (src/gsa_rec.c) against the host contract's offsets, by their names in
# the contract's own header as oocc vendors it (<ooap/ooap.h>: -iquote its folder alone, so the host's C library
# stays the host's).
$(BUILD)/host/gsa_check: test/host/gsa_check.c src/gsa_rec.c include/gs.h include/gs/gsa.h $(BUILD)/oocc.txt
	@mkdir -p $(@D)
	$(HOSTCC) -std=c99 -O2 -Wall -Wextra -Werror -I include -iquote "$$(cat $(BUILD)/oocc.txt)/include/ooap" -o $@ \
	    test/host/gsa_check.c src/gsa_rec.c

test-host: $(BUILD)/oogs-muldiv.lib

gate: all test-host test-oo2

clean:
	rm -rf $(BUILD)

FORCE:

.PHONY: all test-host test-oo2 gate clean FORCE
