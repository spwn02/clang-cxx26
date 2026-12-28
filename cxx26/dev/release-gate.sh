#!/usr/bin/env bash
# Release gate for a C++26 toolchain candidate (issues #168 and #283). Runs every verification step in
# order, gates each on its exit status, and prints one summary table. Nothing is promoted unless the
# whole table is green.
#
# Steps (select with STEPS="build clang clangd libcxx-<std>... modules audit"; default: all):
#   build        ninja: clang clang-tidy clang-query clang-scan-deps clangd clang-extdef-mapping c-index-test
#                (build-llvm) and cxx-tidy, cxx-test-depends (build-libcxx); both must exit 0
#   clang        check-clang (the whole clang test suite) and check-clang-tools (clang-tidy and the other tools)
#   clangd       check-clangd (lit) and the ClangdTests unit binary
#   audit-constexpr every function that the synopses of <cmath>, <cstdlib> and <cinttypes> declare constexpr (tags
#                n4950 for C++23 and n5050 for C++26 of DRAFT_DIR) is constant-evaluable for every floating-point
#                type it covers (cxx26/dev/audit-cmath-constexpr.py); seconds
#   libcxx-<std> the libc++ suite at that -std, one lit run per test directory
#                (cxx26/dev/sweep-libcxx-std.sh), tallied by sweep-summary.py. <std> is each of
#                STDS (default: c++26 c++23 c++20 c++17 c++14 c++11 c++03)
#   modules      the std / std.compat module export drift tests at c++23 and c++26
#   audit-modes  vocabulary audit at c++23..c++11 against each draft, compared with upstream libc++
#                (cxx26/dev/audit-older-modes.sh); restores DRAFT_DIR to DRAFT_TAG
#   audit        vocabulary audit and overload audit (#283) against the draft tag in DRAFT_DIR; run last on purpose
#
# Env: GATE_STD (c++26 default, or c++29: adds c++29 to STDS and the module step, draft n5054, output cxx29-release-gate),
#      JOBS (default nproc), STDS, STEPS, OUT (default $HOME/.local/share/cxx26-release-gate/<HEAD>),
#      DRAFT_DIR (a cplusplus/draft checkout that has the tag DRAFT_TAG, default n5050).
# Never run it while another build or lit run uses the build trees, and do not edit the sources while it
# runs (the lit runs reinstall the headers from the working tree on every call). Needs about 3 GB of
# free disk; the sweep deletes the lit Output directories between test directories.
# `release-gate.sh --list` prints the plan and exits.
set -uo pipefail
ulimit -c 0

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$repo_root"
jobs="${JOBS:-$(nproc)}"
# GATE_STD selects the line being gated: c++26 (default, branch cxx26, draft n5050) or c++29 (branch cxx29, draft n5054).
gate_std="${GATE_STD:-c++26}"
case "$gate_std" in
  c++26) default_stds="c++26 c++23 c++20 c++17 c++14 c++11 c++03"; default_tag="n5050"; module_stds="c++23 c++26"; audit_stds="c++26"; gate_name="cxx26" ;;
  c++29) default_stds="c++29 c++26 c++23 c++20 c++17 c++14 c++11 c++03"; default_tag="n5054"; module_stds="c++23 c++26 c++29"; audit_stds="c++26 c++29"; gate_name="cxx29" ;;
  *) echo "GATE_STD must be c++26 or c++29 (got $gate_std)" >&2; exit 2 ;;
esac
stds="${STDS:-$default_stds}"
head_rev="$(git rev-parse --short HEAD)"
out="${OUT:-$HOME/.local/share/$gate_name-release-gate/$head_rev}"
draft_dir="${DRAFT_DIR:-}"
draft_tag="${DRAFT_TAG:-$default_tag}"
llvm_dir="$repo_root/build-llvm"
lcx="$repo_root/build-libcxx"

default_steps="build clang clangd audit-constexpr"
for s in $stds; do default_steps="$default_steps libcxx-$s"; done
default_steps="$default_steps modules audit-modes audit"
steps="${STEPS:-$default_steps}"

if [[ "${1:-}" == "--list" ]]; then
  echo "revision $head_rev, jobs $jobs, output $out"
  for s in $steps; do echo "  $s"; done
  exit 0
fi

mkdir -p "$out"
if [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then
  echo "refusing to run: the working tree has uncommitted changes (the table must name a revision)" >&2
  exit 2
fi
df_free_gb=$(df --output=avail -BG /home | tail -1 | tr -dc 0-9)
if (( df_free_gb < 3 )); then echo "refusing to run: only ${df_free_gb} GB free on /home" >&2; exit 2; fi

declare -a names results details
record() { names+=("$1"); results+=("$2"); details+=("$3"); printf '%-22s %-6s %s\n' "$1" "$2" "$3"; }

# run <step> <logfile> <command...>: record PASS/FAIL by exit status
run() {
  local step="$1" log="$2"; shift 2
  local t0=$SECONDS
  if "$@" >"$log" 2>&1; then record "$step" PASS "$((SECONDS - t0))s, log $log"; else record "$step" FAIL "exit $?, $((SECONDS - t0))s, log $log"; fi
}

# clean_lit_cache: empty the persistent probe cache of the libc++ lit configuration. It is only ever appended to and killed
# runs leave multi-hundred-MB .tmp.<pid> files in it: at 3.5 GB every libcxx-lit call spent about 3.5 minutes on startup
# (a sweep took 4.2 hours instead of 2.8). Nothing else runs lit while the gate does, so wiping it between steps is safe;
# the probes are recomputed once.
clean_lit_cache() {
  local d
  for d in "$repo_root"/build-libcxx*/libcxx/test/__config_cache__; do
    [ -d "$d" ] && find "$d" -mindepth 1 -maxdepth 1 -type f -delete
  done
}

step_build() {
  run build-llvm "$out/build-llvm.log" ninja -C "$llvm_dir" -j"$jobs" clang clang-tidy clang-query clang-scan-deps clangd clang-extdef-mapping c-index-test
  run build-libcxx "$out/build-libcxx.log" ninja -C "$lcx" -j"$jobs" cxx-tidy cxx-test-depends
}
step_clang() {
  run check-clang "$out/check-clang.log" ninja -C "$llvm_dir" -j"$jobs" check-clang
  run check-clang-tools "$out/check-clang-tools.log" ninja -C "$llvm_dir" -j"$jobs" check-clang-tools
}
step_clangd() {
  run check-clangd "$out/check-clangd.log" ninja -C "$llvm_dir" -j"$jobs" check-clangd
  run ClangdTests "$out/ClangdTests.log" "$llvm_dir/tools/clang/tools/extra/clangd/unittests/ClangdTests"
}
step_audit_constexpr() {
  if [[ -z "$draft_dir" || ! -d "$draft_dir/source" ]]; then record audit-constexpr FAIL "DRAFT_DIR is not a cplusplus/draft checkout"; return; fi
  run audit-constexpr "$out/audit-constexpr.log" python3 -I cxx26/dev/audit-cmath-constexpr.py \
    --clang "$llvm_dir/bin/clang++" --headers libcxx/include --generated "$lcx/include/c++/v1" --draft "$draft_dir"
}
step_libcxx() {
  local std="$1" log="$out/sweep-$1.log"
  clean_lit_cache
  if bash cxx26/dev/sweep-libcxx-std.sh "$std" "$log" >"$out/sweep-$std.out" 2>&1 \
     && python3 cxx26/dev/sweep-summary.py "$log" >"$out/sweep-$std.summary" 2>&1; then
    record "libcxx-$std" PASS "$(head -1 "$out/sweep-$std.summary" | sed 's/^[^:]*: //')"
  else
    record "libcxx-$std" FAIL "$(grep -E 'BAD|INCOMPLETE' "$out/sweep-$std.summary" 2>/dev/null | head -3 | tr '\n' ';') see $log"
  fi
}
step_modules() {
  clean_lit_cache
  for std in $module_stds; do
    run "modules-$std" "$out/modules-$std.log" libcxx/utils/libcxx-lit "$lcx" -sv -j"$jobs" --param std="$std" \
      libcxx/test/libcxx/module_std.gen.py libcxx/test/libcxx/module_std_compat.gen.py libcxx/test/std/modules
  done
}
step_audit_modes() {
  if [[ -z "$draft_dir" || ! -d "$draft_dir/source" ]]; then record audit-modes FAIL "DRAFT_DIR is not a cplusplus/draft checkout"; return; fi
  run audit-modes "$out/audit-modes.log" bash cxx26/dev/audit-older-modes.sh "$draft_dir" "$out/audit-modes"
}
step_audit() {
  if [[ -z "$draft_dir" || ! -d "$draft_dir/source" ]]; then record audit FAIL "DRAFT_DIR is not a cplusplus/draft checkout"; return; fi
  if [[ "$(git -C "$draft_dir" rev-parse HEAD 2>/dev/null)" != "$(git -C "$draft_dir" rev-parse "$draft_tag^{commit}" 2>/dev/null)" ]]; then
    record audit FAIL "DRAFT_DIR is not checked out at $draft_tag (the audit reads the working tree)"; return
  fi
  local inc="$lcx/libcxx/test-suite-install/include/c++/v1" extra=()
  for d in "$lcx"/libcxx/test-suite-install/include/*/c++/v1; do [[ -d "$d" ]] && extra+=(--extra-include "$d"); done
  # Every mode of the line that is being gated: the C++29 names are seen with --std c++29 only.
  local flags audit_std
  for flags in ""; do for audit_std in $audit_stds; do
    run "audit [$audit_std${flags:+ $flags}]" "$out/audit-$audit_std${flags:+-$flags}.log" python3 -I libcxx/utils/vocabulary_audit.py \
      --std "$audit_std" --draft "$draft_dir" --sd6 libcxx/utils/sd6_lib_macros.txt --allow libcxx/utils/vocabulary_allowlist.txt \
      --clang "$llvm_dir/bin/clang++" --include "$inc" ${extra[@]+"${extra[@]}"} "--flags=$flags"
  done; done
  # Overload sets: no function, member function or constructor accepts a number of arguments that no declaration
  # of the draft with that name does, and no declaration the draft specifies unconditionally noexcept lacks noexcept.
  run "audit overloads" "$out/audit-overloads.log" python3 -I libcxx/utils/overload_audit.py \
    --draft "$draft_dir" --clang "$llvm_dir/bin/clang++" --include "$inc" --allow libcxx/utils/overload_allowlist.txt --noexcept --constexpr
}

echo "release gate at $head_rev, steps: $steps"
for s in $steps; do
  case "$s" in
    build) step_build ;;
    clang) step_clang ;;
    clangd) step_clangd ;;
    audit-constexpr) step_audit_constexpr ;;
    libcxx-*) step_libcxx "${s#libcxx-}" ;;
    modules) step_modules ;;
    audit-modes) step_audit_modes ;;
    audit) step_audit ;;
    *) record "$s" FAIL "unknown step" ;;
  esac
  # Stop at the first failing step (GATE_KEEP_GOING=1 runs the rest): investigate before spending more time.
  if [[ "${GATE_KEEP_GOING:-0}" != 1 ]]; then
    for r in "${results[@]}"; do
      if [[ "$r" != PASS ]]; then echo "stopping after the first failure"; break 2; fi
    done
  fi
done

echo
echo "=== release gate summary, revision $head_rev ==="
fail=0
for i in "${!names[@]}"; do
  printf '%-22s %-6s %s\n' "${names[$i]}" "${results[$i]}" "${details[$i]}"
  [[ "${results[$i]}" == PASS ]] || fail=1
done | tee "$out/summary.txt"
for r in "${results[@]}"; do [[ "$r" == PASS ]] || fail=1; done
if (( fail )); then echo "GATE: FAIL"; else echo "GATE: PASS"; fi | tee -a "$out/summary.txt"
exit "$fail"
