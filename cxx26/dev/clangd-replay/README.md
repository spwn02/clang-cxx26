# clangd replay in the real editor stack

`replay.sh` drives Neovim headless with nvim-lspconfig and blink.cmp against a given
`clangd` binary. It reports completion items blink receives from the LSP source and
can invoke Neovim's hover handler and report the returned contents. Use it for every
feature that adds completions (see the clangd completion contracts in the C++29
program plan, issue #362).

Example (do expressions, C++29):

    cxx26/dev/clangd-replay/replay.sh build-llvm/bin/clangd t.cpp \
      '[{"input":"ggjjOint z = do ","show":true,"report":"after-do","wait":3000}]' \
      -std=c++29

Traps: key input is only processed once the main loop runs, so steps are chained with
timers; type `<lt>` for `<`; wait for the first DiagnosticChanged (done by the script)
before typing, or the preamble does not exist yet; type the opening brace in a separate
step from the prefix that is completed afterwards. Set `CLANGD_DEV=1` in the owner's
own config to try the tree's clangd in the daily editor.

## Scenarios

`run-all.sh [clangd]` runs every `scenarios/<name>/` (`t.cpp`, `flags`, `steps.json`,
`expect`) and checks that, at the step with a given `report` label, an item is (`must`)
or is not (`never`) among the LSP items blink received. In every step (request,
hover, input), `line` is 1-based and `col` is a 0-based byte offset, as in Neovim
(`nvim_win_set_cursor`): `"col": 5` puts the cursor before the line's sixth byte.
Printed results (semantic tokens, diagnostics, edit ranges, locations) use 1-based
`line:col`. Hover steps use `{"hover":true,"line":N,"col":N,"label":"name"}`, and the
captured response is checked with `must-contain`/`never-contain`. The step moves with
normal-mode `G` and `|`, calls `vim.lsp.buf.hover()`, and captures its response
callback. Every C++29
feature that adds completions ships one scenario directory (do expressions:
`scenarios/do-expr`); the close-out gate runs the script against `build-llvm/bin/clangd`
(done-checklist item 10, issue #359).

## Work directory, END line, failures

Each run gets a private work directory under `$REPLAY_TMPDIR` (default: `$TMPDIR`, else
`~/.cache/clangd-replay`; never a hard-coded `/tmp`, and not inside the repository, whose
`.clang-tidy` would add tidy diagnostics to every scenario). `replay.sh` also exports it as
`TMPDIR`, and clangd runs with `--pch-storage=memory`, so no `preamble-*.pch` is left behind
when clangd is killed. If that filesystem has under 200 MB free, the run fails at once with
`FAIL replay: <dir> has under 200 MB free ...`.

The output of every run ends with an `END` line. `run-all.sh` treats a missing `END` as one
line per scenario, `FAIL <name>: output truncated or not written (no END line)`, instead of a
"no step reported" line per expectation. Typical causes: the disk filled up (nvim's stderr then
shows `E80`/`cannot write`, and `replay.sh` prints its tail), or the 180 s timeout hit, which
is reported as `FAIL <name>: replay timed out after 180 s (exit 124)` followed by nvim's
stderr tail. A non-zero nvim exit is reported the same way.
