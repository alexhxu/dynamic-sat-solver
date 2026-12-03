#!/usr/bin/env bash
# How far along is the triage?
set -u
TSV=${1:-results/triage.tsv}
if [ ! -f "$TSV" ]; then
    echo "no triage results yet at $TSV"
    exit 0
fi
echo "$(( $(wc -l < "$TSV") - 1 )) instances done"
echo ""
tail -n +2 "$TSV" | cut -f2 | sort | uniq -c | sort -rn
if pgrep -f 'scripts/triage.sh' >/dev/null 2>&1; then
    echo ""
    echo "still running"
else
    echo ""
    echo "finished -- next: make in-band"
fi
