-- Wi-Fi – scan for and save networks, e.g., a phone hotspot while traveling.
-- The Sticky remembers up to 8 networks in addition to the home network from setup and
-- automatically connects to the strongest known network in range.
-- atomlabor.de

local C
local zones = {}
local view = "list"       -- list | net | ha
local networks = {}       -- scan results
local done = false
local scanned = false
local page = 1
local sel = nil           -- selected network {ssid, secure, saved, rssi}
local message = nil
local poll = nil

local function zone(x, y, w, h, fn) zones[#zones + 1] = { x = x, y = y, w = w, h = h, fn = fn } end

local function signal_bars(g, x, y, rssi, c)
  local bars = rssi >= -55 and 4 or rssi >= -65 and 3 or rssi >= -75 and 2 or 1
  for i = 1, 4 do
    local bh = 6 + i * 5
    local bx = x + (i - 1) * 8
    if i <= bars then g:rect(bx, y + 26 - bh, 6, bh, { fill = true, color = c })
    else g:rect(bx, y + 26 - bh, 6, bh, { color = c }) end
  end
end

local function poll_results()
  local f, l = C.wifi.results()
  done = f
  networks = l or {}
  if not done then
    poll = C:after(1000, function(ctx) poll_results(); ctx:invalidate() end)
  else
    poll = nil
  end
end

local function scan()
  if poll then C:cancel(poll) end
  C.wifi.scan()
  scanned = true
  done = false
  page = 1
  poll = C:after(1500, function(ctx) poll_results(); ctx:invalidate() end)
end

local function button(g, x, y, w, h, text, fn, dark)
  g:rect(x, y, w, h, { radius = 12, line_width = 2, fill = dark and true or nil })
  g:text(x, y, w, h, text, { font = C.fonts:size(20, { bold = true }), align = "center", valign = "middle", color = dark and 0 or 15 })
  zone(x, y, w, h, fn)
end

local function save_network(ssid, pw)
  local ok, err = C.wifi:save(ssid, pw)
  if ok then
    message = "\"" .. ssid .. "\" saved. If it is in range and no other known network is connected, the Sticky will switch to it."
  else
    message = "Not saved: " .. tostring(err)
  end
  view = "list"
  poll_results()
end

local function ask_password(ssid)
  C.input:text({ title = "Wi-Fi Password", hint = "for \"" .. ssid .. "\" (8 to 63 chars)", secret = true, max_bytes = 63, ok_label = "OK" },
    function(ctx, pw)
      if pw then save_network(ssid, pw) end
      ctx:invalidate()
    end)
end

local function ask_hidden()
  C.input:text({ title = "Network Name (SSID)", max_bytes = 32, no_caps = true, ok_label = "Next" },
    function(ctx, ssid)
      if ssid and ssid ~= "" then ask_password(ssid) end
      ctx:invalidate()
    end)
end

local function rssi_label(r)
  if not r or r == 0 then return "" end
  if r >= -55 then return "Excellent"
  elseif r >= -67 then return "Good"
  elseif r >= -76 then return "Fair"
  else return "Weak" end
end

local function draw_status(g, W, m, y)
  local st = C.wifi.status() or {}
  local h = 86
  g:rect(m, y, W - 2 * m, h, { radius = 14, line_width = 3 })
  local bf = C.fonts:size(24, { bold = true })
  local sf = C.fonts:size(17)
  if st.enabled == false then
    g:text(m + 16, y + 10, W - 2 * m - 32, 30, "Wi-Fi is off", { font = bf })
    g:text(m + 16, y + 48, W - 2 * m - 32, 24, "Turn it on here or in the top bar", { font = sf })
  elseif st.connected then
    local q = rssi_label(st.rssi)
    local mode = st.power_save and "Power Save" or "Max Power"
    local info = (st.ip and ("IP " .. st.ip .. " · ") or "") .. tostring(st.rssi or "?") .. " dBm" .. (q ~= "" and (" (" .. q .. ")") or "") .. " · " .. mode
    g:text(m + 16, y + 10, W - 2 * m - 80, 30, "Connected: " .. (st.ssid or "?"), { font = bf })
    g:text(m + 16, y + 48, W - 2 * m - 80, 24, info, { font = sf })
    signal_bars(g, W - m - 52, y + 28, st.rssi or -90, 15)
  else
    g:text(m + 16, y + 10, W - 2 * m - 32, 30, "Not connected", { font = bf })
    g:text(m + 16, y + 48, W - 2 * m - 32, 24, "searching for known networks…", { font = sf })
  end
  return y + h
end

-- ---------- Home Assistant remote access
local function edit_ha_url()
  local cfg = C.ha.config() or {}
  C.input:text({ title = "Home Assistant URL", text = cfg.url ~= "" and cfg.url or "https://", max_bytes = 120,
                 no_caps = true, hint = "e.g. https://homeassistant.example.com", ok_label = "OK" },
    function(ctx, t)
      if t then
        C.ha:set("url", t)
        message = "URL saved."
      end
      ctx:invalidate()
    end)
end

local function enter_ha_token()
  C.input:text({ title = "Long-Lived Access Token", secret = true, max_bytes = 400, no_caps = true,
                 hint = "Home Assistant → Profile → Security → Long-Lived Access Tokens", ok_label = "OK" },
    function(ctx, t)
      if t and #t > 20 then
        C.ha:set("token", t)
        message = "Token saved."
      elseif t then
        message = "That is too short for a token."
      end
      ctx:invalidate()
    end)
end

local function load_ha_token_sd()
  if not C.sd:available() then message = "No SD card found."; return end
  local t, err = C.sd:read("/ha_token.txt")
  if not t then message = "No ha_token.txt file found on the SD card."; return end
  t = t:gsub("%s+", "")
  if #t < 20 then message = "ha_token.txt does not contain a valid token."; return end
  C.ha:set("token", t)
  C.sd:remove("/ha_token.txt")
  message = "Token imported from SD card; the file has been deleted."
end

local function draw_ha(g, W, H)
  local m = 12
  button(g, m, m, 130, 48, "‹ Wi-Fi", function() view = "list"; message = nil end)
  g:text(m + 146, m, W - 2 * m - 146, 48, "Home Assistant Remote", { font = C.fonts:size(24, { bold = true }), valign = "middle" })
  local cfg = C.ha.config() or {}
  local sf = C.fonts:size(19)
  local bf = C.fonts:size(22, { bold = true })
  local y = m + 64
  g:text(m, y, W - 2 * m, 72,
    "When the Sticky is away from your home network, it fetches values and sends commands via this URL. " ..
    "A long-lived access token is required.", { font = sf, wrap = true })
  y = y + 80
  local zw = W - 2 * m
  g:rect(m, y, zw, 60, { radius = 12, line_width = 2 })
  g:text(m + 14, y + 6, "URL", { font = C.fonts:size(15) })
  g:text(m + 14, y + 26, zw - 28, 28, cfg.url ~= "" and cfg.url or "none yet", { font = bf })
  zone(m, y, zw, 60, edit_ha_url)
  y = y + 70
  g:rect(m, y, zw, 60, { radius = 12, line_width = 2 })
  g:text(m + 14, y + 6, "Token", { font = C.fonts:size(15) })
  g:text(m + 14, y + 26, zw - 28, 28, cfg.token and "saved" or "missing", { font = bf })
  y = y + 70
  g:text(m, y, zw, 28, "Status: " .. (cfg.status or "?"), { font = C.fonts:size(19, { bold = true }) })
  y = y + 34
  if message then g:text(m, y, zw, 46, message, { font = C.fonts:size(17, { bold = true }), wrap = true }); end
  local by = H - m - 56
  local bw = (W - 2 * m - 10) // 2
  button(g, m, by, bw, 56, "Token from SD Card", load_ha_token_sd, true)
  button(g, m + bw + 10, by, bw, 56, "Enter Token", enter_ha_token)
end

local function draw_list(g, W, H)
  local m = 12
  g:text(m, m + 4, "Wi-Fi", { font = C.fonts:size(28, { bold = true }) })
  local bw = W > H and 170 or 140
  button(g, W - m - bw, m, bw, 48, done and "Rescan" or "scanning…", scan)
  button(g, W - m - 2 * bw - 10, m, bw, 48, "Hidden", ask_hidden)
  local y = draw_status(g, W, m, m + 60) + 10
  local st = C.wifi.status() or {}
  do
    local cfg = C.ha.config() or {}
    local hf = C.fonts:size(17, { bold = true })
    local ps_w = W > 500 and 196 or 162
    local ha_w = W - 2 * m - ps_w - 8
    g:rect(m, y, ha_w, 40, { radius = 10, line_width = 2 })
    g:text(m + 14, y, ha_w - 28, 40, "HA Remote: " .. (cfg.status or "?") .. "  ›",
      { font = hf, valign = "middle" })
    zone(m, y, ha_w, 40, function() view = "ha"; message = nil end)
    local is_ps = st.power_save and true or false
    g:rect(m + ha_w + 8, y, ps_w, 40, { radius = 10, line_width = 2, fill = not is_ps and true or nil })
    g:text(m + ha_w + 8, y, ps_w, 40, is_ps and "Power Save" or "Max Power (20dBm)",
      { font = C.fonts:size(15, { bold = true }), align = "center", valign = "middle", color = not is_ps and 0 or 15 })
    zone(m + ha_w + 8, y, ps_w, 40, function()
      local next_ps = not is_ps
      C.wifi:set_power_save(next_ps)
      message = next_ps and "Power Save enabled (lower draw, slower Wi-Fi)." or "Max Power enabled (best signal & speed)."
    end)
    y = y + 50
  end
  if st.enabled == false then
    button(g, m, y, W - 2 * m, 56, "Turn on Wi-Fi", function()
      C.wifi:enable(true)
      C:after(4000, function(ctx) scan(); ctx:invalidate() end)
    end, true)
    return
  end
  if message then
    local mf = C.fonts:size(17, { bold = true })
    local _, n = g:text(m + 4, y, W - 2 * m - 8, 46, message, { font = mf, wrap = true })
    y = y + 50
  end
  local rh = 64
  local footer_h = 40
  local per_page = math.max(1, (H - y - footer_h) // (rh + 6))
  local pages = math.max(1, (#networks + per_page - 1) // per_page)
  if page > pages then page = pages end
  if #networks == 0 then
    g:text(m, y + 10, W - 2 * m, 40, done and scanned and "No networks found." or "Scanning…", { font = C.fonts:size(22) })
  end
  local tf = C.fonts:size(22, { bold = true })
  local sf = C.fonts:size(15)
  for k = 1, per_page do
    local n = networks[(page - 1) * per_page + k]
    if not n then break end
    local ny = y + (k - 1) * (rh + 6)
    g:rect(m, ny, W - 2 * m, rh, { radius = 12, line_width = n.saved and 3 or 1 })
    signal_bars(g, m + 14, ny + 18, n.rssi, 15)
    g:text(m + 60, ny + 8, W - 2 * m - 76, 28, n.ssid, { font = tf })
    local info = (n.secure and "secured" or "open") .. (n.saved and " · saved" or "")
    g:text(m + 60, ny + 38, W - 2 * m - 76, 20, info, { font = sf })
    zone(m, ny, W - 2 * m, rh, function()
      sel = n
      message = nil
      if n.saved then view = "net"
      elseif n.secure then ask_password(n.ssid)
      else save_network(n.ssid, "") end
    end)
  end
  local fy = H - footer_h + 6
  local hint = pages > 1 and string.format("Page %d/%d · swipe · ", page, pages) or ""
  g:text(m, fy, W - 2 * m, 30, hint .. "The Sticky automatically selects known networks by signal strength.",
    { font = C.fonts:size(15), align = "center", valign = "middle" })
end

local function draw_net(g, W, H)
  local m = 12
  button(g, m, m, 130, 48, "‹ Networks", function() view = "list" end)
  local n = sel or {}
  g:text(m, m + 70, W - 2 * m, 40, n.ssid or "", { font = C.fonts:size(32, { bold = true }) })
  local portal = false
  for _, s in ipairs(C.wifi.saved() or {}) do if s.ssid == n.ssid and s.portal then portal = true end end
  local st = C.wifi.status() or {}
  local txt = portal and "Home network from setup." or "Saved network."
  if st.connected and st.ssid == n.ssid then txt = txt .. " Currently connected." end
  g:text(m, m + 120, W - 2 * m, 80, txt, { font = C.fonts:size(22), wrap = true })
  local y = H - m - 60
  local bw = (W - 2 * m - 10) // 2
  button(g, m, y, bw, 56, "Change Password", function() ask_password(n.ssid) end, true)
  if portal then
    g:text(m + bw + 10, y, bw, 56, "always saved", { font = C.fonts:size(17), align = "center", valign = "middle" })
  else
    button(g, m + bw + 10, y, bw, 56, "Forget", function()
      local ok, err = C.wifi:forget(n.ssid)
      message = ok and ("\"" .. n.ssid .. "\" forgotten.") or ("Failed: " .. tostring(err))
      view = "list"
      poll_results()
    end)
  end
end

function on_draw(ctx, g)
  zones = {}
  local W, H = ctx.screen.width, ctx.screen.height
  if view == "net" then draw_net(g, W, H)
  elseif view == "ha" then draw_ha(g, W, H)
  else draw_list(g, W, H) end
end

function on_input(ctx, ev)
  if ev.type == "key" then
    if ev.phase == "up" and ev.key == "back" and view ~= "list" then view = "list"; ctx:invalidate(); return true end
    return false
  end
  if ev.type ~= "pointer" or ev.phase ~= "up" then return false end
  if view == "list" and (ev.gesture == "swipe_left" or ev.gesture == "swipe_up") then page = page + 1; ctx:invalidate(); return true end
  if view == "list" and (ev.gesture == "swipe_right" or ev.gesture == "swipe_down") then page = math.max(1, page - 1); ctx:invalidate(); return true end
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
  scan()
end
