# Working here

OOGS is part of the One Off Computer System. The rules for every OOCS repository are in the `oocs` repository's
`AGENTS.md`; this file adds only what is OOGS's own, and wins for its code.

## How work is run

- This repository follows the rules across the OOCS repositories in the oocs repository's `AGENTS.md`, and the
  **sdlc skill** (code-monkeys, 1.4.1 or later) with these settings:

  <!-- sdlc:begin -->
  tracker: gitea
  release.model: train
  roles.coordinator: claude-coord
  roles.builder: claude-builder
  <!-- sdlc:end -->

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

- **Build:** OOCC (its `cl65`) and the OO-2 SDK. C and ca65 assembly both use OOCC's calling convention; the hot
  paths are hand-written in assembly. The minimum OOCC version is an open question in the design.
- **Tests:** on the emulator (ooe-6502), against OODOS 2 and the OO-2's cards; each step ships its software path first
  and its hardware path when its gate opens.
- **Gate:** to be defined with G1, and written here then, run through oocs's `tools/gate.sh`. Until there is code,
  a change is content: read your own diff.
- **Frozen:** nothing yet. Once programs link against it, OOGS's published calls and records (`gs_init`, the caps
  record, versioned by its length) only grow, as oocs's `AGENTS.md` says of every frozen interface.
