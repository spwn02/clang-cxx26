#!/usr/bin/env bash
# usage: replay.sh <clangd> <source-file> '<steps-json>' [compile flags...]
# Runs the steps against a scratch copy of <source-file> in the real editor stack
# (Neovim + nvim-lspconfig + blink.cmp) and prints what blink shows from the LSP source.
# Steps (JSON list): {"input": "<keys>", "line": N, "col": N, "show": bool, "report": "<label>", "wait": ms, "pre": ms}
#   - "input" goes through nvim_input (send "<lt>" for "<"); every step is chained with timers,
#     because inputs are only processed once the main loop runs.
#   - "show" asks blink to show the menu; "report" prints the LSP items at the end of the step.
set -euo pipefail
clangd="$1"; src="$2"; steps="$3"; shift 3
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# Work dir: $REPLAY_TMPDIR, else $TMPDIR, else ~/.cache/clangd-replay (never a hard-coded /tmp, and not
# inside the repository: clangd would pick up the repository's .clang-tidy and add tidy diagnostics).
tmp_base="${REPLAY_TMPDIR:-${TMPDIR:-${XDG_CACHE_HOME:-$HOME/.cache}/clangd-replay}}"
mkdir -p "$tmp_base"
free_kb="$(df -Pk "$tmp_base" | awk 'NR==2 {print $4}')"
if [[ -z "$free_kb" || "$free_kb" -lt 204800 ]]; then
  echo "FAIL replay: $tmp_base has under 200 MB free (${free_kb:-?} KiB); set REPLAY_TMPDIR to a roomier directory"
  exit 1
fi
work="$(mktemp -d "$tmp_base/replay.XXXXXX")"; trap 'rm -rf "$work"' EXIT
export TMPDIR="$work"  # anything clangd or nvim still writes to a temp dir lands in the work dir
mkdir -p "$work/state/nvim"
source_name="${REPLAY_SOURCE_NAME:-t.cpp}"
cp "$src" "$work/$source_name"
flags="${*:--std=c++26}"
cat > "$work/compile_commands.json" <<JSON
[{"directory":"$work","command":"$(dirname "$clangd")/clang++ $flags -fsyntax-only $work/$source_name","file":"$work/$source_name"}]
JSON
cd "$work"
rc=0
XDG_STATE_HOME="$work/state" REPLAY_CLANGD="$clangd" REPLAY_FILE="$work/$source_name" REPLAY_OUT="$work/out.txt" REPLAY_STEPS="$steps" \
  timeout 180 nvim --headless -u "$here/init.lua" -c "luafile $here/run.lua" >/dev/null 2>"$work/nvim.err" || rc=$?
name="${REPLAY_SCENARIO:-$source_name}"
if [[ $rc -eq 124 ]]; then
  echo "FAIL $name: replay timed out after 180 s (exit 124); nvim stderr tail:"
  tail -n 20 "$work/nvim.err"
elif [[ $rc -ne 0 ]]; then
  echo "FAIL $name: nvim exited with status $rc; stderr tail:"
  tail -n 20 "$work/nvim.err"
fi
cat "$work/out.txt" 2>/dev/null || true
