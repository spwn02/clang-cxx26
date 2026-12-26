local out = {}
local function log(s) table.insert(out, s) end
-- The last line is END, so a truncated or unwritten output is detectable (run-all.sh).
-- A failed write (e.g. no space left on device) must never leave nvim idling: report and quit.
local function finish()
  log("END")
  local ok, err = pcall(vim.fn.writefile, out, vim.env.REPLAY_OUT)
  if not ok then
    io.stderr:write("replay: cannot write " .. tostring(vim.env.REPLAY_OUT) .. ": " .. tostring(err) .. "\n")
    vim.cmd("cquit 3")
  end
  vim.cmd("qa!")
end
local function items(label)
  local ok, its = pcall(function() return require("blink.cmp").get_items() end)
  local names = {}
  if ok and its then for _, it in ipairs(its) do if it.source_id == "lsp" then table.insert(names, it.label) end end end
  log(label .. " [" .. #names .. " lsp items]: " .. table.concat(vim.list_slice(names, 1, 14), " | "))
end
local function hover_contents(result)
  local c = result and result.contents
  if type(c) == "string" then return c end
  if type(c) == "table" and c.kind and c.value then return c.value end
  if type(c) == "table" then
    local parts = {}
    for _, x in ipairs(c) do
      if type(x) == "string" then table.insert(parts, x)
      elseif type(x) == "table" then table.insert(parts, x.value or x.language or vim.inspect(x)) end
    end
    return table.concat(parts, " ")
  end
  return "NOTHING"
end
local steps = vim.env.REPLAY_STEPS and vim.json.decode(vim.env.REPLAY_STEPS) or {}
vim.cmd("edit " .. vim.env.REPLAY_FILE)
local attached = false
vim.api.nvim_create_autocmd("DiagnosticChanged", { once = true, callback = function() attached = true end })
local function run_step(i)
  local s = steps[i]
  if not s then return finish() end
  if s.line then
    if s.hover then
      -- Exercise the same normal-mode line/column movement used by an editor user.
      -- Neovim buffer columns are 0-based bytes; make_position_params below
      -- converts the cursor to the negotiated LSP encoding (UTF-16 here).
      local line = vim.api.nvim_buf_get_lines(0, s.line - 1, s.line, false)[1] or ""
      local prefix = string.sub(line, 1, s.col or 0)
      local screen_col = vim.fn.strdisplaywidth(prefix)
      vim.api.nvim_input(tostring(s.line) .. "G" .. tostring(screen_col + 1) .. "|")
    else
      vim.api.nvim_win_set_cursor(0, { s.line, s.col or 0 })
    end
  end
  if s.input then vim.api.nvim_input(s.input) end
  vim.defer_fn(function()
    if s.show then require("blink.cmp").show() end
    vim.defer_fn(function()
      if s.report then items(s.report) end
      if s.dump then
        -- {"dump": label}: the last lines of the buffer, to check what the typed keys produced
        local n = vim.api.nvim_buf_line_count(0)
        log(s.dump .. " [buffer, " .. n .. " lines]: " .. table.concat(vim.api.nvim_buf_get_lines(0, math.max(0, n - 4), n, false), " ⏎ "))
      end
      if s.diagnostics then
        -- {"diagnostics": label}: diagnostics as "severity:line:startCol-endCol:message"
        local ds, parts = vim.diagnostic.get(0), {}
        table.insert(parts, #ds .. " diagnostics")
        for _, d in ipairs(ds) do
          local start_col = (d.col or 0) + 1
          local end_col = (d.end_col or d.col or 0) + 1
          local message = d.message:gsub("%s+", " ")
          if s.relatedInformation then
            local LSP = d.user_data and d.user_data.lsp
            for _, Related in ipairs((LSP and LSP.relatedInformation) or {}) do
              message = message .. " [related: " ..
                        (Related.message or ""):gsub("%s+", " ") .. "]"
            end
          end
          table.insert(parts, d.severity .. ":" .. (d.lnum + 1) .. ":" .. start_col .. "-" .. end_col .. ":" .. message)
        end
        log(s.diagnostics .. " [diagnostics]: " .. table.concat(parts, " | "))
      end
      if s.hover then
        local old_request_all = vim.lsp.buf_request_all
        local captured = false
        vim.lsp.buf_request_all = function(bufnr, method, params, handler)
          if method ~= "textDocument/hover" then
            return old_request_all(bufnr, method, params, handler)
          end
          return old_request_all(bufnr, method, params, function(results, ctx, config)
            captured = true
            local parts = {}
            for _, response in pairs(results or {}) do
              if response.err then table.insert(parts, "ERROR " .. vim.inspect(response.err))
              elseif response.result then table.insert(parts, hover_contents(response.result)) end
            end
            local value = #parts > 0 and table.concat(parts, " | ") or "NOTHING"
            log((s.label or s.hover) .. " [hover]: " .. value:gsub("%s+", " "))
            vim.lsp.buf_request_all = old_request_all
            return handler(results, ctx, config)
          end)
        end
        vim.lsp.buf.hover()
        local function wait_hover(tries)
          if captured then return run_step(i + 1) end
          if tries >= 100 then
            vim.lsp.buf_request_all = old_request_all
            log((s.label or s.hover) .. " [hover]: NOTHING (timeout)")
            return run_step(i + 1)
          end
          vim.defer_fn(function() wait_hover(tries + 1) end, 50)
        end
        return vim.defer_fn(function() wait_hover(0) end, 50)
      end
      if s.request then
        -- {"request": "textDocument/hover|references|documentHighlight", "report": label}: the answer of the server
        local pos = vim.lsp.util.make_position_params(0, "utf-16")
        local params = { textDocument = pos.textDocument, position = pos.position, context = { includeDeclaration = true, triggerKind = 1 } }
        if s.request == "textDocument/rename" then params.newName = s.newName or "renamed" end
        if s.request == "textDocument/codeAction" then
          -- {"request": "textDocument/codeAction"}: the quick fixes for the diagnostics on the cursor line,
          -- printed as "title -> line:col-line:col=>newText" for every edit
          local lnum = pos.position.line
          local lsp_diags = {}
          for _, d in ipairs(vim.diagnostic.get(0, { lnum = lnum })) do
            local ld = d.user_data and d.user_data.lsp
            if ld then table.insert(lsp_diags, ld) end
          end
          params = { textDocument = pos.textDocument, range = { start = pos.position, ["end"] = pos.position },
                     context = { diagnostics = lsp_diags } }
          local res = vim.lsp.buf_request_sync(0, s.request, params, 5000) or {}
          local parts = {}
          for _, r in pairs(res) do
            if r.err then table.insert(parts, "error: " .. ((r.err.message or ""):gsub("%s+", " "))) end
            for _, a in ipairs(r.result or {}) do
              local edits = {}
              local chg = (a.edit and a.edit.changes) or {}
              for _, dc in ipairs((a.edit and a.edit.documentChanges) or {}) do chg[dc.textDocument.uri] = dc.edits end
              for _, es in pairs(chg) do
                for _, e in ipairs(es) do
                  table.insert(edits, (e.range.start.line + 1) .. ":" .. (e.range.start.character + 1) .. "-" ..
                    (e.range["end"].line + 1) .. ":" .. (e.range["end"].character + 1) .. "=>" .. e.newText)
                end
              end
              table.insert(parts, a.title .. " -> " .. table.concat(edits, ";"))
            end
          end
          log((s.label or s.request) .. " [lsp request]: " .. (#parts > 0 and table.concat(parts, " | ") or "NOTHING"))
          return run_step(i + 1)
        end
        local res = vim.lsp.buf_request_sync(0, s.request, params, 5000) or {}
        if s.request == "textDocument/completion" then
          -- {"match": "<label>"}: print the item with that label and the text its additionalTextEdits insert
          local parts = {}
          for _, r in pairs(res) do
            local list = r.result and (r.result.items or r.result) or {}
            for _, it in ipairs(list) do
              if it.label and it.label:find(s.match, 1, true) then
                local edits = {}
                for _, e in ipairs(it.additionalTextEdits or {}) do table.insert(edits, (e.newText:gsub("%s+", " "))) end
                local documentation = it.documentation or ""
                if type(documentation) == "table" then documentation = documentation.value or "" end
                documentation = tostring(documentation):gsub("%s+", " ")
                local detail = it.labelDetails and it.labelDetails.detail or ""
                table.insert(parts, it.label:gsub("^%s+", "") .. " edits=" .. table.concat(edits, ";") ..
                  " insertText=" .. tostring(it.insertText or "") ..
                  " kind=" .. tostring(it.kind or "") ..
                  " detail=" .. tostring(detail) ..
                  " documentation=" .. documentation ..
                  (it.insertTextFormat == 2 and " insertTextFormat=2" or ""))
              end
            end
          end
          local n = 0; for _, r in pairs(res) do if r.err then log("err: " .. vim.inspect(r.err)) end end
          for _, r in pairs(res) do n = n + #(r.result and (r.result.items or r.result) or {}) end
          log((s.label or s.request) .. " [lsp request, " .. n .. " items]: " .. table.concat(parts, " | "))
          return run_step(i + 1)
        end
        local parts = {}
        for _, r in pairs(res) do
          if r.err then
            table.insert(parts, "error: " .. ((r.err.message or ""):gsub("%s+", " ")))
          end
          local v = r.result
          if s.request == "textDocument/rename" and type(v) == "table" then
            -- the edits as line:col of each replaced range
            local chg = v.changes or {}
            for _, dc in ipairs(v.documentChanges or {}) do chg[dc.textDocument.uri] = dc.edits end
            for _, edits in pairs(chg) do
              table.insert(parts, #edits .. " edits")
              for _, e in ipairs(edits) do table.insert(parts, e.range.start.line + 1 .. ":" .. e.range.start.character + 1) end
            end
          elseif s.request == "textDocument/semanticTokens/full" then
            -- the tokens as line:col:len (delta encoding decoded)
            local d, line, col = (v and v.data) or {}, 0, 0
            local legend
            if s.legend then
              for _, client in ipairs(vim.lsp.get_clients({ bufnr = 0 })) do
                local provider = client.server_capabilities.semanticTokensProvider
                if provider and provider.legend then legend = provider.legend; break end
              end
            end
            table.insert(parts, #d / 5 .. " tokens")
            for k = 1, #d, 5 do
              if d[k] > 0 then line = line + d[k]; col = d[k + 1] else col = col + d[k + 1] end
              local token = line + 1 .. ":" .. col + 1 .. ":" .. d[k + 2]
              if legend then
                local token_type = legend.tokenTypes[(d[k + 3] or 0) + 1] or "unknown"
                local modifiers, bits = {}, d[k + 4] or 0
                for i, name in ipairs(legend.tokenModifiers) do
                  if math.floor(bits / (2 ^ (i - 1))) % 2 == 1 then
                    table.insert(modifiers, name)
                  end
                end
                token = token .. ":" .. token_type .. ":" .. table.concat(modifiers, ",")
              end
              table.insert(parts, token)
            end
          elseif s.request == "textDocument/foldingRange" and type(v) == "table" then
            table.insert(parts, #v .. " ranges")
            for _, x in ipairs(v) do table.insert(parts, x.startLine + 1 .. "-" .. x.endLine + 1) end
          elseif type(v) == "table" and v.contents then
            local c = v.contents
            local txt = (type(c) == "table" and (c.value or vim.inspect(c)) or tostring(c)):gsub("%s+", " ")
            table.insert(parts, txt)
          elseif type(v) == "table" then
            table.insert(parts, #v .. " results")
            for _, x in ipairs(v) do
              local rg = x.range or (x.location and x.location.range)
              if rg then table.insert(parts, rg.start.line + 1 .. ":" .. rg.start.character + 1) end
            end
          end
        end
        log((s.label or s.request) .. " [lsp request]: " .. table.concat(parts, " | "))
      end
      run_step(i + 1)
    end, s.wait or 1500)
  end, s.pre or 300)
end
local tries = 0
local function wait_attach()
  tries = tries + 1
  if attached or tries > 60 then log("attached=" .. tostring(attached) .. " clients=" .. #vim.lsp.get_clients()); return run_step(1) end
  vim.defer_fn(wait_attach, 500)
end
vim.defer_fn(wait_attach, 500)
