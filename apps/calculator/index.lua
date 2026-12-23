-- Calculator – pocket calculator for the reTerminal Sticky
-- Key layout inspired by the Braun ET66 (Dieter Rams, Dietrich Lubs): memory, percent, square root.
-- atomlabor.de

local C
local zones = {}
local acc, op, cur = nil, nil, "0"   -- accumulator, pending operator, current input (string)
local is_new = true                  -- next digit starts a new number
local last_op, last_val = nil, nil   -- for repeated =
local mem = 0
local history = ""                   -- expression line above the result
local has_error = false

local function zone(x, y, w, h, fn) zones[#zones + 1] = { x = x, y = y, w = w, h = h, fn = fn } end

local function parse_num(s) return tonumber(s) or 0 end

local function fmt(v)
  if v ~= v or v == math.huge or v == -math.huge then return nil end
  if math.abs(v) < 1e-12 then v = 0 end
  local s
  if math.abs(v) >= 1e12 then s = string.format("%.6e", v)
  else
    s = string.format("%.10f", v):gsub("0+$", ""):gsub("%.$", "")
    -- display at most 12 digits
    local int_part = s:match("^%-?(%d+)") or ""
    local space = 12 - #int_part
    if space < 0 then s = string.format("%.6e", v)
    elseif s:find("%.") then
      s = string.format("%." .. math.max(0, space) .. "f", v):gsub("0+$", ""):gsub("%.$", "")
    end
  end
  if s == "-0" then s = "0" end
  return s
end

local SYM = { ["+"] = "+", ["-"] = "–", ["*"] = "×", ["/"] = "÷" }

local function compute(a, o, b)
  if o == "+" then return a + b end
  if o == "-" then return a - b end
  if o == "*" then return a * b end
  if o == "/" then if b == 0 then return nil end return a / b end
  return b
end

local function set_val(v)
  local s = fmt(v)
  if not s then has_error = true; cur = "Error"; return end
  cur = s
end

local function clear()
  acc, op, cur, is_new, last_op, last_val, history, has_error = nil, nil, "0", true, nil, nil, "", false
end

local function digit(d)
  if has_error then clear() end
  if is_new then cur = "0"; is_new = false end
  if d == "." then
    if not cur:find("%.") then cur = cur .. "." end
    return
  end
  local digits = #cur:gsub("[^%d]", "")
  if digits >= 12 then return end
  if cur == "0" then cur = d elseif cur == "-0" then cur = "-" .. d else cur = cur .. d end
end

local function operator(o)
  if has_error then return end
  local v = parse_num(cur)
  if acc ~= nil and op and not is_new then
    local r = compute(acc, op, v)
    if not r then has_error = true; cur = "Error"; return end
    acc = r
    set_val(r)
  elseif acc == nil or not op or not is_new then
    acc = v
  end
  op = o
  is_new = true
  last_op = nil
  history = fmt(acc) .. " " .. SYM[o]
end

local function equals()
  if has_error then return end
  local v = parse_num(cur)
  if op and acc ~= nil then
    local r = compute(acc, op, v)
    history = fmt(acc) .. " " .. SYM[op] .. " " .. fmt(v) .. " ="
    last_op, last_val = op, v
    if not r then has_error = true; cur = "Error"; op = nil; acc = nil; return end
    set_val(r)
    acc, op = nil, nil
  elseif last_op then
    local r = compute(v, last_op, last_val)
    history = fmt(v) .. " " .. SYM[last_op] .. " " .. fmt(last_val) .. " ="
    if not r then has_error = true; cur = "Error"; return end
    set_val(r)
  end
  is_new = true
end

local function percent()
  if has_error then return end
  local v = parse_num(cur)
  if acc ~= nil and (op == "+" or op == "-") then v = acc * v / 100
  else v = v / 100 end
  set_val(v)
  is_new = true
end

local function sqrt_op()
  if has_error then return end
  local v = parse_num(cur)
  if v < 0 then has_error = true; cur = "Error"; return end
  history = "sqrt(" .. fmt(v) .. ")"
  set_val(math.sqrt(v))
  is_new = true
end

local function toggle_sign()
  if has_error then return end
  if cur:sub(1, 1) == "-" then cur = cur:sub(2) elseif cur ~= "0" then cur = "-" .. cur end
end

local function backspace()
  if has_error then clear(); return end
  if is_new then return end
  cur = cur:sub(1, -2)
  if cur == "" or cur == "-" then cur = "0" end
end

local KEYS = {
  { { "C", "clear" }, { "+/–", "pm" }, { "%", "pct" }, { "√", "sqrt" }, { "÷", "/" } },
  { { "7" }, { "8" }, { "9" }, { "MR", "mr" }, { "×", "*" } },
  { { "4" }, { "5" }, { "6" }, { "M–", "m-" }, { "–", "-" } },
  { { "1" }, { "2" }, { "3" }, { "M+", "m+" }, { "+", "+" } },
  { { "0" }, { ".", "." }, { "⌫", "back" }, { "MC", "mc" }, { "=", "=" } },
}

local function press(code)
  if code:match("^%d$") or code == "." then digit(code)
  elseif code == "clear" then clear()
  elseif code == "pm" then toggle_sign()
  elseif code == "pct" then percent()
  elseif code == "sqrt" then sqrt_op()
  elseif code == "back" then backspace()
  elseif code == "=" then equals()
  elseif code == "mr" then if has_error then clear() end; cur = fmt(mem); is_new = true
  elseif code == "mc" then mem = 0
  elseif code == "m+" or code == "m-" then
    if not has_error then
      if op and acc ~= nil and not is_new then equals() end
      local v = parse_num(cur)
      mem = mem + (code == "m+" and v or -v)
      is_new = true
    end
  else operator(code) end
  C.state.mem = mem
end

-- Draw square-root and backspace glyphs directly (not present in every font)
local function draw_sqrt_icon(g, cx, cy, c)
  g:polyline({ cx - 18, cy + 2, cx - 12, cy - 2, cx - 4, cy + 14, cx + 4, cy - 16, cx + 20, cy - 16 }, { color = c, line_width = 3 })
end
local function draw_backspace_icon(g, cx, cy, c)
  local s = 16
  g:polyline({ cx - s, cy, cx - s // 2, cy - 12, cx + s, cy - 12, cx + s, cy + 12, cx - s // 2, cy + 12, cx - s, cy }, { color = c, line_width = 3 })
  g:line(cx - 3, cy - 6, cx + 8, cy + 6, { color = c, line_width = 3 })
  g:line(cx - 3, cy + 6, cx + 8, cy - 6, { color = c, line_width = 3 })
end

function on_draw(ctx, g)
  zones = {}
  local W, H = ctx.screen.width, ctx.screen.height
  local landscape = W > H
  local m = 10
  -- Display
  local dh = landscape and 128 or 190
  g:rect(m, m, W - 2 * m, dh, { radius = 14, line_width = 3 })
  local kf = ctx.fonts:size(19, { bold = true })
  if mem ~= 0 then
    g:rect(m + 14, m + 12, 36, 26, { radius = 6, fill = true })
    g:text(m + 14, m + 12, 36, 26, "M", { font = kf, align = "center", valign = "middle", color = 0 })
  end
  if history ~= "" then
    g:text(m + 60, m + 12, W - 2 * m - 76, 28, history, { font = ctx.fonts:size(22), align = "right" })
  end
  if op and is_new and not has_error then
    g:text(m + 14, m + dh - 44, SYM[op], { font = ctx.fonts:size(32, { bold = true }) })
  end
  local zw = W - 2 * m - 70
  local f
  for _, px in ipairs({ 88, 56, 40, 32 }) do
    f = ctx.fonts:size(px, { bold = true })
    if f:measure(cur) <= zw and f.height <= dh - 44 then break end
  end
  g:text(m + 50, m + dh - f.height - 6, zw, f.height, cur, { font = f, align = "right" })
  -- Keys
  local top = m + dh + 12
  local gap = 8
  local kw = (W - 2 * m - 4 * gap) // 5
  local kh = (H - top - m - 4 * gap) // 5
  local tf = ctx.fonts:size(kh >= 80 and 40 or 32, { bold = true })
  local sf = ctx.fonts:size(24, { bold = true })
  for r, row in ipairs(KEYS) do
    for c, t in ipairs(row) do
      local x = m + (c - 1) * (kw + gap)
      local y = top + (r - 1) * (kh + gap)
      local code = t[2] or t[1]
      local dark = code == "=" or code == "clear"
      local is_op = code == "+" or code == "-" or code == "*" or code == "/"
      g:rect(x, y, kw, kh, { radius = 14, line_width = is_op and 4 or 2, fill = dark and true or nil })
      local col = dark and 0 or 15
      local cx, cy = x + kw // 2, y + kh // 2
      if code == "sqrt" then draw_sqrt_icon(g, cx, cy, col)
      elseif code == "back" then draw_backspace_icon(g, cx, cy, col)
      else
        local lab = t[1]
        g:text(x, y, kw, kh, lab, { font = #lab > 1 and lab ~= "÷" and lab ~= "×" and lab ~= "–" and sf or tf,
          align = "center", valign = "middle", color = col })
      end
      zone(x, y, kw, kh, code)
    end
  end
end

function on_input(ctx, ev)
  if ev.type == "key" then
    if ev.phase == "up" and ev.key == "back" then return false end
    return false
  end
  if ev.type ~= "pointer" or ev.phase ~= "up" then return false end
  for _, z in ipairs(zones) do
    if ev.x >= z.x and ev.x < z.x + z.w and ev.y >= z.y and ev.y < z.y + z.h then
      if z.fn == "back" and ev.gesture == "long" then clear() else press(z.fn) end
      ctx:invalidate()
      return true
    end
  end
  return false
end

function on_load(ctx)
  C = ctx
  mem = tonumber(ctx.state.mem) or 0
end
