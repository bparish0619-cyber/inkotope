-- Google & iOS / iCloud Calendar (private .ics feeds) for Parchment OS.
-- Supports both Google Calendar ("Secret address in iCal format") and Apple iCloud / iOS
-- Calendar ("Public Calendar" webcal:// or https:// link). URLs are stored strictly in
-- device NVS flash (cal_google_url, cal_icloud_url) and can be entered on-device or
-- pasted easily via http://parchment-os.local/files.

local C
local zones = {}
local view = "agenda"      -- agenda | setup
local filter = "all"       -- all | google | icloud
local setup_tab = "google" -- google | icloud
local page = 1
local events = {}          -- cached upcoming events sorted by start_key
local loading = false
local load_queue = {}
local fetch_errs = {}
local status_msg = ""
local last_sync = ""

local function zone(x, y, w, h, fn)
  zones[#zones + 1] = { x = x, y = y, w = w, h = h, fn = fn }
end

local function button(g, x, y, w, h, text, fn, dark)
  g:rect(x, y, w, h, { radius = 12, line_width = 2, fill = dark and true or nil })
  local fsize = (w < 100) and 17 or 19
  g:text(x + 4, y, w - 8, h, text, {
    font = C.fonts:size(fsize, { bold = true }),
    align = "center", valign = "middle",
    color = dark and 0 or 15,
  })
  zone(x, y, w, h, fn)
end

local function trim(s)
  return tostring(s or ""):gsub("^%s+", ""):gsub("%s+$", "")
end

local function normalize_url(u)
  u = trim(u)
  if u:lower():sub(1, 9) == "webcal://" then
    return "https://" .. u:sub(10)
  elseif u:lower():sub(1, 7) == "http://" then
    return "https://" .. u:sub(8)
  end
  return u
end

local function get_url(which)
  if not C or not C.prefs then return "" end
  return normalize_url(C.prefs:get("cal_" .. which .. "_url") or "")
end

local function set_url(which, val)
  if not C or not C.prefs then return end
  C.prefs:set("cal_" .. which .. "_url", normalize_url(val))
end

local function use_12h()
  if not C or not C.prefs then return true end
  local v = C.prefs:get("clock_12h")
  if v == "0" then return false end
  return true
end

local function local_now()
  local d = C.clock:now()
  return d
end

local function days_in_month(y, m)
  if m == 2 then
    if (y % 4 == 0 and y % 100 ~= 0) or (y % 400 == 0) then return 29 end
    return 28
  end
  if m == 4 or m == 6 or m == 9 or m == 11 then return 30 end
  return 31
end

-- Convert calendar date to Gregorian day number (exact, timezone-independent)
local function ymd_to_days(y, m, d)
  local a = (14 - m) // 12
  local yy = y + 4800 - a
  local mm = m + 12 * a - 3
  return d + (153 * mm + 2) // 5 + 365 * yy + yy // 4 - yy // 100 + yy // 400 - 32045
end

local function days_to_ymd(jd)
  local a = jd + 32044
  local b = (4 * a + 3) // 146097
  local c = a - (146097 * b) // 4
  local d = (4 * c + 3) // 1461
  local e = c - (1461 * d) // 4
  local m = (5 * e + 2) // 153
  local day = e - (153 * m + 2) // 5 + 1
  local month = m + 3 - 12 * (m // 10)
  local year = 100 * b + d - 4800 + (m // 10)
  return year, month, day
end

local function dow_name(jd)
  local names = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" }
  return names[(jd % 7) + 1]
end

local function month_name(m)
  local names = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" }
  return names[m] or ""
end

local function fmt_time(hh, mm)
  if use_12h() then
    local ap = hh >= 12 and "p" or "a"
    local h = hh % 12
    if h == 0 then h = 12 end
    return string.format("%d:%02d%s", h, mm, ap)
  end
  return string.format("%02d:%02d", hh, mm)
end

-- Approximate UTC offset in minutes by comparing local clock table to UTC epoch
local function utc_offset_min()
  local d = local_now()
  if not d or not d.epoch or d.epoch < 100000 then return 0 end
  local local_as_utc = (ymd_to_days(d.year, d.month, d.day) - 2440588) * 86400 + d.hour * 3600 + d.min * 60 + (d.sec or 0)
  local diff = local_as_utc - d.epoch
  return math.floor((diff + 30) / 60)
end

local function unescape_ics(s)
  s = tostring(s or "")
  s = s:gsub("\\n", " "):gsub("\\N", " ")
  s = s:gsub("\\,", ","):gsub("\\;", ";"):gsub("\\\\", "\\")
  return trim(s)
end

local function parse_dt(raw, tz_off_min)
  raw = trim(raw)
  local y, mo, dy, hh, mi, z = raw:match("^(%d%d%d%d)(%d%d)(%d%d)T(%d%d)(%d%d)%d%d(Z?)$")
  if y then
    y, mo, dy, hh, mi = tonumber(y), tonumber(mo), tonumber(dy), tonumber(hh), tonumber(mi)
    local jd = ymd_to_days(y, mo, dy)
    if z == "Z" and tz_off_min ~= 0 then
      local tot = jd * 1440 + hh * 60 + mi + tz_off_min
      jd = tot // 1440
      local rem = tot % 1440
      hh = rem // 60
      mi = rem % 60
      y, mo, dy = days_to_ymd(jd)
    end
    return { y = y, mo = mo, dy = dy, jd = jd, hh = hh, mi = mi, allday = false }
  end
  y, mo, dy = raw:match("^(%d%d%d%d)(%d%d)(%d%d)$")
  if y then
    y, mo, dy = tonumber(y), tonumber(mo), tonumber(dy)
    return { y = y, mo = mo, dy = dy, jd = ymd_to_days(y, mo, dy), hh = 0, mi = 0, allday = true }
  end
  return nil
end

local function parse_rrule(val)
  local r = {}
  for part in (tostring(val or "") .. ";"):gmatch("([^;]+);") do
    local k, v = part:match("^([A-Z]+)=(.+)$")
    if k then r[k] = v end
  end
  if not r.FREQ then return nil end
  r.INTERVAL = tonumber(r.INTERVAL) or 1
  if r.INTERVAL < 1 then r.INTERVAL = 1 end
  r.COUNT = r.COUNT and tonumber(r.COUNT) or nil
  if r.UNTIL then
    local u = parse_dt(r.UNTIL, 0)
    r.UNTIL_JD = u and u.jd or nil
  end
  return r
end

local function parse_ics(body, source_id)
  if type(body) ~= "string" or body == "" then return {}, "Empty response" end
  if not body:find("BEGIN:VCALENDAR", 1, true) then
    return {}, "Invalid calendar feed (missing VCALENDAR)"
  end
  -- Unfold RFC 5545 folded lines
  local unfolded = body:gsub("\r\n", "\n"):gsub("\n[ \t]", "")
  local d = local_now()
  local today_jd = ymd_to_days(d.year, d.month, d.day)
  local end_jd = today_jd + 13
  local tz_off = utc_offset_min()

  local out = {}
  local cur = nil
  local count_limit = 60

  local function push_event(ev, jd)
    if jd < today_jd or jd > end_jd then return end
    if #out >= count_limit then return end
    local y, mo, dy = days_to_ymd(jd)
    local hh = ev.dt.allday and 0 or ev.dt.hh
    local mi = ev.dt.allday and 0 or ev.dt.mi
    local key = jd * 1440 + (ev.dt.allday and -1 or (hh * 60 + mi))
    out[#out + 1] = {
      src = source_id,
      jd = jd,
      y = y, mo = mo, dy = dy,
      hh = hh, mi = mi,
      allday = ev.dt.allday,
      key = key,
      title = ev.summary ~= "" and ev.summary or "(No title)",
      loc = ev.loc or "",
    }
  end

  for line in (unfolded .. "\n"):gmatch("([^\n]*)\n") do
    if line == "BEGIN:VEVENT" then
      cur = { summary = "", loc = "", cancelled = false }
    elseif line == "END:VEVENT" and cur then
      if not cur.cancelled and cur.dt then
        if not cur.rrule then
          -- Handle multi-day all-day events cleanly
          local span_end = cur.dt.jd
          if cur.dtend and cur.dt.allday and cur.dtend.jd > cur.dt.jd then
            span_end = math.min(end_jd, cur.dtend.jd - 1)
          end
          for jd = math.max(today_jd, cur.dt.jd), span_end do
            push_event(cur, jd)
          end
        else
          local r = cur.rrule
          local max_jd = end_jd
          if r.UNTIL_JD and r.UNTIL_JD < max_jd then max_jd = r.UNTIL_JD end
          if cur.dt.jd <= max_jd then
            if r.FREQ == "DAILY" then
              local step = r.INTERVAL
              local idx = 0
              local start_jd = cur.dt.jd
              if start_jd < today_jd then
                local skip = (today_jd - start_jd) // step
                start_jd = start_jd + skip * step
                idx = skip
              end
              for jd = start_jd, max_jd, step do
                if r.COUNT and idx >= r.COUNT then break end
                push_event(cur, jd)
                idx = idx + 1
              end
            elseif r.FREQ == "WEEKLY" then
              local step = r.INTERVAL * 7
              local idx = 0
              local start_jd = cur.dt.jd
              if start_jd < today_jd then
                local skip = (today_jd - start_jd) // step
                start_jd = start_jd + skip * step
                idx = skip
              end
              for jd = start_jd, max_jd, step do
                if r.COUNT and idx >= r.COUNT then break end
                push_event(cur, jd)
                idx = idx + 1
              end
            elseif r.FREQ == "MONTHLY" then
              for mo_off = 0, 1 do
                local total_m = (d.year * 12 + d.month - 1) + mo_off
                local ty = total_m // 12
                local tm = (total_m % 12) + 1
                local start_m = cur.dt.y * 12 + cur.dt.mo - 1
                local dm = total_m - start_m
                if dm >= 0 and (dm % r.INTERVAL) == 0 then
                  local idx = dm // r.INTERVAL
                  if (not r.COUNT or idx < r.COUNT) and cur.dt.dy <= days_in_month(ty, tm) then
                    local jd = ymd_to_days(ty, tm, cur.dt.dy)
                    if jd <= max_jd then push_event(cur, jd) end
                  end
                end
              end
            elseif r.FREQ == "YEARLY" then
              local dy = d.year - cur.dt.y
              if dy >= 0 and (dy % r.INTERVAL) == 0 then
                local idx = dy // r.INTERVAL
                if (not r.COUNT or idx < r.COUNT) and cur.dt.dy <= days_in_month(d.year, cur.dt.mo) then
                  local jd = ymd_to_days(d.year, cur.dt.mo, cur.dt.dy)
                  if jd <= max_jd then push_event(cur, jd) end
                end
              end
            end
          end
        end
      end
      cur = nil
    elseif cur then
      local prop, val = line:match("^([^:]+):(.*)$")
      if prop and val then
        local name = prop:match("^([^;]+)") or prop
        if name == "SUMMARY" then
          cur.summary = unescape_ics(val)
        elseif name == "LOCATION" then
          cur.loc = unescape_ics(val)
        elseif name == "STATUS" and trim(val):upper() == "CANCELLED" then
          cur.cancelled = true
        elseif name == "DTSTART" then
          cur.dt = parse_dt(val, tz_off)
        elseif name == "DTEND" then
          cur.dtend = parse_dt(val, tz_off)
        elseif name == "RRULE" then
          cur.rrule = parse_rrule(val)
        end
      end
    end
  end
  return out, nil
end

local function save_cache()
  -- Save compact JSON in NVS (under ~3.5 KB) so Calendar opens instantaneously
  local compact = {}
  local bytes = 0
  for _, ev in ipairs(events) do
    local e = { s = ev.src, jd = ev.jd, y = ev.y, m = ev.mo, d = ev.dy,
                h = ev.hh, mi = ev.mi, a = ev.allday and 1 or 0, k = ev.key,
                t = tostring(ev.title or ""):sub(1, 70),
                l = tostring(ev.loc or ""):sub(1, 40) }
    local est = #e.t + #e.l + 64
    if bytes + est > 3400 then break end
    compact[#compact + 1] = e
    bytes = bytes + est
  end
  C.storage:write("events_cache", C.json.encode(compact))
  C.storage:write("last_sync", last_sync)
end

local function load_cache()
  local raw = C.storage:read("events_cache")
  local ok, t = pcall(C.json.decode, raw or "[]")
  events = {}
  if ok and type(t) == "table" then
    for _, e in ipairs(t) do
      events[#events + 1] = {
        src = e.s, jd = e.jd, y = e.y, mo = e.m, dy = e.d,
        hh = e.h, mi = e.mi, allday = (e.a == 1), key = e.k,
        title = e.t, loc = e.l or "",
      }
    end
  end
  last_sync = C.storage:read("last_sync") or ""
end

local function sort_and_finish(collected)
  table.sort(collected, function(a, b) return (a.key or 0) < (b.key or 0) end)
  events = collected
  local d = local_now()
  last_sync = fmt_time(d.hour, d.min)
  save_cache()
  loading = false
  page = 1
  if #fetch_errs > 0 then
    status_msg = table.concat(fetch_errs, " · ")
  else
    status_msg = string.format("Synced %d events at %s", #events, last_sync)
  end
end

local function fetch_next(ctx, collected)
  if #load_queue == 0 then
    sort_and_finish(collected)
    ctx:invalidate()
    return
  end
  local item = table.remove(load_queue, 1)
  local label = item.src == "google" and "Google" or "iOS/iCloud"
  status_msg = "Syncing " .. label .. "…"
  ctx:invalidate()
  local ok, err = C.net:request({
    url = item.url,
    method = "GET",
    timeout_ms = 20000,
    headers = { ["User-Agent"] = "ParchmentOS/2.3" },
  }, function(cb_ctx, res)
    if not res or not res.ok then
      local why = res and (res.err or ("HTTP " .. tostring(res.status))) or "Network error"
      if why == "limit_exceeded" then why = "feed > 1 MB" end
      fetch_errs[#fetch_errs + 1] = label .. ": " .. tostring(why)
    else
      local parsed, perr = parse_ics(res.body, item.src)
      if perr then
        fetch_errs[#fetch_errs + 1] = label .. ": " .. perr
      else
        for _, ev in ipairs(parsed) do collected[#collected + 1] = ev end
      end
    end
    fetch_next(cb_ctx, collected)
  end)
  if not ok then
    fetch_errs[#fetch_errs + 1] = label .. ": " .. tostring(err or "request failed")
    fetch_next(ctx, collected)
  end
end

local function refresh_all(ctx)
  if loading then return end
  local gu, iu = get_url("google"), get_url("icloud")
  load_queue = {}
  fetch_errs = {}
  if gu ~= "" then load_queue[#load_queue + 1] = { src = "google", url = gu } end
  if iu ~= "" then load_queue[#load_queue + 1] = { src = "icloud", url = iu } end
  if #load_queue == 0 then
    view = "setup"
    status_msg = "Add a Google or iOS/iCloud calendar link first."
    if ctx then ctx:invalidate() end
    return
  end
  if C.device and C.device.radios and not C.device.radios().wifi_connected then
    status_msg = "Wi-Fi not connected. Check Settings -> Wireless."
    if ctx then ctx:invalidate() end
    return
  end
  loading = true
  fetch_next(ctx, {})
end

local function filtered_events()
  local out = {}
  for _, ev in ipairs(events) do
    if filter == "all" or ev.src == filter then
      out[#out + 1] = ev
    end
  end
  return out
end

local function edit_cal_url(which, label)
  local cur_v = get_url(which)
  C.input:text({
    title = label .. " .ics URL",
    text = cur_v,
    max_bytes = 380,
    no_caps = true,
    hint = "https://... or webcal://...",
    ok_label = "Save",
  }, function(ctx, val)
    if val ~= nil then
      set_url(which, val)
      status_msg = trim(val) == "" and (label .. " URL cleared.") or (label .. " URL saved.")
    end
    ctx:invalidate()
  end)
end

local function draw_setup(g, W, H)
  local m = 12
  button(g, m, m, 114, 46, "‹ Agenda", function() view = "agenda" end)
  g:text(m + 122, m, W - 2 * m - 122, 46, "Calendar Setup",
    { font = C.fonts:size(24, { bold = true }), valign = "middle" })

  local y = m + 58
  local tw = (W - 2 * m - 8) // 2
  button(g, m, y, tw, 44, "Google Calendar", function() setup_tab = "google" end, setup_tab == "google")
  button(g, m + tw + 8, y, tw, 44, "iOS / iCloud", function() setup_tab = "icloud" end, setup_tab == "icloud")
  y = y + 56

  local box_h = H - y - 134
  g:rect(m, y, W - 2 * m, box_h, { radius = 14, line_width = 2 })
  local dev_ip = (C.wifi and C.wifi.ip) and (C.wifi:ip() or "") or ""
  local cal_url = (dev_ip ~= "") and ("http://" .. dev_ip .. "/calendar") or "http://parchment-os.local/calendar"
  local steps
  if setup_tab == "google" then
    steps =
      "Easiest: scan the Calendar QR code (Menu -> Files -> Calendar QR)\n" ..
      "or open  " .. cal_url .. "  on your phone.\n\n" ..
      "1. Open calendar.google.com (desktop site) -> Settings (gear).\n" ..
      "2. Select your calendar -> Integrate calendar.\n" ..
      "3. Copy \"Secret address in iCal format\" (.ics URL).\n" ..
      "4. Paste on your phone (auto-detects) OR tap Enter URL below."
  else
    steps =
      "Easiest: scan the Calendar QR code (Menu -> Files -> Calendar QR)\n" ..
      "or open  " .. cal_url .. "  on your phone.\n\n" ..
      "1. Open Apple Calendar on iPhone/iPad -> tap Calendars.\n" ..
      "2. Tap (i) beside a calendar -> turn Public Calendar ON.\n" ..
      "3. Tap Share Link -> Copy (webcal:// converts automatically).\n" ..
      "4. Paste on your phone OR tap Enter URL below."
  end
  g:text(m + 16, y + 14, W - 2 * m - 32, box_h - 46, steps,
    { font = C.fonts:size(W > 500 and 18 or 16), wrap = true })

  local cur_u = get_url(setup_tab)
  local badge = cur_u ~= "" and "Status: Saved on device (NVS)" or "Status: Not configured yet"
  g:text(m + 16, y + box_h - 32, W - 2 * m - 32, 24, badge,
    { font = C.fonts:size(16, { bold = true }) })

  local by = H - 122
  local b2 = (W - 2 * m - 10) // 2
  local lbl = setup_tab == "google" and "Enter Google URL" or "Enter iCloud URL"
  button(g, m, by, b2, 48, lbl, function()
    edit_cal_url(setup_tab, setup_tab == "google" and "Google" or "iCloud")
  end, true)
  button(g, m + b2 + 10, by, b2, 48, "Clear URL", function()
    set_url(setup_tab, "")
    status_msg = (setup_tab == "google" and "Google" or "iCloud") .. " URL cleared."
  end)

  local by2 = H - 64
  button(g, m, by2, W - 2 * m, 48, "Save & Sync Now", function(ctx)
    view = "agenda"
    refresh_all(ctx)
  end, false)
  if status_msg ~= "" then
    g:text(m + 16, y + box_h - 54, W - 2 * m - 32, 22, status_msg,
      { font = C.fonts:size(15), align = "right" })
  end
end

local function draw_agenda(g, W, H)
  local m = 12
  local has_g = get_url("google") ~= ""
  local has_i = get_url("icloud") ~= ""

  -- Top row: Filter tabs + Setup + Refresh
  local bw_ref = W > 500 and 106 or 84
  local bw_set = W > 500 and 92 or 76
  local tab_area = W - 2 * m - bw_ref - bw_set - 16
  local tw = (tab_area - 16) // 3
  button(g, m, m, tw, 46, "All", function() filter = "all"; page = 1 end, filter == "all")
  button(g, m + tw + 8, m, tw, 46, "Google", function() filter = "google"; page = 1 end, filter == "google")
  button(g, m + 2 * (tw + 8), m, tw, 46, "iOS", function() filter = "icloud"; page = 1 end, filter == "icloud")
  button(g, W - m - bw_ref - bw_set - 8, m, bw_set, 46, "Setup", function() view = "setup" end)
  button(g, W - m - bw_ref, m, bw_ref, 46, loading and "…" or "Sync", function(ctx) refresh_all(ctx) end, true)

  local y = m + 56
  local footer_h = 52
  local list = filtered_events()
  local d = local_now()
  local today_jd = ymd_to_days(d.year, d.month, d.day)

  if status_msg ~= "" then
    g:text(m + 2, y, W - 2 * m - 4, 22, status_msg, { font = C.fonts:size(15) })
    y = y + 24
  elseif not has_g and not has_i then
    g:text(m + 2, y, W - 2 * m - 4, 22, "No calendars linked — tap Setup to connect Google or iOS/iCloud.",
      { font = C.fonts:size(15) })
    y = y + 24
  end

  if #list == 0 then
    local ch = H - y - footer_h - 12
    g:rect(m, y, W - 2 * m, ch, { radius = 14, line_width = 2 })
    local dev_ip = (C.wifi and C.wifi.ip) and (C.wifi:ip() or "") or ""
    local cal_url = (dev_ip ~= "") and ("http://" .. dev_ip .. "/calendar") or "http://parchment-os.local/calendar"
    local msg = loading and "Downloading calendar feeds…"
      or ((not has_g and not has_i) and ("Connect Google or iOS / iCloud Calendar in Setup.\n\nOpen on your phone:\n" .. cal_url .. "\n\nOr scan QR: Menu -> Files -> Calendar QR")
      or "No upcoming events in the next 14 days.")
    g:text(m + 20, y + 20, W - 2 * m - 40, ch - 40, msg,
      { font = C.fonts:size(19), align = "center", valign = "middle", wrap = true })
  else
    -- Build display rows (day headers + event cards)
    local rows = {}
    local last_jd = -1
    for _, ev in ipairs(list) do
      if ev.jd ~= last_jd then
        last_jd = ev.jd
        local day_lbl
        if ev.jd == today_jd then day_lbl = "TODAY · " .. dow_name(ev.jd) .. ", " .. month_name(ev.mo) .. " " .. tostring(ev.dy)
        elseif ev.jd == today_jd + 1 then day_lbl = "TOMORROW · " .. dow_name(ev.jd) .. ", " .. month_name(ev.mo) .. " " .. tostring(ev.dy)
        else day_lbl = dow_name(ev.jd):upper() .. ", " .. month_name(ev.mo):upper() .. " " .. tostring(ev.dy) end
        rows[#rows + 1] = { kind = "hdr", text = day_lbl }
      end
      rows[#rows + 1] = { kind = "ev", ev = ev }
    end

    local rh = W > 500 and 52 or 62
    local per = math.max(2, (H - y - footer_h - 8) // rh)
    local pages = math.max(1, (#rows + per - 1) // per)
    if page > pages then page = pages end
    if page < 1 then page = 1 end

    for k = 1, per do
      local r = rows[(page - 1) * per + k]
      if not r then break end
      local ry = y + (k - 1) * rh
      if r.kind == "hdr" then
        g:text(m + 4, ry + 8, W - 2 * m - 8, 22, r.text, { font = C.fonts:size(15, { bold = true }) })
        g:line(m + 4, ry + 32, W - m - 4, ry + 32)
      else
        local ev = r.ev
        local tm = ev.allday and "All day" or fmt_time(ev.hh, ev.mi)
        local badge = ev.src == "google" and "G" or "i"
        g:rect(m, ry + 2, 26, 26, { radius = 6, fill = (ev.src == "google") and true or nil, line_width = 2 })
        g:text(m, ry + 2, 26, 26, badge, {
          font = C.fonts:size(14, { bold = true }),
          align = "center", valign = "middle",
          color = (ev.src == "google") and 0 or 15,
        })
        local time_w = W > 500 and 86 or 76
        g:text(m + 34, ry + 4, time_w, 24, tm, { font = C.fonts:size(16, { bold = true }) })
        local tx = m + 34 + time_w + 6
        local tw_ev = W - m - tx
        g:text(tx, ry + 3, tw_ev, 26, ev.title, { font = C.fonts:size(19, { bold = true }) })
        if ev.loc and ev.loc ~= "" then
          g:text(tx, ry + 28, tw_ev, 20, ev.loc, { font = C.fonts:size(14) })
        end
      end
    end

    local fy = H - footer_h
    local bw3 = (W - 2 * m - 16) // 3
    button(g, m, fy, bw3, 42, "‹ Prev", function() if page > 1 then page = page - 1 end end)
    g:text(m + bw3 + 8, fy, bw3, 42, string.format("Page %d / %d", page, pages),
      { font = C.fonts:size(17, { bold = true }), align = "center", valign = "middle" })
    button(g, m + 2 * (bw3 + 8), fy, bw3, 42, "Next ›", function() if page < pages then page = page + 1 end end)
    return
  end

  local fy = H - footer_h
  local b2 = (W - 2 * m - 10) // 2
  button(g, m, fy, b2, 42, "Setup Instructions", function() view = "setup" end, true)
  button(g, m + b2 + 10, fy, b2, 42, "Refresh", function(ctx) refresh_all(ctx) end)
end

function on_draw(ctx, g)
  C = ctx
  zones = {}
  local W, H = ctx.screen.width, ctx.screen.height
  if view == "setup" then
    draw_setup(g, W, H)
  else
    draw_agenda(g, W, H)
  end
end

function on_input(ctx, ev)
  if ev.type == "tap" then
    for _, z in ipairs(zones) do
      if ev.x >= z.x and ev.x < z.x + z.w and ev.y >= z.y and ev.y < z.y + z.h then
        z.fn(ctx)
        ctx:invalidate()
        return true
      end
    end
  elseif ev.type == "key" and ev.phase == "down" then
    if ev.key == "back" or ev.key == "esc" then
      if view == "setup" then view = "agenda"; ctx:invalidate(); return true end
      return false
    elseif ev.key == "up" or ev.key == "left" then
      if page > 1 then page = page - 1; ctx:invalidate(); return true end
    elseif ev.key == "down" or ev.key == "right" then
      page = page + 1; ctx:invalidate(); return true
    elseif ev.key == "ok" then
      refresh_all(ctx)
      return true
    end
  end
  return false
end

function on_load(ctx)
  C = ctx
  load_cache()
  local has_any = (get_url("google") ~= "" or get_url("icloud") ~= "")
  view = has_any and "agenda" or "setup"
  if has_any and #events == 0 then
    refresh_all(ctx)
  end
end

function on_leave()
  loading = false
  load_queue = {}
end
