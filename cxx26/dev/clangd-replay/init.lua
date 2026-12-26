-- Headless Neovim init for replaying clangd behaviour through the real editor
-- stack (nvim-lspconfig + blink.cmp). Configured by environment variables:
--   REPLAY_CLANGD   clangd binary to test (required)
--   REPLAY_LAZY     directory holding the lazy.nvim plugins (default ~/.local/share/nvim/lazy)
--   REPLAY_SNIPPETS "0" announces a client without snippet support
vim.opt.rtp:prepend(vim.fn.expand((vim.env.REPLAY_LAZY or "~/.local/share/nvim/lazy") .. "/nvim-lspconfig"))
vim.opt.rtp:prepend(vim.fn.expand((vim.env.REPLAY_LAZY or "~/.local/share/nvim/lazy") .. "/blink.cmp"))
vim.opt.swapfile = false
require("blink.cmp").setup({
  fuzzy = { implementation = "prefer_rust_with_warning" },
  completion = { menu = { auto_show = true } },
})
local clangd_cmd = {
  vim.env.REPLAY_CLANGD, "--background-index=false", "--completion-style=detailed",
  "--header-insertion=" .. (vim.env.REPLAY_HEADER_INSERTION or "never"), "--log=error",
  "--pch-storage=memory", -- keeps preamble-*.pch files out of /tmp when clangd is killed
}
if vim.env.REPLAY_LIMIT_RESULTS then
  table.insert(clangd_cmd, "--limit-results=" .. vim.env.REPLAY_LIMIT_RESULTS)
end
local capabilities = require("blink.cmp").get_lsp_capabilities()
if vim.env.REPLAY_SNIPPETS == "0" then
  capabilities.textDocument.completion.completionItem.snippetSupport = false
end
vim.lsp.config("clangd", {
  cmd = clangd_cmd,
  root_markers = { "compile_commands.json" },
  filetypes = { "cpp" },
  capabilities = capabilities,
})
vim.lsp.enable("clangd")
