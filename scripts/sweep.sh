#!/usr/bin/env bash
# GHC sweep for the scheduling modes that run today.
#
#   scripts/sweep.sh <cnf-dir> <out.csv>
#
# Sequential, static, dynamic-activity, dynamic-flip, and portfolio.
# Workers 1, 2, 4, and 8. Dynamic modes also use --min-runtime 0, 1, and 5.
# Three trials. Sequential is workers 1 only, because that mode rejects any
# other count. Learned-clause sharing is not in this sweep.
#
# A run is killed at 600s and recorded as TIMEOUT. Rows already in the CSV are
# skipped, so a second launch continues the sweep. Each trial is appended
# immediately.
set -u

ROOT=$(cd "$(dirname "$0")/.." && pwd)
DIR=${1:?usage: sweep.sh <cnf-dir> <out.csv>}
OUT=${2:?usage: sweep.sh <cnf-dir> <out.csv>}
SOLVER=$ROOT/build/dssolver
MEDIAN=${OUT%.csv}_median.csv
CAP=600
REPS=3
HOST=$(hostname -s 2>/dev/null || uname -n)
CORES=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo '?')

mkdir -p "$DIR" "$(dirname "$OUT")"
if [ ! -x "$SOLVER" ]; then
  echo "missing solver: $SOLVER" >&2
  exit 1
fi

decompress() {
  find "$DIR" -type f -name '*.cnf.xz' -print0 | while IFS= read -r -d '' f; do
    if [ ! -s "${f%.xz}" ]; then xz -dk "$f"; fi
  done
}

need() {
  find "$DIR" -type f \( -name "$1" -o -name "$1.cnf" -o -name "$1.cnf.gz" -o -name "$1.sat" -o -name "$1.sat.cnf" \) | head -1
}

decompress
if [ -z "$(need UTI-15-5p1)" ] || [ -z "$(need q_query_3_L60_coli.sat)" ] || [ -z "$(need countbitsrotate016)" ] || [ -z "$(need schup-l2s-abp4-1-k31)" ]; then
  echo "downloading SAT 2009 application archive"
  ZIP=$DIR/sat2009-app.zip
  curl -L --fail --retry 5 --retry-all-errors --retry-delay 5 -C - -o "$ZIP" \
    "https://zenodo.org/records/11561225/files/sat-competition-2009-application-benchmarks.zip?download=1"
  unzip -l "$ZIP" | awk '/UTI-15-5p1|q_query_3_L60_coli|countbitsrotate016|schup-l2s-abp4-1-k31/{print $4}' > "$DIR/wanted.txt"
  unzip -o "$ZIP" -d "$DIR" $(cat "$DIR/wanted.txt")
  decompress
fi

UTI=$(need UTI-15-5p1)
QUERY=$(need q_query_3_L60_coli.sat)
COUNT=$(need countbitsrotate016)
SCHUP=$(need schup-l2s-abp4-1-k31)
for f in "$UTI" "$QUERY" "$COUNT" "$SCHUP"; do
  [ -n "$f" ] || { echo "missing a cnf in $DIR" >&2; exit 1; }
done

if [ ! -s "$OUT" ]; then
  printf 'instance\texpected\tmode\theuristic\tworkers\tmin_runtime\trep\tresult\twall_seconds\tidle_seconds\tsteals\tcubes_generated\tinterrupt_latency_seconds\thost\tcores\n' > "$OUT"
fi

field() { awk -v k="$1" '$1=="c" && $2==k {print $3}' <<<"$2"; }

already() {
  awk -F '\t' -v inst="$1" -v mode="$2" -v heur="$3" -v workers="$4" -v runtime="$5" -v rep="$6" \
    'NR>1 && $1==inst && $3==mode && $4==heur && $5==workers && $6==runtime && $7==rep {found=1} END{exit !found}' "$OUT"
}

run_one() {
  local instance=$1 expected=$2 mode=$3 heuristic=$4 workers=$5 runtime=$6 rep=$7 cnf=$8
  if already "$instance" "$mode" "$heuristic" "$workers" "$runtime" "$rep"; then
    echo "skip $instance $mode $heuristic workers=$workers min_runtime=$runtime rep=$rep"
    return 0
  fi
  local -a cmd=("$SOLVER" --mode "$mode" --workers "$workers")
  if [ "$mode" = "dynamic" ]; then
    cmd+=(--heuristic "$heuristic" --min-runtime "$runtime")
  fi
  cmd+=("$cnf")
  echo "run $instance $mode $heuristic workers=$workers min_runtime=$runtime rep=$rep"
  local out rc=0
  out=$(timeout "$CAP" "${cmd[@]}" 2>&1) || rc=$?
  local result wall idle steals cubes latency
  case $rc in
    10) result=SAT ;;
    20) result=UNSAT ;;
    124) result=TIMEOUT ;;
    *) result=ERROR_$rc ;;
  esac
  wall=$(field wall_seconds "$out")
  idle=$(field idle_seconds "$out")
  steals=$(field steals "$out")
  cubes=$(field cubes_generated "$out")
  latency=$(field interrupt_latency_seconds "$out")
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$instance" "$expected" "$mode" "$heuristic" "$workers" "$runtime" "$rep" \
    "$result" "${wall:-}" "${idle:-}" "${steals:-}" "${cubes:-}" "${latency:-}" \
    "$HOST" "$CORES" >> "$OUT"
  echo "  $result wall=${wall:-?} steals=${steals:-?} idle=${idle:-?}"
  if [ "$result" != "$expected" ]; then
    echo "  expected $expected" >&2
  fi
}

summarize() {
  python3 - "$OUT" "$MEDIAN" <<'PY'
import sys
src, dst = sys.argv[1], sys.argv[2]
rows = []
with open(src) as f:
    header = f.readline().rstrip("\n").split("\t")
    for line in f:
        if line.strip():
            rows.append(dict(zip(header, line.rstrip("\n").split("\t"))))
groups = {}
for row in rows:
    key = (row["instance"], row["expected"], row["mode"], row["heuristic"], row["workers"], row["min_runtime"])
    groups.setdefault(key, []).append(row)
cols = ["instance","expected","mode","heuristic","workers","min_runtime","trials","median_rep","result","wall_seconds","idle_seconds","steals","cubes_generated","interrupt_latency_seconds","host","cores"]
with open(dst, "w") as f:
    f.write("\t".join(cols) + "\n")
    for key in groups:
        group = groups[key]
        ok = [r for r in group if r["result"] == r["expected"] and r["wall_seconds"]]
        chosen = sorted(ok or group, key=lambda r: float(r["wall_seconds"] or "inf"))
        mid = chosen[len(chosen)//2]
        f.write("\t".join([
            mid["instance"], mid["expected"], mid["mode"], mid["heuristic"], mid["workers"], mid["min_runtime"],
            str(len(group)), mid["rep"], mid["result"], mid["wall_seconds"], mid["idle_seconds"],
            mid["steals"], mid["cubes_generated"], mid["interrupt_latency_seconds"], mid["host"], mid["cores"],
        ]) + "\n")
print("wrote", dst)
PY
}

while IFS=$'\t' read -r instance expected cnf; do
  for ((rep = 1; rep <= REPS; rep++)); do
    run_one "$instance" "$expected" sequential na 1 na "$rep" "$cnf"
  done
  for workers in 1 2 4 8; do
    for ((rep = 1; rep <= REPS; rep++)); do
      run_one "$instance" "$expected" static na "$workers" na "$rep" "$cnf"
      run_one "$instance" "$expected" portfolio na "$workers" na "$rep" "$cnf"
      for heuristic in activity flip; do
        for runtime in 0 1 5; do
          run_one "$instance" "$expected" dynamic "$heuristic" "$workers" "$runtime" "$rep" "$cnf"
        done
      done
    done
  done
  summarize
done <<EOF
countbitsrotate016	UNSAT	$COUNT
schup-l2s-abp4-1-k31	UNSAT	$SCHUP
q_query_3_L60_coli.sat	SAT	$QUERY
UTI-15-5p1	SAT	$UTI
EOF

echo "done $(date) -> $OUT"
