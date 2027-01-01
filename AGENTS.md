# Working here

OOGS is part of the One Off Computer System. The rules for every OOCS repository are in the `oocs` repository's
`AGENTS.md`; this file adds only what is OOGS's own, and wins for its code.

## How work is run

- This repository follows the rules across the OOCS repositories in the oocs repository's `AGENTS.md`, and the
  **sdlc skill** (code-monkeys, 1.14.0 or later) with these settings:

  <!-- sdlc:begin -->
  tracker: gitea
  release.model: train
  roles.coordinator: claude-coord
  roles.builder: claude-builder
  skill.min_version: 1.14.0
  setup.roles: coordinated
  setup.hub: oocs
  setup.model: none
  setup.accepted: 2026-12-25
  <!-- sdlc:end -->

  `setup.hub: oocs`: what OOCS is, how its work reaches the owner and what it uses of the machine are in the
  oocs repository's `AGENTS.md`, and are not repeated here.

- **Work is tracked on the OOCS project board in Gitea:** each piece of work is an issue in the repository whose
  code it changes, a long design is a page in the oocs wiki (this one's: "OOGS design", from issue 1), and the
  owner's decisions are quoted on the issue. `main` is protected: the owner merges pull requests.
- **This repository keeps what belongs with the code:** the code and its tests, the README and CHANGELOG, the
  guides and references, the specs and frozen interfaces, and this file. No plan files.
- New issues use the OOCS templates (the oocs repository's `.gitea/ISSUE_TEMPLATE/`).
- Licences, trademarks and third-party material follow oocs's `docs/licensing.md`: [LICENSE](LICENSE) (MIT),
  [TRADEMARKS.md](TRADEMARKS.md), and [THIRD-PARTY.md](THIRD-PARTY.md) for anything taken in.
- **One builder per plan step** (G1, G2, ...), each step its own branch and pull request (the owner, 2026-12-21).

## Build, tests and gate

- **Build:** `make` (the [Makefile](Makefile)): `build/oogs.lib` by OOCC's `cl65 -t oodos -O`, every public header
  compiled alone, a warning failing the build. C and ca65 assembly both use OOCC's calling convention; the hot paths
  are hand-written in assembly (`src/*.s`). **The minimum OOCC is 1.17.0** (the release with `-muldiv`, oocc issue
  293, and the first with `<ooap.h>`'s jobs, oocc issue 294, which G5d's `gsa_` builds on, oogs issue 17); 1.15.0
  before (oogs issue 23: the jobs, and the scalers' lock, use its C11 `<threads.h>`), 1.11.0 before that. `OOCC_PIN`
  is its tag's commit (`oocc-1.17.0`), built once per machine by oodos's `tools/toolchain/oocc.sh` when `OOCC` names
  no other. GS's code is in `LIBCODE2`, the second library bank, a bank of its own beside OOCLib's `LIBCODE`
  (`make test-host` checks every object); it calls OODOS through OOCC's `<oodos.h>` and `<ooap.h>` only (the owner,
  2026-12-31, oogs issue 17).
- **Pins:** `OOCC_PIN` (oocc 1.17.0) and `OODOS_PIN` (the oodos whose rig
  runs the tests, and whose `oocc.sh` builds oocc: oodos `main` ee5c080b, OODOS 2.18's group `$15` interface 2, until
  2.18 has its release commit), both commits on their repositories' `main`, in the Makefile; and the emulator,
  ooe-6502, a commit on its `main`, in [ci/ooe-6502.pin](ci/ooe-6502.pin). **To move the emulator's pin:** the new commit's whole id in that
  file, on a branch of its own or with the change that needs it, and that branch's gate with no `--args`. The
  rig's build folder carries that pin in its name (the Makefile's `RIG_BUILD`), so at a desk a move starts from a
  new folder and never boots the old emulator's kits. What
  oodos's rig is built from (its own oocc, oofs, oobasic, ooap) is pinned by oodos, and moves with `OODOS_PIN`.
- **Two libraries** (oogs issue 37): `build/oogs.lib`, and `build/oogs-muldiv.lib`, every module built with OOCC's
  `-muldiv` (the NorthBridge's multiply and divide unit) and `src/gsf_md.s` in `src/gsf.c`'s place, for programs built
  with it. `oogs.lib` never touches the unit. The tests and the host check take both.
- **Tests:** `make test-oo2 OODOS=<oodos> OOE_6502_BUILD=<build>` ([test/README.md](test/README.md)): GST.816 on
  oodos's rig at `OODOS_PIN`, on the emulated OO-2 (ooe-6502), against OODOS 2 and the OO-2's cards. Each step
  ships its software path first and its hardware path when its gate opens. Tests wait on conditions, never on time.
- **Gate:** `sh ci/check.sh` ([ci/check.sh](ci/check.sh)): `make gate` (the build, the host check
  `make test-host`, and the tests, `make test-oo2`) with what it takes from the other repositories fetched at their
  pins, once at a branch's end. `sh ci/check.sh NAME...` runs only the parts named: `build`, `test-host`,
  `test-oo2`; a name that is not one of them is an error, and nothing runs.
- **The gate of record is a run on the fleet's Actions runner** (oogs issue 24): `sh ci/check.sh` on a fresh clone
  of the pushed commit, in this repository's own builder image ([tools/builder/](tools/builder/README.md): its
  Dockerfile is where a tool the gate needs goes), on a build host. **The job does not work out what changed;
  whoever starts the run names the parts** (the owner, 2026-12-28). On the pushed commit, with the sdlc skill's
  `forge.py`:

      forge.py gate start oogs --ref BRANCH --sha "$(git rev-parse HEAD)" --args "PART..."    # prints the run
      forge.py gate wait oogs RUN --limit 1500     # 0 passed, 1 ended and did not pass, 4 still going: wait again

  `--args` is what follows `sh ci/check.sh` in the job. **With no `--args`, the whole gate, which is what these
  get:** a change to the library (anything in the Makefile's `MODULES` or `ASM`, `src/gsr_ref.c` included, `src/gsf.c`
  and `src/gsf_md.s`, which the Makefile names apart, and its headers), a move of any pin (`OODOS_PIN`, `OOCC_PIN`,
  `ci/ooe-6502.pin`), and a change to the gate's own files
  (`ci/check.sh`, the Makefile, the workflow, `tools/builder/Dockerfile`); when unsure, no `--args`. Otherwise
  name the parts the change touches: `test-oo2` for a change to the tests on the OO-2 alone (`test/oo2/`),
  `test-host` for one to the host checks alone (`test/host/`). The mark `gate` on the commit, with the arguments
  in it, and the run's page are the record. A run holds the build host's gate lock shared, beside one other job
  (gate scaffold 4), and can wait many minutes for it before it starts. A job is capped at 12 cores: `nproc` in
  it still says 24, so what sizes itself by `nproc` takes at most 12 (the Makefile's `JOBS` is half of it).
  - **In a job nothing comes from a desk:** the emulator is ooe-6502 at [ci/ooe-6502.pin](ci/ooe-6502.pin), its
    test API's library built in the job as oocs's `tools/ooe-gate.sh` builds it; oodos, oocc and what the rig is
    built from are fetched at their pins from the job's own server. Nothing is taken from oocs's tools.
  - **Not run in a job: nothing of `make gate`.** A job has no Docker, and the gate needs none: oodos's rig makes
    its own CP/M images by cpmtools, but no `gs_` test boots a card of the rig's, so each waits for OOGS's card
    alone (the rig's `oo2_progtest` with `CARDS gs_card`, [test/oo2/tests.cmake](test/oo2/tests.cmake)), and the
    Makefile configures the rig with `OODOS_CPMTOOLS=here`, so it asks for no `docker`.
  - **If the runner is down, tell the owner.** There is no fallback gate. At a desk, `sh ci/check.sh`, or
    `make gate OODOS=<oodos> OOE_6502_BUILD=<build>` with checkouts beside this one (the build from oocs's
    `tools/ooe-gate.sh "$(cat ci/ooe-6502.pin)"`), is a quick check, not the gate.
  - **The measurements** ([test/README.md](test/README.md): `OODOS_MEASURE=1`) are no part of the gate. They
    print the emulated machine's times (its own clock and cycles), not the host's, so a run of them on the runner
    is a `--cmd` run with no quiet host; a step that times the host itself would ask for one (`--quiet-host`, or
    `/gate/gate-quiet` around the step: [tools/builder/README.md](tools/builder/README.md)).

  A change to words alone is content: read your own diff. **What the gate takes:** 3 minutes in the builder image
  on a 16-CPU desk (2026-12-28: `gs_render` is 2 of them), nothing cached; a build host's time is not measured
  yet: write it here from the first runs. Reported, not pinned.
- **Frozen:** nothing yet. Once programs link against it, OOGS's published calls and records (`gs_init`, the caps
  record, versioned by its length, and every record a call fills) only grow, as oocs's `AGENTS.md` says of every
  frozen interface.
