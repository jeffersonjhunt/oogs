#!/bin/sh
# OOGS's check: `make gate` or the parts of it that are named, with what it takes from the other OOCS repositories
# fetched at their pins. Exit 0 only if every step passed.
#
# Usage: ci/check.sh [NAME...]
#   NAME...  the parts of `make gate` to run: build (`make`: build/oogs.lib and every header alone), test-host,
#            test-oo2. With no name, all three: the gate. A name that is not one of these is an error (exit 2:
#            nothing is run), never a skip. The scaffold's test of the gate's own files (test/gate/test_gate.py)
#            always runs first.
#
# It needs no history, so it runs where there is none: a job on the fleet's Actions runner, whose clone is one
# commit (oogs issue 24; tools/builder/README.md). Whoever starts the run names the parts. Nothing of `make gate` is
# left out of a job.
#
# What is fetched, each commit once, into ${OOGS_CACHE:-~/.cache/oogs}, and only read:
#   oodos at the Makefile's OODOS_PIN        the test rig, and tools/toolchain/oocc.sh
#   oocc at the Makefile's OOCC_PIN          built by oodos's oocc.sh (its own cache), for the library and its tests
#   oocc, oofs, oobasic and ooap at the      what the rig itself is built from (its kernel, OOFS.BIN, the card)
#     pins that oodos names
#   ooe-6502 at ci/ooe-6502.pin              the emulator: its test API's library is built here, as oocs's
#                                            tools/ooe-gate.sh builds it (Release, no sanitizers, emu_test_api)
# From where: beside origin (its address with oogs replaced by the name); and where there is no origin, in a job
# (its clone is a new repository with no remote), from the job's own server and repository, GITHUB_SERVER_URL and
# GITHUB_REPOSITORY, which the runner gives every step: the others are the same owner's there. No address is
# written here, and no login is used.
set -eu
PARTS=
for a in "$@"; do
    case $a in
        build | test-host | test-oo2) PARTS="$PARTS $a" ;;
        *) echo "ci/check.sh: '$a' is not a part of the gate (build, test-host, test-oo2): nothing was run" >&2; exit 2 ;;
    esac
done
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
SHA=$(git -c safe.directory='*' rev-parse --short HEAD 2>/dev/null || echo "no commit")
if [ -n "$PARTS" ]; then
    echo "oogs check: $SHA on $(uname -m): the parts were named:$PARTS"
else
    PARTS=" build test-host test-oo2"
    echo "oogs check: $SHA on $(uname -m): no part was named: the whole gate"
fi

echo "=== the gate's own files (test/gate/test_gate.py) ($(date +%T))"
python3 -I test/gate/test_gate.py

sib() {
    if o=$(git -c safe.directory='*' remote get-url origin 2>/dev/null); then
        echo "$o" | sed "s#/oogs\(\.git\)*\$#/$1.git#"
    elif [ -n "${GITHUB_SERVER_URL:-}" ] && [ -n "${GITHUB_REPOSITORY:-}" ]; then
        echo "$GITHUB_SERVER_URL/${GITHUB_REPOSITORY%/*}/$1.git"
    else
        echo "ci/check.sh: no remote origin and no GITHUB_SERVER_URL and GITHUB_REPOSITORY (a job's)" >&2
        return 1
    fi
}
CACHE=${OOGS_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/oogs}
# fetch NAME COMMIT...: a bare repository of NAME holding these commits (each fetched alone, once), for `git archive`
fetch() {
    name=$1; shift
    d=$CACHE/$name.git
    [ -d "$d" ] || git init -q --bare "$d"
    for c in "$@"; do
        case $c in *[!0-9a-f]* | "") echo "ci/check.sh: $name's pin '$c' is not a commit id" >&2; exit 1 ;; esac
        git -C "$d" cat-file -e "$c^{commit}" 2>/dev/null && continue
        url=$(sib "$name")
        echo "ci/check.sh: $name $c from $url" >&2
        GIT_TERMINAL_PROMPT=0 git -C "$d" fetch -q --depth 1 "$url" "$c" </dev/null
        git -C "$d" cat-file -e "$c^{commit}"
    done
}
# A build's width: nproc, at most 12. A job on the fleet's runner is capped at 12 cores, and nproc there still says 24.
width() { n=$(nproc 2>/dev/null || echo 4); [ "$n" -le 12 ] || n=12; echo "$n"; }
pin() { sed -n "s/^$1 *?= *\([0-9a-f]*\)\$/\1/p" Makefile; }
rigpin() { git -C "$CACHE/oodos.git" show "$OODOS_PIN:test/oo2/CMakeLists.txt" | sed -n "s/^set($1 \([0-9a-f]*\))\$/\1/p"; }

echo "=== the other repositories, at their pins ($(date +%T))"
mkdir -p "$CACHE"
OODOS_PIN=$(pin OODOS_PIN)
fetch oodos "$OODOS_PIN"
fetch oocc "$(pin OOCC_PIN)"
export OOCC_REPO="$CACHE/oocc.git"
set -- OODOS="$CACHE/oodos.git"
case $PARTS in *test-oo2*)
    fetch oocc "$(rigpin OOCC_PIN)"
    fetch oofs "$(rigpin OOFS_PIN)"
    fetch oobasic "$(rigpin OOBASIC_PIN)"
    fetch ooap "$(git -C "$CACHE/oodos.git" show "$OODOS_PIN:oodos2/ooap.pin" | head -1)"
    export OOFS_REPO="$CACHE/oofs.git" OOBASIC_REPO="$CACHE/oobasic.git" OOAP_REPO="$CACHE/ooap.git"
    OOE_PIN=$(head -1 ci/ooe-6502.pin)
    OOE=$CACHE/ooe-6502-$OOE_PIN
    if [ ! -f "$OOE/.built" ]; then
        fetch ooe-6502 "$OOE_PIN"
        echo "=== ooe-6502 $OOE_PIN: its test API's library ($(date +%T))"
        rm -rf "$OOE"
        mkdir -p "$OOE/src"
        git -C "$CACHE/ooe-6502.git" archive "$OOE_PIN" | tar -x -C "$OOE/src"
        cmake -S "$OOE/src" -B "$OOE/build" -DCMAKE_BUILD_TYPE=Release -DEMU_SANITIZE=OFF > "$OOE/configure.log" 2>&1 ||
            { tail -30 "$OOE/configure.log"; exit 1; }
        cmake --build "$OOE/build" --target emu_test_api -j "$(width)" > "$OOE/build.log" 2>&1 ||
            { tail -30 "$OOE/build.log"; exit 1; }
        touch "$OOE/.built"
    fi
    set -- "$@" OOE_6502_BUILD="$OOE/build" ;;
esac

for p in $PARTS; do
    case $p in build) t=all ;; *) t=$p ;; esac
    echo "=== make $t ($(date +%T))"
    make "$t" "$@"
done
echo "=== oogs check PASSED:$PARTS: $SHA on $(uname -m) ($(date +%T))"
