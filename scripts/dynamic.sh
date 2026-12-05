#!/usr/bin/env bash
# measure dynamic partitioning against static partitioning.
#
#   scripts/dynamic.sh <cnf-dir> [out.tsv]
#
# Four instances x four configurations x three trials:
#   sequential         1 worker                        (speedup baseline)
#   static             4 workers
#   dynamic activity   4 workers --min-runtime 0
#   dynamic activity   4 workers --min-runtime 1
#
# A run is killed at 600s and recorded as TIMEOUT. Rows already in the output
# are skipped, so re-launching continues where it stopped, and each trial is
# appended as soon as it finishes. Override REPS or WORKERS from the command
# line for a quick shakedown, e.g. REPS=1 scripts/dynamic.sh /tmp/sat-cnf
set -u

ROOT=$(cd "$(dirname "$0")/.." && pwd)
DIR=${1:?usage: dynamic.sh <cnf-dir> [out.tsv]}
OUT=${2:-$ROOT/results/dynamic.tsv}
SOLVER=$ROOT/build/dssolver
CAP=${CAP:-600}
REPS=${REPS:-3}
WORKERS=${WORKERS:-4}
HOST=$(hostname -s 2>/dev/null || uname -n)
# GNU timeout. Present on GHC; on a Mac it is gtimeout, or absent.
TIMEOUT=$(command -v timeout || command -v gtimeout || true)
CORES=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo '?')

mkdir -p "$(dirname "$OUT")"
if [ ! -x "$SOLVER" ]; then
  echo "missing solver: $SOLVER  (run: make build)" >&2
  exit 1
fi

# First file under $DIR whose name contains the key. A plain .cnf wins over a
# .cnf.gz, so this works whether the instances were decompressed or not.
find_cnf() {
  local hit
  hit=$(find "$DIR" -type f -name "*$1*.cnf" 2>/dev/null | sort | head -1)
  [ -n "$hit" ] || hit=$(find "$DIR" -type f -name "*$1*.cnf.gz" 2>/dev/null | sort | head -1)
  printf '%s' "$hit"
}

if [ -z "$TIMEOUT" ]; then
  echo "note: no timeout command found, runs are not capped" >&2
fi

if [ ! -s "$OUT" ]; then
  printf 'instance\texpected\tconfig\tmode\tworkers\tmin_runtime\trep\tresult\twall_seconds\tidle_seconds\tsteals\tcubes_generated\tmean_latency_seconds\tmax_latency_seconds\tworker_busy\tworker_idle\thost\tcores\n' > "$OUT"
fi

# The value of a "c <key> <value>" line.
field() { awk -v k="$2" '$1=="c" && $2==k {print $3; exit}' <<<"$1"; }
# "0:v;1:v;..." from the per-worker "c <key> <id> <value>" lines.
series() {
  awk -v k="$2" '$1=="c" && $2==k {printf "%s%s:%s", sep, $3, $4; sep=";"} END{printf "\n"}' <<<"$1"
}

already() {
  awk -F '\t' -v i="$1" -v c="$2" -v r="$3" \
    'NR>1 && $1==i && $3==c && $7==r {found=1} END{exit !found}' "$OUT"
}

run_one() {
  local instance=$1 expected=$2 config=$3 mode=$4 workers=$5 runtime=$6 rep=$7 cnf=$8
  if already "$instance" "$config" "$rep"; then
    echo "skip $instance $config rep=$rep"
    return 0
  fi
  local -a cmd=("$SOLVER" --mode "$mode" --workers "$workers")
  if [ "$mode" = dynamic ]; then
    cmd+=(--heuristic activity --min-runtime "$runtime")
  fi
  cmd+=("$cnf")
  echo "run  $instance $config rep=$rep"
  local out rc=0
  if [ -n "$TIMEOUT" ]; then
    out=$("$TIMEOUT" "$CAP" "${cmd[@]}" 2>&1) || rc=$?
  else
    out=$("${cmd[@]}" 2>&1) || rc=$?
  fi
  local result
  case $rc in
    10) result=SAT ;;
    20) result=UNSAT ;;
    124) result=TIMEOUT ;;
    *) result=ERROR_$rc ;;
  esac
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$instance" "$expected" "$config" "$mode" "$workers" "$runtime" "$rep" "$result" \
    "$(field "$out" wall_seconds)" "$(field "$out" idle_seconds)" \
    "$(field "$out" steals)" "$(field "$out" cubes_generated)" \
    "$(field "$out" interrupt_latency_seconds)" \
    "$(field "$out" max_interrupt_latency_seconds)" \
    "$(series "$out" worker_seconds)" "$(series "$out" worker_idle_seconds)" \
    "$HOST" "$CORES" >> "$OUT"
  echo "     $result wall=$(field "$out" wall_seconds)" \
       "steals=$(field "$out" steals)" \
       "idle=$(field "$out" idle_seconds)" \
       "maxlat=$(field "$out" max_interrupt_latency_seconds)"
  if [ "$result" != "$expected" ]; then
    echo "     WARNING: expected $expected" >&2
  fi
}

while IFS='|' read -r key instance expected; do
  cnf=$(find_cnf "$key")
  if [ -z "$cnf" ]; then
    echo "no CNF matching *$key* under $DIR" >&2
    exit 1
  fi
  echo "== $instance  ($cnf)"
  for ((rep = 1; rep <= REPS; rep++)); do
    run_one "$instance" "$expected" sequential sequential 1         na "$rep" "$cnf"
    run_one "$instance" "$expected" static     static     "$WORKERS" na "$rep" "$cnf"
    run_one "$instance" "$expected" dynamic-0s dynamic    "$WORKERS" 0  "$rep" "$cnf"
    run_one "$instance" "$expected" dynamic-1s dynamic    "$WORKERS" 1  "$rep" "$cnf"
  done
done <<'EOF'
countbitsrotate016|countbitsrotate016|UNSAT
schup-l2s-abp4-1-k31|schup-l2s-abp4-1-k31|UNSAT
q_query_3_L60_coli|q_query_3_L60_coli.sat|SAT
UTI-15-5p1|UTI-15-5p1|SAT
EOF

echo
echo "done $(date) -> $OUT"
python3 "$ROOT/scripts/dynamic_benchmarks.py" "$OUT"