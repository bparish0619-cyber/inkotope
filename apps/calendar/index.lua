-- Multi-Calendar (Google, iOS / iCloud & .ics feeds) for Parchment OS.
-- Supports up to 10 named calendars stored strictly in device NVS flash
-- (cal_0 .. cal_9, with automatic migration from legacy cal_google_url / cal_icloud_url).
-- Manage easily on your phone via http://<ip>/calendar or http://parchment-os.local/calendar.

local C
local MAX_CALS = 10
local zones = {}
local view = "agenda"      -- agenda | setup | filter
local filter = "all"       -- all | google | icloud | ics | slot:<n>
local setup_tab = "list"   -- list | guide
local guide_tab = "google" -- google | icloud | sub
local setup_page = 1
local filter_page = 1
local page = 1
local events = {}          -- cached upcoming events sorted by key
local loading = false
local load_queue = {}
local load_total = 0
local load_done = 0
local fetch_errs = {}
local status_msg = ""
local last_sync = ""

local function zone(x, y, w, h, fn)
  zones[#zones + 1] = { x = x, y = y, w = w, h = h, fn = fn }
end

local function button(g, x, y, w, h, text, fn, dark, fsz)
  g:rect(x, y, w, h, { radius = 12, line_width = 2, fill = dark and true or nil })
  local fsize = fsz or ((w < 84) and 15 or ((w < 110) and 17 or 19))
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
  u = trim(u):gsub("%s+", "")
  local lo = u:lower()
  if lo:sub(1, 10) == "webcals://" then
    return "https://" .. u:sub(11)
  elseif lo:sub(1, 9) == "webcal://" then
    return "https://" .. u:sub(10)
  end
  return u
end

local function detect_src(u)
  local lo = tostring(u or ""):lower()
  if lo:find("icloud%.com") or lo:find("apple%.com") then return "icloud" end
  if lo:find("google%.com") or lo:find("googleusercontent%.com") then return "google" end
  return "ics"
end

local function src_label(src)
  if src == "google" then return "Google" end
  if src == "icloud" then return "iOS" end
  return "Sub / ICS"
end

local function slot_key(i)
  return "cal_" .. tostring(i)
end

local function default_name(src, slot)
  if src == "icloud" then return "iCloud" end
  if src == "google" then return "Google" end
  return "Calendar " .. tostring(slot + 1)
end

local function read_slot(i)
  if not C or not C.prefs then return nil end
  local raw = C.prefs:get(slot_key(i)) or ""
  if raw == "" then return nil end
  local ok, t = pcall(C.json.decode, raw)
  if not ok or type(t) ~= "table" then return nil end
  local u = normalize_url(t.url or "")
  if u == "" then return nil end
  local src = t.src
  if src ~= "google" and src ~= "icloud" and src ~= "ics" then src = detect_src(u) end
  local nm = trim(t.name or "")
  if nm == "" then nm = default_name(src, i) end
  local on = true
  if t.on == false or t.on == 0 then on = false end
  return { slot = i, name = nm:sub(1, 24), src = src, url = u, on = on }
end

local function write_slot(i, s)
  if not C or not C.prefs then return end
  if not s then
    C.prefs:set(slot_key(i), "")
    return
  end
  C.prefs:set(slot_key(i), C.json.encode({
    name = trim(s.name or ""):sub(1, 24),
    src = s.src or detect_src(s.url),
    url = normalize_url(s.url),
    on = (s.on ~= false),
  }))
end

local function migrate_cals()
  if not C or not C.prefs then return end
  if C.prefs:get("cal_v2") == "1" then return end
  local lg = normalize_url(C.prefs:get("cal_google_url") or "")
  local li = normalize_url(C.prefs:get("cal_icloud_url") or "")
  local next_slot = 0
  if lg ~= "" then
    write_slot(next_slot, { name = "Google", src = "google", url = lg, on = true })
    next_slot = next_slot + 1
  end
  if li ~= "" then
    write_slot(next_slot, { name = "iCloud", src = "icloud", url = li, on = true })
  end
  C.prefs:set("cal_v2", "1")
end

local function list_cals(only_enabled)
  migrate_cals()
  local out = {}
  for i = 0, MAX_CALS - 1 do
    local s = read_slot(i)
    if s and (not only_enabled or s.on) then
      out[#out + 1] = s
    end
  end
  return out
end

local function find_empty_slot()
  migrate_cals()
  for i = 0, MAX_CALS - 1 do
    if not read_slot(i) then return i end
  end
  return nil
end

local function cal_url_hint()
  local dev_ip = (C.wifi and C.wifi.ip) and (C.wifi:ip() or "") or ""
  return (dev_ip ~= "") and ("http://" .. dev_ip .. "/calendar") or "http://parchment-os.local/calendar"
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

local function parse_ics(body, source_id, slot, cal_name)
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
      slot = slot or 0,
      cal_name = cal_name or "",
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
    local e = { s = ev.src, c = ev.slot or 0, cn = tostring(ev.cal_name or ""):sub(1, 10),
                jd = ev.jd, y = ev.y, m = ev.mo, d = ev.dy,
                h = ev.hh, mi = ev.mi, a = ev.allday and 1 or 0, k = ev.key,
                t = tostring(ev.title or ""):sub(1, 64),
                l = tostring(ev.loc or ""):sub(1, 32) }
    local est = #e.t + #e.l + #e.cn + 74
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
        src = e.s, slot = e.c or 0, cal_name = e.cn or "",
        jd = e.jd, y = e.y, mo = e.m, dy = e.d,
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
    status_msg = string.format("Synced %d events (%d cal%s) at %s",
      #events, load_total, load_total == 1 and "" or "s", last_sync)
  end
end

local function fetch_next(ctx, collected)
  if #load_queue == 0 then
    sort_and_finish(collected)
    ctx:invalidate()
    return
  end
  local item = table.remove(load_queue, 1)
  load_done = load_done + 1
  local label = item.name ~= "" and item.name or default_name(item.src, item.slot)
  status_msg = string.format("Syncing %d/%d: %s…", load_done, load_total, label)
  ctx:invalidate()
  local ok, err = C.net:request({
    url = item.url,
    method = "GET",
    timeout_ms = 20000,
    headers = { ["User-Agent"] = "ParchmentOS/2.5" },
  }, function(cb_ctx, res)
    if not res or not res.ok then
      local why = res and (res.err or ("HTTP " .. tostring(res.status))) or "Network error"
      if why == "limit_exceeded" then why = "feed > 1 MB" end
      fetch_errs[#fetch_errs + 1] = label .. ": " .. tostring(why)
    else
      local parsed, perr = parse_ics(res.body, item.src, item.slot, label)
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
  local enabled = list_cals(true)
  load_queue = {}
  fetch_errs = {}
  load_total = #enabled
  load_done = 0
  for _, c in ipairs(enabled) do
    load_queue[#load_queue + 1] = c
  end
  if #load_queue == 0 then
    view = "setup"
    setup_tab = "list"
    status_msg = "Add or enable at least one calendar first."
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
  local slot_f = nil
  if filter:sub(1, 5) == "slot:" then
    slot_f = tonumber(filter:sub(6))
  end
  for _, ev in ipairs(events) do
    local keep = (filter == "all")
      or (slot_f ~= nil and (ev.slot or 0) == slot_f)
      or (slot_f == nil and ev.src == filter)
    if keep then out[#out + 1] = ev end
  end
  return out
end

local function add_cal_dialog(ctx)
  local slot = find_empty_slot()
  if not slot then
    status_msg = "Maximum 10 calendars reached. Remove one first."
    ctx:invalidate()
    return
  end
  C.input:text({
    title = "Calendar .ics / webcal:// URL",
    text = "",
    max_bytes = 380,
    no_caps = true,
    hint = "https://... or webcal://...",
    ok_label = "Next",
  }, function(cb_ctx, raw_u)
    local u = normalize_url(raw_u or "")
    if u == "" then cb_ctx:invalidate(); return end
    local lo = u:lower()
    if lo:sub(1, 8) ~= "https://" and lo:sub(1, 7) ~= "http://" then
      status_msg = "URL must start with https://, http://, or webcal://"
      cb_ctx:invalidate()
      return
    end
    local src = detect_src(u)
    local def = default_name(src, slot)
    cb_ctx.input:text({
      title = "Calendar Name",
      text = def,
      max_bytes = 24,
      hint = "e.g. Personal, Work, Family",
      ok_label = "Save",
    }, function(cb2, nm)
      local final_name = trim(nm or "")
      if final_name == "" then final_name = def end
      write_slot(slot, { name = final_name, src = src, url = u, on = true })
      status_msg = "Added '" .. final_name .. "' (" .. src .. ")."
      cb2:invalidate()
    end)
  end)
end

local function src_badge(g, x, y, sz, src)
  local letter = src == "google" and "G" or (src == "icloud" and "i" or "C")
  local fill = (src == "google") and true or nil
  g:rect(x, y, sz, sz, { radius = 6, fill = fill, line_width = 2 })
  g:text(x, y, sz, sz, letter, {
    font = C.fonts:size(sz > 24 and 14 or 13, { bold = true }),
    align = "center", valign = "middle",
    color = fill and 0 or 15,
  })
end

local function filter_display_name(cals)
  if filter == "all" then return "All" end
  if filter == "google" then return "Google" end
  if filter == "icloud" then return "iOS" end
  if filter == "ics" then return "Sub / ICS" end
  if filter:sub(1, 5) == "slot:" then
    local target = tonumber(filter:sub(6))
    for _, c in ipairs(cals) do
      if c.slot == target then return c.name:sub(1, 10) end
    end
  end
  return "All"
end

local function draw_filter(g, W, H)
  local m = 12
  local cals = list_cals(false)
  button(g, m, m, 126, 52, "‹ Agenda", function() view = "agenda" end, false, 18)
  g:text(m + 136, m, W - 2 * m - 136, 52, "Filter Calendars",
    { font = C.fonts:size(24, { bold = true }), valign = "middle" })

  local opts = {
    { key = "all", label = "All Calendars" },
    { key = "google", label = "Google Only" },
    { key = "icloud", label = "iOS / iCloud Only" },
    { key = "ics", label = "Subscribed / ICS" },
  }
  for _, c in ipairs(cals) do
    opts[#opts + 1] = { key = "slot:" .. tostring(c.slot), label = c.name .. " (" .. src_label(c.src) .. ")" }
  end

  local y = m + 64
  local footer_h = 62
  local cols = W > 500 and 2 or 1
  local ggap = 10
  local bh = W > 500 and 58 or 56
  local rows_per = math.max(2, (H - y - footer_h - 6) // (bh + ggap))
  local per = rows_per * cols
  local pages = math.max(1, (#opts + per - 1) // per)
  if filter_page > pages then filter_page = pages end
  if filter_page < 1 then filter_page = 1 end

  local cw = (W - 2 * m - (cols - 1) * ggap) // cols
  local start_i = (filter_page - 1) * per + 1
  for k = 0, per - 1 do
    local o = opts[start_i + k]
    if not o then break end
    local col = k % cols
    local row = k // cols
    local x = m + col * (cw + ggap)
    local by = y + row * (bh + ggap)
    button(g, x, by, cw, bh, o.label, function()
      filter = o.key
      page = 1
      view = "agenda"
    end, filter == o.key, 18)
  end

  local fy = H - footer_h
  if pages > 1 then
    local bw3 = (W - 2 * m - 16) // 3
    button(g, m, fy, bw3, 52, "‹ Prev", function() if filter_page > 1 then filter_page = filter_page - 1 end end, false, 17)
    g:text(m + bw3 + 8, fy, bw3, 52, string.format("Page %d / %d", filter_page, pages),
      { font = C.fonts:size(17, { bold = true }), align = "center", valign = "middle" })
    button(g, m + 2 * (bw3 + 8), fy, bw3, 52, "Next ›", function() if filter_page < pages then filter_page = filter_page + 1 end end, false, 17)
  else
    button(g, m, fy, W - 2 * m, 52, "Done", function() view = "agenda" end, true, 18)
  end
end

local function draw_setup(g, W, H)
  local m = 12
  local cals = list_cals(false)
  button(g, m, m, 126, 52, "‹ Agenda", function() view = "agenda" end, false, 18)
  g:text(m + 136, m, W - 2 * m - 136, 52, "Calendar Setup",
    { font = C.fonts:size(24, { bold = true }), valign = "middle" })

  local y = m + 62
  local tw = (W - 2 * m - 10) // 2
  button(g, m, y, tw, 48, string.format("Calendars (%d/%d)", #cals, MAX_CALS),
    function() setup_tab = "list" end, setup_tab == "list", 17)
  button(g, m + tw + 10, y, tw, 48, "Setup Guide",
    function() setup_tab = "guide" end, setup_tab == "guide", 17)
  y = y + 58

  local cal_url = cal_url_hint()

  if setup_tab == "list" then
    local bot_area = 126
    local list_h = H - y - bot_area - 8
    g:rect(m, y, W - 2 * m, list_h, { radius = 14, line_width = 2 })

    if #cals == 0 then
      local msg =
        "No calendars added yet.\n\n" ..
        "Easiest way to add multiple calendars:\n" ..
        "Open  " .. cal_url .. "  on your phone\n" ..
        "(or scan QR: Menu -> Files -> Calendar QR)\n\n" ..
        "Supports Google, iCloud & webcal:// subscriptions."
      g:text(m + 16, y + 16, W - 2 * m - 32, list_h - 32, msg,
        { font = C.fonts:size(W > 500 and 18 or 16), align = "center", valign = "middle", wrap = true })
    else
      local nav_h = 44
      local row_h = W > 500 and 56 or 64
      local per = math.max(1, (list_h - nav_h - 14) // row_h)
      local pages = math.max(1, (#cals + per - 1) // per)
      if setup_page > pages then setup_page = pages end
      if setup_page < 1 then setup_page = 1 end

      for k = 1, per do
        local c = cals[(setup_page - 1) * per + k]
        if not c then break end
        local ry = y + 8 + (k - 1) * row_h
        src_badge(g, m + 10, ry + (row_h - 28) // 2, 28, c.src)
        local del_w = 70
        local tog_w = 74
        local nm_w = W - 2 * m - 48 - del_w - tog_w - 26
        local prov = src_label(c.src)
        g:text(m + 46, ry + 4, nm_w, row_h // 2, c.name,
          { font = C.fonts:size(18, { bold = true }), valign = "bottom" })
        g:text(m + 46, ry + row_h // 2, nm_w, row_h // 2 - 4, prov .. (c.on and " · active" or " · paused"),
          { font = C.fonts:size(13), valign = "top" })
        local tx = W - m - 10 - del_w - 8 - tog_w
        button(g, tx, ry + 6, tog_w, row_h - 14, c.on and "ON" or "OFF", function()
          c.on = not c.on
          write_slot(c.slot, c)
          status_msg = c.name .. (c.on and " enabled." or " paused.")
        end, c.on, 16)
        button(g, W - m - 10 - del_w, ry + 6, del_w, row_h - 14, "Del", function()
          write_slot(c.slot, nil)
          if filter == "slot:" .. tostring(c.slot) then filter = "all" end
          status_msg = "Removed " .. c.name .. "."
        end, false, 16)
        if k < per then
          g:line(m + 10, ry + row_h - 1, W - m - 10, ry + row_h - 1)
        end
      end

      local ny = y + list_h - nav_h - 4
      if pages > 1 then
        button(g, m + 10, ny, 92, nav_h - 2, "‹ Prev", function() if setup_page > 1 then setup_page = setup_page - 1 end end, false, 16)
        g:text(m + 106, ny, W - 2 * m - 212, nav_h - 2, string.format("Page %d/%d", setup_page, pages),
          { font = C.fonts:size(15, { bold = true }), align = "center", valign = "middle" })
        button(g, W - m - 102, ny, 92, nav_h - 2, "Next ›", function() if setup_page < pages then setup_page = setup_page + 1 end end, false, 16)
      else
        g:text(m + 12, ny, W - 2 * m - 24, nav_h - 2, "Phone manager: " .. cal_url,
          { font = C.fonts:size(14), align = "center", valign = "middle" })
      end
    end

    local by = H - 118
    local b2 = (W - 2 * m - 10) // 2
    button(g, m, by, b2, 52, "+ Add Calendar", function(ctx) add_cal_dialog(ctx) end, true, 17)
    button(g, m + b2 + 10, by, b2, 52, "Setup Guide", function() setup_tab = "guide" end, false, 17)
    button(g, m, H - 58, W - 2 * m, 48, "Save & Sync All Enabled", function(ctx)
      view = "agenda"
      refresh_all(ctx)
    end, false, 18)
  else
    -- Setup Guide tab (3 roomy tabs: Google | iCloud | Subscribed)
    local gt_w = (W - 2 * m - 16) // 3
    button(g, m, y, gt_w, 46, "Google", function() guide_tab = "google" end, guide_tab == "google", 16)
    button(g, m + gt_w + 8, y, gt_w, 46, "iCloud", function() guide_tab = "icloud" end, guide_tab == "icloud", 16)
    button(g, m + 2 * (gt_w + 8), y, gt_w, 46, "Subscribed", function() guide_tab = "sub" end, guide_tab == "sub", 15)
    y = y + 56
    local box_h = H - y - 68
    g:rect(m, y, W - 2 * m, box_h, { radius = 14, line_width = 2 })
    local steps
    if guide_tab == "google" then
      steps =
        "Phone manager: " .. cal_url .. "\n" ..
        "QR code: Menu -> Files -> Calendar QR\n\n" ..
        "1. Open calendar.google.com (desktop site).\n" ..
        "2. Settings (gear) -> pick each calendar.\n" ..
        "3. Scroll to \"Integrate calendar\".\n" ..
        "4. Copy \"Secret address in iCal format\".\n" ..
        "   (Subscribed calendars under \"Other calendars\"\n" ..
        "    may show a Public or Secret .ics address.)"
    elseif guide_tab == "icloud" then
      steps =
        "Phone manager: " .. cal_url .. "\n" ..
        "QR code: Menu -> Files -> Calendar QR\n\n" ..
        "Owned iCloud calendar:\n" ..
        "1. Apple Calendar -> Calendars -> tap (i).\n" ..
        "2. Public Calendar ON -> Share Link -> Copy.\n\n" ..
        "Subscribed iOS calendar:\n" ..
        "Tap (i) -> copy the Subscription URL (webcal://\n" ..
        "or webcals://). On Mac: right-click -> Get Info."
    else
      steps =
        "Phone manager: " .. cal_url .. "\n" ..
        "QR code: Menu -> Files -> Calendar QR\n\n" ..
        "Any subscription feed works (up to 10 total):\n" ..
        "• Copy the webcal://, webcals://, or .ics link\n" ..
        "  from sports, school, holidays, Airbnb, Outlook,\n" ..
        "  Nextcloud, or Radicale.\n" ..
        "• Note: some work/school Exchange feeds hide\n" ..
        "  their URL — grab it from the original source."
    end
    g:text(m + 14, y + 12, W - 2 * m - 28, box_h - 24, steps,
      { font = C.fonts:size(W > 500 and 17 or 15), wrap = true })
    button(g, m, H - 58, W - 2 * m, 50, "‹ Back to Calendar List", function() setup_tab = "list" end, true, 18)
  end
end

local function draw_agenda(g, W, H)
  local m = 12
  local cals = list_cals(false)
  local has_any = #cals > 0

  -- Top row: ONLY 3 large, thumb-friendly 56px buttons (no cramped 5-button row!)
  local bh_top = 56
  local gap_top = 10
  local bw_sync = W > 500 and 144 or 106
  local bw_setup = W > 500 and 144 or 106
  local bw_flt = W - 2 * m - bw_sync - bw_setup - 2 * gap_top
  local flt_lbl = "Filter: " .. filter_display_name(cals) .. " ›"
  button(g, m, m, bw_flt, bh_top, flt_lbl, function()
    filter_page = 1
    view = "filter"
  end, filter ~= "all", 18)
  button(g, m + bw_flt + gap_top, m, bw_setup, bh_top, "Setup", function()
    view = "setup"
    setup_tab = "list"
  end, false, 18)
  button(g, W - m - bw_sync, m, bw_sync, bh_top, loading and "Sync…" or "Sync", function(ctx)
    refresh_all(ctx)
  end, true, 18)

  local y = m + bh_top + 10
  local footer_h = 58
  local list = filtered_events()
  local d = local_now()
  local today_jd = ymd_to_days(d.year, d.month, d.day)

  if status_msg ~= "" then
    g:text(m + 2, y, W - 2 * m - 4, 22, status_msg, { font = C.fonts:size(14) })
    y = y + 24
  elseif not has_any then
    g:text(m + 2, y, W - 2 * m - 4, 22, "No calendars linked — tap Setup to add up to 10 calendars.",
      { font = C.fonts:size(14) })
    y = y + 24
  end

  if #list == 0 then
    local ch = H - y - footer_h - 10
    g:rect(m, y, W - 2 * m, ch, { radius = 14, line_width = 2 })
    local cal_url = cal_url_hint()
    local msg = loading and (status_msg ~= "" and status_msg or "Downloading calendar feeds…")
      or ((not has_any) and ("Connect Google, iOS / iCloud, or subscribed .ics calendars.\n\nOpen on your phone:\n" .. cal_url .. "\n\nOr scan QR: Menu -> Files -> Calendar QR")
      or "No upcoming events in the next 14 days.")
    g:text(m + 20, y + 20, W - 2 * m - 40, ch - 40, msg,
      { font = C.fonts:size(18), align = "center", valign = "middle", wrap = true })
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

    local rh = W > 500 and 50 or 58
    local per = math.max(2, (H - y - footer_h - 6) // rh)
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
        src_badge(g, m, ry + 3, 26, ev.src)
        local time_w = W > 500 and 86 or 76
        g:text(m + 34, ry + 5, time_w, 24, tm, { font = C.fonts:size(16, { bold = true }) })
        local tx = m + 34 + time_w + 6
        local tw_ev = W - m - tx
        g:text(tx, ry + 2, tw_ev, 25, ev.title, { font = C.fonts:size(18, { bold = true }) })
        local sub = ""
        if ev.cal_name and ev.cal_name ~= "" and #cals >= 2 then
          sub = "[" .. ev.cal_name .. "]"
        end
        if ev.loc and ev.loc ~= "" then
          sub = sub ~= "" and (sub .. " · " .. ev.loc) or ev.loc
        end
        if sub ~= "" then
          g:text(tx, ry + 27, tw_ev, 20, sub, { font = C.fonts:size(13) })
        end
      end
    end

    local fy = H - footer_h
    local bw3 = (W - 2 * m - 16) // 3
    button(g, m, fy, bw3, 52, "‹ Prev", function() if page > 1 then page = page - 1 end end, false, 18)
    g:text(m + bw3 + 8, fy, bw3, 52, string.format("Page %d / %d", page, pages),
      { font = C.fonts:size(17, { bold = true }), align = "center", valign = "middle" })
    button(g, m + 2 * (bw3 + 8), fy, bw3, 52, "Next ›", function() if page < pages then page = page + 1 end end, false, 18)
    return
  end

  local fy = H - footer_h
  local b2 = (W - 2 * m - 10) // 2
  button(g, m, fy, b2, 52, "Manage Calendars", function() view = "setup"; setup_tab = "list" end, true, 17)
  button(g, m + b2 + 10, fy, b2, 52, "Refresh", function(ctx) refresh_all(ctx) end, false, 18)
end

function on_draw(ctx, g)
  C = ctx
  zones = {}
  local W, H = ctx.screen.width, ctx.screen.height
  if view == "setup" then
    draw_setup(g, W, H)
  elseif view == "filter" then
    draw_filter(g, W, H)
  else
    draw_agenda(g, W, H)
  end
end

function on_input(ctx, ev)
  C = ctx
  if ev.type == "key" then
    if ev.phase == "up" then
      if ev.key == "back" or ev.key == "esc" then
        if view == "setup" or view == "filter" then
          view = "agenda"
          ctx:invalidate()
          return true
        end
        return false
      elseif ev.key == "up" or ev.key == "left" then
        if view == "agenda" and page > 1 then page = page - 1; ctx:invalidate(); return true end
        if view == "setup" and setup_page > 1 then setup_page = setup_page - 1; ctx:invalidate(); return true end
        if view == "filter" and filter_page > 1 then filter_page = filter_page - 1; ctx:invalidate(); return true end
      elseif ev.key == "down" or ev.key == "right" then
        if view == "agenda" then page = page + 1; ctx:invalidate(); return true end
        if view == "setup" then setup_page = setup_page + 1; ctx:invalidate(); return true end
        if view == "filter" then filter_page = filter_page + 1; ctx:invalidate(); return true end
      elseif ev.key == "ok" and view == "agenda" then
        refresh_all(ctx)
        return true
      end
    end
    return false
  end
  if ev.type ~= "pointer" or ev.phase ~= "up" then return false end
  if view == "agenda" then
    if ev.gesture == "swipe_left" then page = page + 1; ctx:invalidate(); return true end
    if ev.gesture == "swipe_right" and page > 1 then page = page - 1; ctx:invalidate(); return true end
  end
  for i = #zones, 1, -1 do
    local z = zones[i]
    if ev.x >= z.x and ev.x < z.x + z.w and ev.y >= z.y and ev.y < z.y + z.h then
      z.fn(ctx)
      ctx:invalidate()
      return true
    end
  end
  return false
end

function on_load(ctx)
  C = ctx
  migrate_cals()
  load_cache()
  local has_any = #list_cals(true) > 0
  view = (#list_cals(false) > 0) and "agenda" or "setup"
  setup_tab = "list"
  if has_any and #events == 0 then
    refresh_all(ctx)
  end
end

function on_leave()
  loading = false
  load_queue = {}
end
