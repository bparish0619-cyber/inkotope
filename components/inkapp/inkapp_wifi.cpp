// Wi-Fi for apps: scan networks, save multiple networks (e.g. home and phone hotspot), connect.
// The network from the captive setup portal always remains first; custom networks are stored in NVS
// (namespace "inkwifi") and appended as additional networks to the ESPHome Wi-Fi component at boot
// and after every change. The component then automatically picks the strongest known network.
#include "inkapp_wifi.h"
#include "inkapp_lua.h"

#include <string>
#include <vector>
#include <algorithm>

#include "esphome/core/log.h"
#include "esphome/core/hal.h"

#if defined(USE_ESP32) && defined(USE_WIFI)
#include "esphome/components/wifi/wifi_component.h"
#include <esp_wifi.h>
#include <esp_event.h>
#include <nvs.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#define INK_WIFI 1
#ifdef USE_API
#include "esphome/components/api/api_server.h"
#endif
#endif

namespace esphome {
namespace inkapp {

static const char *const TAG = "inkapp.wifi";

struct Network {
  std::string ssid, pw;
};
struct SeenNetwork {
  std::string ssid;
  int rssi;
  bool auth;
};

static std::vector<Network> g_networks;        // custom networks (excluding the portal network)
static std::string g_portal_ssid, g_portal_pw;
static bool g_portal_known = false;            // read from the Wi-Fi component yet?
static std::vector<SeenNetwork> g_seen;        // last scan result
static bool g_scanning = false;                // custom scan in progress
static bool g_power_save = true;               // default true = WIFI_PS_MIN_MODEM (lower idle draw; transfers auto-boost to NONE)
static uint32_t g_scan_since = 0;
static uint32_t g_scan_done_at = 0;            // millis() of the last finished scan (0 = never)
static const int MAX_NETWORKS = 8;

#ifdef INK_WIFI
static SemaphoreHandle_t g_lock = nullptr;
static volatile bool g_own_scan = false;       // we started the active scan
static std::vector<SeenNetwork> g_raw;         // populated in the event task
static volatile bool g_raw_ready = false;

static void apply_rf_(bool pre_connect = true) {
  esp_wifi_set_ps(g_power_save ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
  if (pre_connect) {
    // 20 MHz (HT20) halves noise bandwidth vs HT40 (~+3 dB effective SNR / range on 2.4 GHz)
    esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
    // Keep 802.11b/g/n enabled so weak links can fall back to robust long-range rates
    esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N);
  }
  // 12 s inactive timeout avoids dropping weak links after a few missed beacons
  esp_wifi_set_inactive_time(WIFI_IF_STA, 12);
  // Adaptive max TX power (units of 0.25 dBm): 60 (15.0 dBm) when connected with Power Save ON
  // and RSSI >= -67 dBm; keep 80 (20.0 dBm) for connecting, weak links, or Power Save OFF.
  int8_t max_tx = 80;
  if (!pre_connect && g_power_save) {
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK && ap.rssi >= -67)
      max_tx = 60;
  }
  esp_wifi_set_max_tx_power(max_tx);
}

static void sta_rf_event_(void *, esp_event_base_t, int32_t event_id, void *) {
  if (event_id == WIFI_EVENT_STA_START) {
    apply_rf_(true);
  } else if (event_id == WIFI_EVENT_STA_CONNECTED) {
    apply_rf_(false);
    int8_t txp = 0;
    esp_wifi_get_max_tx_power(&txp);
    wifi_bandwidth_t bw = WIFI_BW_HT20;
    esp_wifi_get_bandwidth(WIFI_IF_STA, &bw);
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
      ESP_LOGI(TAG, "Wi-Fi RF active: %s, 11b/g/n, tx_max=%.2f dBm, ch=%u, rssi=%d dBm, ps=%s",
               bw == WIFI_BW_HT40 ? "HT40" : "HT20", txp * 0.25f, (unsigned) ap.primary,
               (int) ap.rssi, g_power_save ? "MIN_MODEM" : "NONE");
    }
  }
}

static void nvs_load_() {
  g_networks.clear();
  nvs_handle_t h;
  if (nvs_open("inkwifi", NVS_READONLY, &h) != ESP_OK)
    return;
  uint8_t ps = 0;
  if (nvs_get_u8(h, "powersave", &ps) == ESP_OK)
    g_power_save = (ps != 0);
  size_t n = 0;
  if (nvs_get_blob(h, "networks", nullptr, &n) == ESP_OK && n > 0 && n < 4096) {
    std::string b(n, '\0');
    if (nvs_get_blob(h, "networks", &b[0], &n) == ESP_OK) {
      // Format: ssid \0 pw \0 ssid \0 pw \0 ...
      size_t p = 0;
      while (p < b.size()) {
        size_t a = b.find('\0', p);
        if (a == std::string::npos) break;
        size_t c = b.find('\0', a + 1);
        if (c == std::string::npos) break;
        Network x{b.substr(p, a - p), b.substr(a + 1, c - a - 1)};
        if (!x.ssid.empty() && (int) g_networks.size() < MAX_NETWORKS)
          g_networks.push_back(x);
        p = c + 1;
      }
    }
  }
  nvs_close(h);
}

static bool nvs_save_() {
  std::string b;
  for (auto &x : g_networks) {
    b += x.ssid;
    b.push_back('\0');
    b += x.pw;
    b.push_back('\0');
  }
  nvs_handle_t h;
  if (nvs_open("inkwifi", NVS_READWRITE, &h) != ESP_OK)
    return false;
  esp_err_t e = b.empty() ? nvs_erase_key(h, "networks") : nvs_set_blob(h, "networks", b.data(), b.size());
  if (e == ESP_ERR_NVS_NOT_FOUND)
    e = ESP_OK;
  if (e == ESP_OK)
    e = nvs_commit(h);
  nvs_close(h);
  return e == ESP_OK;
}

// Pass all networks to the Wi-Fi component: portal network first, then custom ones
static void apply_(bool connect) {
  auto *w = wifi::global_wifi_component;
  if (w == nullptr)
    return;
  std::vector<Network> all;
  if (!g_portal_ssid.empty())
    all.push_back({g_portal_ssid, g_portal_pw});
  for (auto &x : g_networks)
    if (x.ssid != g_portal_ssid)
      all.push_back(x);
  if (all.empty())
    return;
  w->clear_sta();
  w->init_sta(all.size());
  for (auto &x : all) {
    wifi::WiFiAP ap;
    ap.set_ssid(x.ssid);
    ap.set_password(x.pw);
    w->add_sta(ap);
  }
  ESP_LOGI(TAG, "%u known networks", (unsigned) all.size());
  if (connect && !w->is_connected())
    w->start_scanning();
}

static void scan_done_(void *, esp_event_base_t, int32_t, void *) {
  if (!g_own_scan)
    return;  // Wi-Fi component's own scan: leave the results for it
  g_own_scan = false;
  uint16_t n = 0;
  esp_wifi_scan_get_ap_num(&n);
  std::vector<SeenNetwork> v;
  if (n > 0) {
    n = std::min<uint16_t>(n, 40);
    auto *rec = (wifi_ap_record_t *) calloc(n, sizeof(wifi_ap_record_t));
    if (rec != nullptr && esp_wifi_scan_get_ap_records(&n, rec) == ESP_OK) {
      for (int i = 0; i < n; i++) {
        const char *s = (const char *) rec[i].ssid;
        if (*s == 0)
          continue;  // hidden network
        v.push_back({std::string(s, strnlen(s, 32)), rec[i].rssi, rec[i].authmode != WIFI_AUTH_OPEN});
      }
    } else {
      esp_wifi_clear_ap_list();
    }
    free(rec);
  }
  if (xSemaphoreTake(g_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
    g_raw = std::move(v);
    g_raw_ready = true;
    xSemaphoreGive(g_lock);
  }
}
#endif

#ifdef INK_WIFI
// The setup portal network, available once the Wi-Fi component has started
static void portal_load_() {
  auto *w = wifi::global_wifi_component;
  if (g_portal_known || w == nullptr)
    return;
  g_portal_known = true;
  auto ap = w->get_sta();
  g_portal_ssid = std::string(ap.get_ssid().c_str(), ap.get_ssid().size());
  g_portal_pw = std::string(ap.get_password().c_str(), ap.get_password().size());
}
#endif

void wifi_boot() {
#ifdef INK_WIFI
  g_lock = xSemaphoreCreateMutex();
  esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_SCAN_DONE, scan_done_, nullptr);
  esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_START, sta_rf_event_, nullptr);
  esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_CONNECTED, sta_rf_event_, nullptr);
  nvs_load_();
  // Wi-Fi stays off on timer wakes: the component has no networks yet, wifi_set_enabled() catches up
  if (!wifi_enabled())
    return;
  portal_load_();
  apply_rf_();
  if (!g_networks.empty())
    apply_(false);
#endif
}

std::string wifi_ip() {
#ifdef INK_WIFI
  auto *w = wifi::global_wifi_component;
  if (w == nullptr || !w->is_connected())
    return "";
  for (auto &ip : w->get_ip_addresses()) {
    if (ip.is_set() && ip.is_ip4()) {
      char b[network::IP_ADDRESS_BUFFER_SIZE];
      return ip.str_to(b);
    }
  }
  return "";
#else
  return "192.168.178.57";
#endif
}

int wifi_rssi() {
#ifdef INK_WIFI
  auto *w = wifi::global_wifi_component;
  if (w == nullptr || !w->is_connected())
    return 0;
  wifi_ap_record_t ap{};
  if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK)
    return (int) ap.rssi;
  return 0;
#else
  return -52;
#endif
}

bool wifi_power_save() { return g_power_save; }

void wifi_set_power_save(bool on) {
  g_power_save = on;
#ifdef INK_WIFI
  nvs_handle_t h;
  if (nvs_open("inkwifi", NVS_READWRITE, &h) == ESP_OK) {
    nvs_set_u8(h, "powersave", on ? 1 : 0);
    nvs_commit(h);
    nvs_close(h);
  }
  apply_rf_(false);
  ESP_LOGI(TAG, "Wi-Fi power save: %s", on ? "MIN_MODEM" : "NONE (max performance)");
#endif
}

bool wifi_enabled() {
#ifdef INK_WIFI
  auto *w = wifi::global_wifi_component;
  return w != nullptr && !w->is_disabled();
#else
  static bool on = true;
  return on;
#endif
}

bool wifi_setup_in_use() {
#ifdef INK_WIFI
  wifi_sta_list_t l{};
  return wifi_enabled() && esp_wifi_ap_get_sta_list(&l) == ESP_OK && l.num > 0;
#else
  return false;
#endif
}

void wifi_set_enabled(bool on) {
#ifdef INK_WIFI
  auto *w = wifi::global_wifi_component;
  if (w == nullptr || on == !w->is_disabled())
    return;
  if (on) {
    w->enable();     // reloads only the setup portal network...
    portal_load_();
    apply_(false);   // ...so re-add the custom networks
    apply_rf_();
#ifdef USE_API
    if (api::global_api_server != nullptr)
      api::global_api_server->set_reboot_timeout(15 * 60 * 1000);
#endif
    ESP_LOGI(TAG, "Wi-Fi on");
  } else {
#ifdef USE_API
    // Without Wi-Fi there is no Home Assistant: otherwise ESPHome reboots after 15 min disconnected
    if (api::global_api_server != nullptr)
      api::global_api_server->set_reboot_timeout(0);
#endif
    w->disable();
    ESP_LOGI(TAG, "Wi-Fi off");
  }
#endif
}

// Collect scan results (called from Lua bindings on the main loop)
static void collect_() {
#ifdef INK_WIFI
  if (g_raw_ready && xSemaphoreTake(g_lock, 0) == pdTRUE) {
    g_seen = std::move(g_raw);
    g_raw.clear();
    g_raw_ready = false;
    xSemaphoreGive(g_lock);
    g_scanning = false;
    g_scan_done_at = millis();
  }
  if (g_scanning && millis() - g_scan_since > 12000) {
    // Could not run our own scan (the Wi-Fi component is scanning): reuse its results
    g_scanning = false;
    g_own_scan = false;
    auto *w = wifi::global_wifi_component;
    if (w != nullptr) {
      std::vector<SeenNetwork> v;
      for (auto &r : w->get_scan_result())
        if (r.get_ssid().size() > 0)
          v.push_back({std::string(r.get_ssid().c_str(), r.get_ssid().size()), r.get_rssi(), r.get_with_auth()});
      g_seen = v;
    }
    g_scan_done_at = millis();
  }
#endif
}

// ------------------------------------------------------------------ Lua
// sys.wifi_scan() -> true | nil, message
static int l_wifi_scan(lua_State *L) {
#ifdef INK_WIFI
  collect_();
  if (g_scanning) {
    lua_pushboolean(L, 1);
    return 1;
  }
  wifi_scan_config_t c{};
  c.show_hidden = false;
  c.scan_type = WIFI_SCAN_TYPE_ACTIVE;
  c.scan_time.active.min = 80;
  c.scan_time.active.max = 200;
  g_own_scan = true;
  esp_err_t e = esp_wifi_scan_start(&c, false);
  g_scanning = true;
  g_scan_since = millis();
  if (e != ESP_OK) {
    // A Wi-Fi component scan is already running: wait for its result
    g_own_scan = false;
    ESP_LOGD(TAG, "Scan not started: %s", esp_err_to_name(e));
    g_scan_since = millis() - 8000;  // reuse its results in 4 s
  }
  lua_pushboolean(L, 1);
  return 1;
#else
  g_scanning = true;
  g_scan_since = millis();
  lua_pushboolean(L, 1);
  return 1;
#endif
}

// sys.wifi_results() -> done(bool), { {ssid=, rssi=, secure=, saved=}, ... }
static int l_wifi_results(lua_State *L) {
  collect_();
#ifndef INK_WIFI
  if (g_scanning && millis() - g_scan_since > 1500) {  // Host/test env: a few sample networks
    g_seen = {{"FRITZ!Box 7590 KL", -48, true}, {"Jens iPhone", -55, true}, {"Telekom_FON", -71, false},
              {"Neighbor-WiFi", -83, true}};
    g_scanning = false;
    g_scan_done_at = millis();
  }
#endif
  lua_pushboolean(L, !g_scanning);
  // Deduplicate by SSID (keep strongest signal), sorted by signal strength
  std::vector<SeenNetwork> v;
  for (auto &g : g_seen) {
    auto it = std::find_if(v.begin(), v.end(), [&](const SeenNetwork &x) { return x.ssid == g.ssid; });
    if (it == v.end())
      v.push_back(g);
    else if (g.rssi > it->rssi)
      it->rssi = g.rssi;
  }
  std::sort(v.begin(), v.end(), [](const SeenNetwork &a, const SeenNetwork &b) { return a.rssi > b.rssi; });
  lua_createtable(L, v.size(), 0);
  int i = 1;
  for (auto &g : v) {
    lua_createtable(L, 0, 4);
    lua_pushstring(L, g.ssid.c_str());
    lua_setfield(L, -2, "ssid");
    lua_pushinteger(L, g.rssi);
    lua_setfield(L, -2, "rssi");
    lua_pushboolean(L, g.auth);
    lua_setfield(L, -2, "secure");
    bool saved = g.ssid == g_portal_ssid ||
                 std::any_of(g_networks.begin(), g_networks.end(), [&](const Network &n) { return n.ssid == g.ssid; });
    lua_pushboolean(L, saved);
    lua_setfield(L, -2, "saved");
    lua_rawseti(L, -2, i++);
  }
  return 2;
}

// sys.wifi_status() -> { enabled=, connected=, ssid=, ip=, rssi=, power_save= }
static int l_wifi_status(lua_State *L) {
  lua_createtable(L, 0, 6);
  lua_pushboolean(L, wifi_enabled());
  lua_setfield(L, -2, "enabled");
  lua_pushboolean(L, wifi_power_save());
  lua_setfield(L, -2, "power_save");
#ifdef INK_WIFI
  auto *w = wifi::global_wifi_component;
  bool c = w != nullptr && w->is_connected();
  lua_pushboolean(L, c);
  lua_setfield(L, -2, "connected");
  if (c) {
    char b[wifi::SSID_BUFFER_SIZE];
    lua_pushstring(L, w->wifi_ssid_to(b));
    lua_setfield(L, -2, "ssid");
    lua_pushinteger(L, wifi_rssi());
    lua_setfield(L, -2, "rssi");
    auto ips = w->get_ip_addresses();
    for (auto &ip : ips) {
      if (ip.is_set() && ip.is_ip4()) {
        char ib[network::IP_ADDRESS_BUFFER_SIZE];
        lua_pushstring(L, ip.str_to(ib));
        lua_setfield(L, -2, "ip");
        break;
      }
    }
  }
#else
  lua_pushboolean(L, 1);
  lua_setfield(L, -2, "connected");
  lua_pushstring(L, "Home-WiFi");
  lua_setfield(L, -2, "ssid");
  lua_pushinteger(L, -48);
  lua_setfield(L, -2, "rssi");
  lua_pushstring(L, "192.168.1.57");
  lua_setfield(L, -2, "ip");
#endif
  return 1;
}

// sys.wifi_saved() -> { {ssid=, portal=bool}, ... }
static int l_wifi_saved(lua_State *L) {
  lua_newtable(L);
  int i = 1;
  if (!g_portal_ssid.empty()) {
    lua_createtable(L, 0, 2);
    lua_pushstring(L, g_portal_ssid.c_str());
    lua_setfield(L, -2, "ssid");
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "portal");
    lua_rawseti(L, -2, i++);
  }
  for (auto &x : g_networks) {
    if (x.ssid == g_portal_ssid)
      continue;
    lua_createtable(L, 0, 2);
    lua_pushstring(L, x.ssid.c_str());
    lua_setfield(L, -2, "ssid");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "portal");
    lua_rawseti(L, -2, i++);
  }
  return 1;
}

// sys.wifi_save(ssid, password) -> true | nil, message
static int l_wifi_save(lua_State *L) {
  std::string s = luaL_checkstring(L, 1), p = luaL_optstring(L, 2, "");
  if (s.empty() || s.size() > 32) {
    lua_pushnil(L);
    lua_pushstring(L, "Invalid network name");
    return 2;
  }
  if (!p.empty() && (p.size() < 8 || p.size() > 63)) {
    lua_pushnil(L);
    lua_pushstring(L, "Password must be 8 to 63 characters");
    return 2;
  }
  if (s == g_portal_ssid) {
    // Home network with new password: save as if it came from the setup portal
    g_portal_pw = p;
#ifdef INK_WIFI
    if (wifi::global_wifi_component != nullptr)
      wifi::global_wifi_component->save_wifi_sta(s, p);
    apply_(true);
#endif
    lua_pushboolean(L, 1);
    return 1;
  }
  auto it = std::find_if(g_networks.begin(), g_networks.end(), [&](const Network &n) { return n.ssid == s; });
  if (it != g_networks.end()) {
    it->pw = p;
  } else {
    if ((int) g_networks.size() >= MAX_NETWORKS) {
      lua_pushnil(L);
      lua_pushstring(L, "Maximum 8 networks - remove one first");
      return 2;
    }
    g_networks.push_back({s, p});
  }
#ifdef INK_WIFI
  if (!nvs_save_()) {
    lua_pushnil(L);
    lua_pushstring(L, "Failed to save");
    return 2;
  }
  apply_(true);
#endif
  ESP_LOGI(TAG, "Network saved: %s", s.c_str());
  lua_pushboolean(L, 1);
  return 1;
}

// sys.wifi_forget(ssid) -> true | nil, message
static int l_wifi_forget(lua_State *L) {
  std::string s = luaL_checkstring(L, 1);
  if (s == g_portal_ssid) {
    lua_pushnil(L);
    lua_pushstring(L, "The home network from setup must stay");
    return 2;
  }
  auto it = std::remove_if(g_networks.begin(), g_networks.end(), [&](const Network &n) { return n.ssid == s; });
  if (it == g_networks.end()) {
    lua_pushnil(L);
    lua_pushstring(L, "not saved");
    return 2;
  }
  g_networks.erase(it, g_networks.end());
#ifdef INK_WIFI
  nvs_save_();
  apply_(false);
#endif
  lua_pushboolean(L, 1);
  return 1;
}

// sys.wifi_enable(bool)
static int l_wifi_enable(lua_State *L) {
  wifi_set_enabled(lua_toboolean(L, 1));
  lua_pushboolean(L, 1);
  return 1;
}

// sys.wifi_rssi() -> int (dBm, 0 if disconnected)
static int l_wifi_rssi(lua_State *L) {
  lua_pushinteger(L, wifi_rssi());
  return 1;
}

// sys.wifi_ps_get() -> bool (true = power save, false = max performance)
static int l_wifi_ps_get(lua_State *L) {
  lua_pushboolean(L, wifi_power_save());
  return 1;
}

// sys.wifi_ps_set(bool)
static int l_wifi_ps_set(lua_State *L) {
  wifi_set_power_save(lua_toboolean(L, 1));
  lua_pushboolean(L, 1);
  return 1;
}

// sys.wifi_ip() -> string (empty if disconnected)
static int l_wifi_ip(lua_State *L) {
  std::string ip = wifi_ip();
  lua_pushstring(L, ip.c_str());
  return 1;
}

void wifi_register(lua_State *L) {
  static const luaL_Reg F[] = {{"wifi_scan", l_wifi_scan},     {"wifi_results", l_wifi_results},
                               {"wifi_status", l_wifi_status}, {"wifi_saved", l_wifi_saved},
                               {"wifi_save", l_wifi_save},     {"wifi_forget", l_wifi_forget},
                               {"wifi_enable", l_wifi_enable}, {"wifi_rssi", l_wifi_rssi},
                               {"wifi_ps_get", l_wifi_ps_get}, {"wifi_ps_set", l_wifi_ps_set},
                               {"wifi_ip", l_wifi_ip},         {nullptr, nullptr}};
  luaL_setfuncs(L, F, 0);
}

}  // namespace inkapp
}  // namespace esphome
