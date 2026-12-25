-- Notes & To-Do – short notes and checklists on the reTerminal Sticky.
-- Stored on the device; when an SD card is inserted, everything is also saved as text files in /notes.
-- atomlabor.de

local C
local zones = {}
local tab = "notes"          -- notes | todo
local view = "list"          -- list | note | edit
local page = 1
local todo_page = 1
local cur = nil              -- open note (index in notes)
local notes = {}             -- { {id, t, d, f, text}, ... } newest first
local todos = {}             -- { {id, text, done}, ... }
local confirm_delete = false
local edit_text = ""
local edit_idx = nil         -- nil = new entry, number = existing entry
local edit_kind = "note"     -- note | todo
local pin = ""               -- "" | "todo" | note id: pinned to the clock page
local voice_poll = nil
local voice_msg = ""
local voice_save_wav = false
local voice_provider = "openai"
local voice_last_sec = -1
local voice_has_sd = false

local function zone(x, y, w, h, fn) zones[#zones + 1] = { x = x, y = y, w = w, h = h, fn = fn } end

local function hid_connected()
  if not C then return false end
  if type(C.pref_get) == "function" then
    local ok, v = pcall(function() return C:pref_get("ble_hid") end)
    if ok and v == "1" then return true end
  end
  if type(C.prefs) == "table" and type(C.prefs.get) == "function" then
    local ok, v = pcall(function() return C.prefs:get("ble_hid") end)
    if ok and v == "1" then return true end
  end
  if type(C.ble) == "table" and type(C.ble.connected) == "function" then
    local ok, res = pcall(function() return C.ble:connected() end)
    if ok and res then return true end
  end
  return false
end

-- ---------- Pin to clock
local function update_pin()
  if not C.clock_pin then return end
  local txt, kind = "", ""
  if pin == "todo" then
    local t, open_count = { "To-Do" }, 0
    for _, item in ipairs(todos) do
      if not item.done then open_count = open_count + 1; t[#t + 1] = "• " .. tostring(item.text or "") end
    end
    if open_count == 0 then t[#t + 1] = "All done" end
    txt, kind = table.concat(t, "\n"), "todo"
  elseif pin ~= "" then
    for _, n in ipairs(notes) do
      if n.id == pin then txt, kind = tostring(n.text or ""), "note"; break end
    end
    if txt == "" then pin = "" end   -- pinned note was deleted
  end
  C.clock_pin:set(txt, kind)
  C.storage:write("pin", pin)
end

local function toggle_pin(what)
  pin = (pin == what) and "" or what
  update_pin()
end

-- Import to-dos from /notes/todos.txt if the file was modified elsewhere (e.g. in the browser)
local function load_todos_from_sd()
  if not C.sd or not C.sd:available() then return end
  local s = C.sd:read("/notes/todos.txt")
  if type(s) ~= "string" then return end
  if s == (C.storage:read("todos_sd") or "") then return end
  local prev_ids = {}
  for _, item in ipairs(todos) do prev_ids[item.text] = item.id end
  local new_list = {}
  for line in (s .. "\n"):gmatch("([^\n]*)\n") do
    line = line:gsub("\r", "")
    local x, rest = line:match("^%s*%[([ xX])%]%s*(.*)$")
    local text = (rest or line):gsub("^%s+", ""):gsub("%s+$", "")
    if text ~= "" then
      new_list[#new_list + 1] = { id = prev_ids[text] or string.format("%08x", math.random(0, 0x7fffffff)), text = text,
                                  done = (x == "x" or x == "X") }
    end
  end
  todos = new_list
  C.storage:write("todos", C.json.encode(todos))
  C.storage:write("todos_sd", s)
end

local function load_data()
  local s = C.storage:read("notes")
  local ok, t = pcall(C.json.decode, s or "[]")
  notes = (ok and type(t) == "table") and t or {}

  local ts = C.storage:read("todos")
  local tok, tt = pcall(C.json.decode, ts or "[]")
  todos = (tok and type(tt) == "table") and tt or {}
  pin = C.storage:read("pin") or ""
  load_todos_from_sd()
  update_pin()
end

local function save_notes()
  C.storage:write("notes", C.json.encode(notes))
  update_pin()
end

local function save_todos_to_sd()
  if not C.sd or not C.sd:available() then return end
  C.sd:mkdir("/notes")
  local out = {}
  for _, item in ipairs(todos) do
    out[#out + 1] = (item.done and "[x] " or "[ ] ") .. tostring(item.text or "")
  end
  local s = table.concat(out, "\n")
  C.sd:write("/notes/todos.txt", s)
  C.storage:write("todos_sd", s)
end

local function save_todos()
  C.storage:write("todos", C.json.encode(todos))
  save_todos_to_sd()
  update_pin()
end

local function time_text(n) return n.d or "" end

local function save_note_to_sd(n)
  if not C.sd or not C.sd:available() then return end
  C.sd:mkdir("/notes")
  local name = string.format("/notes/%s_%s.txt", n.f or "note", n.id)
  C.sd:write(name, n.text)
end

-- Set timestamp: t (seconds), d (display), f (for filename)
local function stamp_note(n)
  local d = C.clock:now()
  n.t = d.epoch
  n.d = string.format("%04d-%02d-%02d · %02d:%02d", d.year, d.month, d.day, d.hour, d.min)
  n.f = string.format("%04d-%02d-%02d_%02d%02d%02d", d.year, d.month, d.day, d.hour, d.min, d.sec)
end

local function save_editor()
  local text = edit_text or ""
  if edit_kind == "todo" then
    local clean = text:gsub("[\r\n]+", " "):gsub("^%s+", ""):gsub("%s+$", "")
    if clean ~= "" then
      table.insert(todos, 1, { id = string.format("%08x", math.random(0, 0x7fffffff)), text = clean, done = false })
      save_todos()
      todo_page = 1
    end
    tab = "todo"
    view = "list"
  elseif edit_idx and notes[edit_idx] then
    local n = notes[edit_idx]
    n.text = text
    stamp_note(n)
    table.remove(notes, edit_idx)
    table.insert(notes, 1, n)
    cur = 1
    save_notes()
    save_note_to_sd(n)
    view = "note"
  else
    if text:match("%S") then
      local n = { id = string.format("%08x", math.random(0, 0x7fffffff)), text = text }
      stamp_note(n)
      table.insert(notes, 1, n)
      save_notes()
      save_note_to_sd(n)
      page = 1
    end
    view = "list"
  end
  edit_text = ""
  edit_idx = nil
  edit_kind = "note"
end

local function new_note(start)
  if hid_connected() then
    edit_kind = "note"
    edit_idx = nil
    edit_text = start or ""
    view = "edit"
    if C then C:invalidate() end
    return
  end
  C.input:text({ title = "New Note", text = start, multiline = true, max_bytes = 4000, ok_label = "Save" },
    function(ctx, text)
      if text and text:match("%S") then
        local n = { id = string.format("%08x", math.random(0, 0x7fffffff)), text = text }
        stamp_note(n)
        table.insert(notes, 1, n)
        save_notes()
        save_note_to_sd(n)
        page = 1
      end
      ctx:invalidate()
    end)
end

local function new_todo(start)
  if hid_connected() then
    edit_kind = "todo"
    edit_idx = nil
    edit_text = start or ""
    view = "edit"
    if C then C:invalidate() end
    return
  end
  C.input:text({ title = "New To-Do Item", text = start, multiline = false, max_bytes = 300, ok_label = "Save" },
    function(ctx, text)
      if text and text:match("%S") then
        local clean = text:gsub("[\r\n]+", " "):gsub("^%s+", ""):gsub("%s+$", "")
        table.insert(todos, 1, { id = string.format("%08x", math.random(0, 0x7fffffff)), text = clean, done = false })
        save_todos()
        todo_page = 1
      end
      ctx:invalidate()
    end)
end

local function edit_note(i)
  local n = notes[i]
  if not n then return end
  if hid_connected() then
    edit_kind = "note"
    edit_idx = i
    edit_text = n.text or ""
    view = "edit"
    if C then C:invalidate() end
    return
  end
  C.input:text({ title = "Edit Note", text = n.text, multiline = true, max_bytes = 4000, ok_label = "Save" },
    function(ctx, text)
      if text then
        n.text = text
        stamp_note(n)
        table.remove(notes, i)
        table.insert(notes, 1, n)
        cur = 1
        save_notes()
        save_note_to_sd(n)
      end
      ctx:invalidate()
    end)
end

local function button(g, x, y, w, h, text, fn, dark)
  g:rect(x, y, w, h, { radius = 12, line_width = 2, fill = dark and true or nil })
  g:text(x, y, w, h, text, { font = C.fonts:size(20, { bold = true }), align = "center", valign = "middle", color = dark and 0 or 15 })
  zone(x, y, w, h, fn)
end

local function first_line(t)
  local z = t:match("^%s*([^\n]+)") or ""
  return z
end

local function draw_top_tabs(g, W, m)
  local bw_add = W > 500 and 128 or 96
  local bw_voice = W > 500 and 112 or 82
  local tab_area = W - 2 * m - bw_add - bw_voice - 16
  local tw = (tab_area - 8) // 2
  button(g, m, m, tw, 48, "Notes", function() tab = "notes"; view = "list" end, tab == "notes")
  button(g, m + tw + 8, m, tw, 48, string.format("To-Do (%d)", #todos), function() tab = "todo"; view = "list" end, tab == "todo")
  local vx = m + 2 * tw + 16
  button(g, vx, m, bw_voice, 48, "Voice", function()
    voice_provider = (C.prefs and C.prefs:get("ai_provider")) or "openai"
    if voice_provider ~= "openai" and voice_provider ~= "gemini" and voice_provider ~= "claude" then voice_provider = "openai" end
    voice_save_wav = (C.storage:read("voice_save_wav") == "1")
    voice_has_sd = (C.sd and C.sd:available()) and true or false
    voice_msg = ""
    view = "voice"
  end, false)
  if tab == "todo" then
    button(g, W - m - bw_add, m, bw_add, 48, "+ Item", function() new_todo("") end, true)
  else
    button(g, W - m - bw_add, m, bw_add, 48, "+ Note", function() new_note("") end, true)
  end
end

local function draw_list(g, W, H)
  local m = 12
  draw_top_tabs(g, W, m)
  local top = m + 62
  if #notes == 0 then
    local hint = hid_connected()
      and "No notes yet. Type on the Bluetooth keyboard or tap \"+ Note\" above (without the on-screen keyboard)."
      or  "No notes yet. Tap \"+ Note\" above to use the English QWERTY on-screen keyboard."
    g:text(m, top + 24, W - 2 * m, 130, hint, { font = C.fonts:size(20), wrap = true })
    return
  end
  local rh = 90
  local footer_h = 48
  local per_page = math.max(1, (H - top - footer_h) // (rh + 8))
  local pages = math.max(1, (#notes + per_page - 1) // per_page)
  if page > pages then page = pages end
  local tf = C.fonts:size(22, { bold = true })
  local sf = C.fonts:size(17)
  for k = 1, per_page do
    local i = (page - 1) * per_page + k
    local n = notes[i]
    if not n then break end
    local y = top + (k - 1) * (rh + 8)
    g:rect(m, y, W - 2 * m, rh, { radius = 12, line_width = 2 })
    g:text(m + 16, y + 10, W - 2 * m - 32, 30, first_line(n.text), { font = tf })
    local rest = n.text:gsub("^%s*[^\n]*\n?", ""):gsub("\n", " ")
    if rest ~= "" then g:text(m + 16, y + 40, W - 2 * m - 32, 24, rest, { font = sf }) end
    g:text(m + 16, y + rh - 24, time_text(n) .. (pin == n.id and "  ·  pinned to clock" or ""), { font = C.fonts:size(15, pin == n.id and { bold = true } or nil) })
    zone(m, y, W - 2 * m, rh, function() cur = i; view = "note"; confirm_delete = false end)
  end
  if pages > 1 then
    local y = H - footer_h + 2
    g:text(m, y, W - 2 * m, 40, string.format("Page %d of %d · swipe to turn", page, pages),
      { font = C.fonts:size(17), align = "center", valign = "middle" })
  end
end

local function draw_todos(g, W, H)
  local m = 12
  draw_top_tabs(g, W, m)
  local top = m + 62
  local has_done = false
  for _, item in ipairs(todos) do
    if item.done then has_done = true; break end
  end

  if #todos == 0 then
    local hint = hid_connected()
      and "No to-dos yet. Type on the Bluetooth keyboard or tap \"+ Item\" above."
      or  "No to-dos yet. Tap \"+ Item\" above for your first item."
    g:text(m, top + 24, W - 2 * m, 120, hint, { font = C.fonts:size(20), wrap = true })
    return
  end

  local footer_h = 62
  local rh = 58
  local per_page = math.max(1, (H - top - footer_h) // (rh + 8))
  local pages = math.max(1, (#todos + per_page - 1) // per_page)
  if todo_page > pages then todo_page = pages end
  local tf = C.fonts:size(20, { bold = true })
  local tf_done = C.fonts:size(19)

  for k = 1, per_page do
    local i = (todo_page - 1) * per_page + k
    local item = todos[i]
    if not item then break end
    local y = top + (k - 1) * (rh + 8)
    g:rect(m, y, W - 2 * m, rh, { radius = 12, line_width = 2 })
    -- Checkbox on left [ ] or [X]
    local cbx, cby, cbs = m + 14, y + (rh - 30) // 2, 30
    if item.done then
      g:rect(cbx, cby, cbs, cbs, { radius = 6, fill = true })
      g:line(cbx + 7, cby + 15, cbx + 13, cby + 22, { color = 0, line_width = 3 })
      g:line(cbx + 13, cby + 22, cbx + 23, cby + 8, { color = 0, line_width = 3 })
    else
      g:rect(cbx, cby, cbs, cbs, { radius = 6, line_width = 2 })
    end
    local tx = cbx + cbs + 14
    local tw = W - m - tx - 14
    g:text(tx, y, tw, rh, tostring(item.text or ""), { font = item.done and tf_done or tf, valign = "middle" })
    if item.done then
      local mid_y = y + rh // 2
      g:line(tx, mid_y, tx + math.min(tw, tf_done:measure(tostring(item.text or ""))), mid_y, { line_width = 2 })
    end
    zone(m, y, W - 2 * m, rh, function()
      item.done = not item.done
      save_todos()
    end)
  end

  local hw = (W - 2 * m - 10) // 2
  button(g, m, H - 54, hw, 46, pin == "todo" and "Unpin from clock" or "Pin to clock", function() toggle_pin("todo") end, pin == "todo")
  if has_done then
    button(g, m + hw + 10, H - 54, W - 2 * m - hw - 10, 46, "Remove completed", function()
      local kept = {}
      for _, itm in ipairs(todos) do
        if not itm.done then kept[#kept + 1] = itm end
      end
      todos = kept
      save_todos()
    end, false)
  elseif pages > 1 then
    g:text(m + hw + 10, H - 54, W - 2 * m - hw - 10, 46, string.format("Page %d/%d", todo_page, pages),
      { font = C.fonts:size(17), align = "center", valign = "middle" })
  end
end

local function draw_note(g, W, H)
  local n = notes[cur]
  if not n then view = "list"; return draw_list(g, W, H) end
  local m = 12
  button(g, m, m, 130, 48, "‹ List", function() view = "list" end)
  g:text(m + 146, m, W - 2 * m - 146, 48, time_text(n), { font = C.fonts:size(19), valign = "middle" })
  local footer_h = 70
  g:text(m + 4, m + 64, W - 2 * m - 8, H - m - 64 - footer_h, n.text, { font = C.fonts:size(26), wrap = true })
  local y = H - footer_h + 10
  local bw = (W - 2 * m - 10) // 2
  if confirm_delete then
    button(g, m, y, bw, 52, "Confirm delete", function()
      table.remove(notes, cur); save_notes(); view = "list"; confirm_delete = false
    end, true)
    button(g, m + bw + 10, y, bw, 52, "Keep", function() confirm_delete = false end)
  else
    local b3 = (W - 2 * m - 20) // 3
    button(g, m, y, b3, 52, "Edit", function() edit_note(cur) end, true)
    button(g, m + b3 + 10, y, b3, 52, pin == n.id and "Unpin from clock" or "Pin to clock", function() toggle_pin(n.id) end, pin == n.id)
    button(g, m + 2 * (b3 + 10), y, b3, 52, "Delete", function() confirm_delete = true end)
  end
end

-- Direct editor without on-screen keyboard when a BLE HID keyboard is active (only Save & Cancel buttons)
local function draw_hid_edit(g, W, H)
  local m = 12
  local title = (edit_kind == "todo") and "New To-Do Item (BT Keyboard)"
    or (edit_idx and "Edit Note (BT Keyboard)" or "New Note (BT Keyboard)")
  g:text(m, m + 8, W - 2 * m, 36, title, { font = C.fonts:size(22, { bold = true }) })
  local footer_h = 70
  local box_y = m + 50
  local box_h = math.max(120, H - box_y - footer_h - 8)
  g:rect(m, box_y, W - 2 * m, box_h, { radius = 12, line_width = 2 })
  local shown = edit_text .. "▌"
  g:text(m + 14, box_y + 12, W - 2 * m - 28, box_h - 24, shown, { font = C.fonts:size(24), wrap = true })

  local y = H - footer_h + 10
  local bw = (W - 2 * m - 10) // 2
  button(g, m, y, bw, 52, "Save", save_editor, true)
  button(g, m + bw + 10, y, bw, 52, "Cancel", function()
    local was_edit = (edit_kind == "note" and edit_idx ~= nil)
    edit_text = ""
    edit_idx = nil
    edit_kind = "note"
    view = was_edit and "note" or "list"
  end, false)
end

-- ---------- Voice Notes & AI Transcription/Summary
local function prov_label(p)
  if p == "gemini" then return "Gemini"
  elseif p == "claude" then return "Claude"
  else return "OpenAI" end
end

local function has_key(which)
  if not C or not C.prefs then return false end
  local v = C.prefs:get("ai_" .. which .. "_key") or ""
  return v ~= ""
end

local function stop_voice_poll()
  if voice_poll and C then
    C:cancel(voice_poll)
    voice_poll = nil
  end
end

local function save_voice_result(st)
  local title = (st.title and st.title ~= "") and st.title or "Voice Note"
  local summary_parts = { title }
  if st.summary and st.summary ~= "" then
    summary_parts[#summary_parts + 1] = "\nSummary:\n" .. st.summary
  end
  if st.actions and st.actions ~= "" and st.actions:lower() ~= "- none" and st.actions:lower() ~= "none" then
    summary_parts[#summary_parts + 1] = "\nAction Items:\n" .. st.actions
  end
  local used = st.provider and st.provider ~= "" and st.provider or voice_provider
  local full_parts = {}
  for _, p in ipairs(summary_parts) do full_parts[#full_parts + 1] = p end
  if st.transcript and st.transcript ~= "" then
    full_parts[#full_parts + 1] = "\nTranscript:\n" .. st.transcript
  end
  full_parts[#full_parts + 1] = "\n[Voice AI: " .. used .. "]"
  local full_text = table.concat(full_parts, "\n")

  local n = { id = string.format("%08x", math.random(0, 0x7fffffff)), text = full_text }
  stamp_note(n)
  local sd_ok = (C.sd and C.sd:available()) and true or false
  if sd_ok then
    -- Always save complete transcript to SD card first
    save_note_to_sd(n)
  end
  if #full_text > 3500 then
    -- Keep NVS copy compact so long 30-min transcripts never overflow ESP32 NVS
    local sd_name = string.format("/notes/%s_%s.txt", n.f or "note", n.id)
    if sd_ok then
      summary_parts[#summary_parts + 1] = "\n[Full transcript saved on SD: " .. sd_name .. "]"
    else
      summary_parts[#summary_parts + 1] = "\nTranscript (truncated for device storage):\n" ..
        tostring(st.transcript or ""):sub(1, 2200) .. "…"
    end
    summary_parts[#summary_parts + 1] = "\n[Voice AI: " .. used .. "]"
    n.text = table.concat(summary_parts, "\n")
  end
  table.insert(notes, 1, n)
  save_notes()
  if voice_save_wav and sd_ok and C.audio then
    C.sd:mkdir("/notes")
    local wp = string.format("/notes/voice_%s.wav", n.f or n.id)
    C.audio:save(wp)
  end
  if C.audio then C.audio:clear() end
  cur = 1
  tab = "notes"
  view = "note"
  voice_msg = ""
  if C.dialog and C.dialog.toast then C.dialog:toast("Voice note saved") end
end

local function schedule_voice_poll()
  stop_voice_poll()
  if not C or not C.audio then return end
  voice_poll = C:after(1000, function(ctx)
    voice_poll = nil
    local st = C.audio:status() or {}
    if st.state == "done" then
      save_voice_result(st)
      ctx:invalidate()
      return
    elseif st.state == "error" then
      voice_msg = tostring(st.error or "Transcription failed")
      ctx:invalidate()
      return
    elseif st.state == "recording" then
      local sec = (st.ms or 0) // 1000
      -- Throttle e-paper refreshes during long recordings (every 1s for first 3s, then every 5s)
      if sec ~= voice_last_sec and (sec <= 3 or (sec % 5) == 0) then
        voice_last_sec = sec
        ctx:invalidate()
      end
      schedule_voice_poll()
      return
    elseif st.state == "uploading" or st.state == "summarizing" then
      if st.progress and st.progress ~= "" then
        voice_msg = st.progress
      else
        voice_msg = (st.state == "uploading") and ("Uploading audio to " .. prov_label(voice_provider) .. "…")
                                               or ("Summarizing with " .. prov_label(voice_provider) .. "…")
      end
      ctx:invalidate()
      schedule_voice_poll()
      return
    end
    ctx:invalidate()
  end)
end

local function start_voice_rec()
  if not C.audio then voice_msg = "Audio not available on this build."; return end
  voice_msg = ""
  voice_last_sec = -1
  voice_has_sd = (C.sd and C.sd:available()) and true or false
  local ok, err = C.audio:start(voice_has_sd and 1800 or 120)
  if not ok then
    voice_msg = "Mic error: " .. tostring(err)
    return
  end
  schedule_voice_poll()
end

local function stop_and_transcribe()
  if not C.audio then return end
  stop_voice_poll()
  local bytes = C.audio:stop() or 0
  if bytes <= 44 then
    voice_msg = "Recording too short. Try speaking closer to the mic."
    return
  end
  local ok, err = C.audio:transcribe(voice_provider)
  if not ok then
    voice_msg = "Error: " .. tostring(err)
    return
  end
  voice_msg = "Uploading audio to " .. prov_label(voice_provider) .. "…"
  schedule_voice_poll()
end

local function edit_api_key(which, label, hint)
  C.input:text({ title = label .. " API Key", secret = true, max_bytes = 256, no_caps = true, hint = hint, ok_label = "Save" },
    function(ctx, val)
      if val and val:match("%S") then
        C.prefs:set("ai_" .. which .. "_key", val:gsub("^%s+", ""):gsub("%s+$", ""))
        voice_msg = label .. " key saved."
      end
      ctx:invalidate()
    end)
end

local function fmt_size(bytes)
  if bytes >= 1024 * 1024 then
    return string.format("%.1f MB", bytes / (1024 * 1024))
  end
  return string.format("%.1f KB", bytes / 1024)
end

local function draw_voice(g, W, H)
  local m = 12
  local default_max = voice_has_sd and 1800000 or 120000
  local st = (C.audio and C.audio:status()) or { state = "idle", ms = 0, max_ms = default_max, level = 0, bytes = 0, sd_mode = voice_has_sd }
  local busy = (st.state == "uploading" or st.state == "summarizing")
  local rec = (st.state == "recording")
  if rec or (st.bytes or 0) > 44 then
    voice_has_sd = st.sd_mode and true or false
  end
  button(g, m, m, 110, 48, "‹ List", function()
    if C.audio and (rec or not busy) then C.audio:clear() end
    stop_voice_poll()
    view = "list"
  end)
  g:text(m + 122, m, W - 2 * m - 244, 48, "Voice Note", { font = C.fonts:size(24, { bold = true }), valign = "middle", align = "center" })
  button(g, W - m - 118, m, 118, 48, "AI Setup", function()
    if not rec and not busy then view = "ai_cfg" end
  end)

  local y = m + 64
  -- Provider selector row
  local p3 = (W - 2 * m - 16) // 3
  local provs = { { "openai", "OpenAI" }, { "gemini", "Gemini" }, { "claude", "Claude" } }
  for i, p in ipairs(provs) do
    local px = m + (i - 1) * (p3 + 8)
    button(g, px, y, p3, 44, p[2], function()
      if rec or busy then return end
      voice_provider = p[1]
      if C.prefs then C.prefs:set("ai_provider", p[1]) end
    end, voice_provider == p[1])
  end
  y = y + 58

  -- Status / Timer card
  local card_h = math.max(150, H - y - 142)
  g:rect(m, y, W - 2 * m, card_h, { radius = 14, line_width = 2 })
  local sec = (st.ms or 0) // 1000
  local max_sec = (rec or (st.bytes or 0) > 44) and ((st.max_ms or default_max) // 1000) or (voice_has_sd and 1800 or 120)
  local ttxt = string.format("%02d:%02d / %02d:%02d", sec // 60, sec % 60, max_sec // 60, max_sec % 60)
  g:text(m, y + 18, W - 2 * m, 52, ttxt, { font = C.fonts:size(40, { bold = true }), align = "center", valign = "middle" })

  -- Level meter bar
  local bar_x, bar_y, bar_w, bar_h = m + 24, y + 82, W - 2 * m - 48, 20
  g:rect(bar_x, bar_y, bar_w, bar_h, { radius = 8, line_width = 2 })
  local lv = math.max(0, math.min(100, st.level or 0))
  if lv > 0 then
    local fw = math.max(8, ((bar_w - 4) * lv) // 100)
    g:rect(bar_x + 2, bar_y + 2, fw, bar_h - 4, { radius = 6, fill = true })
  end

  local status_line
  if rec then
    status_line = voice_has_sd and "Recording to microSD… timer updates every 5s."
                               or "Recording in RAM (max 2 min)… insert microSD for 30 min."
  elseif busy then status_line = voice_msg ~= "" and voice_msg or "Processing…"
  elseif voice_msg ~= "" then status_line = voice_msg
  elseif voice_provider == "claude" and not (has_key("openai") or has_key("gemini")) then
    status_line = "Claude needs an OpenAI or Gemini key for audio transcription (tap AI Setup)."
  elseif not has_key(voice_provider) then
    status_line = prov_label(voice_provider) .. " key missing. Tap AI Setup or open http://parchment-os.local/files."
  elseif (st.bytes or 0) > 44 then
    status_line = string.format("Recorded %s. Tap Transcribe or Record again.", fmt_size(st.bytes or 0))
  elseif voice_has_sd then
    status_line = "Ready (up to 30 min via microSD). Long clips auto-split in 2-min parts."
  else
    status_line = "Ready (max 2 min in RAM). Insert microSD card for 30 min recordings."
  end
  g:text(m + 20, bar_y + 34, W - 2 * m - 40, card_h - 126, status_line,
    { font = C.fonts:size(19), align = "center", wrap = true })
  y = y + card_h + 12

  -- Save WAV toggle row
  button(g, m, y, W - 2 * m, 44,
    voice_save_wav and "Backup .wav to SD card: ON" or "Backup .wav to SD card: OFF",
    function()
      voice_save_wav = not voice_save_wav
      C.storage:write("voice_save_wav", voice_save_wav and "1" or "0")
    end, voice_save_wav)

  -- Bottom action buttons
  local by = H - 68
  local bw = (W - 2 * m - 10) // 2
  if rec then
    button(g, m, by, bw, 56, "Stop & Transcribe", stop_and_transcribe, true)
    button(g, m + bw + 10, by, bw, 56, "Cancel", function()
      stop_voice_poll()
      if C.audio then C.audio:clear() end
      voice_msg = "Canceled."
    end)
  elseif busy then
    g:rect(m, by, W - 2 * m, 56, { radius = 12, line_width = 2 })
    g:text(m, by, W - 2 * m, 56, "Working… please wait",
      { font = C.fonts:size(20, { bold = true }), align = "center", valign = "middle" })
  elseif (st.bytes or 0) > 44 then
    local b3 = (W - 2 * m - 16) // 3
    button(g, m, by, b3, 56, "Transcribe", function()
      local ok, err = C.audio:transcribe(voice_provider)
      if not ok then voice_msg = "Error: " .. tostring(err); return end
      voice_msg = "Uploading audio to " .. prov_label(voice_provider) .. "…"
      schedule_voice_poll()
    end, true)
    button(g, m + b3 + 8, by, b3, 56, "Re-record", start_voice_rec)
    button(g, m + 2 * (b3 + 8), by, b3, 56, "Discard", function()
      if C.audio then C.audio:clear() end
      voice_msg = ""
    end)
  else
    local rec_lbl = voice_has_sd and "Record (30m)" or "Record (2m)"
    button(g, m, by, bw, 56, rec_lbl, start_voice_rec, true)
    button(g, m + bw + 10, by, bw, 56, "AI Setup", function() view = "ai_cfg" end)
  end
end

local function draw_ai_cfg(g, W, H)
  local m = 12
  button(g, m, m, 118, 48, "‹ Voice", function() view = "voice"; voice_msg = "" end)
  g:text(m + 130, m, W - 2 * m - 130, 48, "Voice AI Settings",
    { font = C.fonts:size(24, { bold = true }), valign = "middle" })
  local y = m + 62
  local p3 = (W - 2 * m - 16) // 3
  local provs = {
    { "openai", "OpenAI", "sk-..." },
    { "gemini", "Gemini", "AIza..." },
    { "claude", "Claude", "sk-ant-..." },
  }
  for i, p in ipairs(provs) do
    local px = m + (i - 1) * (p3 + 8)
    button(g, px, y, p3, 44, p[2], function()
      voice_provider = p[1]
      if C.prefs then C.prefs:set("ai_provider", p[1]) end
    end, voice_provider == p[1])
  end
  y = y + 58

  local rh = 56
  for _, p in ipairs(provs) do
    local saved = has_key(p[1])
    local kw = W - 2 * m - 98
    g:rect(m, y, kw, rh, { radius = 12, line_width = 2 })
    g:text(m + 14, y + 7, kw - 28, 22, p[2] .. " API Key", { font = C.fonts:size(19, { bold = true }) })
    g:text(m + 14, y + 30, kw - 28, 20, saved and "Saved on device (tap to replace)" or "Missing (tap to enter)",
      { font = C.fonts:size(15) })
    zone(m, y, kw, rh, function() edit_api_key(p[1], p[2], p[3]) end)
    button(g, m + kw + 8, y, 90, rh, "Clear", function()
      if C.prefs then C.prefs:set("ai_" .. p[1] .. "_key", "") end
      voice_msg = p[2] .. " key cleared."
    end)
    y = y + rh + 10
  end

  local note = "Keys stay strictly in device flash (NVS). Easier paste: http://parchment-os.local/files\n" ..
               "Note: Claude does not accept raw audio; Claude mode transcribes first using your OpenAI or Gemini key, then summarizes with Claude."
  g:text(m + 4, y + 4, W - 2 * m - 8, H - y - 16, note, { font = C.fonts:size(17), wrap = true })
  if voice_msg ~= "" then
    g:text(m, H - 40, W - 2 * m, 30, voice_msg, { font = C.fonts:size(17, { bold = true }), align = "center" })
  end
end

function on_draw(ctx, g)
  zones = {}
  local W, H = ctx.screen.width, ctx.screen.height
  if view == "edit" then
    draw_hid_edit(g, W, H)
  elseif view == "voice" then
    draw_voice(g, W, H)
  elseif view == "ai_cfg" then
    draw_ai_cfg(g, W, H)
  elseif tab == "todo" then
    draw_todos(g, W, H)
  elseif view == "note" then
    draw_note(g, W, H)
  else
    draw_list(g, W, H)
  end
end

function on_input(ctx, ev)
  if ev.type == "key" then
    if view == "edit" then
      if ev.phase == "down" then
        if ev.key == "backspace" then
          if #edit_text > 0 then
            edit_text = edit_text:gsub("[\0-\127\194-\244][\128-\191]*$", "")
            ctx:invalidate()
          end
          return true
        elseif ev.key == "enter" then
          if edit_kind == "todo" then
            save_editor()
          else
            edit_text = edit_text .. "\n"
          end
          ctx:invalidate()
          return true
        elseif ev.key == "space" then
          edit_text = edit_text .. " "
          ctx:invalidate()
          return true
        elseif C.input and C.input.is_char and C.input:is_char(ev.key) then
          if #edit_text < 4000 then
            edit_text = edit_text .. ev.key
            ctx:invalidate()
          end
          return true
        end
      end
      if ev.phase == "up" and ev.key == "back" then
        save_editor()
        ctx:invalidate()
        return true
      end
      return false
    end

    if ev.phase == "up" and ev.key == "back" then
      if view == "ai_cfg" then view = "voice"; ctx:invalidate(); return true end
      if view == "voice" then
        stop_voice_poll()
        if C.audio then C.audio:clear() end
        view = "list"; ctx:invalidate(); return true
      end
      if view == "note" then view = "list"; ctx:invalidate(); return true end
    end
    if ev.phase == "up" and (ev.key == "down" or ev.key == "up") and view == "list" then
      if tab == "todo" then
        todo_page = math.max(1, todo_page + (ev.key == "down" and 1 or -1))
      else
        page = math.max(1, page + (ev.key == "down" and 1 or -1))
      end
      ctx:invalidate(); return true
    end
    -- Bluetooth keyboard: typing in the list view starts a new entry directly (without on-screen keyboard)
    if ev.phase == "down" and view == "list" and (ev.key == "space" or ev.key == "enter" or (C.input and C.input:is_char(ev.key))) then
      local ch = ev.key == "space" and " " or (ev.key == "enter" and "" or ev.key)
      if tab == "todo" then new_todo(ch) else new_note(ch) end
      return true
    end
    -- Arrow keys in note view: left returns to the list
    if ev.phase == "down" and view == "note" and ev.key == "left" then view = "list"; ctx:invalidate(); return true end
    return false
  end
  if ev.type ~= "pointer" or ev.phase ~= "up" then return false end
  if view == "list" and (ev.gesture == "swipe_left" or ev.gesture == "swipe_up") then
    if tab == "todo" then todo_page = todo_page + 1 else page = page + 1 end
    ctx:invalidate(); return true
  end
  if view == "list" and (ev.gesture == "swipe_right" or ev.gesture == "swipe_down") then
    if tab == "todo" then todo_page = math.max(1, todo_page - 1) else page = math.max(1, page - 1) end
    ctx:invalidate(); return true
  end
  for i = #zones, 1, -1 do
    local z = zones[i]
    if ev.x >= z.x and ev.x < z.x + z.w and ev.y >= z.y and ev.y < z.y + z.h then
      z.fn()
      ctx:invalidate()
      return true
    end
  end
  return false
end

function on_load(ctx)
  C = ctx
  load_data()
  voice_provider = (C.prefs and C.prefs:get("ai_provider")) or "openai"
  if voice_provider ~= "openai" and voice_provider ~= "gemini" and voice_provider ~= "claude" then voice_provider = "openai" end
  voice_save_wav = (C.storage:read("voice_save_wav") == "1")
  -- Tapping the card on the clock page opens the pinned item
  if ctx.launch_arg == "pin" then
    if pin == "todo" then tab = "todo"; view = "list"
    elseif pin ~= "" then
      for i, n in ipairs(notes) do if n.id == pin then cur = i; tab = "notes"; view = "note" end end
    end
  end
end

function on_resume(ctx)
  load_todos_from_sd()
  update_pin()
  ctx:invalidate()
end

function on_leave()
  stop_voice_poll()
  if C and C.audio then C.audio:stop() end
end
