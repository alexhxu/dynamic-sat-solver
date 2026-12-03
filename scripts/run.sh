#!/usr/bin/env bash
# Run a command in the project directory, in the right place.
#
#   - If we are already on a GHC machine, run it right here.
#   - If we are on your Mac, run it on GHC over ssh.
#
# This is what lets the same Makefile work both from your laptop and from
# inside an ssh session. Set SAT_LOCAL=1 to force the "run it here" branch.
#
#   scripts/run.sh '<shell command>'
set -euo pipefail

HOST=${HOST:-ghc}
DEST=${DEST:-'~/private/15418/SAT'}
CMD=${1:?usage: run.sh '<command>'}

on_ghc() {
    [ -n "${SAT_LOCAL:-}" ] && return 0
    case "$(hostname -s 2>/dev/null || uname -n)" in
        ghc*) return 0 ;;
    esac
    return 1
}

if on_ghc; then
    # Already on GHC. Run in the repo this script lives in, inheriting the
    # environment of the shell you are sitting in.
    cd "$(dirname "$0")/.."
    exec bash -c "$CMD"
else
    exec ssh "$HOST" "cd $DEST && $CMD"
fi
