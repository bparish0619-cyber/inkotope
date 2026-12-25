#pragma once
// Lightweight, zero-allocation i18n table for Parchment OS core UI.
// Languages: 0=en (English), 1=es (Spanish), 2=fr (French), 3=de (German), 4=ja (Japanese), 5=zh (Chinese Simplified).
#include <string>

namespace esphome {
namespace inkapp {
namespace i18n {

static constexpr int LANG_COUNT = 6;

inline const char *id_to_code(int lang) {
  static const char *const CODES[LANG_COUNT] = {"en", "es", "fr", "de", "ja", "zh"};
  return (lang >= 0 && lang < LANG_COUNT) ? CODES[lang] : "en";
}

inline const char *id_to_name(int lang) {
  static const char *const NAMES[LANG_COUNT] = {"English", "Español", "Français", "Deutsch", "日本語", "中文"};
  return (lang >= 0 && lang < LANG_COUNT) ? NAMES[lang] : "English";
}

inline int code_to_id(const std::string &code) {
  if (code == "es") return 1;
  if (code == "fr") return 2;
  if (code == "de") return 3;
  if (code == "ja") return 4;
  if (code == "zh") return 5;
  return 0;
}

inline const char *weekday(int lang, int dow) {
  // ESPHome day_of_week: 1=Sun .. 7=Sat
  static const char *const W[LANG_COUNT][7] = {
      {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"},
      {"DOMINGO", "LUNES", "MARTES", "MIÉRCOLES", "JUEVES", "VIERNES", "SÁBADO"},
      {"DIMANCHE", "LUNDI", "MARDI", "MERCREDI", "JEUDI", "VENDREDI", "SAMEDI"},
      {"SONNTAG", "MONTAG", "DIENSTAG", "MITTWOCH", "DONNERSTAG", "FREITAG", "SAMSTAG"},
      {"日曜日", "月曜日", "火曜日", "水曜日", "木曜日", "金曜日", "土曜日"},
      {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"},
  };
  int l = (lang >= 0 && lang < LANG_COUNT) ? lang : 0;
  int d = (dow >= 1 && dow <= 7) ? (dow - 1) : 0;
  return W[l][d];
}

inline const char *month(int lang, int m) {
  static const char *const M[LANG_COUNT][12] = {
      {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"},
      {"Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio", "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"},
      {"Janvier", "Février", "Mars", "Avril", "Mai", "Juin", "Juillet", "Août", "Septembre", "Octobre", "Novembre", "Décembre"},
      {"Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember"},
      {"1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月"},
      {"1月", "2月", "3月", "4月", "5月", "6月", "7月", "8月", "9月", "10月", "11月", "12月"},
  };
  int l = (lang >= 0 && lang < LANG_COUNT) ? lang : 0;
  int idx = (m >= 1 && m <= 12) ? (m - 1) : 0;
  return M[l][idx];
}

enum Key {
  // Quick Bar
  QB_BACK,
  QB_CLOSE,
  QB_CLOCK,
  QB_REFRESH,
  QB_LOCK,
  QB_WIFI_ON,
  QB_WIFI_OFF,
  QB_KEYBOARD,
  QB_BT_ON,
  QB_BT_OFF,
  QB_SOUND_ON,
  QB_SOUND_OFF,
  QB_AUTOROT,
  QB_LOCKED,
  QB_SLEEP,
  QB_MODE_HA,
  QB_MODE_SOLO,
  QB_SWIPE_CLOSE,
  // Clock & Night
  NIGHT_GOOD,
  NIGHT_SLEEPING,
  NIGHT_MODE_LBL,
  NIGHT_WIFI_OFF_TAG,
  NIGHT_TAP_WAKE,
  CLK_SYNCING,
  CLK_SOLO,
  CLK_HA,
  CLK_TIMER,
  CLK_BATTERY,
  CLK_TAP_MENU,
  // Page headers
  HDR_MENU,
  HDR_MUSIC,
  HDR_TIMER,
  HDR_APPS,
  HDR_FILES,
  HDR_SETTINGS,
  HDR_GUIDE,
  HDR_BT,
  HDR_LANGUAGE,
  // Main Menu
  MM_SMART_HOME,
  MM_MUSIC,
  MM_MEDIA_PLAYER,
  MM_TIMER,
  MM_POMODORO,
  MM_SD_CARD,
  MM_BOOKS_FILES,
  MM_APPS,
  MM_NOTES,
  MM_NOTES_SUB,
  MM_GALLERY,
  MM_PHOTO_FRAME,
  MM_SETTINGS,
  // Timer / Pomodoro / Alarm
  TM_TIMER,
  TM_POMO,
  TM_ALARM,
  TM_ALARM_RING,
  TM_ALARM_ON,
  TM_ALARM_OFF,
  TM_TURN_OFF,
  TM_TURN_ON,
  TM_ROUND,
  TM_DONE,
  TM_MIN_LEFT,
  TM_PRESS_START,
  TM_SKIP,
  TM_RESET,
  TM_PAUSE,
  TM_START,
  // Apps & Files
  APP_PAGE,
  BTN_NEXT,
  BTN_PREV,
  FILES_NO_WIFI,
  FILES_TITLE,
  // Settings tabs
  SET_TAB_GEN,
  SET_TAB_CLK,
  SET_TAB_WIRE,
  // Settings Tab 0 (General)
  SET_MODE,
  SET_AUTO_ON,
  SET_AUTO_OFF,
  SET_ORIENT,
  SET_FLIP,
  SET_CALIB,
  SET_LOGO_HDR,
  SET_LOGO_SHOW,
  SET_LOGO_HIDE,
  SET_GHOST_HDR,
  SET_GHOST_AUTO,
  SET_GHOST_PART,
  SET_GHOST_NOW,
  SET_LANG_HELP,
  SET_GUIDE,
  SET_SETUP,
  // Settings Tab 1 (Clock)
  SET_CLK_DESIGN,
  SET_CLK_CLASSIC,
  SET_CLK_MINIMAL,
  SET_CLK_ANALOG,
  SET_CLK_FLIP,
  SET_CLK_WORDS,
  SET_CLK_DIAL,
  SET_TIME_FMT,
  SET_12H,
  SET_24H,
  SET_TIME_ZONE,
  SET_NIGHT_HDR,
  SET_ON,
  SET_OFF,
  SET_NIGHT_DISP,
  SET_ND_LOGO,
  SET_ND_CLOCK,
  SET_ND_SLEEP,
  SET_ND_WIFI_OFF,
  SET_ND_WIFI_ON,
  // Settings Tab 2 (Wireless)
  SET_WIFI_STAT,
  SET_WIFI_OFF,
  SET_WIFI_CONN,
  SET_Q_EXC,
  SET_Q_GOOD,
  SET_Q_FAIR,
  SET_Q_WEAK,
  SET_WIFI_PWR_HDR,
  SET_PWR_MAX,
  SET_PWR_SAVE,
  SET_NETWORKS,
  SET_BT_HDR,
  SET_BT_ON,
  SET_BT_OFF,
  SET_DEVICES,
  SET_OTA_HDR,
  SET_OTA_START,
  SET_OTA_STOP,
  SET_BAT_WEB,
  SET_SLEEP_ON,
  SET_SLEEP_OFF,
  SET_SLEEP_NOW,
  SET_FILES_AI,
  // Bluetooth page
  BT_STATUS_PREFIX,
  BT_SCANNING,
  BT_SCAN,
  BT_BACK_SET,
  BT_HINT_OFF,
  BT_HINT_SCAN,
  BT_HINT_NONE,
  // Language page
  LANG_HINT,
  LANG_SAVED_NOTE,
  // Guide section headings & labels
  GD_SEC,
  GD_H1, GD_B1A, GD_B1B, GD_B1C, GD_B1D, GD_B1E,
  GD_H2, GD_B2A, GD_B2B, GD_B2C, GD_B2D, GD_B2E,
  GD_H3, GD_B3A, GD_B3B, GD_B3C, GD_B3D, GD_B3E,
  GD_H4, GD_B4A, GD_B4B, GD_B4C, GD_B4D, GD_B4E,
  GD_H5, GD_B5A, GD_B5B, GD_B5C, GD_B5D,
  GD_H6, GD_B6A, GD_B6B, GD_B6C,
  GD_H7, GD_B7A, GD_B7B, GD_B7C,
  GD_H8, GD_B8A, GD_B8B, GD_B8C,
  // Battery & Power page
  HDR_BATTERY,
  SET_BATTERY_BTN,
  BAT_DISCHARGING,
  BAT_CHARGING,
  BAT_USB_PWR,
  BAT_FULL,
  BAT_UNAVAIL,
  BAT_LIVE_DRAW,
  BAT_EST_LIFE,
  BAT_EST_FULL,
  BAT_AVG_LBL,
  BAT_VOLTAGE,
  BAT_TEMP_PWR,
  BAT_CELL_CAP,
  BAT_REFRESH,
  BAT_MEASURING,
  BAT_NOTE,
  KEY_COUNT
};

inline const char *tr(int lang, Key k) {
  static const char *const T[KEY_COUNT][LANG_COUNT] = {
      // Quick Bar
      /* QB_BACK */        {"Back", "Atrás", "Retour", "Zurück", "戻る", "返回"},
      /* QB_CLOSE */       {"Close", "Cerrar", "Fermer", "Schließen", "閉じる", "关闭"},
      /* QB_CLOCK */       {"Clock", "Reloj", "Horloge", "Uhr", "時計", "时钟"},
      /* QB_REFRESH */     {"Refresh", "Actualizar", "Actualiser", "Aktualis.", "更新", "刷新"},
      /* QB_LOCK */        {"Lock", "Bloquear", "Verrou", "Sperre", "ロック", "锁定"},
      /* QB_WIFI_ON */     {"Wi-Fi on", "Wi-Fi sí", "Wi-Fi on", "WLAN an", "Wi-Fi ON", "Wi-Fi 开"},
      /* QB_WIFI_OFF */    {"Wi-Fi off", "Wi-Fi no", "Wi-Fi off", "WLAN aus", "Wi-Fi OFF", "Wi-Fi 关"},
      /* QB_KEYBOARD */    {"Keyboard", "Teclado", "Clavier", "Tastatur", "キーボード", "键盘"},
      /* QB_BT_ON */       {"BT on", "BT sí", "BT on", "BT an", "BT ON", "蓝牙 开"},
      /* QB_BT_OFF */      {"BT off", "BT no", "BT off", "BT aus", "BT OFF", "蓝牙 关"},
      /* QB_SOUND_ON */    {"Sound on", "Sonido sí", "Son on", "Ton an", "音 ON", "声音 开"},
      /* QB_SOUND_OFF */   {"Sound off", "Sonido no", "Son off", "Ton aus", "音 OFF", "声音 关"},
      /* QB_AUTOROT */     {"Auto-Rot.", "Auto-Gir.", "Auto-Rot.", "Auto-Dreh", "自動回転", "自动旋转"},
      /* QB_LOCKED */      {"Locked", "Fijo", "Fixe", "Fixiert", "固定", "已固定"},
      /* QB_SLEEP */       {"Sleep", "Dormir", "Veille", "Schlaf", "スリープ", "休眠"},
      /* QB_MODE_HA */     {"Mode: HA", "Modo: HA", "Mode: HA", "Modus: HA", "モード: HA", "模式: HA"},
      /* QB_MODE_SOLO */   {"Mode: Solo", "Modo: Solo", "Mode: Solo", "Modus: Solo", "モード: 単独", "模式: 独立"},
      /* QB_SWIPE_CLOSE */ {"swipe up to close", "desliza arriba para cerrar", "glisser en haut pour fermer", "nach oben wischen", "上にスワイプで閉じる", "上滑关闭"},
      // Clock & Night
      /* NIGHT_GOOD */         {"Good Night", "Buenas noches", "Bonne nuit", "Gute Nacht", "おやすみなさい", "晚安"},
      /* NIGHT_SLEEPING */     {"Sleeping · Press OK / Up / Down to wake", "En reposo · Pulsa OK / Arriba / Abajo", "En veille · Appuyez sur OK / Haut / Bas", "Ruhezustand · OK / Hoch / Runter zum Wecken", "スリープ中・OK / 上 / 下で復帰", "休眠中 · 按 OK / 上 / 下唤醒"},
      /* NIGHT_MODE_LBL */     {"Night Mode", "Modo noche", "Mode nuit", "Nachtmodus", "ナイトモード", "夜间模式"},
      /* NIGHT_WIFI_OFF_TAG */ {" (Wi-Fi off)", " (Wi-Fi no)", " (Wi-Fi off)", " (WLAN aus)", " (Wi-Fi OFF)", " (Wi-Fi 关)"},
      /* NIGHT_TAP_WAKE */     {"Tap to wake", "Toca para activar", "Touchez pour réveiller", "Tippen zum Wecken", "タップで復帰", "点击唤醒"},
      /* CLK_SYNCING */        {"Syncing time ...", "Sincronizando hora ...", "Synchro de l'heure ...", "Zeit wird synchronisiert ...", "時刻を同期中 ...", "正在同步时间 ..."},
      /* CLK_SOLO */           {"Standalone", "Independiente", "Autonome", "Eigenständig", "スタンドアロン", "独立模式"},
      /* CLK_HA */             {"Home Assistant", "Home Assistant", "Home Assistant", "Home Assistant", "Home Assistant", "Home Assistant"},
      /* CLK_TIMER */          {"Timer", "Temporizador", "Minuteur", "Timer", "タイマー", "计时器"},
      /* CLK_BATTERY */        {"Battery", "Batería", "Batterie", "Akku", "バッテリー", "电量"},
      /* CLK_TAP_MENU */       {"Tap for Menu", "Toca para menú", "Touchez: menu", "Tippen: Menü", "タップでメニュー", "点击打开菜单"},
      // Headers
      /* HDR_MENU */     {"Menu", "Menú", "Menu", "Menü", "メニュー", "菜单"},
      /* HDR_MUSIC */    {"Music", "Música", "Musique", "Musik", "音楽", "音乐"},
      /* HDR_TIMER */    {"Timer", "Temporizador", "Minuteur", "Timer", "タイマー", "计时器"},
      /* HDR_APPS */     {"Apps", "Apps", "Apps", "Apps", "アプリ", "应用"},
      /* HDR_FILES */    {"Files via Wi-Fi", "Archivos por Wi-Fi", "Fichiers par Wi-Fi", "Dateien per WLAN", "Wi-Fi ファイル", "Wi-Fi 文件管理"},
      /* HDR_SETTINGS */ {"Settings", "Ajustes", "Réglages", "Einstellungen", "設定", "设置"},
      /* HDR_GUIDE */    {"Parchment OS · Guide", "Parchment OS · Guía", "Parchment OS · Guide", "Parchment OS · Hilfe", "Parchment OS · ガイド", "Parchment OS · 指南"},
      /* HDR_BT */       {"Bluetooth Devices", "Dispositivos Bluetooth", "Appareils Bluetooth", "Bluetooth-Geräte", "Bluetooth デバイス", "蓝牙设备"},
      /* HDR_LANGUAGE */ {"Language", "Idioma", "Langue", "Sprache", "言語", "语言"},
      // Main Menu
      /* MM_SMART_HOME */   {"Smart Home", "Casa", "Maison", "Smart Home", "スマートホーム", "智能家居"},
      /* MM_MUSIC */        {"Music", "Música", "Musique", "Musik", "音楽", "音乐"},
      /* MM_MEDIA_PLAYER */ {"Media Player", "Reproductor", "Lecteur", "Mediaplayer", "プレーヤー", "播放器"},
      /* MM_TIMER */        {"Timer", "Temporizador", "Minuteur", "Timer", "タイマー", "计时器"},
      /* MM_POMODORO */     {"Pomodoro", "Pomodoro", "Pomodoro", "Pomodoro", "ポモドーロ", "番茄钟"},
      /* MM_SD_CARD */      {"SD Card", "Tarjeta SD", "Carte SD", "SD-Karte", "SD カード", "SD 卡"},
      /* MM_BOOKS_FILES */  {"Books & Files", "Libros y archivos", "Livres & fichiers", "Bücher & Dateien", "本とファイル", "书籍与文件"},
      /* MM_APPS */         {"Apps", "Apps", "Apps", "Apps", "アプリ", "应用"},
      /* MM_NOTES */        {"Notes", "Notas", "Notes", "Notizen", "メモ", "笔记"},
      /* MM_NOTES_SUB */    {"Voice & To-Do", "Voz y tareas", "Voix & tâches", "Sprache & To-Do", "音声とタスク", "语音与待办"},
      /* MM_GALLERY */      {"Gallery", "Galería", "Galerie", "Galerie", "ギャラリー", "相册"},
      /* MM_PHOTO_FRAME */  {"Photo Frame", "Marco digital", "Cadre photo", "Fotorahmen", "フォトフレーム", "相框"},
      /* MM_SETTINGS */     {"Settings", "Ajustes", "Réglages", "Einstellungen", "設定", "设置"},
      // Timer / Pomodoro / Alarm
      /* TM_TIMER */       {"Timer", "Temporizador", "Minuteur", "Timer", "タイマー", "计时器"},
      /* TM_POMO */        {"Pomodoro", "Pomodoro", "Pomodoro", "Pomodoro", "ポモドーロ", "番茄钟"},
      /* TM_ALARM */       {"Alarm", "Alarma", "Alarme", "Wecker", "アラーム", "闹钟"},
      /* TM_ALARM_RING */  {"Alarm ringing! Press OK", "¡Alarma! Pulsa OK", "Alarme ! Appuyez OK", "Wecker! OK drücken", "アラーム中！OKで停止", "闹钟响了！按 OK"},
      /* TM_ALARM_ON */    {"Alarm enabled", "Alarma activada", "Alarme activée", "Wecker aktiv", "アラーム有効", "闹钟已开启"},
      /* TM_ALARM_OFF */   {"Alarm off", "Alarma desactivada", "Alarme arrêtée", "Wecker aus", "アラームオフ", "闹钟已关闭"},
      /* TM_TURN_OFF */    {"Turn Off", "Desactivar", "Désactiver", "Ausschalten", "オフにする", "关闭"},
      /* TM_TURN_ON */     {"Turn On", "Activar", "Activer", "Einschalten", "オンにする", "开启"},
      /* TM_ROUND */       {"Round", "Ronda", "Cycle", "Runde", "ラウンド", "回合"},
      /* TM_DONE */        {"Time is up! Press OK", "¡Tiempo! Pulsa OK", "Temps écoulé ! OK", "Zeit um! OK drücken", "時間です！OKを押す", "时间到！按 OK"},
      /* TM_MIN_LEFT */    {"minutes left", "minutos restantes", "minutes restantes", "Minuten übrig", "分残り", "分钟剩余"},
      /* TM_PRESS_START */ {"Press Start", "Pulsa Iniciar", "Appuyez Démarrer", "Start drücken", "開始を押してください", "点击开始"},
      /* TM_SKIP */        {"Skip", "Saltar", "Passer", "Überspr.", "スキップ", "跳过"},
      /* TM_RESET */       {"Reset", "Reiniciar", "Réinit.", "Zurücksetz.", "リセット", "重置"},
      /* TM_PAUSE */       {"Pause", "Pausa", "Pause", "Pause", "一時停止", "暂停"},
      /* TM_START */       {"Start", "Iniciar", "Démarrer", "Start", "開始", "开始"},
      // Apps & Files
      /* APP_PAGE */       {"Page", "Pág.", "Page", "Seite", "ページ", "第"},
      /* BTN_NEXT */       {"Next ›", "Sig. ›", "Suiv. ›", "Weiter ›", "次へ ›", "下一页 ›"},
      /* BTN_PREV */       {"‹ Prev", "‹ Ant.", "‹ Préc.", "‹ Zurück", "‹ 前へ", "‹ 上一页"},
      /* FILES_NO_WIFI */  {"No Wi-Fi", "Sin Wi-Fi", "Pas de Wi-Fi", "Kein WLAN", "Wi-Fi 未接続", "无 Wi-Fi"},
      /* FILES_TITLE */    {"File Manager & OTA", "Archivos y OTA", "Fichiers & OTA", "Dateien & OTA", "ファイル管理・OTA", "文件管理与 OTA"},
      // Settings Tabs
      /* SET_TAB_GEN */    {"General", "General", "Général", "Allgemein", "一般", "通用"},
      /* SET_TAB_CLK */    {"Clock", "Reloj", "Horloge", "Uhr", "時計", "时钟"},
      /* SET_TAB_WIRE */   {"Wireless", "Red", "Réseau", "Funk", "無線", "无线"},
      // Tab 0 (General)
      /* SET_MODE */       {"MODE", "MODO", "MODE", "MODUS", "モード", "模式"},
      /* SET_AUTO_ON */    {"Auto On", "Auto sí", "Auto on", "Auto an", "自動ON", "自动开"},
      /* SET_AUTO_OFF */   {"Auto Off", "Auto no", "Auto off", "Auto aus", "自動OFF", "自动关"},
      /* SET_ORIENT */     {"ORIENTATION", "ORIENTACIÓN", "ORIENTATION", "AUSRICHTUNG", "画面の向き", "屏幕方向"},
      /* SET_FLIP */       {"Flip", "Girar", "Inverser", "Drehen", "反転", "翻转"},
      /* SET_CALIB */      {"Calibrate", "Calibrar", "Calibrer", "Kalibr.", "校正", "校准"},
      /* SET_LOGO_HDR */   {"HOME SCREEN LOGO", "LOGO INICIAL", "LOGO D'ACCUEIL", "STARTBILD-LOGO", "ホームロゴ", "主屏徽标"},
      /* SET_LOGO_SHOW */  {"Show Logo", "Mostrar", "Afficher", "Zeigen", "表示", "显示"},
      /* SET_LOGO_HIDE */  {"Hide Logo", "Ocultar", "Masquer", "Ausblend.", "非表示", "隐藏"},
      /* SET_GHOST_HDR */  {"GHOSTING GUARD", "ANTIFANTASMA", "ANTI-RÉMANENCE", "GHOSTING-SCHUTZ", "残像対策", "残影清理"},
      /* SET_GHOST_AUTO */ {"Auto (12)", "Auto (12)", "Auto (12)", "Auto (12)", "自動(12)", "自动(12)"},
      /* SET_GHOST_PART */ {"Partial", "Parcial", "Partiel", "Teilweise", "部分のみ", "仅局部"},
      /* SET_GHOST_NOW */  {"Clean Now", "Limpiar", "Nettoyer", "Reinigen", "今すぐ消去", "立即清理"},
      /* SET_LANG_HELP */  {"LANGUAGE & HELP", "IDIOMA Y AYUDA", "LANGUE & AIDE", "SPRACHE & HILFE", "言語とヘルプ", "语言与帮助"},
      /* SET_GUIDE */      {"Guide", "Guía", "Guide", "Hilfe", "ガイド", "指南"},
      /* SET_SETUP */      {"Setup", "Config.", "Config.", "Setup", "初期設定", "向导"},
      // Tab 1 (Clock)
      /* SET_CLK_DESIGN */  {"CLOCK DESIGN", "DISEÑO DEL RELOJ", "STYLE D'HORLOGE", "UHRENDESIGN", "時計デザイン", "时钟样式"},
      /* SET_CLK_CLASSIC */ {"Classic", "Clásico", "Classique", "Klassisch", "クラシック", "经典"},
      /* SET_CLK_MINIMAL */ {"Minimal", "Mínimo", "Minimal", "Minimal", "ミニマル", "简约"},
      /* SET_CLK_ANALOG */  {"Analog", "Analógico", "Analog.", "Analog", "アナログ", "指针"},
      /* SET_CLK_FLIP */    {"Flip", "Flip", "À volets", "Klappuhr", "フリップ", "翻页"},
      /* SET_CLK_WORDS */   {"Words", "Palabras", "Mots", "Worte", "ワード", "文字"},
      /* SET_CLK_DIAL */    {"Dial", "Esfera", "Cadran", "Zifferbl.", "ダイヤル", "表盘"},
      /* SET_TIME_FMT */    {"TIME FORMAT", "FORMATO DE HORA", "FORMAT D'HEURE", "ZEITFORMAT", "時刻形式", "时间格式"},
      /* SET_12H */         {"12-Hour", "12 horas", "12 h", "12 Std.", "12時間", "12小时"},
      /* SET_24H */         {"24-Hour", "24 horas", "24 h", "24 Std.", "24時間", "24小时"},
      /* SET_TIME_ZONE */   {"TIME ZONE", "ZONA HORARIA", "FUSEAU HORAIRE", "ZEITZONE", "タイムゾーン", "时区"},
      /* SET_NIGHT_HDR */   {"NIGHT MODE & SCHEDULE", "MODO NOCHE Y HORARIO", "MODE NUIT & HORAIRE", "NACHTMODUS & ZEITPLAN", "ナイトモードと時間", "夜间模式与时段"},
      /* SET_ON */          {"On", "Sí", "On", "An", "オン", "开"},
      /* SET_OFF */         {"Off", "No", "Off", "Aus", "オフ", "关"},
      /* SET_NIGHT_DISP */  {"NIGHT DISPLAY & WI-FI", "PANTALLA NOCHE Y WI-FI", "AFFICH. NUIT & WI-FI", "NACHTANZEIGE & WLAN", "夜間表示と Wi-Fi", "夜间显示与 Wi-Fi"},
      /* SET_ND_LOGO */     {"Logo", "Logo", "Logo", "Logo", "ロゴ", "徽标"},
      /* SET_ND_CLOCK */    {"Clock", "Reloj", "Horloge", "Uhr", "時計", "时钟"},
      /* SET_ND_SLEEP */    {"Sleep", "Dormir", "Veille", "Schlaf", "休止", "休眠"},
      /* SET_ND_WIFI_OFF */ {"Wi-Fi Off", "Wi-Fi no", "Wi-Fi off", "WLAN aus", "Wi-Fi 切", "Wi-Fi 关"},
      /* SET_ND_WIFI_ON */  {"Wi-Fi On", "Wi-Fi sí", "Wi-Fi on", "WLAN an", "Wi-Fi 入", "Wi-Fi 开"},
      // Tab 2 (Wireless)
      /* SET_WIFI_STAT */    {"WI-FI STATUS", "ESTADO WI-FI", "STATUT WI-FI", "WLAN-STATUS", "Wi-Fi 状態", "Wi-Fi 状态"},
      /* SET_WIFI_OFF */     {"Wi-Fi is off", "Wi-Fi apagado", "Wi-Fi désactivé", "WLAN ist aus", "Wi-Fi はオフです", "Wi-Fi 已关闭"},
      /* SET_WIFI_CONN */    {"Connecting to Wi-Fi...", "Conectando a Wi-Fi...", "Connexion Wi-Fi...", "Verbinde mit WLAN...", "Wi-Fi 接続中...", "正在连接 Wi-Fi..."},
      /* SET_Q_EXC */        {"Excellent", "Excelente", "Excellent", "Exzellent", "非常に良好", "极佳"},
      /* SET_Q_GOOD */       {"Good", "Buena", "Bon", "Gut", "良好", "良好"},
      /* SET_Q_FAIR */       {"Fair", "Regular", "Moyen", "Mäßig", "普通", "一般"},
      /* SET_Q_WEAK */       {"Weak", "Débil", "Faible", "Schwach", "弱い", "较弱"},
      /* SET_WIFI_PWR_HDR */ {"WI-FI POWER & NETWORKS", "POTENCIA Y REDES", "PUISSANCE & RÉSEAUX", "WLAN-LEISTUNG & NETZE", "Wi-Fi 出力と接続先", "Wi-Fi 功耗与网络"},
      /* SET_PWR_MAX */      {"Max Power", "Máxima", "Puiss. max", "Max. Leist.", "最大出力", "最大性能"},
      /* SET_PWR_SAVE */     {"Power Save", "Ahorro", "Éco", "Stromspar", "省電力", "省电模式"},
      /* SET_NETWORKS */     {"Networks ›", "Redes ›", "Réseaux ›", "Netze ›", "ネットワーク ›", "网络 ›"},
      /* SET_BT_HDR */       {"BLUETOOTH (KEYBOARD / HID)", "BLUETOOTH (TECLADO / HID)", "BLUETOOTH (CLAVIER / HID)", "BLUETOOTH (TASTATUR / HID)", "BLUETOOTH (キーボード)", "蓝牙 (键盘 / HID)"},
      /* SET_BT_ON */        {"BT On", "BT sí", "BT on", "BT an", "BT オン", "蓝牙开"},
      /* SET_BT_OFF */       {"BT Off", "BT no", "BT off", "BT aus", "BT オフ", "蓝牙关"},
      /* SET_DEVICES */      {"Devices ›", "Equipos ›", "Appareils ›", "Geräte ›", "デバイス ›", "设备 ›"},
      /* SET_OTA_HDR */      {"BLE FIRMWARE UPDATE (OTA)", "ACTUALIZAR FIRMWARE BLE", "MISE À JOUR BLE (OTA)", "BLE-FIRMWARE-UPDATE (OTA)", "BLE ファーム更新 (OTA)", "BLE 固件更新 (OTA)"},
      /* SET_OTA_START */    {"Start BLE OTA", "Iniciar OTA", "Lancer OTA", "BLE OTA start", "BLE OTA 開始", "启动 BLE OTA"},
      /* SET_OTA_STOP */     {"Stop BLE OTA", "Detener OTA", "Arrêter OTA", "BLE OTA stopp", "BLE OTA 停止", "停止 BLE OTA"},
      /* SET_BAT_WEB */      {"BATTERY & WEB TOOLS", "BATERÍA Y WEB", "BATTERIE & WEB", "AKKU & WEB-TOOLS", "電池と Web ツール", "电池与网页工具"},
      /* SET_SLEEP_ON */     {"Auto Sleep: On", "Auto-sueño: Sí", "Veille auto: On", "Auto-Schlaf: An", "自動休止: ON", "自动休眠: 开"},
      /* SET_SLEEP_OFF */    {"Auto Sleep: Off", "Auto-sueño: No", "Veille auto: Off", "Auto-Schlaf: Aus", "自動休止: OFF", "自动休眠: 关"},
      /* SET_SLEEP_NOW */    {"Sleep Now", "Dormir ya", "Veille", "Jetzt schlafen", "今すぐ休止", "立即休眠"},
      /* SET_FILES_AI */     {"Files & AI", "Archivos e IA", "Fichiers & IA", "Dateien & KI", "ファイルと AI", "文件与 AI"},
      // Bluetooth page
      /* BT_STATUS_PREFIX */ {"Status: ", "Estado: ", "Statut : ", "Status: ", "状態: ", "状态: "},
      /* BT_SCANNING */      {"Scanning...", "Buscando...", "Recherche...", "Suche...", "検索中...", "扫描中..."},
      /* BT_SCAN */          {"Scan", "Buscar", "Rechercher", "Suchen", "検索", "扫描"},
      /* BT_BACK_SET */      {"‹ Settings", "‹ Ajustes", "‹ Réglages", "‹ Einstell.", "‹ 設定", "‹ 设置"},
      /* BT_HINT_OFF */      {"Bluetooth is off. Tap 'BT: Off' or 'Scan' above.", "Bluetooth apagado. Pulsa 'BT' o 'Buscar'.", "Bluetooth coupé. Touchez 'BT' ou 'Rechercher'.", "Bluetooth aus. Oben 'BT' oder 'Suchen' tippen.", "Bluetooth はオフです。上の「BT」か「検索」をタップ。", "蓝牙已关闭。请点击上方“BT”或“扫描”。"},
      /* BT_HINT_SCAN */     {"Scanning for BLE keyboards & devices...", "Buscando teclados y dispositivos BLE...", "Recherche de claviers & appareils BLE...", "Suche nach BLE-Tastaturen & Geräten...", "BLE キーボードとデバイスを検索中...", "正在扫描蓝牙键盘和设备..."},
      /* BT_HINT_NONE */     {"No devices found. Tap 'Scan'.", "Sin dispositivos. Pulsa 'Buscar'.", "Aucun appareil. Touchez 'Rechercher'.", "Keine Geräte gefunden. 'Suchen' tippen.", "見つかりません。「検索」をタップ。", "未找到设备。请点击“扫描”。"},
      // Language picker page
      /* LANG_HINT */       {"Select display language (saved automatically):", "Elige el idioma (se guarda automáticamente):", "Choisissez la langue (enregistrée auto.) :", "Anzeigesprache wählen (automatisch gespeichert):", "表示言語を選択（自動保存）:", "选择显示语言（自动保存）："},
      /* LANG_SAVED_NOTE */ {"Tip: You can change language anytime in Settings -> General.", "Puedes cambiarlo cuando quieras en Ajustes -> General.", "Modifiable à tout moment dans Réglages -> Général.", "Jederzeit änderbar unter Einstellungen -> Allgemein.", "設定 -> 一般 からいつでも変更できます。", "随时可在 设置 -> 通用 中更改。"},
      // Guide
      /* GD_SEC */ {"Section", "Sección", "Section", "Abschnitt", "セクション", "章节"},
      /* GD_H1 */ {"1. Gestures & Controls", "1. Gestos y controles", "1. Gestes et commandes", "1. Gesten & Tasten", "1. 操作とボタン", "1. 手势与按键"},
      /* GD_B1A */ {"• Swipe bottom -> up: Back to Menu", "• Desliza abajo -> arriba: Menú", "• Glisser bas -> haut : Menu", "• Unten -> oben wischen: Menü", "• 下から上へスワイプ：メニューに戻る", "• 从下往上滑动：返回菜单"},
      /* GD_B1B */ {"• Swipe top -> down: Quick Bar (Wi-Fi, BT, Sleep)", "• Desliza arriba -> abajo: Barra rápida", "• Glisser haut -> bas : Barre rapide", "• Oben -> unten: Schnellleiste", "• 上から下へスワイプ：クイックバー", "• 从上往下滑动：快捷栏"},
      /* GD_B1C */ {"• Swipe left / right: Cycle pages", "• Desliza izq. / der.: Cambiar página", "• Glisser gauche / droite : Pages", "• Links / rechts: Seiten wechseln", "• 左右スワイプ：ページ切替", "• 左右滑动：切换页面"},
      /* GD_B1D */ {"• Up / Down buttons: Cycle pages or scroll", "• Botones Arriba / Abajo: Páginas o scroll", "• Boutons Haut / Bas : Pages / défiler", "• Hoch / Runter: Seiten / Scrollen", "• 上 / 下ボタン：ページ切替・スクロール", "• 上 / 下键：翻页或滚动"},
      /* GD_B1E */ {"• OK button: Touch lock (apps: tap=OK, hold=Back)", "• Botón OK: Bloqueo táctil (apps: OK / mantener=Atrás)", "• Bouton OK : Verrou tactile (apps : OK / long=Retour)", "• OK-Taste: Touch-Sperre (Apps: kurz=OK, lang=Zurück)", "• OK ボタン：タッチロック（アプリ：短押し=OK、長押し=戻る）", "• OK 键：触控锁（应用中：短按=确认，长按=返回）"},

      /* GD_H2 */ {"2. Settings: General", "2. Ajustes: General", "2. Réglages : Général", "2. Einstellungen: Allgemein", "2. 設定：一般", "2. 设置：通用"},
      /* GD_B2A */ {"• Mode: Standalone or Home Assistant.", "• Modo: Independiente o Home Assistant.", "• Mode : Autonome ou Home Assistant.", "• Modus: Eigenständig oder Home Assistant.", "• モード：スタンドアロン または Home Assistant。", "• 模式：独立模式 或 Home Assistant。"},
      /* GD_B2B */ {"• Orientation: Auto On/Off, Flip 180°, Calibrate.", "• Orientación: Auto, Girar 180°, Calibrar.", "• Orientation : Auto, Inverser 180°, Calibrer.", "• Ausrichtung: Auto, Drehen 180°, Kalibrieren.", "• 向き：自動ON/OFF、180°反転、校正。", "• 方向：自动、翻转180°、校准。"},
      /* GD_B2C */ {"• Logo: Show or hide Parchment OS logo.", "• Logo: Mostrar u ocultar el logo.", "• Logo : Afficher ou masquer le logo.", "• Logo: Logo anzeigen oder ausblenden.", "• ロゴ：ホーム画面のロゴ表示切替。", "• 徽标：显示或隐藏主屏徽标。"},
      /* GD_B2D */ {"• Ghosting Guard: Auto (12), Partial, Clean Now.", "• Antifantasma: Auto (12), Parcial o Limpiar.", "• Anti-rémanence : Auto (12), Partiel, Nettoyer.", "• Ghosting-Schutz: Auto (12), Teilw., Reinigen.", "• 残像対策：自動(12)、部分、今すぐ消去。", "• 残影清理：自动(12)、局部、立即清理。"},
      /* GD_B2E */ {"• Language & Help: Language, Guide, Setup.", "• Idioma y ayuda: Idioma, Guía y Config.", "• Langue & aide : Langue, Guide, Config.", "• Sprache & Hilfe: Sprache, Hilfe, Setup.", "• 言語とヘルプ：言語、ガイド、初期設定。", "• 语言与帮助：语言、指南、向导。"},

      /* GD_H3 */ {"3. Settings: Clock & Night", "3. Ajustes: Reloj y noche", "3. Réglages : Horloge & nuit", "3. Einstellungen: Uhr & Nacht", "3. 設定：時計とナイト", "3. 设置：时钟与夜间"},
      /* GD_B3A */ {"• Clock Design: Classic, Minimal, or Analog.", "• Diseño: Clásico, Mínimo o Analógico.", "• Style : Classique, Minimal ou Analogique.", "• Design: Klassisch, Minimal oder Analog.", "• デザイン：クラシック、ミニマル、アナログ。", "• 样式：经典、简约或指针。"},
      /* GD_B3B */ {"• Time Format: Switch 12-Hour or 24-Hour.", "• Formato: Cambia entre 12 y 24 horas.", "• Format : Basculer 12 h ou 24 h.", "• Format: 12- oder 24-Stunden-Anzeige.", "• 時刻形式：12時間 / 24時間。", "• 时间格式：切换 12 或 24 小时制。"},
      /* GD_B3C */ {"• Time Zone: PT, MT, CT, ET, AZ, AK, HI, UTC, CET.", "• Zona: PT, MT, CT, ET, AZ, AK, HI, UTC, CET.", "• Fuseau : PT, MT, CT, ET, AZ, AK, HI, UTC, CET.", "• Zeitzone: PT, MT, CT, ET, AZ, AK, HI, UTC, CET.", "• タイムゾーン：PT/MT/CT/ET/AZ/AK/HI/UTC/CET。", "• 时区：PT/MT/CT/ET/AZ/AK/HI/UTC/CET。"},
      /* GD_B3D */ {"• Night Mode: Schedule 22-06, 23-06, or 00-07.", "• Modo noche: 22-06, 23-06 o 00-07.", "• Mode nuit : 22-06, 23-06 ou 00-07.", "• Nachtmodus: 22-06, 23-06 oder 00-07.", "• ナイトモード：22-06 / 23-06 / 00-07。", "• 夜间模式：22-06、23-06 或 00-07。"},
      /* GD_B3E */ {"• Night Display & Wi-Fi: Logo/Clock/Sleep; Wi-Fi Off saves power.", "• Pantalla noche y Wi-Fi: Wi-Fi off ahorra batería.", "• Nuit & Wi-Fi : Wi-Fi off économise la batterie.", "• Nacht & WLAN: WLAN aus spart Akku.", "• 夜間表示：Wi-Fi切でバッテリー節約。", "• 夜间显示：关 Wi-Fi 可省电。"},

      /* GD_H4 */ {"4. Settings: Wireless & Battery", "4. Ajustes: Red y batería", "4. Réglages : Réseau & batterie", "4. Einstellungen: Funk & Akku", "4. 設定：無線とバッテリー", "4. 设置：无线与电池"},
      /* GD_B4A */ {"• Wi-Fi: Power Save (default) vs Max Power.", "• Wi-Fi: Ahorro (defecto) o Máxima.", "• Wi-Fi : Éco (défaut) ou Puissance max.", "• WLAN: Stromspar (Standard) oder Max.", "• Wi-Fi：省電力（標準）または最大出力。", "• Wi-Fi：省电（默认）或最大性能。"},
      /* GD_B4B */ {"• Bluetooth: Off by default. Enable for keyboards.", "• Bluetooth: Apagado por defecto (teclados).", "• Bluetooth : Coupé par défaut (claviers).", "• Bluetooth: Standard aus (Tastaturen).", "• Bluetooth：既定オフ（キーボード用）。", "• 蓝牙：默认关闭（用于键盘）。"},
      /* GD_B4C */ {"• BLE OTA: Starts 'Parchment-OTA' wireless updater.", "• BLE OTA: Inicia 'Parchment-OTA' inalámbrico.", "• BLE OTA : Lance 'Parchment-OTA' sans fil.", "• BLE OTA: Startet 'Parchment-OTA'-Update.", "• BLE OTA：「Parchment-OTA」で無線更新。", "• BLE OTA：开启 Parchment-OTA 无线更新。"},
      /* GD_B4D */ {"• Auto Sleep: Sleeps after 5m idle, wakes every 15m.", "• Auto-sueño: Duerme tras 5m, despierta cada 15m.", "• Veille auto : Dort après 5m, réveil / 15m.", "• Auto-Schlaf: Nach 5m idle, weckt alle 15m.", "• 自動休止：5分無操作で休止、15分毎復帰。", "• 自动休眠：闲置5分钟休眠，每15分钟唤醒。"},
      /* GD_B4E */ {"• Sleep Now: Immediate deep sleep until button press.", "• Dormir ya: Sueño profundo hasta pulsar botón.", "• Veille : Veille profonde jusqu'à un bouton.", "• Jetzt schlafen: Tiefschlaf bis Tastendruck.", "• 今すぐ休止：ボタン押下までスリープ。", "• 立即休眠：按键前保持深度休眠。"},

      /* GD_H5 */ {"5. Notes, Voice & Bluetooth", "5. Notas, voz y Bluetooth", "5. Notes, voix & Bluetooth", "5. Notizen, Sprache & BT", "5. メモ・音声・Bluetooth", "5. 笔记、语音与蓝牙"},
      /* GD_B5A */ {"• Notes opens Writedeck & To-Do; tap to check [X].", "• Notas abre Writedeck y tareas [X].", "• Notes ouvre Writedeck & tâches [X].", "• Notizen öffnet Writedeck & To-Do [X].", "• メモ：ノートとTo-Do [X] を管理。", "• 笔记：打开写作与待办 [X]。"},
      /* GD_B5B */ {"• Voice Notes records 30s to OpenAI, Gemini, or Claude.", "• Voz graba 30s a OpenAI, Gemini o Claude.", "• Notes vocales : 30s vers OpenAI/Gemini/Claude.", "• Sprache: 30s an OpenAI, Gemini oder Claude.", "• 音声メモ：30秒録音をAIへ送信。", "• 语音笔记：30秒录音发给 AI 转写摘要。"},
      /* GD_B5C */ {"• Enter API keys in browser at /files (stored in NVS).", "• Configura claves API en /files (en NVS).", "• Clés API sur /files (stockées en NVS).", "• API-Keys im Browser unter /files (NVS).", "• APIキーは /files で設定（NVS保存）。", "• 在浏览器 /files 中设置 API 密钥。"},
      /* GD_B5D */ {"• Pair a BLE keyboard in Wireless -> Devices ›.", "• Empareja teclado en Red -> Equipos ›.", "• Clavier BLE dans Réseau -> Appareils ›.", "• BT-Tastatur unter Funk -> Geräte ›.", "• キーボードは 無線 -> デバイス › で接続。", "• 在 无线 -> 设备 › 配对蓝牙键盘。"},

      /* GD_H6 */ {"6. Files, HA & Updates", "6. Archivos, HA y OTA", "6. Fichiers, HA & OTA", "6. Dateien, HA & Updates", "6. ファイル・HA・更新", "6. 文件、HA 与更新"},
      /* GD_B6A */ {"• Files & AI setup: http://parchment-os.local/files", "• Archivos e IA: http://parchment-os.local/files", "• Fichiers & IA : http://parchment-os.local/files", "• Dateien & KI: http://parchment-os.local/files", "• ファイル/AI設定: http://parchment-os.local/files", "• 文件与 AI 设置: http://parchment-os.local/files"},
      /* GD_B6B */ {"• Wi-Fi OTA update: http://parchment-os.local/", "• Actualización Wi-Fi: http://parchment-os.local/", "• OTA Wi-Fi : http://parchment-os.local/", "• WLAN-OTA: http://parchment-os.local/", "• Wi-Fi OTA: http://parchment-os.local/", "• Wi-Fi OTA: http://parchment-os.local/"},
      /* GD_B6C */ {"• BLE OTA: Wireless -> Start BLE OTA + ble-ota.html", "• BLE OTA: Red -> Iniciar OTA + ble-ota.html", "• BLE OTA : Réseau -> Lancer OTA + ble-ota.html", "• BLE OTA: Funk -> BLE OTA + ble-ota.html", "• BLE OTA: 無線 -> BLE OTA 開始 + ble-ota.html", "• BLE OTA: 无线 -> 启动 OTA + ble-ota.html"},

      /* GD_H7 */ {"7. Dashboard (dashboard.json)", "7. Panel (dashboard.json)", "7. Tableau (dashboard.json)", "7. Dashboard (dashboard.json)", "7. ダッシュボード (dashboard.json)", "7. 仪表盘 (dashboard.json)"},
      /* GD_B7A */ {"• 1. Download /dashboard.json from parchment-os.local/files.", "• 1. Descarga /dashboard.json desde /files.", "• 1. Téléchargez /dashboard.json sur /files.", "• 1. /dashboard.json von /files laden.", "• 1. /files から dashboard.json を取得。", "• 1. 从 /files 下载 dashboard.json。"},
      /* GD_B7B */ {"• 2. Ask an AI to adapt entities, rooms & widgets.", "• 2. Pide a una IA adaptarlo a tu casa.", "• 2. Adaptez vos entités et pièces avec une IA.", "• 2. Per KI an Räume & Entitäten anpassen.", "• 2. AIで部屋やエンティティ向けに編集。", "• 2. 让 AI 适配你的房间和实体。"},
      /* GD_B7C */ {"• 3. Upload back to SD card — instant update!", "• 3. Súbelo de nuevo a la SD — listo.", "• 3. Renvoyez-le sur la SD — mise à jour directe.", "• 3. Auf SD hochladen — sofort aktiv!", "• 3. SDへ戻すだけで即反映！", "• 3. 上传回 SD 卡即可生效！"},

      /* GD_H8 */ {"8. Open Source & Credits", "8. Código abierto y créditos", "8. Open Source & crédits", "8. Open Source & Lizenzen", "8. オープンソース", "8. 开源与致谢"},
      /* GD_B8A */ {"• Licenses: MIT License & Apache-2.0", "• Licencias: MIT y Apache-2.0", "• Licences : MIT & Apache-2.0", "• Lizenzen: MIT & Apache-2.0", "• ライセンス：MIT / Apache-2.0", "• 许可证：MIT 与 Apache-2.0"},
      /* GD_B8B */ {"• Built on: ESPHome, Lua 5.4 & OSS libraries", "• Base: ESPHome, Lua 5.4 y libs OSS", "• Basé sur : ESPHome, Lua 5.4 & libs OSS", "• Basis: ESPHome, Lua 5.4 & OSS-Libs", "• 構成：ESPHome・Lua 5.4・OSS", "• 基于：ESPHome、Lua 5.4 与开源库"},
      /* GD_B8C */ {"• Original base: Inkotope by atomlabor.de (MIT)", "• Base original: Inkotope de atomlabor.de (MIT)", "• Base originale : Inkotope / atomlabor.de (MIT)", "• Ursprung: Inkotope von atomlabor.de (MIT)", "• 原作：Inkotope (atomlabor.de / MIT)", "• 原作：atomlabor.de Inkotope (MIT)"},
      // Battery & Power page
      /* HDR_BATTERY */     {"Battery & Power", "Batería y energía", "Batterie & énergie", "Akku & Energie", "バッテリーと電力", "电池与功耗"},
      /* SET_BATTERY_BTN */ {"Battery ›", "Batería ›", "Batterie ›", "Akku ›", "バッテリー ›", "电池 ›"},
      /* BAT_DISCHARGING */ {"Discharging", "Descargando", "Décharge", "Entlädt", "放電中", "放电中"},
      /* BAT_CHARGING */    {"Charging (USB)", "Cargando (USB)", "Charge (USB)", "Lädt (USB)", "充電中 (USB)", "充电中 (USB)"},
      /* BAT_USB_PWR */     {"USB Power", "Energía USB", "Alim. USB", "USB-Strom", "USB 給電", "USB 供电"},
      /* BAT_FULL */        {"Full", "Llena", "Pleine", "Voll", "満充電", "已充满"},
      /* BAT_UNAVAIL */     {"Gauge unavailable", "Sin lectura", "Capteur indispo.", "Sensor nicht bereit", "ゲージ読取不可", "电量计不可用"},
      /* BAT_LIVE_DRAW */   {"LIVE DRAW", "CONSUMO ACTUAL", "CONSOMMATION", "AKT. VERBRAUCH", "現在の消費電力", "实时功耗"},
      /* BAT_EST_LIFE */    {"EST. RUNTIME", "AUTONOMÍA EST.", "AUTONOMIE EST.", "GESCH. LAUFZEIT", "推定残り時間", "预计续航"},
      /* BAT_EST_FULL */    {"EST. TO FULL", "TIEMPO A 100%", "TEMPS CHARGE", "ZEIT BIS VOLL", "満充電まで", "预计充满"},
      /* BAT_AVG_LBL */     {"Avg", "Prom", "Moy", "Ø", "平均", "平均"},
      /* BAT_VOLTAGE */     {"VOLTAGE", "VOLTAJE", "TENSION", "SPANNUNG", "電圧", "电压"},
      /* BAT_TEMP_PWR */    {"TEMP & MODE", "TEMP. Y MODO", "TEMP. & MODE", "TEMP & MODUS", "温度と動作", "温度与模式"},
      /* BAT_CELL_CAP */    {"750 mAh LiPo", "LiPo 750 mAh", "LiPo 750 mAh", "750 mAh LiPo", "750 mAh LiPo", "750 mAh 锂电"},
      /* BAT_REFRESH */     {"Refresh", "Actualizar", "Actualiser", "Aktualis.", "更新", "刷新"},
      /* BAT_MEASURING */   {"Measuring...", "Midiendo...", "Mesure...", "Messe...", "計測中...", "测量中..."},
      /* BAT_NOTE */        {"BQ27220 (100 mOhm shunt) · 750 mAh cell estimate", "BQ27220 (shunt 100 mOhm) · estimado en 750 mAh", "BQ27220 (shunt 100 mOhm) · est. sur 750 mAh", "BQ27220 (100 mOhm Shunt) · 750 mAh Schätzung", "BQ27220 (100 mOhm)・750 mAh 基準推定", "BQ27220 (100 mOhm 分流) · 基于 750 mAh 估算"},
  };
  int l = (lang >= 0 && lang < LANG_COUNT) ? lang : 0;
  return T[k][l];
}

}  // namespace i18n
}  // namespace inkapp
}  // namespace esphome
