#!/usr/bin/env bash
# Copy the repo up to GHC. Called by `make push`; usable on its own.
#   scripts/push.sh [host] [dest]
set -euo pipefail
HOST=${1:-ghc}
DEST=${2:-'~/private/15418/SAT'}
cd "$(dirname "$0")/.."

ssh "$HOST" "mkdir -p $DEST"

# --delete makes the remote match local. Excluded paths are NOT deleted, so the
# remote build tree, staged CNFs and results survive.
# Copy source files while preserving remote-only files.
rsync -az --stats \
  --exclude '.git' --exclude '.vscode' --exclude '.DS_Store' \
  --exclude 'build' --exclude 'build-local' --exclude '*.o' --exclude '*.dSYM' \
  --exclude 'results' --exclude 'cnf' --exclude '/minisat' \
  --exclude '*.cnf.gz' --exclude '*.cnf.xz' --exclude 'test_interrupt_php.cnf' \
  ./ "$HOST:$DEST/"
