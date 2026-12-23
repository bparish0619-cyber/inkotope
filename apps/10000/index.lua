-- 10,000 – the dice game, edition for the reTerminal Sticky
-- Five dice: you vs. the computer, or 2 to 5 players on one device.
-- atomlabor.de

local C            -- ctx
local W, H = 800, 480
local LAND = true
local zones = {}
local focus, keymode = 1, false
local view = "menu"          -- menu | game | rules
local rules_page = 1
local anim = nil             -- nil | "shake" | "slam"
local hint, hint_id = nil, nil
local cpu_timer = nil
local seed_angles = {}

local GOAL = 10000

-- ------------------------------------------------------------------ Helpers
local function F(px, bold) return C.fonts:size(px, { bold = bold }) end
local function fmt(n)
  local s = tostring(math.floor(n))
  local out = s:reverse():gsub("(%d%d%d)", "%1,"):reverse()
  if out:sub(1, 1) == "," then out = out:sub(2) end
  return out
end

local function settings()
  local s = C.state.settings
  if type(s) ~= "table" then
    s = { mode = 1, prove = false, entry = false, takeover = true }
    C.state.settings = s
  end
  return s
end

local function game() return C.state.game end

-- ------------------------------------------------------------------ Scoring
local function counts(v)
  local c = { 0, 0, 0, 0, 0, 0 }
  for _, x in ipairs(v) do c[x] = c[x] + 1 end
  return c
end

local function is_straight(v)
  if #v ~= 5 then return false end
  local c = counts(v)
  local low = c[1] == 1 and c[2] == 1 and c[3] == 1 and c[4] == 1 and c[5] == 1
  local high = c[2] == 1 and c[3] == 1 and c[4] == 1 and c[5] == 1 and c[6] == 1
  return low or high
end

-- Score of a selection from a roll; nil if any die does not score.
-- Second return value: "straight", "set", or nil
local function score(v)
  if #v == 0 then return 0 end
  if is_straight(v) then return 1000, "straight" end
  local c = counts(v)
  local pts, kind = 0, nil
  for f = 1, 6 do
    if c[f] >= 3 then
      local base = (f == 1) and 1000 or f * 100
      pts = pts + base * (1 << (c[f] - 3))
      kind = "set"
      c[f] = 0
    end
  end
  if c[2] + c[3] + c[4] + c[6] > 0 then return nil end
  return pts + c[1] * 100 + c[5] * 50, kind
end

-- all valid selections from a roll: { {mask = {bool…}, pts, kind, n} }
local function options(throw)
  local res = {}
  local n = #throw
  for m = 1, (1 << n) - 1 do
    local v, mask, k = {}, {}, 0
    for i = 1, n do
      mask[i] = (m >> (i - 1)) & 1 == 1
      if mask[i] then v[#v + 1] = throw[i]; k = k + 1 end
    end
    local p, kind = score(v)
    if p and p > 0 then res[#res + 1] = { mask = mask, pts = p, kind = kind, n = k } end
  end
  return res
end

-- ------------------------------------------------------------------ Game flow
local next_player, start_turn, after_throw

local function cur() local g = game(); return g.players[g.cur] end

local function set_hint(text, ms)
  hint = text
  if hint_id then C:cancel(hint_id) end
  hint_id = C:after(ms or 2200, function() hint = nil; hint_id = nil; C:invalidate() end)
  C:invalidate()
end

local function sel_values()
  local g, v = game(), {}
  for i, x in ipairs(g.throw or {}) do if g.sel[i] then v[#v + 1] = x end end
  return v
end

-- Evaluate the current selection
local function sel_info()
  local g = game()
  local v = sel_values()
  local info = { n = #v, pts = 0 }
  if #v == 0 then info.state = "none"; return info end
  local p, kind = score(v)
  if not p then info.state = "invalid"; return info end
  info.pts, info.kind = p, kind
  local pl = cur()
  if pl.total + g.turn + p > GOAL then info.state = "over"; return info end
  info.state = "ok"
  local left = g.dice_n - #v
  info.hot = left == 0
  info.must_roll = info.hot or kind == "straight" or (kind == "set" and g.opts.prove)
  local s = settings()
  info.entry_missing = g.opts.entry and not pl.on and (g.turn + p) < 350
  info.can_roll = true
  info.can_bank = not info.must_roll and not info.entry_missing
  return info
end

local function new_game()
  local s = settings()
  local players = {}
  if s.mode == 1 then
    players[1] = { name = "You", total = 0, on = false, cpu = false }
    players[2] = { name = "Computer", total = 0, on = false, cpu = true }
  else
    for i = 1, s.mode do players[i] = { name = "Player " .. i, total = 0, on = false, cpu = false } end
  end
  C.state.game = {
    players = players, cur = 1, turn = 0, kept = {}, dice_n = 5, throw = nil, sel = {},
    phase = "cup", must_roll = false, offer = nil, winner = nil, msg = nil,
    opts = { prove = s.prove, entry = s.entry, takeover = s.takeover }, rounds = 1,
  }
  view = "game"
  focus = 1
  start_turn()
  C:save_state()
  C:invalidate("full")
end

local function schedule_cpu(ms)
  if cpu_timer then C:cancel(cpu_timer) end
  cpu_timer = C:after(ms or 1100, function()
    cpu_timer = nil
    local ok, err = pcall(function() _G.cpu_step() end)
    if not ok then C.log("CPU: " .. tostring(err)) end
  end)
end

function start_turn()
  local g = game()
  g.turn, g.kept, g.dice_n, g.throw, g.sel = 0, {}, 5, nil, {}
  g.must_roll, g.msg, g.took_over = false, nil, false
  local p = cur()
  if g.opts.takeover and g.offer and g.offer.n >= 1 and (p.on or not g.opts.entry) then
    g.phase = "offer"
  else
    g.offer = nil
    g.phase = "cup"
  end
  if p.cpu and view == "game" then schedule_cpu(1300) end
end

local function take_selection()
  local g = game()
  local info = sel_info()
  local keep, rest = {}, {}
  for i, x in ipairs(g.throw) do
    if g.sel[i] then keep[#keep + 1] = x else rest[#rest + 1] = x end
  end
  g.turn = g.turn + info.pts
  for _, x in ipairs(keep) do g.kept[#g.kept + 1] = x end
  g.dice_n = g.dice_n - #keep
  g.throw, g.sel = nil, {}
  g.must_roll = info.must_roll
  if g.dice_n == 0 then
    g.dice_n = 5
    g.kept = {}
    g.hot = true
  else
    g.hot = false
  end
  return info
end

local function roll()
  local g = game()
  if g.phase == "pick" then
    local info = sel_info()
    if info.state ~= "ok" then return end
    take_selection()
  elseif g.phase ~= "cup" then return end
  g.offer = nil
  g.throw, g.sel = {}, {}
  seed_angles = {}
  for i = 1, g.dice_n do
    g.throw[i] = C.random:int(1, 6)
    seed_angles[i] = (C.random:int(0, 40) - 20)
  end
  g.phase = "anim"
  anim = "shake"
  C:invalidate()
  C:after(420, function()
    anim = "slam"
    C:invalidate()
    C:after(480, function()
      anim = nil
      after_throw()
    end)
  end)
end

local function farkle(title, sub)
  local g = game()
  g.msg = { title = title, sub = sub, lost = g.turn }
  g.phase = "farkle"
  g.offer = nil
  C:invalidate()
  C:after(2600, function()
    local gg = game()
    if gg and gg.phase == "farkle" then next_player() end
  end)
end

function after_throw()
  local g = game()
  g.phase = "pick"
  g.hot = false
  local opts = options(g.throw)
  if #opts == 0 then
    farkle("Farkle!", fmt(g.turn) .. " points lost")
    return
  end
  local room = GOAL - cur().total - g.turn
  local fits = false
  for _, o in ipairs(opts) do if o.pts <= room then fits = true end end
  if not fits then
    farkle("Bust!", "Every scoring combo goes over 10,000")
    return
  end
  if cur().cpu then schedule_cpu(1000) end
  C:invalidate()
end

local function bank()
  local g = game()
  if g.phase ~= "pick" then return end
  local info = sel_info()
  if info.state ~= "ok" or not info.can_bank then return end
  take_selection()
  local p = cur()
  local won = g.turn
  p.total = p.total + g.turn
  p.on = true
  g.offer = (g.dice_n < 5 and g.dice_n >= 1) and { pts = g.turn, n = g.dice_n, from = p.name } or nil
  if p.total == GOAL then
    g.phase = "win"
    g.winner = g.cur
    C:save_state()
    C:invalidate("full")
    return
  end
  g.msg = { title = "+" .. fmt(won), sub = (p.name == "You" and "You now have " or (p.name .. " now has ")) .. fmt(p.total) }
  g.phase = "written"
  C:save_state()
  C:invalidate()
  C:after(1900, function()
    local gg = game()
    if gg and gg.phase == "written" then next_player() end
  end)
end

function next_player()
  local g = game()
  g.cur = g.cur % #g.players + 1
  if g.cur == 1 then g.rounds = (g.rounds or 1) + 1 end
  start_turn()
  C:invalidate()
end

local function accept_offer(yes)
  local g = game()
  if g.phase ~= "offer" then return end
  if yes then
    g.turn = g.offer.pts
    g.dice_n = g.offer.n
    g.took_over = true
    g.must_roll = true
  end
  g.offer = nil
  g.phase = "cup"
  if cur().cpu then schedule_cpu(900) end
  C:invalidate()
end

local function toggle_die(i)
  local g = game()
  if g.phase ~= "pick" or cur().cpu then return end
  g.sel[i] = not g.sel[i]
  local info = sel_info()
  if info.state == "invalid" then
    set_hint("This selection doesn't score", 1800)
  elseif info.state == "over" then
    set_hint("That would go over 10,000", 1800)
  else
    if hint_id then C:cancel(hint_id); hint_id = nil end
    hint = nil
    C:invalidate()
  end
end

-- ------------------------------------------------------------------ Computer
function _G.cpu_step()
  local g = game()
  if not g or view ~= "game" or not cur().cpu then return end
  local p = cur()
  if g.phase == "offer" then
    accept_offer(g.offer.pts >= 300 and g.offer.n >= 2 or g.offer.pts >= 600)
  elseif g.phase == "cup" then
    roll()
  elseif g.phase == "pick" then
    if not g.cpu_chosen then
      local room = GOAL - p.total - g.turn
      local best
      for _, o in ipairs(options(g.throw)) do
        if o.pts <= room then
          local left = g.dice_n - o.n
          local val = o.pts + (left == 0 and 400 or left * 40)
          if o.pts == room then val = 1e9 end
          if not best or val > best.val then best = { o = o, val = val } end
        end
      end
      g.sel = {}
      for i, m in ipairs(best.o.mask) do g.sel[i] = m end
      g.cpu_chosen = true
      C:invalidate()
      schedule_cpu(1300)
      return
    end
    g.cpu_chosen = false
    local info = sel_info()
    local turn = g.turn + info.pts
    local left = g.dice_n - info.n
    local need = GOAL - p.total - turn
    local want_bank = need == 0
      or (turn >= 300 and left <= 2)
      or (turn >= 450 and left <= 3)
      or turn >= 1000
      or (need <= 100 and need > 0)
    if info.can_bank and want_bank then bank() else roll() end
  end
end

-- ------------------------------------------------------------------ Drawing: shapes
local function zone(x, y, w, h, act, focusable)
  zones[#zones + 1] = { x = x, y = y, w = w, h = h, act = act, focusable = focusable ~= false }
end

local function button(g, x, y, w, h, label, kind, enabled, act, size)
  local primary = kind == "primary"
  if enabled == false then
    g:rect(x, y, w, h, { radius = 12, color = 15, line_width = 1 })
    g:text(x, y, w, h, label, { font = F(size == 19 and 19 or 22, false), align = "center", valign = "middle", color = 15 })
    return
  end
  if primary then
    g:rect(x + 3, y + 4, w, h, { radius = 12, fill = 15 })
    g:rect(x, y, w, h, { radius = 12, fill = 15 })
    g:text(x, y, w, h, label, { font = F(size or 22, true), align = "center", valign = "middle", color = 0 })
  else
    g:rect(x + 3, y + 4, w, h, { radius = 12, fill = 15 })
    g:rect(x, y, w, h, { radius = 12, fill = 0, color = 15, line_width = 3 })
    g:text(x, y, w, h, label, { font = F(size or 22, true), align = "center", valign = "middle", color = 15 })
  end
  if act then zone(x, y, w, h, act) end
end

local PIPS = {
  { { 0, 0 } },
  { { -1, -1 }, { 1, 1 } },
  { { -1, -1 }, { 0, 0 }, { 1, 1 } },
  { { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } },
  { { -1, -1 }, { 1, -1 }, { 0, 0 }, { -1, 1 }, { 1, 1 } },
  { { -1, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 1, 1 } },
}

local function rounded_square(cx, cy, s, ang)
  local h, r = s / 2, s * 0.18
  local ca, sa = math.cos(math.rad(ang or 0)), math.sin(math.rad(ang or 0))
  local pts = {}
  local corners = { { h - r, h - r, 0 }, { -(h - r), h - r, 90 }, { -(h - r), -(h - r), 180 }, { h - r, -(h - r), 270 } }
  for _, c in ipairs(corners) do
    for k = 0, 3 do
      local a = math.rad(c[3] + k * 30)
      local x, y = c[1] + r * math.cos(a), c[2] + r * math.sin(a)
      pts[#pts + 1] = cx + x * ca - y * sa
      pts[#pts + 1] = cy + x * sa + y * ca
    end
  end
  return pts
end

local function die(g, cx, cy, s, v, ang, inv, shadow)
  ang = ang or 0
  if shadow ~= false then
    g:polygon(rounded_square(cx + s * 0.06, cy + s * 0.08, s, ang), { fill = 15 })
  end
  g:polygon(rounded_square(cx, cy, s, ang), { fill = inv and 15 or 0 })
  g:polygon(rounded_square(cx, cy, s, ang), { fill = false, color = 15, line_width = s >= 60 and 3 or 2 })
  local ca, sa = math.cos(math.rad(ang)), math.sin(math.rad(ang))
  local d, pr = s * 0.26, math.max(3, s * 0.095)
  for _, p in ipairs(PIPS[v] or {}) do
    local x, y = p[1] * d, p[2] * d
    g:circle(cx + x * ca - y * sa, cy + x * sa + y * ca, pr, { fill = inv and 0 or 15 })
  end
end

local function cup(g, cx, cy, s, mode)
  -- Dice cup: ridged trapezoid; mode: "stand" | "shake" | "slam"
  local w1, w2, h = s * 0.62, s * 0.9, s
  local ang = (mode == "shake") and -16 or 0
  local function rot(x, y)
    local a = math.rad(ang)
    return cx + x * math.cos(a) - y * math.sin(a), cy + x * math.sin(a) + y * math.cos(a)
  end
  -- Points: narrow end (w1) at "top", wide end (w2) at "bot".
  -- Standing/shaking: opening (wide) on top. Slamming: flipped, opening down on the table.
  local top, bot = h / 2, -h / 2
  if mode == "slam" then top, bot = -h / 2, h / 2 end
  local pts = {}
  for _, p in ipairs({ { -w1 / 2, top }, { w1 / 2, top }, { w2 / 2, bot }, { -w2 / 2, bot } }) do
    local x, y = rot(p[1], p[2])
    pts[#pts + 1] = x; pts[#pts + 1] = y
  end
  g:polygon(pts, { fill = 15 })
  for k = 1, 3 do
    local t = k / 4
    local yy = top + (bot - top) * t
    local ww = (w1 + (w2 - w1) * t) / 2 - 8
    local x1, y1 = rot(-ww, yy)
    local x2, y2 = rot(ww, yy)
    g:line(x1, y1, x2, y2, { color = 0, line_width = 2 })
  end
  if mode == "slam" then
    local by = cy + h / 2 + 10
    for k = -3, 3 do
      local x = cx + k * w2 * 0.22
      g:line(x, by, x + k * 10, by + 18 + math.abs(k) * 2, { color = 15, line_width = 3 })
    end
    g:line(cx - w2 * 0.75, cy + h / 2 + 2, cx + w2 * 0.75, cy + h / 2 + 2, { color = 15, line_width = 3 })
  elseif mode == "shake" then
    for k = 1, 3 do
      local x = cx + w2 * 0.62 + k * 9
      g:arc(x - 30, cy - 10, 30 + k * 10, -40, 40, { color = 15, line_width = 2 })
    end
  end
end

local function card(g, x, y, w, h)
  g:rect(x + 5, y + 6, w, h, { radius = 18, fill = 15 })
  g:rect(x, y, w, h, { radius = 18, fill = 0, color = 15, line_width = 4 })
end

-- ------------------------------------------------------------------ Menu
local MODES = { { 1, "You vs. CPU" }, { 2, "2" }, { 3, "3" }, { 4, "4" }, { 5, "5" } }

local function switch(g, x, y, w, label, note, on, act)
  local h = 58
  g:text(x, y + 4, w - 90, 30, label, { font = F(22, true) })
  if note then g:text(x, y + 32, w - 90, 24, note, { font = F(17) }) end
  local sx, sy = x + w - 74, y + 12
  g:rect(sx, sy, 70, 36, { radius = 18, fill = on and 15 or 0, color = 15, line_width = 3 })
  g:circle(on and (sx + 52) or (sx + 18), sy + 18, 12, { fill = on and 0 or 15 })
  zone(x, y, w, h, act)
  return h
end

local function draw_title(g, x, y, w, h)
  g:rect(x, y, w, h, { fill = 15 })
  local big = F(88, true)
  local th = big.height
  local ds = LAND and math.min(64, w / 6) or 50
  -- Block: number, subtitle, dice – centered together
  local block = th + 30 + 24 + ds
  local top = y + math.max(10, (h - 30 - block) / 2)
  g:text(x, top, w, th, "10,000", { font = big, align = "center", color = 0 })
  g:text(x, top + th, w, 30, "THE DICE GAME", { font = F(19, true), align = "center", color = 0 })
  local by = top + th + 30 + 24 + ds / 2
  die(g, x + w / 2 - ds * 1.6, by, ds, 1, -14, false, false)
  die(g, x + w / 2, by + 6, ds, 5, 9, false, false)
  die(g, x + w / 2 + ds * 1.6, by - 2, ds, 1, 21, false, false)
  g:text(x, y + h - 30, w, 24, "atomlabor.de", { font = F(15, true), align = "center", color = 0 })
end

local function draw_menu(g)
  local s = settings()
  local px, py, pw, ph
  if LAND then
    draw_title(g, 0, 0, 330, H)
    px, py, pw = 360, 22, W - 360 - 26
  else
    draw_title(g, 0, 0, W, 300)
    px, py, pw = 26, 320, W - 52
  end
  g:text(px, py, pw, 28, "PLAYERS", { font = F(15, true) })
  py = py + 26
  local segw = math.floor((pw - 8 * 4) / 6)
  local x = px
  for i, m in ipairs(MODES) do
    local w = (i == 1) and segw * 2 or segw
    local on = s.mode == m[1]
    g:rect(x, py, w, 52, { radius = 10, fill = on and 15 or 0, color = 15, line_width = 3 })
    g:text(x, py, w, 52, m[2], { font = F(22, true), align = "center", valign = "middle", color = on and 0 or 15 })
    zone(x, py, w, 52, function() s.mode = m[1]; C:invalidate() end)
    x = x + w + 8
  end
  py = py + 60
  local desc = s.mode == 1 and "You against the computer" or (s.mode .. " players on one device")
  g:text(px, py, pw, 24, desc, { font = F(17) })
  py = py + 34
  py = py + switch(g, px, py, pw, "Prove triples", "Roll again after three or more of a kind", s.prove,
    function() s.prove = not s.prove; C:invalidate() end) + 4
  py = py + switch(g, px, py, pw, "350 to enter", "First bank needs at least 350", s.entry,
    function() s.entry = not s.entry; C:invalidate() end) + 4
  py = py + switch(g, px, py, pw, "Carry over dice", "Build on the previous player's leftover dice", s.takeover,
    function() s.takeover = not s.takeover; C:invalidate() end) + 10
  local g0 = game()
  local resume = g0 and g0.phase ~= "win"
  local bh = 56
  local by = LAND and (H - bh - 20) or (H - bh - 30)
  if resume then
    local w3 = math.floor((pw - 20) / 3)
    button(g, px, by, w3 + 30, bh, "Resume", "primary", true, function() view = "game"; focus = 1; if cur().cpu then schedule_cpu(900) end; C:invalidate("full") end)
    button(g, px + w3 + 40, by, w3 - 5, bh, "New", nil, true, new_game)
    button(g, px + 2 * w3 + 45, by, w3 - 25, bh, "Rules", nil, true, function() view = "rules"; rules_page = 1; focus = 1; C:invalidate() end, 19)
  else
    local w2 = math.floor((pw - 12) * 0.62)
    button(g, px, by, w2, bh, "New Game", "primary", true, new_game)
    button(g, px + w2 + 12, by, pw - w2 - 12, bh, "Rules", nil, true, function() view = "rules"; rules_page = 1; focus = 1; C:invalidate() end)
  end
end

-- ------------------------------------------------------------------ Rules
local RULES = {
  "# Goal",
  "Reach exactly 10,000 points. First to get there wins.",
  "# Your Turn",
  "Tap the cup or shake the Sticky: the cup slams down and the dice land. You can also shake to roll again.",
  "Set aside at least one scoring die. Then decide: roll the remaining dice or bank your points and end your turn.",
  "Every roll must score. Otherwise it is a farkle and all points from the turn are lost.",
  "# Scoring",
  "A single 1 = 100. A single 5 = 50.",
  "Three of a kind = face value × 100, three 1s = 1,000.",
  "Each extra matching die doubles it: four 5s = 1,000, five 1s = 4,000.",
  "Straight 1-2-3-4-5 or 2-3-4-5-6 = 1,000.",
  "Sets and straights only count when rolled in a single throw.",
  "# Special Cases",
  "Hot dice (all five scored): all five go back in the cup and you keep your points. You must roll again and score before banking.",
  "A straight must be confirmed: roll all five again and score.",
  "Bust: if every scoring option pushes you over 10,000, the turn is lost.",
  "# Menu Options",
  "Prove triples: after three or more of a kind, you must roll again before banking.",
  "350 to enter: your first bank must be at least 350 points.",
  "Carry over dice: after a player banks, the next player may build on the remaining dice and points or start fresh with five dice. If you carry over, you must roll at least once.",
  "# Controls",
  "Tap, or use Up/Down and OK. Long-press OK to go back.",
  "Swipe down from the top edge for the menu bar (Exit app, Home, Refresh).",
}

local function rules_layout(w, h)
  local fb, ft = F(24, true), F(19)
  local pages, cur_p, y = {}, {}, 0
  local function push(item, hh)
    if y + hh > h and #cur_p > 0 then pages[#pages + 1] = cur_p; cur_p, y = {}, 0 end
    cur_p[#cur_p + 1] = item; y = y + hh
  end
  local pending = nil
  for _, l in ipairs(RULES) do
    if l:sub(1, 2) == "# " then
      pending = { head = l:sub(3) }
    else
      local lines = ft:layout(l, w)
      local hh = #lines * (ft.height + 3) + 10
      if pending then
        local hh0 = fb.height + 18
        if y + hh0 + hh > h and #cur_p > 0 then pages[#pages + 1] = cur_p; cur_p, y = {}, 0 end
        cur_p[#cur_p + 1] = pending; y = y + hh0
        pending = nil
      end
      push({ lines = lines }, hh)
    end
  end
  if #cur_p > 0 then pages[#pages + 1] = cur_p end
  return pages, fb, ft
end

local function header(g, title, right_label, right_act)
  g:rect(0, 0, W, 56, { fill = 15 })
  g:text(16, 0, 60, 56, "‹", { font = F(40, true), color = 0, valign = "middle" })
  zone(0, 0, 220, 56, function() view = "menu"; focus = 1; C:invalidate() end)
  g:text(52, 0, W - 260, 56, title, { font = F(24, true), color = 0, valign = "middle" })
  if right_label then
    g:text(W - 230, 0, 214, 56, right_label, { font = F(19, true), color = 0, valign = "middle", align = "right" })
    if right_act then zone(W - 230, 0, 230, 56, right_act) end
  end
end

local function draw_rules(g)
  local m = 28
  local pages, fb, ft = rules_layout(W - 2 * m, H - 56 - 90)
  rules_page = math.max(1, math.min(rules_page, #pages))
  header(g, "How to play", rules_page .. " / " .. #pages)
  local y = 56 + 18
  for _, it in ipairs(pages[rules_page]) do
    if it.head then
      g:text(m, y + 6, W - 2 * m, fb.height, it.head, { font = fb })
      y = y + fb.height + 18
    else
      for _, l in ipairs(it.lines) do
        g:text(m, y, l, { font = ft })
        y = y + ft.height + 3
      end
      y = y + 10
    end
  end
  local bw = 170
  button(g, m, H - 70, bw, 52, "Back", nil, rules_page > 1, rules_page > 1 and function() rules_page = rules_page - 1; C:invalidate() end or nil)
  if rules_page < #pages then
    button(g, W - m - bw, H - 70, bw, 52, "Next", "primary", true, function() rules_page = rules_page + 1; C:invalidate() end)
  else
    button(g, W - m - bw, H - 70, bw, 52, "Done", "primary", true, function() view = "menu"; focus = 1; C:invalidate() end)
  end
end

-- ------------------------------------------------------------------ Game board
local function draw_players(g, x, y, w, h, cols)
  local gm = game()
  local n = #gm.players
  cols = cols or 1
  local rows = (n + cols - 1) // cols
  local cw = (w - (cols - 1) * 10) // cols
  local rh = math.min(78, math.floor((h - (rows - 1) * 8) / rows))
  for i, p in ipairs(gm.players) do
    local rx = x + ((i - 1) % cols) * (cw + 10)
    local ry = y + ((i - 1) // cols) * (rh + 8)
    local act = i == gm.cur and gm.phase ~= "win"
    g:rect(rx, ry, cw, rh, { radius = 12, fill = act and 15 or 0, color = 15, line_width = 2 })
    local fg = act and 0 or 15
    local out = gm.opts.entry and not p.on
    if rh >= 64 then
      local nf = F(22, true)
      g:text(rx + 14, ry + 8, cw - 28, nf.height, p.name, { font = nf, color = fg })
      local sf = F(28, true)
      g:text(rx + 14, ry + rh - sf.height - 12, cw - 28, sf.height, fmt(p.total), { font = sf, color = fg, align = "right" })
      if out then g:text(rx + 14, ry + rh - 32, cw - 100, 22, "not on board", { font = F(15), color = fg }) end
    else
      local sf = F(24, true)
      local sw = sf:measure(fmt(p.total))
      g:text(rx + 14, ry, cw - 40 - sw, rh - 6, p.name .. (out and "  · out" or ""), { font = F(19, true), color = fg, valign = "middle" })
      g:text(rx + 14, ry, cw - 28, rh - 6, fmt(p.total), { font = sf, color = fg, align = "right", valign = "middle" })
    end
    -- Progress toward 10,000
    local bw = cw - 28
    local fill = math.floor(bw * math.min(1, p.total / GOAL))
    g:rect(rx + 14, ry + rh - 10, bw, 6, { radius = 3, color = fg, line_width = 1 })
    if fill > 0 then g:rect(rx + 14, ry + rh - 10, fill, 6, { radius = 3, fill = fg }) end
  end
end

local function die_positions(n, x, y, w, h, s)
  local pos = {}
  local gap = math.min(28, (w - n * s) / (n + 1))
  local total = n * s + (n - 1) * gap
  local x0 = x + (w - total) / 2 + s / 2
  for i = 1, n do
    local wob = ((i * 37) % 5 - 2) * 6
    pos[i] = { x0 + (i - 1) * (s + gap), y + h / 2 + wob }
  end
  return pos
end

local function draw_table(g, x, y, w, h)
  local gm = game()
  local p = gm.players[gm.cur]
  -- set-aside dice
  local ks = 40
  local ky = y + 6
  if #gm.kept > 0 or gm.took_over then
    g:text(x, ky, 200, 20, gm.took_over and "CARRIED OVER" or "SET ASIDE", { font = F(15, true) })
    local kx = x
    for i, v in ipairs(gm.kept) do
      die(g, kx + ks / 2 + (i - 1) * (ks + 8), ky + 26 + ks / 2, ks, v, 0, true, false)
    end
  end
  local s = LAND and 92 or 80
  local ay, ah = y + 78, h - 78 - 96
  local cx, cy = x + w / 2, ay + ah / 2

  if gm.phase == "cup" or gm.phase == "offer" or gm.phase == "anim" then
    if anim == "shake" then
      cup(g, cx, cy - 10, 150, "shake")
    elseif anim == "slam" then
      cup(g, cx, cy, 150, "slam")
    else
      cup(g, cx, cy, 150, "stand")
      if gm.phase == "cup" then
        local label = p.cpu and "Computer is rolling …" or (gm.dice_n .. (gm.dice_n == 1 and " die" or " dice") .. " in cup · tap or shake")
        g:text(x, cy + 92, w, 26, label, { font = F(19, true), align = "center" })
        if not p.cpu then zone(x, ay, w, ah + 40, roll) end
      end
    end
  elseif gm.phase == "pick" or gm.phase == "farkle" then
    local pos = die_positions(#gm.throw, x, ay, w, ah, s)
    for i, v in ipairs(gm.throw) do
      local sel = gm.sel[i]
      local ang = sel and 0 or (seed_angles[i] or ((i * 53) % 31 - 15))
      local dy = sel and -16 or 0
      die(g, pos[i][1], pos[i][2] + dy, s, v, ang, sel)
      if gm.phase == "pick" and not p.cpu then
        zone(pos[i][1] - s / 2 - 8, ay, s + 16, ah, function() toggle_die(i) end)
      end
    end
  end

  -- Overlays
  if gm.phase == "offer" and gm.offer then
    local cw, ch = math.min(w - 20, 470), 200
    local ox, oy = x + (w - cw) / 2, ay + (ah - ch) / 2
    card(g, ox, oy, cw, ch)
    g:text(ox + 20, oy + 16, cw - 40, 30, (gm.offer.from == "You" and "You banked" or (gm.offer.from .. " banked")), { font = F(19), align = "center" })
    g:text(ox + 20, oy + 46, cw - 40, 40, fmt(gm.offer.pts) .. " points · " .. gm.offer.n .. (gm.offer.n == 1 and " die" or " dice"),
      { font = F(28, true), align = "center" })
    if not p.cpu then
      local bw = (cw - 60) / 2
      button(g, ox + 20, oy + ch - 76, bw, 56, "Carry over", "primary", true, function() accept_offer(true) end, 19)
      button(g, ox + 40 + bw, oy + ch - 76, bw, 56, "Fresh 5", nil, true, function() accept_offer(false) end, 19)
    else
      g:text(ox + 20, oy + ch - 60, cw - 40, 30, "Computer is thinking …", { font = F(19), align = "center" })
    end
  elseif gm.phase == "farkle" and gm.msg then
    local cw, ch = math.min(w - 20, 440), 150
    local ox, oy = x + (w - cw) / 2, ay + (ah - ch) / 2
    card(g, ox, oy, cw, ch)
    g:text(ox, oy + 18, cw, 60, gm.msg.title, { font = F(40, true), align = "center" })
    g:text(ox + 16, oy + 86, cw - 32, 50, gm.msg.sub, { font = F(19), align = "center", wrap = true })
  elseif gm.phase == "written" and gm.msg then
    local cw, ch = math.min(w - 20, 440), 170
    local ox, oy = x + (w - cw) / 2, ay + (ah - ch) / 2
    -- Sunburst card (clipped to table area)
    g:clip(x, ay - 10, w, ah + 10)
    for k = 0, 11 do
      local a1, a2 = math.rad(k * 30), math.rad(k * 30 + 12)
      local r = 260
      g:polygon({ ox + cw / 2, oy + ch / 2, ox + cw / 2 + r * math.cos(a1), oy + ch / 2 + r * math.sin(a1) * 0.55,
                  ox + cw / 2 + r * math.cos(a2), oy + ch / 2 + r * math.sin(a2) * 0.55 }, { fill = 15 })
    end
    g:unclip()
    card(g, ox, oy, cw, ch)
    g:text(ox, oy + 12, cw, 26, "BANKED", { font = F(19, true), align = "center" })
    g:text(ox, oy + 40, cw, 70, gm.msg.title, { font = F(56, true), align = "center" })
    g:text(ox + 16, oy + 116, cw - 32, 40, gm.msg.sub, { font = F(19), align = "center" })
  end

  -- bottom bar: turn score + buttons
  local by = y + h - 76
  g:line(x, by - 12, x + w, by - 12, { color = 15, line_width = 2 })
  local info = (gm.phase == "pick") and sel_info() or nil
  local bw = LAND and 170 or 150
  local tvw = (gm.phase == "pick" and not p.cpu) and (w - 2 * bw - 12 - 14) or w
  g:text(x, by - 4, 200, 20, "TURN", { font = F(15, true) })
  local tv = fmt(gm.turn)
  if info and info.pts > 0 and (info.state == "ok") then tv = tv .. " +" .. fmt(info.pts) end
  local tf = F(32, true)
  if tf:measure(tv) > tvw then tf = F(24, true) end
  g:text(x, by + 16, tvw, tf.height, tv, { font = tf })
  local status
  if hint then status = hint
  elseif gm.phase == "pick" and not p.cpu then
    if info.state == "none" then status = "Tap the dice you want to keep"
    elseif info.state == "invalid" then status = "This selection doesn't score"
    elseif info.state == "over" then status = "That would go over 10,000"
    elseif info.entry_missing then status = "Need 350 to get on the board"
    elseif info.hot then status = "Hot dice! Roll all five again"
    elseif info.kind == "straight" then status = "Straight! Roll again to confirm"
    elseif info.must_roll then status = "Prove the set: roll again"
    end
  elseif gm.phase == "pick" and p.cpu then status = "Computer is choosing …"
  end
  if gm.must_roll and gm.phase == "cup" and not status then
    status = gm.took_over and "Carried over: roll first, then bank" or "Roll first, then bank"
  end
  if status and gm.phase ~= "farkle" and gm.phase ~= "written" and gm.phase ~= "offer" then
    g:text(x, ay + ah - 30, w, 26, status, { font = F(17, true), align = "center" })
  end
  if gm.phase == "pick" and not p.cpu then
    local can_roll = info.state == "ok"
    local can_bank = info.state == "ok" and info.can_bank
    button(g, x + w - 2 * bw - 12, by, bw, 60, "Roll", (not can_bank) and "primary" or nil, can_roll, can_roll and roll or nil)
    button(g, x + w - bw, by, bw, 60, "Bank", "primary", can_bank, can_bank and bank or nil)
  end
end

local function draw_win(g)
  local gm = game()
  local p = gm.players[gm.winner]
  g:rect(0, 0, W, H, { fill = 0 })
  local cx, cy = W / 2, H / 2 - 20
  for k = 0, 17 do
    local a1, a2 = math.rad(k * 20), math.rad(k * 20 + 9)
    local r = math.max(W, H)
    g:polygon({ cx, cy, cx + r * math.cos(a1), cy + r * math.sin(a1), cx + r * math.cos(a2), cy + r * math.sin(a2) }, { fill = 15 })
  end
  local cw, ch = math.min(W - 60, 520), 250
  local ox, oy = (W - cw) / 2, cy - ch / 2
  card(g, ox, oy, cw, ch)
  g:text(ox, oy + 18, cw, 30, "EXACTLY 10,000", { font = F(19, true), align = "center" })
  g:text(ox + 20, oy + 50, cw - 40, 80, p.name, { font = F(56, true), align = "center" })
  g:text(ox, oy + 128, cw, 40, p.cpu and "wins!" or (p.name == "You" and "win!" or "wins!"), { font = F(28, true), align = "center" })
  g:text(ox, oy + 172, cw, 24, "after " .. (gm.rounds or 1) .. ((gm.rounds or 1) == 1 and " round" or " rounds"), { font = F(17), align = "center" })
  for i = 1, 5 do
    local x = ox + 40 + (i - 1) * (cw - 80) / 4
    die(g, x, oy + ch + 6, 36, ({ 1, 5, 1, 5, 1 })[i], (i * 17) % 40 - 20, false, false)
  end
  local bw = 200
  local by = H - 78
  g:rect(W / 2 - bw - 20, by - 6, 2 * bw + 40, 70, { radius = 14, fill = 0 })
  button(g, W / 2 - bw - 10, by, bw, 56, "New Game", "primary", true, new_game)
  button(g, W / 2 + 10, by, bw, 56, "Menu", nil, true, function() C.state.game = nil; view = "menu"; focus = 1; C:invalidate("full") end)
end

local function draw_game(g)
  local gm = game()
  if not gm then view = "menu"; return draw_menu(g) end
  if gm.phase == "win" then return draw_win(g) end
  local p = gm.players[gm.cur]
  header(g, "10,000", p.name == "You" and "Your turn" or ((p.cpu and "Computer" or p.name) .. "'s turn"))
  if LAND then
    draw_players(g, 16, 72, 220, H - 72 - 16)
    draw_table(g, 256, 66, W - 256 - 18, H - 66 - 12)
  else
    local n = #gm.players
    local cols = n >= 3 and 2 or 1
    local rows = (n + cols - 1) // cols
    local ph = rows * 78 + (rows - 1) * 8
    draw_players(g, 16, 70, W - 32, ph, cols)
    draw_table(g, 16, 70 + ph + 10, W - 32, H - 70 - ph - 20)
  end
end

-- ------------------------------------------------------------------ Lifecycle
function on_load(ctx)
  C = ctx
  if ctx.motion then ctx.motion:enable(true) end
  settings()
  local g = game()
  if g then
    if g.phase == "anim" then g.phase = "pick" end
    if g.phase == "farkle" or g.phase == "written" then
      g.msg = nil
      next_player()
    end
    view = "menu"
  end
end

function on_draw(ctx, g)
  C = ctx
  W, H = ctx.screen.width, ctx.screen.height
  LAND = W >= H
  zones = {}
  if view == "game" then draw_game(g)
  elseif view == "rules" then draw_rules(g)
  else draw_menu(g) end
  -- Focus ring for button navigation
  if keymode then
    local fz = {}
    for _, z in ipairs(zones) do if z.focusable then fz[#fz + 1] = z end end
    if #fz > 0 then
      focus = ((focus - 1) % #fz) + 1
      local z = fz[focus]
      g:rect(z.x - 5, z.y - 5, z.w + 10, z.h + 10, { radius = 14, color = 15, line_width = 3 })
    end
  end
end

local function hit(x, y)
  for i = #zones, 1, -1 do
    local z = zones[i]
    if x >= z.x and x < z.x + z.w and y >= z.y and y < z.y + z.h then return z end
  end
end

-- Shake: rolls just like the button (cup or roll again with current selection)
local function shake()
  if view ~= "game" then return false end
  local g = game()
  if not g or cur().cpu then return false end
  if g.phase == "cup" then roll(); return true end
  if g.phase == "pick" then
    local info = sel_info()
    if info.state == "ok" and info.can_roll then roll(); return true end
    local reasons = { none = "Set aside scoring dice first, then shake", invalid = "This selection doesn't score",
                      over = "That would go over 10,000" }
    set_hint(reasons[info.state] or "Cannot roll right now", 2200)
    C:invalidate()
    return true
  end
  return false
end

function on_input(ctx, ev)
  C = ctx
  if ev.type == "key" and ev.key == "shake" then
    if ev.phase == "down" then shake() end
    return true
  end
  if ev.type == "pointer" then
    if ev.phase == "up" and (ev.gesture == "tap" or ev.gesture == "long" or ev.gesture == nil) then
      if keymode then keymode = false; ctx:invalidate() end
      local z = hit(ev.x, ev.y)
      if z and z.act then z.act() end
      return true
    end
    return true
  end
  if ev.type == "key" and ev.phase == "up" then
    if ev.key == "back" then
      if view ~= "menu" then
        if cpu_timer then C:cancel(cpu_timer); cpu_timer = nil end
        view = "menu"; focus = 1; ctx:invalidate()
        return true
      end
      return false
    end
    local fz = {}
    for _, z in ipairs(zones) do if z.focusable then fz[#fz + 1] = z end end
    if ev.key == "up" or ev.key == "left" then
      keymode = true; focus = focus - 1; if focus < 1 then focus = #fz end; ctx:invalidate()
    elseif ev.key == "down" or ev.key == "right" then
      keymode = true; focus = focus + 1; if focus > #fz then focus = 1 end; ctx:invalidate()
    elseif ev.key == "ok" then
      if not keymode then keymode = true; ctx:invalidate(); return true end
      local z = fz[focus]
      if z and z.act then z.act() end
      ctx:invalidate()
    end
    return true
  end
  return false
end

function on_leave(ctx)
  if cpu_timer then ctx:cancel(cpu_timer); cpu_timer = nil end
  local g = game()
  if g and g.phase == "anim" then g.phase = "pick" end
end
