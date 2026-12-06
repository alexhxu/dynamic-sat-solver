#!/usr/bin/env bash
# Activity versus flip-count on the four instances from results/static.tsv.
#
#   scripts/compare-heuristics.sh <cnf-dir>
#
# Each instance is solved with dynamic mode at 4 and 8 workers, both heuristics,
# three trials, --min-runtime 1. Writes one row per trial to
# results/dynamic_heuristic_runs.tsv and the median trial to
# results/dynamic_heuristic.tsv. CNFs stay outside the repo.
set -u

ROOT=$(cd "$(dirname "$0")/.." && pwd)
DIR=${1:?usage: compare-heuristics.sh <cnf-dir>}
SOLVER=$ROOT/build/dssolver
RUNS=$ROOT/results/dynamic_heuristic_runs.tsv
SUMMARY=$ROOT/results/dynamic_heuristic.tsv
MIN_RUNTIME=1
REPS=3
HOST=$(hostname -s 2>/dev/null || uname -n)
CORES=$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo '?')

find_cnf() {
    local name=$1
    local hit
    hit=$(find "$DIR" -type f \( -name "${name}" -o -name "${name}.cnf" -o -name "${name}.cnf.gz" -o -name "${name}.sat" -o -name "${name}.sat.cnf" \) | head -1)
    [ -n "$hit" ] || { echo "missing: $name" >&2; exit 1; }
    printf '%s\n' "$hit"
}

UTI=$(find_cnf UTI-15-5p1)
QUERY=$(find_cnf q_query_3_L60_coli.sat)
COUNT=$(find_cnf countbitsrotate016)
SCHUP=$(find_cnf schup-l2s-abp4-1-k31)

mkdir -p "$ROOT/results"
printf 'instance\texpected\theuristic\tworkers\tmin_runtime\trep\tresult\twall_seconds\tidle_seconds\tsteals\tcubes_generated\tinterrupt_latency_seconds\thost\tcores\n' > "$RUNS"

field() { awk -v k="$1" '$1=="c" && $2==k {print $3}' <<<"$2"; }

run_one() {
    local instance=$1 expected=$2 heuristic=$3 workers=$4 rep=$5 cnf=$6
    local out rc result wall idle steals cubes latency
    echo "run $instance $heuristic workers=$workers rep=$rep" >&2
    out=$("$SOLVER" --mode dynamic --workers "$workers" --heuristic "$heuristic" \
        --min-runtime "$MIN_RUNTIME" "$cnf" 2>&1) || rc=$?
    rc=${rc:-0}
    case $rc in
        10) result=SAT ;;
        20) result=UNSAT ;;
        *) result=ERROR_$rc ;;
    esac
    wall=$(field wall_seconds "$out")
    idle=$(field idle_seconds "$out")
    steals=$(field steals "$out")
    cubes=$(field cubes_generated "$out")
    latency=$(field interrupt_latency_seconds "$out")
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$instance" "$expected" "$heuristic" "$workers" "$MIN_RUNTIME" "$rep" \
        "$result" "${wall:-}" "${idle:-}" "${steals:-}" "${cubes:-}" "${latency:-}" \
        "$HOST" "$CORES" >> "$RUNS"
    echo "  $result wall=${wall:-?} steals=${steals:-?} idle=${idle:-?}" >&2
    if [ "$result" != "$expected" ]; then
        echo "  expected $expected" >&2
    fi
}

while IFS=$'\t' read -r instance expected cnf; do
    for heuristic in activity flip; do
        for workers in 4 8; do
            for ((rep = 1; rep <= REPS; rep++)); do
                run_one "$instance" "$expected" "$heuristic" "$workers" "$rep" "$cnf"
            done
        done
    done
done <<EOF
countbitsrotate016	UNSAT	$COUNT
schup-l2s-abp4-1-k31	UNSAT	$SCHUP
q_query_3_L60_coli.sat	SAT	$QUERY
UTI-15-5p1	SAT	$UTI
EOF

python3 - "$RUNS" "$SUMMARY" <<'PY'
import statistics, sys
runs, summary = sys.argv[1], sys.argv[2]
rows = []
with open(runs) as f:
    header = f.readline().rstrip("\n").split("\t")
    for line in f:
        rows.append(dict(zip(header, line.rstrip("\n").split("\t"))))

groups = {}
for row in rows:
    key = (row["instance"], row["expected"], row["heuristic"], row["workers"], row["min_runtime"])
    groups.setdefault(key, []).append(row)

out_header = ["instance", "expected", "heuristic", "workers", "min_runtime", "trials",
              "median_rep", "result", "wall_seconds", "idle_seconds", "steals",
              "cubes_generated", "interrupt_latency_seconds", "host", "cores"]
with open(summary, "w") as f:
    f.write("\t".join(out_header) + "\n")
    for key in groups:
        group = groups[key]
        ok = [r for r in group if r["result"] == r["expected"] and r["wall_seconds"]]
        chosen = ok or group
        chosen.sort(key=lambda r: float(r["wall_seconds"] or "inf"))
        mid = chosen[len(chosen) // 2]
        f.write("\t".join([
            mid["instance"], mid["expected"], mid["heuristic"], mid["workers"], mid["min_runtime"],
            str(len(group)), mid["rep"], mid["result"], mid["wall_seconds"], mid["idle_seconds"],
            mid["steals"], mid["cubes_generated"], mid["interrupt_latency_seconds"],
            mid["host"], mid["cores"],
        ]) + "\n")
print(f"wrote {summary}")
PY
