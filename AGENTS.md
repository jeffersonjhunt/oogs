# Working here

OOGS is part of the One Off Computer System. The rules for every OOCS repository are in the `oocs` repository's
`AGENTS.md`; this file adds only what is OOGS's own, and wins for its code.

## How work is run

- This repository follows the rules across the OOCS repositories in the oocs repository's `AGENTS.md`, and the
  **sdlc skill** (code-monkeys, 1.6.0 or later) with these settings:

  <!-- sdlc:begin -->
  tracker: gitea
  release.model: train
  roles.coordinator: claude-coord
  roles.builder: claude-builder
  skill.min_version: 1.6.0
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
  are hand-written in assembly (`src/*.s`). **The minimum OOCC is 1.11.0** (the owner, 2026-12-23): `OOCC_PIN` is its
  tag's commit, built once per machine by oodos's `tools/toolchain/oocc.sh` when `OOCC` names no other. GS's code is
  in `LIBCODE2`, the second library bank, a bank of its own beside OOCLib's `LIBCODE` (`make test-host` checks every
  object); it calls OODOS through OOCC's `<oodos.h>` only.
- **Pins:** `OOCC_PIN` (oocc 1.11.0) and `OODOS_PIN` (the oodos whose rig runs the tests, and whose `oocc.sh` builds
  oocc), both commits on their repositories' `main`, in the Makefile.
- **Tests:** `make test-oo2 OODOS=<oodos> OOE_6502_BUILD=<build>` ([test/README.md](test/README.md)): GST.816 on
  oodos's rig at `OODOS_PIN`, on the emulated OO-2 (ooe-6502), against OODOS 2 and the OO-2's cards. Each step
  ships its software path first and its hardware path when its gate opens. Tests wait on conditions, never on time.
- **Gate:** `make gate OODOS=<oodos> OOE_6502_BUILD=<build>` (the build, the host check `make test-host`, and the
  tests), once at a branch's end, through oocs's `tools/gate.sh`, with `OOE_6502_BUILD` from oocs's
  `tools/ooe-gate.sh` (ooe-6502's `main`):

  ```
  eval "$(<oocs>/tools/ooe-gate.sh | tail -1)"; export EMU OOE_6502_BUILD
  <oocs>/tools/gate.sh <log> make gate OODOS=<oodos> OOE_6502_BUILD=$OOE_6502_BUILD
  ```

  A change to words alone is content: read your own diff. The gate's time has not been measured: write it here at
  the next run.
- **Frozen:** nothing yet. Once programs link against it, OOGS's published calls and records (`gs_init`, the caps
  record, versioned by its length, and every record a call fills) only grow, as oocs's `AGENTS.md` says of every
  frozen interface.
