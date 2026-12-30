#!/usr/bin/env bash
# cpp/run.sh — one-click build + test + dual-compile ledger for the clean-room
# C++ Quick Battle module (VC T5).
#
#   ./cpp/run.sh            build, self-test, Go-vs-C++ parity check, dual-compile ledger
#   ./cpp/run.sh ledger     only (re)generate devdoc/dual-compile-ledger.tsv
#   ./cpp/run.sh test       only build + self-test + parity check (no ledger)
#
# Requires: g++ (C++17), go (for the parity check), /home/nick/opt/ftlc/dual-compile.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CPP="$ROOT/cpp"
INC="$CPP/include"
SRC="$CPP/src"
OUT="${TMPDIR:-/tmp}/vcqb-cpp-build"
LEDGER="$ROOT/devdoc/dual-compile-ledger.tsv"
DUAL="${DUAL_COMPILE:-/home/nick/opt/ftlc/dual-compile.sh}"
CREATURES="$ROOT/internal/qb/creatures.json"
STDS=(c++17 c++20 c++23)
MODE="${1:-all}"

mkdir -p "$OUT"

log() { printf '[cpp/run.sh] %s\n' "$*"; }

build() {
  log "g++ -std=c++17 build (zero third-party deps)"
  g++ -std=c++17 -O2 -Wall -Wextra -I"$INC" -DVCQB_CREATURES_JSON="\"$CREATURES\"" \
    "$SRC/hex.cpp" "$SRC/creature.cpp" "$SRC/damage.cpp" "$SRC/formation.cpp" "$SRC/battle.cpp" \
    "$SRC/vcqb_cli.cpp" -o "$OUT/vcqb_cli"
  g++ -std=c++17 -O2 -Wall -Wextra -I"$INC" \
    "$SRC/hex.cpp" "$SRC/creature.cpp" "$SRC/damage.cpp" "$SRC/formation.cpp" "$SRC/battle.cpp" \
    "$SRC/selftest_main.cpp" -o "$OUT/vcqb_selftest"
}

selftest() {
  log "self-test (pinned formula + formation contracts)"
  "$OUT/vcqb_selftest"
}

parity() {
  log "Go-vs-C++ parity check across scenarios x seeds (result doc + full JSONL event stream)"
  local scen_dir="$ROOT/testdata/scenarios"
  local scenarios=(pike angel archer complex dragon halberd hero spell xcast xform xtimeout xedge)
  local seeds=(0 1 42 424242)
  local fails=0 total=0 ev_fails=0
  for s in "${scenarios[@]}"; do
    for seed in "${seeds[@]}"; do
      total=$((total + 1))
      local go_line cpp_line
      go_line="$(cd "$ROOT" && go run ./cmd/vcqb --json --seed "$seed" "$scen_dir/scen_$s.json" \
        | python3 -c 'import json,sys; d=json.load(sys.stdin); print(d["winner"],d["rounds"],d["aliveA"],d["aliveB"], [(x["qty"],x["hp"],x["pos"]) for x in d["stacksA"]], [(x["qty"],x["hp"],x["pos"]) for x in d["stacksB"]])')"
      cpp_line="$("$OUT/vcqb_cli" --json --seed "$seed" "$scen_dir/scen_$s.json" \
        | python3 -c 'import json,sys; d=json.load(sys.stdin); print(d["winner"],d["rounds"],d["aliveA"],d["aliveB"], [(x["qty"],x["hp"],x["pos"]) for x in d["stacksA"]], [(x["qty"],x["hp"],x["pos"]) for x in d["stacksB"]])')"
      if [ "$go_line" != "$cpp_line" ]; then
        fails=$((fails + 1))
        log "MISMATCH $s seed=$seed"
        log "  go : $go_line"
        log "  cpp: $cpp_line"
      fi
      # full event stream byte-for-byte (events, factors, positions, casts)
      local go_ev cpp_ev
      go_ev="$(cd "$ROOT" && go run ./cmd/vcqb --events --seed "$seed" "$scen_dir/scen_$s.json" 2>/dev/null | md5sum | cut -d' ' -f1)"
      cpp_ev="$("$OUT/vcqb_cli" --events --seed "$seed" "$scen_dir/scen_$s.json" | md5sum | cut -d' ' -f1)"
      if [ "$go_ev" != "$cpp_ev" ]; then
        ev_fails=$((ev_fails + 1))
        log "EVENT-MISMATCH $s seed=$seed go=$go_ev cpp=$cpp_ev"
      fi
    done
  done
  log "parity: $((total - fails))/$total identical (scenarios: ${scenarios[*]}; seeds: ${seeds[*]})"
  log "events: $((total - ev_fails))/$total identical JSONL streams"
  if [ "$fails" -ne 0 ] || [ "$ev_fails" -ne 0 ]; then
    log "parity FAILED"
    exit 1
  fi
}

ledger() {
  if [ ! -x "$DUAL" ]; then
    log "dual-compile.sh not found at $DUAL — skipping ledger"
    exit 2
  fi
  log "dual-compile ledger -> $LEDGER (stds: ${STDS[*]})"
  local tmp_ledger
  tmp_ledger="$(mktemp)"
  printf 'file\tstd\tgcc_rc\tgcc_run_rc\tftlc_rc\tftlc_run_rc\tverdict\tnote\n' > "$tmp_ledger"
  local lib_srcs=("$SRC/hex.cpp" "$SRC/creature.cpp" "$SRC/damage.cpp" "$SRC/formation.cpp" "$SRC/battle.cpp")
  local drivers=("$CPP/dual/hex_main.cpp" "$CPP/dual/creature_main.cpp" "$CPP/dual/damage_main.cpp" \
                 "$CPP/dual/formation_main.cpp" "$CPP/dual/battle_main.cpp" "$CPP/dual/events_main.cpp" \
                 "$CPP/dual/dual_compile_driver.cpp")
  local failed=0
  local diverged_rows=""
  # per-module drivers, one row per std
  for std in "${STDS[@]}"; do
    for drv in "${drivers[@]}"; do
      local row rc
      set +e
      row="$(DUAL_QUIET=1 DUAL_LEDGER="$tmp_ledger" "$DUAL" "$drv" "$std" \
        -I"$INC" -DVCQB_CREATURES_JSON="\"$CREATURES\"" "${lib_srcs[@]}")"
      rc=$?
      set -e
      if [ "$rc" -ne 0 ]; then
        failed=$((failed + 1))
        diverged_rows="$diverged_rows  $(basename "$drv") $std: $row\n"
      fi
      printf '  %s %s %s\n' "$(basename "$drv")" "$std" "$row" >&2
    done
    # the CLI itself (one row per std)
    local row rc
    set +e
    row="$(DUAL_QUIET=1 DUAL_LEDGER="$tmp_ledger" "$DUAL" "$SRC/vcqb_cli.cpp" "$std" \
      -I"$INC" -DVCQB_CREATURES_JSON="\"$CREATURES\"" "${lib_srcs[@]}")"
    rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
      failed=$((failed + 1))
      diverged_rows="$diverged_rows  vcqb_cli.cpp $std: $row\n"
    fi
  done
  # the self-test
  for std in "${STDS[@]}"; do
    local row rc
    set +e
    row="$(DUAL_QUIET=1 DUAL_LEDGER="$tmp_ledger" "$DUAL" "$SRC/selftest_main.cpp" "$std" -I"$INC" "${lib_srcs[@]}")"
    rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
      failed=$((failed + 1))
      diverged_rows="$diverged_rows  selftest_main.cpp $std: $row\n"
    fi
  done
  # rewrite absolute paths as repo-relative for the committed ledger
  sed "s#$ROOT/##g" "$tmp_ledger" > "$LEDGER"
  rm -f "$tmp_ledger"
  local rows
  rows=$(($(wc -l < "$LEDGER") - 1))
  log "ledger: $rows rows, $failed divergences -> $LEDGER"
  if [ "$failed" -ne 0 ]; then
    printf '%b' "$diverged_rows" >&2
    # Known ftlc divergence (C++ T5 finding #1): ftlc's -std=c++17/20/23 all
    # report __cplusplus == 202302, so a driver that prints it differs from
    # g++'s per-standard value. Everything else is MATCH.
    if [ -n "${ALLOW_KNOWN_FTLC_DIFF:-}" ]; then
      log "known ftlc -std divergence recorded (ALLOW_KNOWN_FTLC_DIFF=1); ledger kept"
      exit 0
    fi
    log "unexpected divergence — see rows above (set ALLOW_KNOWN_FTLC_DIFF=1 to accept the known __cplusplus finding)"
    exit 1
  fi
}

case "$MODE" in
  ledger) ledger ;;
  test) build; selftest; parity ;;
  all) build; selftest; parity; ledger ;;
  *) echo "usage: $0 [all|test|ledger]" >&2; exit 2 ;;
esac
