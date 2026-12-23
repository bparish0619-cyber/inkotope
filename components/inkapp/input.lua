-- ---------------------------------------------------------------- Text input
-- ctx.input:text({title, text, max_bytes, secret, multiline, hint}, fn(ctx, text))
-- On-screen keyboard (English QWERTY, digits, and symbols).
-- Overlays the app while open; fn receives the text, or nil if cancelled.
-- Key grid based on Sticky OS (MIT, github.com/Sticky-OS/sticky-os).
local Input
do
  local I = {}
  local kb = nil

  -- ---------- Text (UTF-8)
  local function backspace_char(t)
    if t == "" then return t end
    local o = uoff(t, -1)
    return o and t:sub(1, o - 1) or t:sub(1, -2)
  end
  local function to_upper(c)
    return c:upper()
  end
  local function at_sentence_start(t)
    if t == "" or t:sub(-1) == "\n" then return true end
    return t:match("[%.!?]%s+$") ~= nil
  end
  local function is_upper() return kb.shift > 0 or (kb.caps_auto and at_sentence_start(kb.text)) end

  local function redraw(immediate)
    if kb.timer then ctx:cancel(kb.timer); kb.timer = nil end
    if immediate then dirty = true; return end
    kb.timer = ctx:after(220, function()
      if kb then kb.timer = nil end
      dirty = true
    end)
  end

  local function append(c)
    if kb.max and #kb.text + #c > kb.max then kb.note = "Text limit reached"; return end
    kb.text = kb.text .. c
    kb.note = nil
  end

  local function type_char(c)
    if c:match("^%a$") then
      if is_upper() then c = to_upper(c) end
      if kb.shift == 1 then kb.shift = 0 end
    end
    append(c)
  end

  local function close(ok)
    local k = kb
    kb = nil
    if k.timer then ctx:cancel(k.timer) end
    dirty = true
    if k.fn then k.fn(ctx, ok and k.text or nil) end
  end

  -- ---------- Key rows
  local ROWS = {
    abc = { "qwertyuiop", "asdfghjkl", "zxcvbnm" },
    sym = { "1234567890", "@#&-+()/:\"", "?!';%*=" },
    sym2 = { "[]{}<>^~|\\", "$_`@#&+~=", "°-/:;%" },
  }
  local function split_chars(s)
    local t = {}
    for _, c in utf8.codes(s) do t[#t + 1] = utf8.char(c) end
    return t
  end

  -- Bluetooth keyboard connected? Show only text field and Save bar (OSK available on demand)
  local function bar_only()
    return kb.osk ~= true and sys.pref_get("ble_hid") == "1"
  end

  local function layout(w, h)
    local L = { keys = {} }
    if bar_only() then
      local bh = w >= h and 60 or 70
      L.rh = bh
      L.fy = 56
      L.ktop = h - 6 - bh
      L.fh = L.ktop - 8 - L.fy
      if not kb.multiline then L.fh = min(L.fh, 96) end
      local yb = h - 6 - bh
      local bw = (w - 8 - 2 * 6) // 3
      L.keys[1] = { x = 4, y = yb, w = bw, h = bh - 6, code = "osk", label = "On-Screen Keyboard" }
      L.keys[2] = { x = 4 + bw + 6, y = yb, w = bw, h = bh - 6, code = "info", label = "BT Keyboard Active" }
      L.keys[3] = { x = 4 + 2 * (bw + 6), y = yb, w = w - 8 - 2 * (bw + 6), h = bh - 6, code = "ok", label = kb.ok_label }
      L.compact = true
      return L
    end
    local rh = min(w >= h and 88 or 108, (h - 8 - 56 - 70 - 8) // 4)
    L.rh = rh
    L.ktop = h - 6 - 4 * rh
    L.fy = 56
    L.fh = L.ktop - 8 - L.fy
    if not kb.multiline then L.fh = min(L.fh, 96) end
    local function key(x, y, kw, kh, code, label)
      L.keys[#L.keys + 1] = { x = x, y = y, w = kw, h = kh, code = code, label = label }
    end
    local M, GAP = 4, 6
    local kh = rh - GAP
    -- Bottom row (in twentieths of screen width)
    local bottom = { { kb.mode == "abc" and "sym" or "abc", 3, kb.mode == "abc" and "?123" or "ABC" }, { ",", 2, "," } }
    bottom[#bottom + 1] = { " ", kb.multiline and 7 or 9, "" }
    if kb.multiline then bottom[#bottom + 1] = { "\n", 2, "Enter" } end
    bottom[#bottom + 1] = { ".", 2, "." }
    bottom[#bottom + 1] = { "ok", 4, kb.ok_label }
    local px = function(i, n) return M + i * (w - 2 * M) // n end
    local acc = 0
    local yb = h - 6 - rh
    for _, u in ipairs(bottom) do
      key(px(acc, 20) + GAP // 2, yb, px(acc + u[2], 20) - px(acc, 20) - GAP, kh, u[1], u[3])
      acc = acc + u[2]
    end
    local src = ROWS[kb.mode] or ROWS.abc
    local rows = { split_chars(src[1]), split_chars(src[2]), split_chars(src[3]) }
    local cols = max(10, #rows[1], #rows[2], #rows[3] + 2)
    local H2 = 2 * cols
    for r = 1, 2 do
      local n = #rows[r]
      for i, c in ipairs(rows[r]) do
        local a = cols - n + 2 * (i - 1)
        key(px(a, H2) + GAP // 2, L.ktop + (r - 1) * rh, px(a + 2, H2) - px(a, H2) - GAP, kh, c)
      end
    end
    local n3 = #rows[3]
    local side = min(3, cols - n3)
    local y3 = L.ktop + 2 * rh
    key(px(0, H2) + GAP // 2, y3, px(side, H2) - px(0, H2) - GAP, kh, kb.mode == "abc" and "shift" or (kb.mode == "sym" and "sym2" or "sym"),
        kb.mode == "sym" and "#+=" or (kb.mode == "sym2" and "123" or nil))
    for i, c in ipairs(rows[3]) do
      local a = cols - n3 + 2 * (i - 1)
      key(px(a, H2) + GAP // 2, y3, px(a + 2, H2) - px(a, H2) - GAP, kh, c)
    end
    key(px(H2 - side, H2) + GAP // 2, y3, px(H2, H2) - px(H2 - side, H2) - GAP, kh, "\b")
    return L
  end

  -- ---------- Drawing
  local function arrow_up(x, y, s, c, filled)
    local pts = { x, y - s, x + s, y, x + s // 2, y, x + s // 2, y + s, x - s // 2, y + s, x - s // 2, y, x - s, y }
    if filled then g:polygon(pts, { fill = true, color = c })
    else
      pts[#pts + 1] = pts[1]; pts[#pts + 1] = pts[2]
      g:polyline(pts, { color = c, line_width = 2 })
    end
  end
  local function draw_backspace(x, y, s, c)
    local pts = { x - s, y, x - s // 2, y - s * 2 // 3, x + s, y - s * 2 // 3, x + s, y + s * 2 // 3, x - s // 2, y + s * 2 // 3 }
    pts[#pts + 1] = pts[1]; pts[#pts + 1] = pts[2]
    g:polyline(pts, { color = c, line_width = 2 })
    g:line(x - 2, y - s // 3, x + s // 2 + 2, y + s // 3, { color = c, line_width = 2 })
    g:line(x - 2, y + s // 3, x + s // 2 + 2, y - s // 3, { color = c, line_width = 2 })
  end

  function I.draw()
    local w, h = sys.screen()
    g:clear(0)
    local L = layout(w, h)
    kb.L = L
    -- Header: title on the left, Cancel (and Show/Hide for passwords) on the right
    local tf = pick_font(22, true)
    local bf = pick_font(19, true)
    local cancel_w = 140
    g:rect(w - cancel_w - 8, 8, cancel_w, 40, { radius = 10, line_width = 2 })
    g:text(w - cancel_w - 8, 8, cancel_w, 40, "Cancel", { font = bf, align = "center", valign = "middle" })
    local rx = w - cancel_w - 16
    if kb.secret then
      g:rect(rx - 120, 8, 120, 40, { radius = 10, line_width = 2, fill = kb.reveal and true or nil })
      g:text(rx - 120, 8, 120, 40, kb.reveal and "Hide" or "Show", { font = bf, align = "center", valign = "middle", color = kb.reveal and 0 or 15 })
      rx = rx - 128
    end
    local title = kb.title or "Input"
    if sys.measure(tf.idx, title) > rx - 20 then tf = pick_font(17, true) end
    g:text(12, 8, rx - 20, 40, title, { font = tf, valign = "middle", wrap = true })
    -- Text box
    g:rect(6, L.fy, w - 12, L.fh, { radius = 12, line_width = 2 })
    local ff = pick_font(L.fh >= 90 and 28 or 24, false)
    local shown = kb.text
    if kb.secret and not kb.reveal then shown = string.rep("•", ulen(kb.text) or #kb.text) end
    if shown == "" and kb.hint then
      local hf = pick_font(19, false)
      g:text(40, L.fy + 10, w - 60, L.fh - 16, kb.hint, { font = hf, wrap = true })
    end
    local lines = wrap(ff, shown .. "|", w - 44)
    local lh = ff.height + 2
    local fit = max(1, (L.fh - 12) // lh)
    local from = max(1, #lines - fit + 1)
    local y = L.fy + 6
    for i = from, #lines do
      sys.text(ff.idx, 22, y, lines[i], 1)
      y = y + lh
    end
    if kb.note then
      local nf = pick_font(15, true)
      local nw = sys.measure(nf.idx, kb.note) + 20
      g:rect(w - 14 - nw, L.fy + L.fh - 30, nw, 24, { radius = 8, fill = true })
      g:text(w - 14 - nw, L.fy + L.fh - 30, nw, 24, kb.note, { font = nf, align = "center", valign = "middle", color = 0 })
    end
    -- Keys
    local kf = pick_font(L.rh >= 70 and 28 or 24, false)
    local kfs = pick_font(19, true)
    for _, k in ipairs(L.keys) do
      local inv = (k.code == "shift" and kb.shift > 0) or k.code == "ok"
      if k.code ~= "info" then
        g:rect(k.x, k.y, k.w, k.h, { radius = 10, line_width = 2, fill = inv and true or nil })
      end
      local c = inv and 0 or 15
      local cx, cy = k.x + k.w // 2, k.y + k.h // 2
      if k.code == "shift" then
        arrow_up(cx, cy - 2, 12, c, kb.shift == 2)
        if kb.shift == 2 then g:line(cx - 12, cy + 16, cx + 12, cy + 16, { color = c, line_width = 3 }) end
      elseif k.code == "\b" then
        draw_backspace(cx, cy, 14, c)
      else
        local lab = k.label
        if not lab then
          lab = k.code
          if kb.mode == "abc" and is_upper() then lab = to_upper(lab) end
        end
        local f = kf
        if (ulen(lab) or #lab) > 1 then
          f = kfs
          for _, px in ipairs({ 19, 17, 15, 13 }) do
            f = pick_font(px, true)
            if sys.measure(f.idx, lab) <= k.w - 8 then break end
          end
        end
        g:text(k.x, k.y, k.w, k.h, lab, { font = f, align = "center", valign = "middle", color = c })
      end
    end
  end

  -- ---------- Input handling
  local function in_box(k, x, y) return x >= k.x and x < k.x + k.w and y >= k.y and y < k.y + k.h end

  local function press_key(code, long_press)
    if code == "ok" then close(true); return end
    if code == "info" then return end
    if code == "osk" then kb.osk = true; redraw(true); return end
    if code == "shift" then
      local now = sys.millis()
      if kb.shift == 1 and now - (kb.shift_t or 0) < 600 then kb.shift = 2
      elseif kb.shift > 0 then kb.shift = 0
      else kb.shift = 1 end
      kb.shift_t = now
      redraw(true)
      return
    end
    if code == "\b" then
      if long_press then kb.text = "" else kb.text = backspace_char(kb.text) end
      kb.note = nil
      redraw()
      return
    end
    if code == "sym" or code == "sym2" or code == "abc" then
      kb.mode = code
      redraw(true)
      return
    end
    type_char(code)
    if kb.mode ~= "abc" and code == " " then kb.mode = "abc" end
    redraw()
  end

  function I.input(ev)
    if ev.type == "key" then
      local k = ev.key or ""
      -- Bluetooth keyboard: firmware delivers UTF-8 characters or key names
      if k == "space" or k == "enter" or k == "backspace" or k == "delete" or k == "tab" or I.is_char(k) then
        if ev.phase ~= "down" then return true end
        if k == "space" then append(" ")
        elseif k == "tab" then append("  ")
        elseif k == "backspace" or k == "delete" then kb.text = backspace_char(kb.text)
        elseif k == "enter" then
          if kb.multiline then append("\n") else close(true); return true end
        else append(k) end
        if kb.shift == 1 then kb.shift = 0 end
        redraw()
        return true
      end
      if k == "left" or k == "right" or k == "esc" then return true end
      if ev.phase ~= "up" then return true end
      if k == "back" then close(false)
      elseif k == "ok" then close(true) end
      return true
    end
    if ev.type ~= "pointer" or ev.phase ~= "up" then return true end
    local L = kb.L
    if not L then return true end
    local w = sys.screen()
    local sx, sy = ev.x, ev.y
    if ev.points then sx, sy = ev.points[1], ev.points[2] end
    -- Header buttons
    if sy < L.fy then
      local cancel_w = 140
      if sx >= w - cancel_w - 8 then close(false); return true end
      if kb.secret and sx >= w - cancel_w - 16 - 120 then
        kb.reveal = not kb.reveal; redraw(true)
      end
      return true
    end
    for _, k in ipairs(L.keys) do
      if in_box(k, sx, sy) then
        press_key(k.code, ev.gesture == "long")
        return true
      end
    end
    return true
  end

  -- Exactly one UTF-8 character (including multi-byte characters), not a key name like "up" or "ok"
  function I.is_char(k)
    return type(k) == "string" and k:match("^[\0-\127\194-\244][\128-\191]*$") ~= nil
  end
  -- Layout mapping is handled by firmware since v2
  function I.hid_char(c) return c end

  function I.open(o, fn)
    o = type(o) == "table" and o or {}
    kb = {
      title = o.title and tostring(o.title) or "Input",
      text = o.text and tostring(o.text) or "",
      hint = o.hint or o.placeholder,
      max = tonumber(o.max_bytes),
      secret = o.secret and true or false,
      multiline = o.multiline and true or false,
      ok_label = o.ok_label or "OK",
      fn = fn,
      mode = o.mode == "sym" and "sym" or "abc",
      shift = 0,
    }
    kb.caps_auto = not kb.secret and not o.no_caps
    if o.numeric then kb.mode = "sym" end
    dirty = true
    return true
  end
  function I.active() return kb ~= nil end
  Input = I
end

ctx.input.text = function(_, o, fn) return Input.open(o, fn) end
ctx.input.hid_char = function(_, c) return Input.hid_char(c) end
ctx.input.is_char = function(_, k) return Input.is_char(k) end
ctx.input.edit = ctx.input.text
