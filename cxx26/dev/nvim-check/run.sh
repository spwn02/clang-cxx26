#!/usr/bin/env bash
# Usage: cxx26/dev/nvim-check/run.sh FILE OUT
# Opens FILE in headless Neovim (the owner's blink.cmp + nvim-lspconfig stack)
# with this tree's clangd and the examples' flags, and writes its semantic
# tokens and diagnostics to OUT (format in tokens.lua). Exit status 0 means
# Neovim ran; check OUT for the result.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
file=$(realpath "$1")
out=$(realpath -m "$2")
work=$(mktemp -d "${TMPDIR:-/tmp}/nvim-check.XXXXXX")
trap 'rm -rf "$work"' EXIT
cat > "$work/compile_commands.json" <<JSON
[{"directory": "$repo", "file": "$file",
  "command": "$repo/build-llvm/bin/clang++ -std=c++29 -nostdinc++ -isystem $repo/libcxx/include -idirafter $repo/build-libcxx/include/c++/v1 -I $repo/cxx26/examples/macros/include ${NVIM_CHECK_EXTRA_FLAGS:-} -fsyntax-only $file"}]
JSON
NVIM_CHECK_REPO="$repo" NVIM_CHECK_FILE="$file" NVIM_CHECK_OUT="$out" \
NVIM_CHECK_CDB="$work" NVIM_CHECK_CLANGD="${NVIM_CHECK_CLANGD:-$repo/build-llvm/bin/clangd}" \
NVIM_CHECK_LOG="${NVIM_CHECK_LOG:-$work/clangd.log}" \
  timeout 180 nvim --headless -u "$here/init.lua" -c "luafile $here/tokens.lua" >/dev/null 2>&1
