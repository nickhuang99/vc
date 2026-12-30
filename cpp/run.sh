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

VCRES_OUT="$OUT"
# Original H3 data dir (read-only). Overridable; skipped when absent.
VC_DATA_DIR="${VC_DATA_DIR:-/home/nick/.wine32-h3m-gate89/drive_c/GOG Games/HoMM 3 Complete/Data}"
VC_DEMO_SCENE="${VC_DEMO_SCENE:-$ROOT/scenes/unified-viewport-cpp-c3-424242.json}"
VC_DEMO_OUT="${VC_DEMO_OUT:-${TMPDIR:-/tmp}/vc-c3-demo}"
VC_DEMO_FRAMES="${VC_DEMO_FRAMES:-45}"
VCMI_HARNESS="${VCMI_HARNESS:-/home/nick/.gopi/sessions/01a2c6a5-32fe-76bb-8b2e-d269168ca07f/vcmi_harness/vcmi_harness}"
VCMI_CASES="${VCMI_CASES:-1500}"

vcres_build() {
  log "g++ -std=c++17 build of the clean-room vcres decoders + makeBFS"
  g++ -std=c++17 -O2 -Wall -Wextra -I"$INC" \
    "$SRC/vcres_sha256.cpp" "$SRC/vcres_inflate.cpp" "$SRC/vcres_h3res.cpp" "$SRC/vcres_makebfs.cpp" \
    "$SRC/vcres_selftest_main.cpp" -o "$OUT/vcres_selftest"
  g++ -std=c++17 -O2 -Wall -Wextra -I"$INC" \
    "$SRC/vcres_sha256.cpp" "$SRC/vcres_inflate.cpp" "$SRC/vcres_h3res.cpp" \
    "$SRC/vcres_manifest.cpp" -o "$OUT/vcres_manifest"
  g++ -std=c++17 -O2 -Wall -Wextra -I"$INC" \
    "$SRC/vcres_makebfs.cpp" "$SRC/vcres_bfs.cpp" -o "$OUT/vcres_bfs"
}

vcres_selftest() {
  log "vcres self-test (sha256/inflate/lod/pal/def/pcx/makebfs contracts)"
  "$OUT/vcres_selftest"
}

vcres_parity() {
  log "vcres Go-vs-C++ per-sample hash manifest diff"
  if [ ! -d "$VC_DATA_DIR" ]; then
    log "VC_DATA_DIR not found ($VC_DATA_DIR) — skipping h3res manifest diff"
    return 0
  fi
  local go_out cpp_out
  go_out="$OUT/go-manifest.txt"
  cpp_out="$OUT/cpp-manifest.txt"
  (cd "$ROOT" && go run ./cmd/vcres-manifest --lod "$VC_DATA_DIR") > "$go_out"
  "$OUT/vcres_manifest" --lod "$VC_DATA_DIR" > "$cpp_out"
  local go_sum cpp_sum
  go_sum="$(head -1 "$go_out")"
  cpp_sum="$(head -1 "$cpp_out")"
  log "go : $go_sum"
  log "cpp: $cpp_sum"
  if ! diff -q "$go_out" "$cpp_out" >/dev/null; then
    log "vcres manifest MISMATCH ($(diff "$go_out" "$cpp_out" | grep -c '^[<>]') differing lines)"
    diff "$go_out" "$cpp_out" | head -10
    exit 1
  fi
  log "vcres manifest: $(($(wc -l < "$cpp_out") - 1)) sample lines identical (sha256 $(sha256sum "$cpp_out" | cut -d' ' -f1))"
}

bfs_parity() {
  log "makeBFS C++ vs VCMI 1.8.0 headless harness ($VCMI_CASES cases)"
  if [ ! -x "$VCMI_HARNESS" ]; then
    log "VCMI harness not found at $VCMI_HARNESS — skipping makeBFS parity"
    return 0
  fi
  "$OUT/vcres_bfs" --gen "$VCMI_CASES" > "$OUT/bfs-cases.txt"
  "$VCMI_HARNESS" < "$OUT/bfs-cases.txt" > "$OUT/bfs-vcmi.txt"
  "$OUT/vcres_bfs" < "$OUT/bfs-cases.txt" > "$OUT/bfs-cpp.txt"
  if ! cmp -s "$OUT/bfs-vcmi.txt" "$OUT/bfs-cpp.txt"; then
    log "makeBFS MISMATCH on case(s): $(cmp -l "$OUT/bfs-vcmi.txt" "$OUT/bfs-cpp.txt" 2>/dev/null | wc -l) bytes differ"
    diff "$OUT/bfs-vcmi.txt" "$OUT/bfs-cpp.txt" | head -4 | cut -c1-200
    exit 1
  fi
  log "makeBFS parity: $VCMI_CASES/$VCMI_CASES cases identical distances+predecessors (sha256 $(sha256sum "$OUT/bfs-cpp.txt" | cut -d' ' -f1))"
}

viewport_build() {
  log "g++ -std=c++17 build of the C++ unified-viewport renderer (C3)"
  g++ -std=c++17 -O2 -Wall -Wextra -I"$INC" \
    "$SRC/vcres_sha256.cpp" "$SRC/vcres_inflate.cpp" "$SRC/vcres_h3res.cpp" "$SRC/vcres_viewport.cpp" \
    "$SRC/vcres_viewport_main.cpp" -o "$OUT/vcres_viewport"
}

viewport_demo() {
  if [ ! -d "$VC_DATA_DIR" ]; then
    log "VC_DATA_DIR not found ($VC_DATA_DIR) — skipping C++ viewport demo"
    return 0
  fi
  mkdir -p "$VC_DEMO_OUT"
  log "C++ unified-viewport demo (C3): scene $(basename "$VC_DEMO_SCENE"), $VC_DEMO_FRAMES frames"
  "$OUT/vcres_viewport" --lod "$VC_DATA_DIR" --scene "$VC_DEMO_SCENE" --out "$VC_DEMO_OUT" \
    --frames "$VC_DEMO_FRAMES" --creatures "$CREATURES" --gif "$VC_DEMO_OUT/demo.gif" \
    --assert-report "$VC_DEMO_OUT/assert.txt"
  local out2="$OUT/viewport-run2"
  rm -rf "$out2"; mkdir -p "$out2"
  "$OUT/vcres_viewport" --lod "$VC_DATA_DIR" --scene "$VC_DEMO_SCENE" --out "$out2" \
    --frames "$VC_DEMO_FRAMES" --creatures "$CREATURES" --assert-report "$out2/assert.txt" >/dev/null
  if ! cmp -s "$VC_DEMO_OUT/manifest.json" "$out2/manifest.json"; then
    log "viewport demo: manifest differs between two runs"
    exit 1
  fi
  log "viewport demo: manifest byte-identical across two runs ($(sha256sum "$VC_DEMO_OUT/manifest.json" | cut -d' ' -f1))"
  log "viewport demo: $(ls "$VC_DEMO_OUT"/frame-*.png | wc -l) PNG frames, hero+7 stacks centre_in asserted"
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
  local vcres_lib=("$SRC/vcres_sha256.cpp" "$SRC/vcres_inflate.cpp" "$SRC/vcres_h3res.cpp" "$SRC/vcres_makebfs.cpp")
  local vcres_drivers=("$CPP/dual/vcres_crypto_main.cpp" "$CPP/dual/vcres_h3res_main.cpp" "$CPP/dual/vcres_makebfs_main.cpp")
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
  # vcres clean-room decoders + makeBFS: 3 dual drivers + selftest, one row per std
  for std in "${STDS[@]}"; do
    for drv in "${vcres_drivers[@]}"; do
      local row rc
      set +e
      row="$(DUAL_QUIET=1 DUAL_LEDGER="$tmp_ledger" "$DUAL" "$drv" "$std" \
        -I"$INC" "${vcres_lib[@]}")"
      rc=$?
      set -e
      if [ "$rc" -ne 0 ]; then
        failed=$((failed + 1))
        diverged_rows="$diverged_rows  $(basename "$drv") $std: $row\n"
      fi
      printf '  %s %s %s\n' "$(basename "$drv")" "$std" "$row" >&2
    done
    local row rc
    set +e
    row="$(DUAL_QUIET=1 DUAL_LEDGER="$tmp_ledger" "$DUAL" "$SRC/vcres_selftest_main.cpp" "$std" -I"$INC" "${vcres_lib[@]}")"
    rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
      failed=$((failed + 1))
      diverged_rows="$diverged_rows  vcres_selftest_main.cpp $std: $row\n"
    fi
  done
  # C3 C++ unified-viewport renderer: dual driver + CLI main, one row per std
  local vp_lib=("$SRC/vcres_viewport.cpp" "$SRC/vcres_h3res.cpp" "$SRC/vcres_inflate.cpp" "$SRC/vcres_sha256.cpp")
  local vp_units=("$CPP/dual/vcres_viewport_main.cpp" "$SRC/vcres_viewport_main.cpp")
  for std in "${STDS[@]}"; do
    for drv in "${vp_units[@]}"; do
      local row rc
      set +e
      row="$(DUAL_QUIET=1 DUAL_LEDGER="$tmp_ledger" "$DUAL" "$drv" "$std" -I"$INC" "${vp_lib[@]}")"
      rc=$?
      set -e
      if [ "$rc" -ne 0 ]; then
        failed=$((failed + 1))
        diverged_rows="$diverged_rows  $(basename "$drv") $std: $row\n"
      fi
      printf '  %s %s %s\n' "$(basename "$drv")" "$std" "$row" >&2
    done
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
  test) build; selftest; parity; vcres_build; vcres_selftest; vcres_parity; bfs_parity; viewport_build; viewport_demo ;;
  viewport) viewport_build; viewport_demo ;;
  vcres) vcres_build; vcres_selftest; vcres_parity; bfs_parity ;;
  all) build; selftest; parity; vcres_build; vcres_selftest; vcres_parity; bfs_parity; viewport_build; viewport_demo; ledger ;;
  *) echo "usage: $0 [all|test|vcres|viewport|ledger]" >&2; exit 2 ;;
esac
