-- Opens $NVIM_CHECK_FILE, waits for clangd's first diagnostics, and writes
-- the legend, every semantic token and every diagnostic to $NVIM_CHECK_OUT:
--   LEGEND <type>,<type>,...
--   TOKEN <line>:<col>:<len>:<type>[:<modifier>|...] <text>
--   DIAG <line>:<col> <message>
-- Lines and columns are 1-based, as in the clangd replay expectations.
local out = {}
local function p(s) out[#out + 1] = s end
local function finish()
  vim.fn.writefile(out, os.getenv("NVIM_CHECK_OUT"))
  vim.cmd("qa!")
end
vim.cmd("edit " .. vim.fn.fnameescape(os.getenv("NVIM_CHECK_FILE")))
local seen = false
vim.api.nvim_create_autocmd("DiagnosticChanged", { callback = function() seen = true end })
local tries = 0
local function dump()
  local c = vim.lsp.get_clients({ bufnr = 0, name = "clangd" })[1]
  if not c then p("ERROR no clangd client") return finish() end
  local legend = c.server_capabilities.semanticTokensProvider.legend
  p("LEGEND " .. table.concat(legend.tokenTypes, ","))
  local res = vim.lsp.buf_request_sync(0, "textDocument/semanticTokens/full",
    { textDocument = { uri = vim.uri_from_bufnr(0) } }, 60000)
  local r = res and res[c.id] and res[c.id].result
  if not r then p("ERROR no semantic tokens") return finish() end
  local d, line, col = r.data, 0, 0
  for i = 1, #d, 5 do
    if d[i] > 0 then line = line + d[i]; col = d[i + 1] else col = col + d[i + 1] end
    local mods = {}
    for b = 0, #legend.tokenModifiers - 1 do
      if bit.band(d[i + 4], bit.lshift(1, b)) ~= 0 then mods[#mods + 1] = legend.tokenModifiers[b + 1] end
    end
    local text = vim.api.nvim_buf_get_lines(0, line, line + 1, false)[1]:sub(col + 1, col + d[i + 2])
    local item = string.format("%d:%d:%d:%s", line + 1, col + 1, d[i + 2], legend.tokenTypes[d[i + 3] + 1])
    if #mods > 0 then item = item .. ":" .. table.concat(mods, "|") end
    p("TOKEN " .. item .. " " .. text)
  end
  for _, g in ipairs(vim.diagnostic.get(0)) do
    p(string.format("DIAG %d:%d %s", g.lnum + 1, g.col + 1, (g.message:gsub("\n", " "))))
  end
  finish()
end
local function wait()
  tries = tries + 1
  if seen or tries > 240 then
    if not seen then p("ERROR no diagnostics after 120 s") end
    vim.defer_fn(dump, 1000)
  else
    vim.defer_fn(wait, 500)
  end
end
wait()
