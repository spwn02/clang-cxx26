-- Neovim with the owner's completion and LSP plugins (blink.cmp,
-- nvim-lspconfig, installed by lazy.nvim), talking to this tree's clangd.
-- run.sh sets the environment.
local lazy = vim.fn.stdpath("data") .. "/lazy/"
vim.opt.rtp:prepend(lazy .. "blink.cmp")
vim.opt.rtp:prepend(lazy .. "nvim-lspconfig")
vim.o.swapfile = false
vim.o.shortmess = vim.o.shortmess .. "I"
require("blink.cmp").setup({})
vim.lsp.config("clangd", {
  cmd = { "sh", "-c", "exec \"$NVIM_CHECK_CLANGD\" --compile-commands-dir=\"$NVIM_CHECK_CDB\""
      .. " --log=verbose --background-index=false 2>\"$NVIM_CHECK_LOG\"" },
  capabilities = require("blink.cmp").get_lsp_capabilities(),
  filetypes = { "c", "cpp" },
  root_dir = function(_, cb) cb(os.getenv("NVIM_CHECK_REPO")) end,
})
vim.lsp.enable("clangd")
