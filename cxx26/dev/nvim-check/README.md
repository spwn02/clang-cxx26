# Neovim check

Opens a file in headless Neovim with the owner's editor stack (blink.cmp and
nvim-lspconfig, as installed by lazy.nvim under `~/.local/share/nvim/lazy`) and
this tree's `build-llvm/bin/clangd`, then writes what the editor receives:

```
cxx26/dev/nvim-check/run.sh FILE OUT
```

`OUT` holds one line per item:

```
LEGEND variable,variable,parameter,...      the server's semantic-token types
TOKEN 4:20:2:class:readonly|globalScope ul  line:column:length:type[:modifiers] text
DIAG 5:28 End tag </ol> does not match <ul>  line:column message
```

Lines and columns are 1-based, the same as the `semantic-tokens` lines of the
clangd replay expectations (`cxx26/dev/clangd-replay/scenarios/*/expect`), so
an expectation such as `4:20:2:class` is checked with
`grep '^TOKEN 4:20:2:class[ :]' OUT`.

The compile command is generated for `FILE`: the fork's `-std=c++29`, this
tree's libc++ headers, and `-I cxx26/examples/macros/include`.
`NVIM_CHECK_EXTRA_FLAGS` adds flags, `NVIM_CHECK_CLANGD` picks another clangd,
and `NVIM_CHECK_LOG` keeps clangd's verbose log (it is deleted otherwise).
Neovim waits for the first diagnostics (at most 120 s) before it asks for the
tokens.
