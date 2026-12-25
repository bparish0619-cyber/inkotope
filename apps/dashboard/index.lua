-- Parchment OS v2.0 - Smart Home Dashboard, Music (with Cover), Calendar & Weather, Blinds, Bus & Details
-- v50 UI Quality - English - License: MIT

local C
local W, H = 800, 480
local zones = {}

local view = "ha"             -- setup | ha | music | detail
local setup_step = 1
local cfg = nil
local page_id = nil
local page_stack = {}
local states = {}
local ha_status = ""
local poll_timer = nil
local query_busy = false
local detail_target = nil
local detail_loading = false
local SEP = "\xE2\x90\x9E"

-- Music cover cache
local cover_url_loaded = ""
local cover_url_loading = ""
local cover_layer = nil
local cover_err = false
local gal_files, gal_idx, gal_layer, gal_loaded = {}, 1, nil, ""
local gal_scanned, gal_loading, gal_err = false, false, false

local LANGS = {
  { code = "en", name = "English" },
  { code = "es", name = "Español" },
  { code = "fr", name = "Français" },
  { code = "de", name = "Deutsch" },
  { code = "ja", name = "日本語" },
  { code = "zh", name = "中文" },
}

local I18N = {
  en = {
    setup_title = "Parchment OS Setup",
    lang_h      = "Choose Your Language",
    lang_b      = "Select your display language. You can change it anytime in Settings.",
    done_btn    = "Finish ›",
    welcome_h   = "Welcome to Parchment OS",
    welcome_b   = "Start right away in standalone mode, or connect Wi-Fi and Home Assistant.",
    solo_btn    = "Start Standalone",
    ha_btn      = "Connect Home Assistant ›",
    wifi_h      = "Wi-Fi Setup",
    wifi_none   = "Not connected yet.",
    wifi_open   = "Open Wi-Fi App",
    next_btn    = "Continue ›",
    ha_h        = "Home Assistant",
    ha_cfg      = "Configure HA",
    tok_saved   = "saved",
    tok_miss    = "missing",
    sd_h        = "dashboard.json",
    sd_ready    = "/dashboard.json ready!",
    sd_hint     = "Upload /dashboard.json via http://parchment-os.local/files",
    on          = "On",
    off         = "Off",
    open_lbl    = "Open ›",
    run_lbl     = "Run",
    long_more   = "hold = details",
    nothing     = "Nothing playing",
    tap_spkr    = "tap = switch speaker",
    cover_load  = "Loading cover...",
    r_is_open   = "open",
    r_is_closed = "closed",
    no_covers   = "No blinds configured. Add \"covers\" to the \"blinds\" page in /dashboard.json.",
    no_stops    = "No stops configured. Add \"stops\" to the \"bus\" page in /dashboard.json.",
    no_cover    = "No cover",
    loading     = "Loading details...",
    brightness  = "BRIGHTNESS",
    color_temp  = "COLOR TEMP",
    color       = "COLOR",
    last24      = "LAST 24 HOURS",
    h24_ago     = "24h ago",
    h12_ago     = "12h ago",
    now         = "now",
    no_data     = "No data yet",
    no_deps     = "No departures",
    on_time     = "on time",
    cancelled   = "cancelled",
    scheduled   = "scheduled",
    events_hdr  = "EVENTS TODAY & TOMORROW",
    no_events   = "No upcoming events",
    weather_hdr = "WEATHER",
    today       = "Today",
    tomorrow    = "Tomorrow",
    open_all    = "Open All",
    close_all   = "Close All",
    r_open      = "Open",
    r_stop      = "Stop",
    r_close     = "Close",
    gal_load    = "Loading image...",
    gal_err     = "Could not load image",
    gal_big     = "Image too large (max. 2 MB)",
    gal_empty   = "No images found. Copy JPG/PNG/BMP files to /photos on the SD card.",
  },
  es = {
    setup_title = "Configuración Parchment OS",
    lang_h      = "Elige tu idioma",
    lang_b      = "Selecciona el idioma de pantalla. Puedes cambiarlo en Ajustes.",
    done_btn    = "Finalizar ›",
    welcome_h   = "Bienvenido a Parchment OS",
    welcome_b   = "Empieza en modo independiente o conecta Wi-Fi y Home Assistant.",
    solo_btn    = "Modo independiente",
    ha_btn      = "Conectar Home Assistant ›",
    wifi_h      = "Configurar Wi-Fi",
    wifi_none   = "Aún sin conexión.",
    wifi_open   = "Abrir app Wi-Fi",
    next_btn    = "Continuar ›",
    ha_h        = "Home Assistant",
    ha_cfg      = "Configurar HA",
    tok_saved   = "guardado",
    tok_miss    = "falta",
    sd_h        = "dashboard.json",
    sd_ready    = "¡/dashboard.json listo!",
    sd_hint     = "Sube /dashboard.json en http://parchment-os.local/files",
    on          = "Enc.",
    off         = "Apag.",
    open_lbl    = "Abrir ›",
    run_lbl     = "Ejecutar",
    long_more   = "mantener = detalles",
    nothing     = "Nada reproduciéndose",
    tap_spkr    = "toca = cambiar altavoz",
    cover_load  = "Cargando portada...",
    r_is_open   = "abierta",
    r_is_closed = "cerrada",
    no_covers   = "Sin persianas. Añade \"covers\" en /dashboard.json.",
    no_stops    = "Sin paradas. Añade \"stops\" en /dashboard.json.",
    no_cover    = "Sin portada",
    loading     = "Cargando detalles...",
    brightness  = "BRILLO",
    color_temp  = "TEMP. COLOR",
    color       = "COLOR",
    last24      = "ÚLTIMAS 24 HORAS",
    h24_ago     = "hace 24h",
    h12_ago     = "hace 12h",
    now         = "ahora",
    no_data     = "Sin datos aún",
    no_deps     = "Sin salidas",
    on_time     = "puntual",
    cancelled   = "cancelado",
    scheduled   = "programado",
    events_hdr  = "EVENTOS HOY Y MAÑANA",
    no_events   = "Sin próximos eventos",
    weather_hdr = "CLIMA",
    today       = "Hoy",
    tomorrow    = "Mañana",
    open_all    = "Abrir todo",
    close_all   = "Cerrar todo",
    r_open      = "Abrir",
    r_stop      = "Parar",
    r_close     = "Cerrar",
    gal_load    = "Cargando imagen...",
    gal_err     = "No se pudo cargar",
    gal_big     = "Imagen muy grande (máx. 2 MB)",
    gal_empty   = "Sin imágenes. Copia JPG/PNG/BMP en /photos en la SD.",
  },
  fr = {
    setup_title = "Config. Parchment OS",
    lang_h      = "Choisissez votre langue",
    lang_b      = "Sélectionnez la langue. Modifiable à tout moment dans Réglages.",
    done_btn    = "Terminer ›",
    welcome_h   = "Bienvenue sur Parchment OS",
    welcome_b   = "Démarrez en mode autonome ou connectez Wi-Fi et Home Assistant.",
    solo_btn    = "Mode autonome",
    ha_btn      = "Connecter Home Assistant ›",
    wifi_h      = "Configuration Wi-Fi",
    wifi_none   = "Pas encore connecté.",
    wifi_open   = "Ouvrir l'app Wi-Fi",
    next_btn    = "Continuer ›",
    ha_h        = "Home Assistant",
    ha_cfg      = "Configurer HA",
    tok_saved   = "enregistré",
    tok_miss    = "manquant",
    sd_h        = "dashboard.json",
    sd_ready    = "/dashboard.json prêt !",
    sd_hint     = "Envoyez /dashboard.json via http://parchment-os.local/files",
    on          = "Allumé",
    off         = "Éteint",
    open_lbl    = "Ouvrir ›",
    run_lbl     = "Lancer",
    long_more   = "appui long = détails",
    nothing     = "Rien en lecture",
    tap_spkr    = "toucher = enceinte",
    cover_load  = "Chargement...",
    r_is_open   = "ouvert",
    r_is_closed = "fermé",
    no_covers   = "Aucun volet. Ajoutez \"covers\" dans /dashboard.json.",
    no_stops    = "Aucun arrêt. Ajoutez \"stops\" dans /dashboard.json.",
    no_cover    = "Sans pochette",
    loading     = "Chargement des détails...",
    brightness  = "LUMINOSITÉ",
    color_temp  = "TEMP. COULEUR",
    color       = "COULEUR",
    last24      = "DERNIÈRES 24 HEURES",
    h24_ago     = "il y a 24h",
    h12_ago     = "il y a 12h",
    now         = "maintenant",
    no_data     = "Pas de données",
    no_deps     = "Aucun départ",
    on_time     = "à l'heure",
    cancelled   = "annulé",
    scheduled   = "prévu",
    events_hdr  = "AGENDA AUJOURD'HUI & DEMAIN",
    no_events   = "Aucun événement",
    weather_hdr = "MÉTÉO",
    today       = "Aujourd'hui",
    tomorrow    = "Demain",
    open_all    = "Tout ouvrir",
    close_all   = "Tout fermer",
    r_open      = "Ouvrir",
    r_stop      = "Stop",
    r_close     = "Fermer",
    gal_load    = "Chargement image...",
    gal_err     = "Erreur de chargement",
    gal_big     = "Image trop grande (max. 2 Mo)",
    gal_empty   = "Aucune image dans /photos sur la carte SD.",
  },
  de = {
    setup_title = "Parchment OS Setup",
    lang_h      = "Sprache wählen",
    lang_b      = "Anzeigesprache wählen. Jederzeit in den Einstellungen änderbar.",
    done_btn    = "Fertig ›",
    welcome_h   = "Willkommen bei Parchment OS",
    welcome_b   = "Direkt eigenständig starten oder WLAN & Home Assistant verbinden.",
    solo_btn    = "Eigenständig starten",
    ha_btn      = "Home Assistant verbinden ›",
    wifi_h      = "WLAN einrichten",
    wifi_none   = "Noch nicht verbunden.",
    wifi_open   = "WLAN-App öffnen",
    next_btn    = "Weiter ›",
    ha_h        = "Home Assistant",
    ha_cfg      = "HA einrichten",
    tok_saved   = "gespeichert",
    tok_miss    = "fehlt",
    sd_h        = "dashboard.json",
    sd_ready    = "/dashboard.json bereit!",
    sd_hint     = "/dashboard.json über http://parchment-os.local/files hochladen",
    on          = "An",
    off         = "Aus",
    open_lbl    = "Öffnen ›",
    run_lbl     = "Start",
    long_more   = "halten = Details",
    nothing     = "Nichts läuft",
    tap_spkr    = "tippen = Lautsprecher",
    cover_load  = "Lade Cover...",
    r_is_open   = "offen",
    r_is_closed = "zu",
    no_covers   = "Keine Rollläden. \"covers\" in /dashboard.json ergänzen.",
    no_stops    = "Keine Haltestellen. \"stops\" in /dashboard.json ergänzen.",
    no_cover    = "Kein Cover",
    loading     = "Lade Details...",
    brightness  = "HELLIGKEIT",
    color_temp  = "FARBTEMP.",
    color       = "FARBE",
    last24      = "LETZTE 24 STUNDEN",
    h24_ago     = "vor 24h",
    h12_ago     = "vor 12h",
    now         = "jetzt",
    no_data     = "Noch keine Daten",
    no_deps     = "Keine Abfahrten",
    on_time     = "pünktlich",
    cancelled   = "fällt aus",
    scheduled   = "planmäßig",
    events_hdr  = "TERMINE HEUTE & MORGEN",
    no_events   = "Keine Termine",
    weather_hdr = "WETTER",
    today       = "Heute",
    tomorrow    = "Morgen",
    open_all    = "Alle öffnen",
    close_all   = "Alle schließen",
    r_open      = "Öffnen",
    r_stop      = "Stopp",
    r_close     = "Schließen",
    gal_load    = "Lade Bild...",
    gal_err     = "Bild nicht ladbar",
    gal_big     = "Bild zu groß (max. 2 MB)",
    gal_empty   = "Keine Bilder in /photos auf der SD-Karte.",
  },
  ja = {
    setup_title = "Parchment OS 初期設定",
    lang_h      = "言語を選択",
    lang_b      = "表示言語を選んでください。設定からいつでも変更できます。",
    done_btn    = "完了 ›",
    welcome_h   = "Parchment OS へようこそ",
    welcome_b   = "スタンドアロンですぐ始めるか、Wi-Fi と Home Assistant に接続します。",
    solo_btn    = "スタンドアロンで開始",
    ha_btn      = "Home Assistant に接続 ›",
    wifi_h      = "Wi-Fi 設定",
    wifi_none   = "未接続です。",
    wifi_open   = "Wi-Fi アプリを開く",
    next_btn    = "次へ ›",
    ha_h        = "Home Assistant",
    ha_cfg      = "HA を設定",
    tok_saved   = "保存済",
    tok_miss    = "未設定",
    sd_h        = "dashboard.json",
    sd_ready    = "/dashboard.json 準備完了！",
    sd_hint     = "http://parchment-os.local/files からアップロード",
    on          = "オン",
    off         = "オフ",
    open_lbl    = "開く ›",
    run_lbl     = "実行",
    long_more   = "長押し=詳細",
    nothing     = "再生なし",
    tap_spkr    = "タップ=切替",
    cover_load  = "読込中...",
    r_is_open   = "開",
    r_is_closed = "閉",
    no_covers   = "/dashboard.json に covers がありません。",
    no_stops    = "/dashboard.json に stops がありません。",
    no_cover    = "画像なし",
    loading     = "詳細を読込中...",
    brightness  = "明るさ",
    color_temp  = "色温度",
    color       = "色",
    last24      = "過去24時間",
    h24_ago     = "24時間前",
    h12_ago     = "12時間前",
    now         = "現在",
    no_data     = "データなし",
    no_deps     = "出発予定なし",
    on_time     = "定刻",
    cancelled   = "運休",
    scheduled   = "予定",
    events_hdr  = "今日と明日の予定",
    no_events   = "予定はありません",
    weather_hdr = "天気",
    today       = "今日",
    tomorrow    = "明日",
    open_all    = "すべて開く",
    close_all   = "すべて閉じる",
    r_open      = "開く",
    r_stop      = "停止",
    r_close     = "閉じる",
    gal_load    = "画像を読込中...",
    gal_err     = "読込できません",
    gal_big     = "画像が大きすぎます (2 MBまで)",
    gal_empty   = "SDカードの /photos に画像がありません。",
  },
  zh = {
    setup_title = "Parchment OS 初始设置",
    lang_h      = "选择语言",
    lang_b      = "请选择显示语言，之后随时可在设置中更改。",
    done_btn    = "完成 ›",
    welcome_h   = "欢迎使用 Parchment OS",
    welcome_b   = "立即以独立模式开始，或连接 Wi-Fi 与 Home Assistant。",
    solo_btn    = "独立模式开始",
    ha_btn      = "连接 Home Assistant ›",
    wifi_h      = "Wi-Fi 设置",
    wifi_none   = "尚未连接。",
    wifi_open   = "打开 Wi-Fi 应用",
    next_btn    = "继续 ›",
    ha_h        = "Home Assistant",
    ha_cfg      = "配置 HA",
    tok_saved   = "已保存",
    tok_miss    = "未设置",
    sd_h        = "dashboard.json",
    sd_ready    = "/dashboard.json 已就绪！",
    sd_hint     = "通过 http://parchment-os.local/files 上传",
    on          = "开",
    off         = "关",
    open_lbl    = "打开 ›",
    run_lbl     = "运行",
    long_more   = "长按=详情",
    nothing     = "无播放内容",
    tap_spkr    = "点击=切换设备",
    cover_load  = "正在加载封面...",
    r_is_open   = "已开",
    r_is_closed = "已关",
    no_covers   = "未配置窗帘。请在 /dashboard.json 添加 covers。",
    no_stops    = "未配置站点。请在 /dashboard.json 添加 stops。",
    no_cover    = "无封面",
    loading     = "正在加载详情...",
    brightness  = "亮度",
    color_temp  = "色温",
    color       = "颜色",
    last24      = "过去24小时",
    h24_ago     = "24小时前",
    h12_ago     = "12小时前",
    now         = "现在",
    no_data     = "暂无数据",
    no_deps     = "暂无班次",
    on_time     = "准点",
    cancelled   = "取消",
    scheduled   = "计划",
    events_hdr  = "今日与明日日程",
    no_events   = "暂无日程",
    weather_hdr = "天气",
    today       = "今天",
    tomorrow    = "明天",
    open_all    = "全部打开",
    close_all   = "全部关闭",
    r_open      = "打开",
    r_stop      = "停止",
    r_close     = "关闭",
    gal_load    = "正在加载图片...",
    gal_err     = "无法加载图片",
    gal_big     = "图片过大（最大 2 MB）",
    gal_empty   = "SD 卡 /photos 中没有图片。",
  },
}

local cur_lang = "en"
local STR = I18N.en
local function apply_lang(code)
  if I18N[code] then cur_lang = code else cur_lang = "en" end
  STR = I18N[cur_lang]
end
local function T(k) return STR[k] or I18N.en[k] or k end
local function F(px, bold) return C.fonts:size(px, { bold = bold }) end
local function zone(x, y, w, h, fn) zones[#zones + 1] = { x = x, y = y, w = w, h = h, fn = fn } end
local function hit(x, y)
  for i = #zones, 1, -1 do
    local z = zones[i]
    if x >= z.x and x < z.x + z.w and y >= z.y and y < z.y + z.h then return z end
  end
end

local function split(s, sep)
  local t = {}
  for part in (tostring(s or "") .. sep):gmatch("(.-)" .. sep) do t[#t + 1] = part end
  return t
end

local function fit_font(text, sizes, bold, max_w)
  text = tostring(text or "")
  for _, sz in ipairs(sizes) do
    local f = F(sz, bold)
    if f:measure(text) <= max_w then return f end
  end
  return F(sizes[#sizes], bold)
end

local function btn(g, x, y, w, h, label, fn, primary)
  local f = fit_font(label, { 22, 19, 17, 15, 13 }, true, w - 12)
  if primary then
    g:rect(x, y, w, h, { radius = 12, fill = 15 })
    g:text(x, y, w, h, label, { font = f, align = "center", valign = "middle", color = 0 })
  else
    g:rect(x, y, w, h, { radius = 12, color = 15, line_width = 2 })
    g:text(x, y, w, h, label, { font = f, align = "center", valign = "middle", color = 15 })
  end
  if fn then zone(x, y, w, h, fn) end
end

local function header(g, title, back_fn, right_txt, right_fn)
  g:rect(0, 0, W, 56, { fill = 15 })
  g:polygon({ 28, 16, 28, 40, 14, 28 }, { fill = 0 })
  local rw = 0
  if right_txt and right_txt ~= "" then
    rw = F(17, true):measure(right_txt) + 28
    g:text(W - rw, 0, rw - 12, 56, right_txt, { font = F(17, true), align = "right", valign = "middle", color = 0 })
    if right_fn then zone(W - rw - 8, 0, rw + 8, 56, right_fn) end
  end
  local tf = fit_font(title, { 24, 22, 19, 17 }, true, W - 64 - rw)
  g:text(48, 0, W - 64 - rw, 56, title, { font = tf, valign = "middle", color = 0 })
  zone(0, 0, W - rw - 8, 56, back_fn or function() C:quit() end)
end

-- ------------------------------------------------------------------ Crisp Weather Graphics
local function draw_weather_icon(g, state_str, cx, cy, r, fg)
  local s = tostring(state_str or ""):lower()
  local function sun(x, y, rad)
    g:circle(x, y, math.floor(rad * 0.48), { fill = fg })
    for a = 0, 315, 45 do
      local rad_a = math.rad(a)
      local x1 = x + math.floor(math.cos(rad_a) * rad * 0.68)
      local y1 = y + math.floor(math.sin(rad_a) * rad * 0.68)
      local x2 = x + math.floor(math.cos(rad_a) * rad * 0.98)
      local y2 = y + math.floor(math.sin(rad_a) * rad * 0.98)
      g:line(x1, y1, x2, y2, { color = fg, line_width = 3 })
    end
  end
  local function cloud(x, y, rad)
    g:circle(x - math.floor(rad * 0.38), y + math.floor(rad * 0.12), math.floor(rad * 0.34), { fill = fg })
    g:circle(x + math.floor(rad * 0.36), y + math.floor(rad * 0.14), math.floor(rad * 0.30), { fill = fg })
    g:circle(x - math.floor(rad * 0.04), y - math.floor(rad * 0.14), math.floor(rad * 0.42), { fill = fg })
    g:rect(x - math.floor(rad * 0.40), y + math.floor(rad * 0.10), math.floor(rad * 0.78), math.floor(rad * 0.36), { fill = fg })
  end

  if s == "sunny" then
    sun(cx, cy, r)
  elseif s == "clear-night" then
    g:circle(cx, cy, math.floor(r * 0.75), { fill = fg })
    g:circle(cx + math.floor(r * 0.32), cy - math.floor(r * 0.22), math.floor(r * 0.62), { fill = (fg == 15 and 0 or 15) })
  elseif s == "partlycloudy" then
    sun(cx - math.floor(r * 0.28), cy - math.floor(r * 0.28), math.floor(r * 0.58))
    cloud(cx + math.floor(r * 0.12), cy + math.floor(r * 0.16), math.floor(r * 0.85))
  elseif s == "rainy" or s == "pouring" then
    cloud(cx, cy - math.floor(r * 0.22), math.floor(r * 0.85))
    for dx = -16, 16, 16 do
      g:line(cx + dx, cy + math.floor(r * 0.34), cx + dx - 6, cy + math.floor(r * 0.78), { color = fg, line_width = 3 })
    end
  elseif s == "snowy" or s == "snowy-rainy" then
    cloud(cx, cy - math.floor(r * 0.22), math.floor(r * 0.85))
    for dx = -16, 16, 16 do
      g:circle(cx + dx, cy + math.floor(r * 0.55), 4, { fill = fg })
    end
  elseif s:find("lightning") then
    cloud(cx, cy - math.floor(r * 0.25), math.floor(r * 0.85))
    g:polygon({ cx + 2, cy + 6, cx - 10, cy + 24, cx, cy + 24, cx - 6, cy + 40, cx + 12, cy + 18, cx + 2, cy + 18 }, { fill = fg })
  elseif s == "fog" then
    cloud(cx, cy - math.floor(r * 0.22), math.floor(r * 0.8))
    g:line(cx - 22, cy + 18, cx + 22, cy + 18, { color = fg, line_width = 3 })
    g:line(cx - 16, cy + 28, cx + 16, cy + 28, { color = fg, line_width = 3 })
  else
    cloud(cx, cy, math.floor(r * 0.9))
  end
end

-- ------------------------------------------------------------------ v50 Crisp MDI Icons (with Vector Fallback)
-- Ordered list so specific keywords (e.g. light, door, trash, water) match before generic ones
local MDI_LIST = {
  { "light",    "\u{F0335}" }, { "lamp",     "\u{F0335}" },
  { "lytmi",    "\u{F0335}" }, { "awtrix",   "\u{F0335}" }, { "tree",     "\u{F0335}" },
  { "sideboard","\u{F0335}" }, { "couch",    "\u{F0335}" }, { "socket",   "\u{F0335}" },
  { "door",     "\u{F033E}" }, { "lock",     "\u{F033E}" },
  { "trash",    "\u{F0A7A}" },
  { "water",    "\u{F058C}" }, { "humidity", "\u{F058C}" },
  { "efficiency","\u{F0241}" }, { "kwh",     "\u{F0241}" }, { "power",    "\u{F0241}" },
  { "window",   "\u{F05AE}" },
  { "weather",  "\u{F0595}" },
  { "home",     "\u{F02DC}" },
  { "kitchen",  "\u{F0B74}" },
  { "dining",   "\u{F0A70}" },
  { "living",   "\u{F04B9}" },
  { "office",   "\u{F095F}" },
  { "bath",     "\u{F09A0}" },
  { "climate",  "\u{F050F}" }, { "temp",     "\u{F050F}" },
  { "outdoor",  "\u{F050F}" }, { "supply",   "\u{F050F}" }, { "probe",    "\u{F050F}" },
  { "cover",    "\u{F00AC}" }, { "blind",    "\u{F00AC}" },
  { "bus",      "\u{F00E7}" },
  { "event",    "\u{F00F0}" }, { "cal",      "\u{F00F0}" },
  { "toggle",   "\u{F0336}" },
}

local function mdi_glyph_for(key)
  key = tostring(key or ""):lower()
  for _, pair in ipairs(MDI_LIST) do
    if key:find(pair[1], 1, true) then return pair[2] end
  end
  return nil
end

local function draw_room_icon(g, key, cx, cy, s, fg)
  local gl = mdi_glyph_for(key)
  if gl then
    local fsz = (s >= 48) and 64 or ((s >= 28) and 36 or 24)
    local ok, mf = pcall(function() return C.fonts:size(fsz, { family = "mdi" }) end)
    if ok and mf then
      local box = math.max(s, fsz + 4)
      g:text(cx - box // 2, cy - box // 2, box, box, gl, { font = mf, align = "center", valign = "middle", color = fg })
      return
    end
  end
  local r = math.max(10, s // 2)
  local bg = (fg == 15) and 0 or 15
  key = tostring(key or ""):lower()

  if key:find("kitchen") then
    g:line(cx - 9, cy - r + 2, cx - 9, cy - r - 6, { color = fg, line_width = 2 })
    g:line(cx,     cy - r,     cx,     cy - r - 8, { color = fg, line_width = 2 })
    g:line(cx + 9, cy - r + 2, cx + 9, cy - r - 6, { color = fg, line_width = 2 })
    g:rect(cx - 6, cy - 11, 12, 4, { radius = 2, fill = fg })
    g:rect(cx - r + 3, cy - 7, s - 6, r + 6, { radius = 6, color = fg, line_width = 3 })
    g:line(cx - r, cy - 7, cx + r, cy - 7, { color = fg, line_width = 3 })
    g:rect(cx - r + 8, cy - 1, 8, 4, { radius = 2, fill = fg })
  elseif key:find("dining") then
    g:line(cx, cy - r, cx, cy - 12, { color = fg, line_width = 2 })
    g:polygon({ cx, cy - 13, cx - 14, cy - 3, cx + 14, cy - 3 }, { fill = fg })
    g:circle(cx, cy - 1, 3, { fill = fg })
    g:rect(cx - r + 2, cy + 5, s - 4, 5, { radius = 2, fill = fg })
    g:line(cx - r + 7, cy + 10, cx - r + 7, cy + r, { color = fg, line_width = 3 })
    g:line(cx + r - 7, cy + 10, cx + r - 7, cy + r, { color = fg, line_width = 3 })
  elseif key:find("living") then
    g:rect(cx - r + 6, cy - 11, s - 12, 11, { radius = 4, color = fg, line_width = 3 })
    g:rect(cx - r + 1, cy - 1, s - 2, 13, { radius = 4, fill = fg })
    g:rect(cx - r + 4, cy + 1, s - 8, 5, { radius = 2, color = bg, line_width = 1 })
    g:line(cx - r + 6, cy + 12, cx - r + 6, cy + r, { color = fg, line_width = 3 })
    g:line(cx + r - 6, cy + 12, cx + r - 6, cy + r, { color = fg, line_width = 3 })
  elseif key:find("office") then
    g:rect(cx - r + 2, cy - r + 3, s - 4, s - 15, { radius = 4, color = fg, line_width = 3 })
    g:line(cx - r + 5, cy + r - 14, cx + r - 5, cy + r - 14, { color = fg, line_width = 2 })
    g:line(cx, cy + r - 11, cx, cy + r - 3, { color = fg, line_width = 3 })
    g:line(cx - 11, cy + r - 2, cx + 11, cy + r - 2, { color = fg, line_width = 3 })
  elseif key:find("bath") then
    g:polygon({ cx - 2, cy - r + 2, cx - 13, cy + 3, cx - 1, cy + 3 }, { fill = fg })
    g:line(cx - 7, cy + 6, cx - 9, cy + 11, { color = fg, line_width = 2 })
    g:line(cx - 2, cy + 6, cx - 4, cy + 12, { color = fg, line_width = 2 })
    g:circle(cx + 7, cy + 11, 9, { fill = fg })
  elseif key:find("climate") or key:find("home") then
    g:rect(cx + 6, cy - r + 2, 6, 10, { fill = fg })
    g:polygon({ cx, cy - r + 1, cx - r + 1, cy - 2, cx + r - 1, cy - 2 }, { fill = fg })
    g:rect(cx - r + 6, cy - 2, s - 12, r + 2, { color = fg, line_width = 3 })
    g:rect(cx - 4, cy + 4, 8, r - 4, { fill = fg })
  elseif key:find("cover") or key:find("blind") then
    g:rect(cx - r + 3, cy - r + 3, s - 6, s - 6, { radius = 3, color = fg, line_width = 3 })
    for yy = cy - r + 9, cy + 2, 6 do
      g:line(cx - r + 6, yy, cx + r - 6, yy, { color = fg, line_width = 2 })
    end
    g:line(cx + r - 6, cy - r + 3, cx + r - 6, cy + 8, { color = fg, line_width = 2 })
    g:circle(cx + r - 6, cy + 10, 2, { fill = fg })
  elseif key:find("bus") then
    g:rect(cx - r + 3, cy - r + 3, s - 6, s - 10, { radius = 5, color = fg, line_width = 3 })
    g:rect(cx - r + 7, cy - r + 7, s - 14, 8, { radius = 2, fill = fg })
    g:line(cx - r + 3, cy + 3, cx + r - 3, cy + 3, { color = fg, line_width = 2 })
    g:circle(cx - 8, cy + r - 5, 4, { fill = fg })
    g:circle(cx - 8, cy + r - 5, 2, { fill = bg })
    g:circle(cx + 8, cy + r - 5, 4, { fill = fg })
    g:circle(cx + 8, cy + r - 5, 2, { fill = bg })
  elseif key:find("weather") or key:find("cal") then
    g:rect(cx - r + 3, cy - r + 5, s - 6, s - 8, { radius = 4, color = fg, line_width = 3 })
    g:rect(cx - r + 3, cy - r + 5, s - 6, 11, { fill = fg })
    g:line(cx - 7, cy - r + 1, cx - 7, cy - r + 7, { color = fg, line_width = 2 })
    g:line(cx + 7, cy - r + 1, cx + 7, cy - r + 7, { color = fg, line_width = 2 })
    g:circle(cx - 6, cy + 4, 2, { fill = fg })
    g:circle(cx + 2, cy + 4, 2, { fill = fg })
    g:circle(cx + 10, cy + 4, 2, { fill = fg })
    g:circle(cx - 6, cy + 11, 2, { fill = fg })
    g:circle(cx + 2, cy + 11, 2, { fill = fg })
  elseif key == "toggle" then
    g:circle(cx, cy - 4, 9, { color = fg, line_width = 3 })
    g:line(cx - 3, cy - 4, cx + 3, cy - 4, { color = fg, line_width = 2 })
    g:rect(cx - 4, cy + 6, 8, 5, { radius = 2, fill = fg })
  else
    g:circle(cx, cy, 10, { color = fg, line_width = 3 })
    g:line(cx, cy, cx + 5, cy - 5, { color = fg, line_width = 2 })
    g:circle(cx, cy, 2, { fill = fg })
  end
end

-- ------------------------------------------------------------------ HA Polling & Cover Fetch
local function load_json()
  if not C.sd:available() then return nil end
  local raw = C.sd:read("/dashboard.json")
  if not raw then return nil end
  local d = C.json.decode(raw)
  return (type(d) == "table" and type(d.pages) == "table" and #d.pages > 0) and d or nil
end

local function find_page(id)
  if not cfg then return nil end
  for _, p in ipairs(cfg.pages) do if p.id == id then return p end end
  return cfg.pages[1]
end

-- Special-view pages read their entities from dashboard.json:
--   {"id":"blinds","covers":[{"entity":"cover.x","label":"Kitchen"}, ...]}      (up to 3)
--   {"id":"bus","stops":[{"entity":"input_text.x","label":"Main St"}, ...],     (up to 2)
--    "refresh_service":"script.departures"}
--   {"id":"calendar","weather_entity":"weather.home"}
local function page_cfg(id)
  if cfg and cfg.pages then
    for _, p in ipairs(cfg.pages) do if p.id == id then return p end end
  end
  return {}
end
local function covers_cfg()
  local out = {}
  for _, c in ipairs(page_cfg("blinds").covers or {}) do
    if type(c) == "table" and c.entity and #out < 3 then out[#out + 1] = c end
  end
  return out
end
local function stops_cfg()
  local out = {}
  for _, c in ipairs(page_cfg("bus").stops or {}) do
    if type(c) == "table" and c.entity and #out < 2 then out[#out + 1] = c end
  end
  return out
end
local function weather_entity() return page_cfg("calendar").weather_entity or "weather.home" end
local function bus_refresh()
  local svc = page_cfg("bus").refresh_service
  if type(svc) == "string" and svc ~= "" then C.ha:call(svc, {}) end
end

local function collect_entities()
  local list, seen = {}, {}
  local function add(ent, attr)
    if type(ent) ~= "string" or ent == "" then return end
    local key = attr and (ent .. "|" .. attr) or ent
    if not seen[key] then seen[key] = true; list[#list + 1] = { key = key, entity = ent, attr = attr } end
  end
  for _, e in ipairs({
    "sensor.sticky_music", "sensor.sticky_cover_url", "input_text.sticky_detail",
    "sensor.sticky_events", "sensor.sticky_weather",
    "sensor.sticky_weather_today", "sensor.sticky_weather_tomorrow",
  }) do add(e, nil) end
  add(weather_entity(), nil)
  for _, c in ipairs(covers_cfg()) do add(c.entity, nil); add(c.entity, "current_position") end
  for _, c in ipairs(stops_cfg()) do add(c.entity, nil) end
  if cfg and cfg.pages then
    for _, p in ipairs(cfg.pages) do
      for _, t in ipairs(p.tiles or {}) do
        add(t.entity, t.attribute)
        add(t.sub_entity, nil)
      end
    end
  end
  return list
end

local function fetch_cover_if_needed()
  if view ~= "music" or not C.sd:available() then return end
  local u = states["sensor.sticky_cover_url"] or ""
  if u == "" or u == "-" or u == "unknown" or u == "unavailable" then
    if cover_layer then cover_layer:release(); cover_layer = nil end
    if gal_layer then gal_layer:release(); gal_layer = nil end
    cover_url_loaded = ""
    return
  end
  if not u:match("^https?://") then
    local hac = C.ha.config() or {}
    if hac.url and hac.url ~= "" then u = hac.url .. u else return end
  end
  if u == cover_url_loaded or u == cover_url_loading then return end
  cover_url_loading = u
  cover_err = false
  C.net:request({ url = u, timeout_ms = 12000 }, function(_, res)
    cover_url_loading = ""
    if res.ok and type(res.body) == "string" and #res.body > 100 then
      local body = res.body
      local function save_and_decode(tries)
        if C.sd:panel_busy() and tries < 10 then
          C:after(300, function() save_and_decode(tries + 1) end)
          return
        end
        local ok = C.sd:write("/.parchment_cover", body)
        if ok then
          local cs = (H > W) and 380 or 370
          local lyr = C.sd:image("/.parchment_cover", cs, cs)
          if lyr then
            if cover_layer then cover_layer:release() end
            cover_layer = lyr
            cover_url_loaded = u
            C:invalidate()
            return
          end
        end
        cover_err = true
        C:invalidate()
      end
      save_and_decode(0)
      return
    end
    cover_err = true
    C:invalidate()
  end)
end

local function schedule_poll(ms)
  if poll_timer then C:cancel(poll_timer); poll_timer = nil end
  if view == "setup" then return end
  poll_timer = C:after(ms or ((cfg and cfg.refresh_sec or 30) * 1000), function() poll_timer = nil; _G.ha_refresh() end)
end

function _G.ha_refresh()
  if view == "setup" or query_busy then return end
  local hac = C.ha.config() or {}
  if not hac.url or hac.url == "" or not hac.token then ha_status = "No HA"; C:invalidate(); return end
  local ents = collect_entities()
  local parts = {}
  for _, e in ipairs(ents) do
    parts[#parts + 1] = (e.attr and e.attr ~= "") and ("{{ state_attr('" .. e.entity .. "','" .. e.attr .. "') }}") or ("{{ states('" .. e.entity .. "') }}")
  end
  query_busy = true
  C.ha:template(table.concat(parts, SEP), function(_, res)
    query_busy = false
    if res.ok and type(res.body) == "string" then
      local vals, pos = {}, 1
      while true do
        local a, b = res.body:find(SEP, pos, true)
        if not a then vals[#vals + 1] = res.body:sub(pos); break end
        vals[#vals + 1] = res.body:sub(pos, a - 1)
        pos = b + 1
      end
      if #vals == #ents then
        for i, e in ipairs(ents) do
          local v = (vals[i] or ""):gsub("^%s+", ""):gsub("%s+$", "")
          if v == "None" then v = "unknown" end
          states[e.key] = v
        end
        if detail_loading and states["input_text.sticky_detail"] and states["input_text.sticky_detail"] ~= "…" and #states["input_text.sticky_detail"] > 3 then
          detail_loading = false
        end
        local t = C.clock:now()
        ha_status = string.format("%02d:%02d", t.hour or 0, t.min or 0)
        -- Cover handled natively in PSRAM (Page 7 & Page 0)
      end
    else
      ha_status = "Err " .. tostring(res.status or "")
    end
    C:invalidate()
    schedule_poll(detail_loading and 1500 or nil)
  end)
end

local function open_detail(entity)
  detail_target = entity
  detail_loading = true
  view = "detail"
  C.ha:call("script.sticky_detail", { target = entity })
  C:invalidate()
  schedule_poll(1200)
end

-- ------------------------------------------------------------------ Setup Wizard
local function draw_setup(g)
  local m = 24
  local portrait = H > W
  header(g, T("setup_title") .. " (" .. setup_step .. "/5)",
         setup_step > 1 and function() setup_step = setup_step - 1; C:invalidate() end or function() C:quit() end,
         T("done_btn"), function() C:quit() end)
  local by, bw = H - 84, (W - 2 * m - 16) // 2
  if setup_step == 1 then
    g:text(m, 74, W - 2 * m, 36, T("lang_h"), { font = F(28, true) })
    g:text(m, 114, W - 2 * m, 44, T("lang_b"), { font = F(19), wrap = true })
    local cols = portrait and 2 or 3
    local rows = portrait and 3 or 2
    local gap = 14
    local gx, gy = m, 168
    local gw = (W - 2 * m - (cols - 1) * gap) // cols
    local avail_h = by - 20 - gy
    local gh = math.min(88, (avail_h - (rows - 1) * gap) // rows)
    for i, l in ipairs(LANGS) do
      local c = (i - 1) % cols
      local r = (i - 1) // cols
      local lx = gx + c * (gw + gap)
      local ly = gy + r * (gh + gap)
      local sel = (cur_lang == l.code)
      local label = sel and ("• " .. l.name .. " •") or l.name
      btn(g, lx, ly, gw, gh, label, function()
        apply_lang(l.code)
        C.prefs:set("lang", l.code)
        C:invalidate()
      end, sel)
    end
    btn(g, m, by, W - 2 * m, 60, T("next_btn"), function() setup_step = 2; C:invalidate() end, true)
  elseif setup_step == 2 then
    g:text(m, 76, W - 2 * m, 36, T("welcome_h"), { font = F(28, true) })
    g:text(m, 120, W - 2 * m, 76, T("welcome_b"), { font = F(19), wrap = true })
    btn(g, m, by, bw, 60, T("solo_btn"), function() C:quit() end, false)
    btn(g, m + bw + 16, by, bw, 60, T("ha_btn"), function() setup_step = 3; C:invalidate() end, true)
  elseif setup_step == 3 then
    local st = C.wifi.status() or {}
    g:text(m, 84, W - 2 * m, 36, T("wifi_h"), { font = F(26, true) })
    g:text(m, 130, W - 2 * m, 80, st.connected and ("Wi-Fi: " .. tostring(st.ssid) .. " (" .. tostring(st.ip) .. ")") or T("wifi_none"), { font = F(20), wrap = true })
    btn(g, m, by, bw, 60, T("wifi_open"), function() C:launch("wifi") end, not st.connected)
    btn(g, m + bw + 16, by, bw, 60, T("next_btn"), function() setup_step = 4; C:invalidate() end, st.connected)
  elseif setup_step == 4 then
    local hac = C.ha.config() or {}
    g:text(m, 84, W - 2 * m, 36, T("ha_h"), { font = F(26, true) })
    g:text(m, 130, W - 2 * m, 100, "URL: " .. (hac.url ~= "" and hac.url or "-") .. "\nToken: " .. (hac.token and T("tok_saved") or T("tok_miss")), { font = F(20), wrap = true })
    btn(g, m, by, bw, 60, T("ha_cfg"), function() C:launch("wifi") end, not (hac.url ~= "" and hac.token))
    btn(g, m + bw + 16, by, bw, 60, T("next_btn"), function() setup_step = 5; C:invalidate() end, (hac.url ~= "" and hac.token))
  else
    local has_sd = C.sd:available()
    local has_json = has_sd and C.sd:exists("/dashboard.json")
    g:text(m, 84, W - 2 * m, 36, T("sd_h"), { font = F(26, true) })
    g:text(m, 130, W - 2 * m, 110, has_json and T("sd_ready") or T("sd_hint"), { font = F(20), wrap = true })
    btn(g, m, by, bw, 60, T("done_btn"), function() C:quit() end, true)
  end
end

-- ------------------------------------------------------------------ v50 Calendar & Weather View
local function draw_calendar_weather(g)
  local m, portrait = 18, H > W
  local y0 = 68
  local col_w = portrait and (W - 2 * m) or ((W - 3 * m) // 2)
  local ev_end = portrait and 430 or (H - 12)

  -- Left / Top: Events
  g:text(m, y0, col_w, 22, T("events_hdr"), { font = F(15, true) })
  g:rect(m, y0 + 24, col_w, 3, { fill = 15 })
  local y = y0 + 36
  local ts = states["sensor.sticky_events"] or ""
  if ts == "" or ts == "-" or ts == "unknown" then
    g:text(m, y, col_w, 28, T("no_events"), { font = F(19) })
  else
    for _, line in ipairs(split(ts, "\n")) do
      if y + 24 > ev_end then break end
      if line ~= "" then
        local bar = line:find("|", 1, true)
        local when_txt = bar and line:sub(1, bar - 1) or ""
        local what_txt = bar and line:sub(bar + 1) or line
        g:rect(m, y + 1, 76, 22, { radius = 6, fill = 15 })
        g:text(m, y + 1, 76, 22, when_txt, { font = fit_font(when_txt, { 15, 13 }, true, 70), align = "center", valign = "middle", color = 0 })
        local h_used = g:text(m + 86, y, col_w - 86, ev_end - y, what_txt, { font = F(19), wrap = true, max_lines = 2 })
        y = y + math.max(24, h_used) + 8
      end
    end
  end

  -- Right / Bottom: Weather
  local x2, yw = m, 450
  if not portrait then
    g:line(m + col_w + m // 2, y0, m + col_w + m // 2, H - 16, { color = 15, line_width = 2 })
    x2, yw = 2 * m + col_w, y0
  end
  g:text(x2, yw, col_w, 22, T("weather_hdr"), { font = F(15, true) })
  g:rect(x2, yw + 24, col_w, 3, { fill = 15 })

  local wz = states[weather_entity()] or "cloudy"
  draw_weather_icon(g, wz, x2 + 34, yw + 68, 30, 15)
  local wt = states["sensor.sticky_weather"] or "-"
  local wf = fit_font(wt, { 32, 28, 24, 19 }, true, col_w - 82)
  g:text(x2 + 78, yw + 46, col_w - 82, 48, wt, { font = wf, valign = "middle" })

  local yy = yw + 114
  g:text(x2, yy, col_w, 22, T("today"), { font = F(19, true) })
  yy = yy + 24
  local h1 = g:text(x2, yy, col_w, 72, states["sensor.sticky_weather_today"] or "-", { font = F(17), wrap = true, max_lines = 3 })
  yy = yy + math.max(24, h1) + 12
  g:text(x2, yy, col_w, 22, T("tomorrow"), { font = F(19, true) })
  yy = yy + 24
  g:text(x2, yy, col_w, H - 12 - yy, states["sensor.sticky_weather_tomorrow"] or "-", { font = F(17), wrap = true })
end

-- ------------------------------------------------------------------ v50 Visual Blinds View
local function draw_blinds(g)
  local m, gap, portrait = 16, 12, H > W
  local y0, bot = 68, H - 68
  local names, ents = {}, {}
  for _, c in ipairs(covers_cfg()) do
    names[#names + 1] = string.upper(c.label or c.entity)
    ents[#ents + 1] = c.entity
  end
  local n = #ents
  if n == 0 then
    g:text(m, y0 + 20, W - 2 * m, 140, T("no_covers"), { font = F(20), wrap = true })
    return
  end
  local kw = portrait and (W - 2 * m) or ((W - 2 * m - (n - 1) * gap) // n)
  local kh = portrait and ((bot - gap - y0 - (n - 1) * gap) // n) or (bot - gap - y0)

  for i = 1, n do
    local kx = portrait and m or (m + (i - 1) * (kw + gap))
    local ky = portrait and (y0 + (i - 1) * (kh + gap)) or y0
    g:rect(kx, ky, kw, kh, { radius = 12, color = 15, line_width = 2 })
    g:text(kx + 12, ky + 8, kw - 24, 22, names[i], { font = F(17, true) })

    local wx, wy = kx + 12, ky + 34
    local ww = portrait and 180 or (kw - 24)
    local wh = portrait and (kh - 46) or (kh - 34 - 106)
    local p = tonumber(states[ents[i] .. "|current_position"]) or 100
    p = math.max(0, math.min(100, p))

    -- Window frame + slats
    g:rect(wx, wy, ww, wh, { color = 15, line_width = 2 })
    g:line(wx + ww // 2, wy + 2, wx + ww // 2, wy + wh - 2, { color = 15 })
    g:line(wx + 2, wy + wh // 2, wx + ww - 2, wy + wh // 2, { color = 15 })
    local closed_h = math.floor(((100 - p) * (wh - 4)) / 100)
    if closed_h > 0 then
      g:rect(wx + 2, wy + 2, ww - 4, closed_h, { fill = 15 })
      for ly = wy + 12, wy + closed_h - 6, 12 do
        g:line(wx + 8, ly, wx + ww - 8, ly, { color = 0 })
      end
    end

    local status_txt = p >= 99 and T("r_is_open") or (p <= 1 and T("r_is_closed") or (p .. " %"))
    local cmds = { { T("r_open"), "cover.open_cover", false }, { T("r_stop"), "cover.stop_cover", true }, { T("r_close"), "cover.close_cover", false } }
    if portrait then
      local ax, aw = wx + ww + 14, kx + kw - 12 - (wx + ww + 14)
      g:text(ax, wy + 4, aw, 28, status_txt, { font = F(22, true) })
      local bw = (aw - 12) // 3
      for j, c in ipairs(cmds) do
        btn(g, ax + (j - 1) * (bw + 6), wy + wh - 52, bw, 48, c[1], function()
          C.ha:call(c[2], { entity_id = ents[i] }); schedule_poll(2000)
        end, c[3])
      end
    else
      g:text(kx, wy + wh + 6, kw, 24, status_txt, { font = F(19, true), align = "center" })
      local bw = (kw - 24 - 12) // 3
      for j, c in ipairs(cmds) do
        btn(g, kx + 12 + (j - 1) * (bw + 6), ky + kh - 58, bw, 46, c[1], function()
          C.ha:call(c[2], { entity_id = ents[i] }); schedule_poll(2000)
        end, c[3])
      end
    end
  end

  local bw = (W - 2 * m - gap) // 2
  local all_e = table.concat(ents, ",")
  btn(g, m, bot, bw, 52, T("open_all"), function() C.ha:call("cover.open_cover", { entity_id = all_e }); schedule_poll(2500) end, false)
  btn(g, m + bw + gap, bot, bw, 52, T("close_all"), function() C.ha:call("cover.close_cover", { entity_id = all_e }); schedule_poll(2500) end, false)
end

-- ------------------------------------------------------------------ v50 Bus View
local function draw_bus_card(g, x, y, w, h, raw, stop_name)
  g:rect(x, y, w, h, { radius = 12, color = 15, line_width = 2 })
  local hash = raw:find("#", 1, true)
  local head = split(hash and raw:sub(1, hash - 1) or raw, "|")
  local list = hash and raw:sub(hash + 1) or ""
  local line = (head[1] and head[1] ~= "" and head[1] ~= "unknown") and head[1] or "-"
  local dir, updated = head[2] or "", head[3] or ""

  local lw = #line > 3 and 84 or 64
  g:rect(x + 12, y + 12, lw, 38, { radius = 8, fill = 15 })
  g:text(x + 12, y + 12, lw, 38, line, { font = F(24, true), align = "center", valign = "middle", color = 0 })

  local rx, rw = x + lw + 22, w - lw - 34
  local rt = dir ~= "" and ("Direction " .. dir) or ""
  g:text(rx, y + 10, rw, 24, rt, { font = fit_font(rt, { 19, 17, 15 }, true, rw) })
  g:text(rx, y + 34, rw, 20, "from " .. stop_name, { font = F(15) })
  g:line(x + 12, y + 60, x + w - 12, y + 60, { color = 15, line_width = 2 })

  local now = C.clock:now()
  local jm = (now and now.hour) and (now.hour * 60 + now.min) or -1
  local zy, zh, n = y + 68, 40, 0
  if list ~= "" then
    for _, fz in ipairs(split(list, ";")) do
      if zy + zh > y + h - 24 then break end
      local p = split(fz, "|")
      local dep_time, delay_str, cancelled = p[1] or "", p[2] or "", p[3] == "1"
      if #dep_time >= 5 then
        local hh, mm = tonumber(dep_time:sub(1, 2)), tonumber(dep_time:sub(4, 5))
        local v = tonumber(delay_str) or 0
        local rest = -1
        if jm >= 0 and hh and mm then
          rest = hh * 60 + mm + v - jm
          if rest < -720 then rest = rest + 1440 end
        end
        if jm < 0 or rest >= 0 then
          g:text(x + 14, zy + 4, 80, 28, dep_time, { font = F(22, true) })
          if cancelled then g:line(x + 12, zy + 17, x + 80, zy + 17, { color = 15, line_width = 3 }) end
          local info = cancelled and T("cancelled") or (delay_str == "" and T("scheduled") or (v > 0 and ("+" .. v .. " min") or (v < 0 and (v .. " min") or T("on_time"))))
          g:text(x + 94, zy + 8, w - 180, 24, info, { font = F(17, cancelled or v > 0) })
          if rest >= 0 and not cancelled then
            local rtxt = rest == 0 and T("now") or (rest < 60 and ("in " .. rest .. " min") or string.format("in %d:%02d h", rest // 60, rest % 60))
            g:text(x + w - 104, zy + 8, 90, 24, rtxt, { font = F(17, rest <= 10), align = "right" })
          end
          g:line(x + 12, zy + zh - 2, x + w - 12, zy + zh - 2, { color = 15 })
          zy = zy + zh; n = n + 1
        end
      end
    end
  end
  if n == 0 then g:text(x + 14, y + 80, w - 28, 30, T("no_deps"), { font = F(19) }) end
  if updated ~= "" then g:text(x + 14, y + h - 22, w - 28, 18, "Updated " .. updated, { font = F(13) }) end
end

-- ------------------------------------------------------------------ v50 Detail View (Light & 24h Graph)
local function draw_detail(g)
  header(g, "Details", function() view = "ha"; C:invalidate() end, ha_status, function() _G.ha_refresh() end)
  local raw = states["input_text.sticky_detail"] or ""
  if detail_loading or #raw < 3 or raw == "…" then
    g:text(0, H // 2 - 20, W, 40, T("loading"), { font = F(24, true), align = "center" })
    return
  end
  local f = split(raw, "|")
  local m, gap, portrait, y0 = 16, 10, H > W, 68

  if f[1] == "L" then
    local name, is_on = f[2] or "Light", f[3] == "on"
    local brightness, kelvin = tonumber(f[4]) or 0, tonumber(f[5]) or 0
    local has_color, ct, target = f[6] == "1", f[7] == "1", f[8] or detail_target or ""
    g:text(m, y0, W - 2 * m - (portrait and 0 or 180), 36, name, { font = F(28, true) })
    if portrait then
      btn(g, m, y0 + 44, W - 2 * m, 52, is_on and (T("on") .. " · Tap = Off") or (T("off") .. " · Tap = On"), function()
        C.ha:call("script.sticky_light", { action = "toggle", value = "", target = target }); schedule_poll(1200)
      end, is_on)
    else
      btn(g, W - m - 160, y0, 160, 48, is_on and T("on") or T("off"), function()
        C.ha:call("script.sticky_light", { action = "toggle", value = "", target = target }); schedule_poll(1200)
      end, is_on)
    end
    local rH = portrait and (y0 + 124) or (y0 + 76)
    g:text(m, rH - 22, W - 2 * m, 20, T("brightness") .. (is_on and ("  ·  " .. brightness .. " %") or ""), { font = F(15, true) })
    local hv, hw = { 10, 30, 50, 75, 100 }, (W - 2 * m - 4 * gap) // 5
    for i, v in ipairs(hv) do
      btn(g, m + (i - 1) * (hw + gap), rH, hw, 52, v .. "%", function()
        C.ha:call("script.sticky_light", { action = "brightness", value = tostring(v), target = target }); schedule_poll(1200)
      end, is_on and math.abs(brightness - v) <= 12)
    end
    local rK = rH + 84
    g:text(m, rK - 22, W - 2 * m, 20, T("color_temp") .. (kelvin > 0 and ("  ·  " .. kelvin .. " K") or ""), { font = F(15, true) })
    if ct then
      local kn, kv, kw = { "Warm", "Neutral", "Cold" }, { 2700, 4000, 6000 }, (W - 2 * m - 2 * gap) // 3
      for i = 1, 3 do
        btn(g, m + (i - 1) * (kw + gap), rK, kw, 52, kn[i], function()
          C.ha:call("script.sticky_light", { action = "kelvin", value = tostring(kv[i]), target = target }); schedule_poll(1200)
        end, is_on and math.abs(kelvin - kv[i]) < 650)
      end
    end
    local rF = rK + 84
    if has_color then
      g:text(m, rF - 22, W - 2 * m, 20, T("color"), { font = F(15, true) })
      local fn, cols = { "Red", "Orange", "Yellow", "Green", "Blue", "Purple" }, portrait and 3 or 6
      local fw = (W - 2 * m - (cols - 1) * gap) // cols
      for i, cn in ipairs(fn) do
        btn(g, m + ((i - 1) % cols) * (fw + gap), rF + ((i - 1) // cols) * 58, fw, 50, cn, function()
          C.ha:call("script.sticky_light", { action = "color", value = cn, target = target }); schedule_poll(1200)
        end, false)
      end
    end
  else
    -- v50-Style 24h Sensor Graph with hatched fill, dashed grid, bold 3px curve & endpoint dot
    local name, unit = f[2] or "Sensor", f[3] or ""
    local cur_val, lo_s, hi_s, avg_s = f[4] or "-", f[5] or "-", f[6] or "-", f[7] or "-"
    g:text(m, y0, W - 2 * m, 30, name, { font = F(24, true) })
    g:text(m, y0 + 34, 240, 38, cur_val .. " " .. unit, { font = F(32, true) })
    local pills = { "Min " .. lo_s, "Max " .. hi_s, "Avg " .. avg_s }
    local px, py = portrait and m or (m + 250), portrait and (y0 + 78) or (y0 + 38)
    for _, pt in ipairs(pills) do
      local pw = F(17, true):measure(pt) + 22
      g:rect(px, py, pw, 30, { radius = 15, fill = 15 })
      g:text(px, py, pw, 30, pt, { font = F(17, true), align = "center", valign = "middle", color = 0 })
      px = px + pw + 8
    end
    local vals = {}
    for _, v in ipairs(split(f[8] or "", ",")) do local n = tonumber(v); if n then vals[#vals + 1] = n end end
    local gx, gy = m + 52, portrait and (y0 + 144) or (y0 + 106)
    local gw, gh = W - m - gx, H - 40 - gy
    g:text(m, gy - 20, W - 2 * m, 18, T("last24"), { font = F(15, true) })
    g:rect(gx, gy, gw, gh, { color = 15, line_width = 2 })
    if #vals >= 2 then
      local lo, hi = vals[1], vals[1]
      for _, v in ipairs(vals) do if v < lo then lo = v end; if v > hi then hi = v end end
      if hi - lo < 0.5 then hi = hi + 0.25; lo = lo - 0.25 end
      -- Horizontal dashed grid lines
      for gi = 1, 3 do
        local gyy = gy + math.floor(gi * gh / 4)
        for xx = gx + 4, gx + gw - 6, 10 do
          g:line(xx, gyy, xx + 4, gyy, { color = 15 })
        end
      end
      -- Hatched area under curve (modern architectural E-Ink look)
      local pts, lastx, lasty = {}, gx + 2, gy + gh - 3
      for xx = gx + 3, gx + gw - 3, 4 do
        local t = (xx - gx - 2) * (#vals - 1) / (gw - 5)
        local i0 = math.min(#vals - 1, math.max(1, math.floor(t) + 1))
        local frac = t - (i0 - 1)
        local v = vals[i0] + (vals[i0 + 1] - vals[i0]) * frac
        local yy = gy + gh - 4 - math.floor((v - lo) * (gh - 8) / (hi - lo))
        if yy + 4 < gy + gh - 2 then
          g:pattern(xx - 1, yy + 4, 4, (gy + gh - 2) - (yy + 4), { kind = "dot", density = 30, color = 15 })
        end
        pts[#pts + 1] = xx; pts[#pts + 1] = yy
        lastx, lasty = xx, yy
      end
      -- Bold 3px curve + endpoint dot
      g:polyline(pts, { color = 15, line_width = 3 })
      g:circle(lastx, lasty, 6, { fill = 15 })
      g:circle(lastx, lasty, 3, { fill = 0 })
      -- Axis labels
      g:text(m, gy, 46, 18, string.format("%.1f", hi), { font = F(13, true), align = "right" })
      g:text(m, gy + gh - 16, 46, 18, string.format("%.1f", lo), { font = F(13, true), align = "right" })
      g:text(gx, gy + gh + 4, 90, 18, T("h24_ago"), { font = F(13, true) })
      g:text(gx + gw // 2 - 45, gy + gh + 4, 90, 18, T("h12_ago"), { font = F(13, true), align = "center" })
      g:text(gx + gw - 90, gy + gh + 4, 90, 18, T("now"), { font = F(13, true), align = "right" })
    else
      g:text(gx + 14, gy + 20, gw - 28, 30, T("no_data"), { font = F(19) })
    end
  end
end

-- ------------------------------------------------------------------ Music Player (with Cover)
local function draw_music(g)
  header(g, "Music", function() C:quit() end, ha_status, function() _G.ha_refresh() end)
  local raw = states["sensor.sticky_music"] or ""
  local f = split(raw, "|")
  local player = (f[1] and f[1] ~= "" and f[1] ~= "unknown") and f[1] or "Music"
  local status = f[2] or ""
  local title  = (f[3] and f[3] ~= "" and f[3] ~= "unknown") and f[3] or T("nothing")
  local artist = f[4] or ""
  local vol    = tonumber(f[5]) or 0

  local m, portrait = 16, H > W
  local cs = portrait and 380 or 370
  local cx = portrait and ((W - cs) // 2) or m
  local cy = 68

  if cover_layer then
    local iw, ih = cover_layer:size()
    local ox, oy = cx + (cs - iw) // 2, cy + (cs - ih) // 2
    g:image(cover_layer, ox, oy)
    g:rect(ox - 1, oy - 1, iw + 2, ih + 2, { color = 15, line_width = 2 })
  else
    g:rect(cx, cy, cs, cs, { radius = 14, fill = 15 })
    local mx, my = cx + cs // 2, cy + cs // 2 - 14
    g:circle(mx - 24, my + 24, 18, { fill = 0 })
    g:circle(mx + 26, my + 16, 18, { fill = 0 })
    g:line(mx - 8, my + 24, mx - 8, my - 44, { color = 0, line_width = 8 })
    g:line(mx + 42, my + 16, mx + 42, my - 52, { color = 0, line_width = 8 })
    g:line(mx - 8, my - 44, mx + 42, my - 52, { color = 0, line_width = 12 })
    local hint = cover_url_loading ~= "" and T("cover_load") or T("no_cover")
    g:text(cx, cy + cs - 46, cs, 28, hint, { font = F(17, true), align = "center", color = 0 })
  end
  zone(cx, cy, cs, cs, function() C.ha:call("script.sticky_music", { command = "play_pause" }); schedule_poll(1200) end)

  local lx = portrait and m or (cx + cs + 18)
  local lw = W - m - lx
  local ty = portrait and (cy + cs + 14) or 70
  g:text(lx, ty, lw, 24, player .. (status ~= "" and (" · " .. status) or ""), { font = F(19, true) })
  g:text(lx, ty + 24, lw, 20, T("tap_spkr"), { font = F(15) })
  zone(lx, ty, lw, 50, function() C.ha:call("script.sticky_music", { command = "player" }); schedule_poll(1500) end)

  local tf = fit_font(title, { 28, 24, 19, 17 }, true, lw)
  g:text(lx, ty + 54, lw, 76, title, { font = tf, wrap = true, max_lines = 3 })
  if artist ~= "" then g:text(lx, ty + 134, lw, 30, artist, { font = F(19) }) end

  local by = H - 72
  local vy = by - 36
  g:text(lx, vy, 74, 22, "Vol " .. vol .. "%", { font = F(15, true) })
  g:rect(lx + 78, vy + 2, lw - 78, 16, { radius = 8, color = 15, line_width = 2 })
  local fw = math.floor((lw - 82) * math.min(100, math.max(0, vol)) / 100)
  if fw > 8 then g:rect(lx + 80, vy + 4, fw, 12, { radius = 6, fill = 15 }) end

  local cmds = {
    { "prev", "previous", false },
    { "play", "play_pause", true },
    { "next", "next", false },
    { "vol-", "volume_down", false },
    { "vol+", "volume_up", false },
  }
  local bw = (lw - 4 * 8) // 5
  for i, c in ipairs(cmds) do
    local bx = lx + (i - 1) * (bw + 8)
    local fg = c[3] and 0 or 15
    if c[3] then g:rect(bx, by, bw, 56, { radius = 12, fill = 15 })
    else g:rect(bx, by, bw, 56, { radius = 12, color = 15, line_width = 2 }) end
    local cx, cy = bx + bw // 2, by + 28
    if c[1] == "prev" then
      g:rect(cx - 12, cy - 9, 3, 18, { fill = fg })
      g:polygon({ cx - 8, cy, cx + 6, cy - 9, cx + 6, cy + 9 }, { fill = fg })
    elseif c[1] == "play" then
      if status == "playing" then
        g:rect(cx - 9, cy - 10, 6, 20, { fill = fg })
        g:rect(cx + 3, cy - 10, 6, 20, { fill = fg })
      else
        g:polygon({ cx - 6, cy - 11, cx - 6, cy + 11, cx + 11, cy }, { fill = fg })
      end
    elseif c[1] == "next" then
      g:polygon({ cx - 6, cy - 9, cx - 6, cy + 9, cx + 8, cy }, { fill = fg })
      g:rect(cx + 9, cy - 9, 3, 18, { fill = fg })
    elseif c[1] == "vol-" then
      g:rect(cx - 9, cy - 2, 18, 4, { fill = fg })
    elseif c[1] == "vol+" then
      g:rect(cx - 9, cy - 2, 18, 4, { fill = fg })
      g:rect(cx - 2, cy - 9, 4, 18, { fill = fg })
    end
    zone(bx, by, bw, 56, function()
      C.ha:call("script.sticky_music", { command = c[2] }); schedule_poll(1200)
    end)
  end
end

-- ------------------------------------------------------------------ Main HA Grid
local function draw_ha(g)
  local p = find_page(page_id)
  if not p then
    header(g, "Smart Home", function() C:quit() end, "", nil)
    g:text(24, 100, W - 48, 120, "No /dashboard.json found on SD card.", { font = F(22), wrap = true })
    return
  end
  local back_fn = (#page_stack > 0) and function() page_id = table.remove(page_stack); C:invalidate() end or function() C:quit() end
  header(g, p.title or "Smart Home", back_fn, ha_status, function()
    if p.id == "bus" then bus_refresh() end
    _G.ha_refresh()
  end)

  if p.id == "bus" then
    local m, portrait = 16, H > W
    local bkw = portrait and (W - 2 * m) or ((W - 3 * m) // 2)
    local bkh = portrait and ((H - 68 - 2 * m) // 2) or (H - 68 - m)
    local st = stops_cfg()
    if #st == 0 then
      g:text(m, 90, W - 2 * m, 140, T("no_stops"), { font = F(20), wrap = true })
      return
    end
    if #st == 1 then bkw, bkh = W - 2 * m, H - 68 - m end
    for i, c in ipairs(st) do
      local bx = (portrait or i == 1) and m or (2 * m + bkw)
      local by = (portrait and i == 2) and (68 + bkh + m) or 68
      draw_bus_card(g, bx, by, bkw, bkh, states[c.entity] or "", c.label or "")
    end
    return
  elseif p.id == "calendar" then
    draw_calendar_weather(g)
    return
  elseif p.id == "blinds" then
    draw_blinds(g)
    return
  end

  local visible = {}
  for _, t in ipairs(p.tiles or {}) do
    local key = t.attribute and (t.entity .. "|" .. t.attribute) or t.entity
    local val = key and states[key] or nil
    if not (t.entity and val == "unavailable") then
      visible[#visible + 1] = t
    end
  end

  local cols = (p.grid and p.grid[1]) or (W >= H and 3 or 2)
  local rows = (p.grid and p.grid[2]) or math.max(1, math.ceil(#visible / cols))
  if W < H and cols > rows then cols, rows = rows, cols end
  if #visible < cols then cols = math.max(1, #visible) end
  rows = math.max(1, math.ceil(#visible / cols))

  local m, gap = 14, 10
  local top, bot = 68, H - 14
  local kw = (W - 2 * m - (cols - 1) * gap) // cols
  local kh = (bot - top - (rows - 1) * gap) // rows

  for i, t in ipairs(visible) do
    local c, r = (i - 1) % cols, (i - 1) // cols
    if r >= rows then break end
    local x, y = m + c * (kw + gap), top + r * (kh + gap)
    local key = t.attribute and (t.entity .. "|" .. t.attribute) or t.entity
    local val = key and states[key] or nil
    local inv = (t.type == "toggle" and val == "on") or (t.type == "cover" and (val == "closed" or val == "0"))
    local fg = inv and 0 or 15

    -- Soft dithered grayscale drop shadow
    g:pattern(x + 4, y + 4, kw, kh, { kind = "dot", density = 25, color = 15 })
    g:rect(x, y, kw, kh, { radius = 12, fill = inv and 15 or 0, color = 15, line_width = 2 })

    if t.type == "page" or t.type == "app" then
      local isz = (kh >= 110) and 64 or 36
      draw_room_icon(g, t.icon or t.target or t.label, x + kw // 2, y + kh // 2 - 14, isz, fg)
      local lbl = tostring(t.label or "")
      local lf = fit_font(lbl, { 22, 19, 17, 15, 13 }, true, kw - 16)
      g:text(x + 8, y + kh - 36, kw - 16, 28, lbl, { font = lf, align = "center", valign = "middle", color = fg })
    else
      local ikey = table.concat({ tostring(t.icon or ""), tostring(t.label or ""), tostring(t.entity or ""), tostring(t.type or "") }, " ")
      draw_room_icon(g, ikey, x + kw - 22, y + 20, 24, fg)
      local lbl = tostring(t.label or "")
      local lf = fit_font(lbl, { 17, 15, 13 }, true, kw - 46)
      g:text(x + 12, y + 10, kw - 46, 22, lbl, { font = lf, color = fg })

      local main_txt = "-"
      if t.type == "toggle" then main_txt = val == "on" and T("on") or (val == "off" and T("off") or "-")
      elseif t.type == "cover" then local n = tonumber(val); main_txt = n and (n .. " %") or (val or "-")
      elseif t.type == "action" then main_txt = val or T("run_lbl")
      else main_txt = (val or "-") .. (t.unit or "") end

      local mf = fit_font(main_txt, { 28, 24, 19, 17, 15, 13 }, true, kw - 24)
      g:text(x + 12, y + 40, kw - 24, kh - 66, main_txt, { font = mf, color = fg, wrap = true })

      local sub = (t.sub_entity and states[t.sub_entity]) and ((t.sub_prefix or "") .. states[t.sub_entity])
                  or ((t.type == "toggle" or t.type == "sensor") and T("long_more") or nil)
      if sub then
        local sf = fit_font(sub, { 15, 13 }, false, kw - 24)
        g:text(x + 12, y + kh - 24, kw - 24, 20, sub, { font = sf, color = fg })
      end
    end

    zone(x, y, kw, kh, function(is_long)
      local tp = t.type or "sensor"
      if is_long and t.entity and (tp == "toggle" or tp == "sensor") then
        open_detail(t.entity)
        return
      end
      if tp == "toggle" and t.entity then
        local dom = t.entity:match("^([^%.]+)%.") or "homeassistant"
        C.ha:call(dom .. ".toggle", { entity_id = t.entity })
        states[t.entity] = (states[t.entity] == "on") and "off" or "on"
        C:invalidate(); schedule_poll(2000)
      elseif tp == "cover" and t.entity then
        local svc = (val == "open" or (tonumber(val) or 0) > 50) and "cover.close_cover" or "cover.open_cover"
        C.ha:call(svc, { entity_id = t.entity })
        schedule_poll(3000)
      elseif tp == "action" and t.service then
        C.ha:call(t.service, t.data or (t.entity and { entity_id = t.entity } or {}))
        schedule_poll(2000)
      elseif tp == "page" and t.target then
        page_stack[#page_stack + 1] = page_id; page_id = t.target
        if t.target == "bus" then bus_refresh(); schedule_poll(1500) end
        C:invalidate()
      elseif tp == "app" and t.target then
        C:launch(t.target)
      end
    end)
  end
end

-- ------------------------------------------------------------------ Gallery / Photo Frame (SPI-safe async SD loading)
local function scan_gallery()
  gal_files = {}
  gal_scanned = true
  if not C.sd:available() then return end
  local function scan_dir(dir)
    local list = C.sd:list(dir)
    if type(list) ~= "table" then return end
    for _, e in ipairs(list) do
      if not e.dir and e.name then
        local low = e.name:lower()
        if low:match("%.jpe?g$") or low:match("%.png$") or low:match("%.bmp$") then
          if e.name:sub(1, 1) ~= "." then
            gal_files[#gal_files + 1] = (dir == "/" and "" or dir) .. "/" .. e.name
          end
        end
      end
    end
  end
  scan_dir("/photos")
  scan_dir("/images")
  scan_dir("/gallery")
  if #gal_files == 0 then scan_dir("/") end
  table.sort(gal_files)
end

local function load_gallery_async(tries)
  tries = tries or 0
  if view ~= "gallery" then gal_loading = false; return end
  if C.sd:panel_busy() and tries < 20 then
    C:after(250, function() load_gallery_async(tries + 1) end)
    return
  end
  if not gal_scanned then scan_gallery() end
  if #gal_files == 0 then
    gal_loading = false
    C:invalidate()
    return
  end
  if gal_idx < 1 then gal_idx = #gal_files end
  if gal_idx > #gal_files then gal_idx = 1 end
  local path = gal_files[gal_idx]
  if path ~= gal_loaded then
    if gal_layer then gal_layer:release(); gal_layer = nil end
    collectgarbage("collect")
    if true then
      collectgarbage("collect")
      if C.budget and C.budget.extend then C.budget:extend(15000) end
      local lyr, why = C.sd:image(path, W, H, { fill = gal_fill() })
      if not lyr and type(why) == "string" and why:lower():find("memory") then
        -- Free memory (music cover) and retry once
        if cover_layer then cover_layer:release(); cover_layer = nil; cover_url_loaded = "" end
        collectgarbage("collect")
        lyr, why = C.sd:image(path, W, H, { fill = gal_fill() })
      end
      if lyr then
        gal_layer = lyr
        gal_loaded = path
        gal_err = false
      else
        gal_loaded = path
        gal_err = T("gal_err") .. (why and ("\n" .. tostring(why)) or "")
      end
    end
  end
  gal_loading = false
  C:invalidate()
end

local function gal_step(delta)
  if gal_loading or #gal_files == 0 then return end
  gal_idx = gal_idx + delta
  if gal_idx < 1 then gal_idx = #gal_files end
  if gal_idx > #gal_files then gal_idx = 1 end
  gal_loading = true
  C:after(150, function() load_gallery_async(0) end)
end

-- Photo frame: fill display by default; long press in the center toggles
function gal_fill() return C.storage:read("gal_fill") ~= "0" end

local function draw_gallery(g)
  if gal_loading and not gal_layer then
    header(g, "Gallery", function() C:quit() end, "", nil)
    g:text(24, H // 2 - 20, W - 48, 40, T("gal_load"), { font = F(22, true), align = "center" })
    return
  end
  if #gal_files == 0 then
    header(g, "Gallery", function() C:quit() end, "", nil)
    g:text(24, 120, W - 48, 120, T("gal_empty"), { font = F(20), wrap = true, align = "center" })
    return
  end
  if gal_layer then
    local iw, ih = gal_layer:size()
    g:image(gal_layer, (W - iw) // 2, (H - ih) // 2)
  elseif gal_err then
    header(g, "Gallery", function() C:quit() end, gal_idx .. "/" .. #gal_files, nil)
    g:text(24, H // 2 - 30, W - 48, 80, type(gal_err) == "string" and gal_err or T("gal_err"), { font = F(20), wrap = true, align = "center" })
  end
  -- Top-left corner = back to menu, left/right = prev/next photo
  zone(0, 0, W // 3, H, function() gal_step(-1) end)
  zone(W // 3, 0, W - W // 3, H, function(long)
    if long then
      C.storage:write("gal_fill", gal_fill() and "0" or "1")
      gal_loaded = ""
      if gal_layer then gal_layer:release(); gal_layer = nil end
      gal_loading = true
      C:invalidate()
      C:after(150, function() load_gallery_async(0) end)
    else gal_step(1) end
  end)
  zone(0, 0, 120, 90, function() C:quit() end)
end

function on_draw(ctx, g)
  W, H = ctx.screen.width, ctx.screen.height
  zones = {}
  if view == "gallery" then draw_gallery(g)
  elseif view == "setup" then draw_setup(g)
  elseif view == "music" then draw_music(g)
  elseif view == "detail" then draw_detail(g)
  else draw_ha(g) end
end

function on_input(ctx, ev)
  if ev.type == "pointer" and ev.phase == "up" then
    local z = hit(ev.x, ev.y)
    if z and z.fn then z.fn(ev.gesture == "long"); return true end
  elseif ev.type == "key" and ev.phase == "up" and ev.key == "back" then
    if view == "detail" then view = "ha"; ctx:invalidate(); return true end
    if view == "ha" and #page_stack > 0 then page_id = table.remove(page_stack); ctx:invalidate(); return true end
    return false
  end
  return false
end

function on_load(ctx)
  C = ctx
  if ctx.prefs then apply_lang(ctx.prefs:get("lang") or "en") end
  if ctx.screen then W, H = ctx.screen.width, ctx.screen.height end
  local arg = ctx.launch_arg
  cfg = load_json()
  if cfg then page_id = cfg.pages[1].id end
  if arg == "setup" then view = "setup"; setup_step = 1
  elseif arg == "gallery" then
    if cover_layer then cover_layer:release(); cover_layer = nil end
    cover_url_loaded = ""
    view = "gallery"
    gal_scanned = false
    gal_loaded = ""
    gal_err = false
    gal_loading = true
    C:after(200, function() load_gallery_async(0) end)
  elseif arg == "music" then view = "music"; _G.ha_refresh()
  else view = "ha"; _G.ha_refresh() end
end

function on_resume(ctx)
  if ctx.screen then W, H = ctx.screen.width, ctx.screen.height end
  if view == "gallery" then
    if not gal_layer and not gal_loading then
      gal_loaded = ""
      gal_loading = true
      C:after(150, function() load_gallery_async(0) end)
    else
      ctx:invalidate()
    end
  elseif view ~= "setup" then
    _G.ha_refresh()
  else
    ctx:invalidate()
  end
end

function on_leave()
  if cover_layer then cover_layer:release(); cover_layer = nil end
  if gal_layer then gal_layer:release(); gal_layer = nil end
  gal_loaded = ""
  gal_loading = false
end
