// BLE OTA firmware update server (Bluedroid GATTS) for Inkotope (reTerminal Sticky).
// Coexists with the existing BLE HID GATT client: advertised as "Inkotope-OTA" only when
// explicitly enabled from Settings -> Wireless.
#include "inkapp_ble_ota.h"

#include <atomic>
#include <cstring>
#include <cstdio>
#include <algorithm>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#if defined(USE_ESP32) && defined(CONFIG_BT_BLE_ENABLED) && defined(CONFIG_BT_GATTS_ENABLE)
#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_gap_ble_api.h>
#include <esp_gatts_api.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#define INK_BLE_OTA 1
#endif

namespace esphome {
namespace inkapp {

static const char *const TAG = "inkapp.ble_ota";

static std::atomic<int> g_state{0};     // 0 idle, 1 adv, 2 conn, 3 rx, 4 verify, 5 ok, 6 err
static std::atomic<int> g_pct{0};
static std::atomic<bool> g_active{false};
static uint32_t g_received = 0;
static uint32_t g_total = 0;
static uint32_t g_expected_crc = 0;
static uint32_t g_crc = 0xFFFFFFFFu;
static uint32_t g_reboot_at = 0;
static std::string g_err;

#ifdef INK_BLE_OTA
static uint32_t crc32_step_(uint32_t crc, const uint8_t *data, size_t len) {
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++)
      crc = (crc & 1) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
  }
  return crc;
}

// 128-bit UUIDs (LSB first):
// Service: e7410001-6a4b-4b5a-9c5f-1d2e3f4a5b6c
// Control: e7410002-6a4b-4b5a-9c5f-1d2e3f4a5b6c
// Data:    e7410003-6a4b-4b5a-9c5f-1d2e3f4a5b6c
// Status:  e7410004-6a4b-4b5a-9c5f-1d2e3f4a5b6c
static const uint8_t SVC_UUID[16] = {0x6c, 0x5b, 0x4a, 0x3f, 0x2e, 0x1d, 0x5f, 0x9c,
                                     0x5a, 0x4b, 0x4b, 0x6a, 0x01, 0x00, 0x41, 0xe7};
static const uint8_t CHR_CTRL_UUID[16] = {0x6c, 0x5b, 0x4a, 0x3f, 0x2e, 0x1d, 0x5f, 0x9c,
                                          0x5a, 0x4b, 0x4b, 0x6a, 0x02, 0x00, 0x41, 0xe7};
static const uint8_t CHR_DATA_UUID[16] = {0x6c, 0x5b, 0x4a, 0x3f, 0x2e, 0x1d, 0x5f, 0x9c,
                                          0x5a, 0x4b, 0x4b, 0x6a, 0x03, 0x00, 0x41, 0xe7};
static const uint8_t CHR_STAT_UUID[16] = {0x6c, 0x5b, 0x4a, 0x3f, 0x2e, 0x1d, 0x5f, 0x9c,
                                          0x5a, 0x4b, 0x4b, 0x6a, 0x04, 0x00, 0x41, 0xe7};

static const uint16_t PRIMARY_SERVICE_UUID = ESP_GATT_UUID_PRI_SERVICE;
static const uint16_t CHAR_DECL_UUID = ESP_GATT_UUID_CHAR_DECLARE;
static const uint16_t CCCD_UUID = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;
static const uint8_t PROP_CTRL = ESP_GATT_CHAR_PROP_BIT_WRITE;
static const uint8_t PROP_DATA = ESP_GATT_CHAR_PROP_BIT_WRITE_NR | ESP_GATT_CHAR_PROP_BIT_WRITE;
static const uint8_t PROP_STAT = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY;
static uint8_t g_cccd[2] = {0, 0};

enum {
  IDX_SVC = 0,
  IDX_CTRL_DECL,
  IDX_CTRL_VAL,
  IDX_DATA_DECL,
  IDX_DATA_VAL,
  IDX_STAT_DECL,
  IDX_STAT_VAL,
  IDX_STAT_CCCD,
  IDX_COUNT
};

static const esp_gatts_attr_db_t g_gatt_db[IDX_COUNT] = {
    [IDX_SVC] = {{ESP_GATT_AUTO_RSP},
                 {ESP_UUID_LEN_16, (uint8_t *) &PRIMARY_SERVICE_UUID, ESP_GATT_PERM_READ, sizeof(SVC_UUID),
                  sizeof(SVC_UUID), (uint8_t *) SVC_UUID}},
    [IDX_CTRL_DECL] = {{ESP_GATT_AUTO_RSP},
                       {ESP_UUID_LEN_16, (uint8_t *) &CHAR_DECL_UUID, ESP_GATT_PERM_READ, sizeof(uint8_t),
                        sizeof(uint8_t), (uint8_t *) &PROP_CTRL}},
    [IDX_CTRL_VAL] = {{ESP_GATT_AUTO_RSP},
                      {ESP_UUID_LEN_128, (uint8_t *) CHR_CTRL_UUID, ESP_GATT_PERM_WRITE, 64, 0, nullptr}},
    [IDX_DATA_DECL] = {{ESP_GATT_AUTO_RSP},
                       {ESP_UUID_LEN_16, (uint8_t *) &CHAR_DECL_UUID, ESP_GATT_PERM_READ, sizeof(uint8_t),
                        sizeof(uint8_t), (uint8_t *) &PROP_DATA}},
    [IDX_DATA_VAL] = {{ESP_GATT_AUTO_RSP},
                      {ESP_UUID_LEN_128, (uint8_t *) CHR_DATA_UUID, ESP_GATT_PERM_WRITE, 512, 0, nullptr}},
    [IDX_STAT_DECL] = {{ESP_GATT_AUTO_RSP},
                       {ESP_UUID_LEN_16, (uint8_t *) &CHAR_DECL_UUID, ESP_GATT_PERM_READ, sizeof(uint8_t),
                        sizeof(uint8_t), (uint8_t *) &PROP_STAT}},
    [IDX_STAT_VAL] = {{ESP_GATT_AUTO_RSP},
                      {ESP_UUID_LEN_128, (uint8_t *) CHR_STAT_UUID, ESP_GATT_PERM_READ, 16, 0, nullptr}},
    [IDX_STAT_CCCD] = {{ESP_GATT_AUTO_RSP},
                       {ESP_UUID_LEN_16, (uint8_t *) &CCCD_UUID, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
                        sizeof(g_cccd), sizeof(g_cccd), g_cccd}},
};

static uint16_t g_handles[IDX_COUNT] = {0};
static esp_gatt_if_t g_gatts_if = ESP_GATT_IF_NONE;
static uint16_t g_conn_id = 0;
static bool g_connected = false;
static bool g_app_registered = false;
static bool g_table_ready = false;
static uint8_t g_adv_ready = 0;  // bit0 = adv data, bit1 = scan rsp
static esp_ota_handle_t g_ota_handle = 0;
static const esp_partition_t *g_ota_part = nullptr;
static bool g_ota_open = false;
static int g_last_notify_pct = -1;
static uint32_t g_last_notify_ms = 0;

static esp_ble_adv_params_t g_adv_params = {
    .adv_int_min = 0x40,
    .adv_int_max = 0x80,
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .peer_addr = {0},
    .peer_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

// Raw adv data: Flags (3 bytes) + Complete 128-bit Service UUID (18 bytes) = 21 bytes
static uint8_t g_adv_raw[21];
// Raw scan response: Complete Local Name "Inkotope-OTA" (14 bytes)
static const uint8_t g_scan_rsp_raw[14] = {13,  0x09, 'I', 'n', 'k', 'o', 't', 'o', 'p', 'e', '-', 'O', 'T', 'A'};

static void build_adv_raw_() {
  g_adv_raw[0] = 2;
  g_adv_raw[1] = 0x01;
  g_adv_raw[2] = 0x06;
  g_adv_raw[3] = 17;
  g_adv_raw[4] = 0x07;
  memcpy(g_adv_raw + 5, SVC_UUID, 16);
}

static void start_adv_() {
  if (!g_active.load())
    return;
  build_adv_raw_();
  g_adv_ready = 0;
  esp_ble_gap_config_adv_data_raw(g_adv_raw, sizeof(g_adv_raw));
  esp_ble_gap_config_scan_rsp_data_raw((uint8_t *) g_scan_rsp_raw, sizeof(g_scan_rsp_raw));
}

static void pack_status_(uint8_t out[10]) {
  out[0] = (uint8_t) g_state.load();
  out[1] = (uint8_t) g_pct.load();
  memcpy(out + 2, &g_received, 4);
  memcpy(out + 6, &g_total, 4);
}

static void notify_status_(bool force) {
  if (!g_table_ready || g_gatts_if == ESP_GATT_IF_NONE)
    return;
  uint8_t buf[10];
  pack_status_(buf);
  esp_ble_gatts_set_attr_value(g_handles[IDX_STAT_VAL], sizeof(buf), buf);
  if (!g_connected || !(g_cccd[0] & 0x01))
    return;
  uint32_t now = millis();
  int pct = g_pct.load();
  if (!force && pct == g_last_notify_pct && (now - g_last_notify_ms < 500))
    return;
  g_last_notify_pct = pct;
  g_last_notify_ms = now;
  esp_ble_gatts_send_indicate(g_gatts_if, g_conn_id, g_handles[IDX_STAT_VAL], sizeof(buf), buf, false);
}

static void ota_abort_() {
  if (g_ota_open) {
    esp_ota_abort(g_ota_handle);
    g_ota_open = false;
    g_ota_handle = 0;
  }
  g_received = 0;
  g_total = 0;
  g_crc = 0xFFFFFFFFu;
  g_pct.store(0);
}

static void handle_ctrl_(const uint8_t *val, uint16_t len) {
  if (len < 1)
    return;
  uint8_t cmd = val[0];
  if (cmd == 0x01) {
    // BEGIN: [0x01, uint32_le size, uint32_le crc32]
    if (len < 9) {
      g_err = "Bad BEGIN frame";
      g_state.store(6);
      notify_status_(true);
      return;
    }
    ota_abort_();
    g_err.clear();
    memcpy(&g_total, val + 1, 4);
    memcpy(&g_expected_crc, val + 5, 4);
    g_ota_part = esp_ota_get_next_update_partition(nullptr);
    if (g_ota_part == nullptr || g_total == 0 || g_total > g_ota_part->size) {
      g_err = "Invalid image size";
      g_state.store(6);
      ESP_LOGE(TAG, "OTA reject: size=%u", (unsigned) g_total);
      notify_status_(true);
      return;
    }
    esp_err_t e = esp_ota_begin(g_ota_part, g_total, &g_ota_handle);
    if (e != ESP_OK) {
      g_err = esp_err_to_name(e);
      g_state.store(6);
      ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(e));
      notify_status_(true);
      return;
    }
    g_ota_open = true;
    g_received = 0;
    g_crc = 0xFFFFFFFFu;
    g_pct.store(0);
    g_state.store(3);
    ESP_LOGI(TAG, "OTA started: %u bytes, crc=0x%08x", (unsigned) g_total, (unsigned) g_expected_crc);
    notify_status_(true);
  } else if (cmd == 0x02) {
    // FINISH
    if (!g_ota_open) {
      g_err = "No active OTA";
      g_state.store(6);
      notify_status_(true);
      return;
    }
    g_state.store(4);
    notify_status_(true);
    uint32_t final_crc = g_crc ^ 0xFFFFFFFFu;
    if (g_received != g_total) {
      ota_abort_();
      g_err = "Incomplete upload";
      g_state.store(6);
      notify_status_(true);
      return;
    }
    if (g_expected_crc != 0 && final_crc != g_expected_crc) {
      ESP_LOGE(TAG, "CRC mismatch: got 0x%08x want 0x%08x", (unsigned) final_crc, (unsigned) g_expected_crc);
      ota_abort_();
      g_err = "CRC32 mismatch";
      g_state.store(6);
      notify_status_(true);
      return;
    }
    esp_err_t e = esp_ota_end(g_ota_handle);
    g_ota_open = false;
    g_ota_handle = 0;
    if (e != ESP_OK) {
      g_err = std::string("Verify: ") + esp_err_to_name(e);
      g_state.store(6);
      notify_status_(true);
      return;
    }
    e = esp_ota_set_boot_partition(g_ota_part);
    if (e != ESP_OK) {
      g_err = std::string("Boot part: ") + esp_err_to_name(e);
      g_state.store(6);
      notify_status_(true);
      return;
    }
    g_pct.store(100);
    g_state.store(5);
    g_reboot_at = millis() + 1800;
    ESP_LOGI(TAG, "OTA success (%u bytes), rebooting shortly", (unsigned) g_received);
    notify_status_(true);
  } else if (cmd == 0x03) {
    // ABORT
    ota_abort_();
    g_err.clear();
    g_state.store(g_connected ? 2 : (g_active.load() ? 1 : 0));
    notify_status_(true);
  }
}

static void handle_data_(const uint8_t *val, uint16_t len) {
  if (!g_ota_open || len == 0)
    return;
  if (g_received + len > g_total) {
    ota_abort_();
    g_err = "Overflow";
    g_state.store(6);
    notify_status_(true);
    return;
  }
  esp_err_t e = esp_ota_write(g_ota_handle, val, len);
  if (e != ESP_OK) {
    ota_abort_();
    g_err = esp_err_to_name(e);
    g_state.store(6);
    notify_status_(true);
    return;
  }
  g_crc = crc32_step_(g_crc, val, len);
  g_received += len;
  int pct = g_total ? (int) ((uint64_t) g_received * 100 / g_total) : 0;
  g_pct.store(std::min(100, pct));
  notify_status_(g_received == g_total || (pct % 4 == 0 && pct != g_last_notify_pct));
}

static void gatts_cb_(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param) {
  if (event == ESP_GATTS_REG_EVT) {
    if (param->reg.status == ESP_GATT_OK && param->reg.app_id == 0x4F) {
      g_gatts_if = gatts_if;
      esp_ble_gap_set_device_name("Inkotope-OTA");
      esp_ble_gatts_create_attr_tab(g_gatt_db, gatts_if, IDX_COUNT, 0);
    }
    return;
  }
  if (g_gatts_if != ESP_GATT_IF_NONE && gatts_if != g_gatts_if)
    return;
  switch (event) {
    case ESP_GATTS_CREAT_ATTR_TAB_EVT:
      if (param->add_attr_tab.status == ESP_GATT_OK && param->add_attr_tab.num_handle == IDX_COUNT) {
        memcpy(g_handles, param->add_attr_tab.handles, sizeof(g_handles));
        g_table_ready = true;
        esp_ble_gatts_start_service(g_handles[IDX_SVC]);
        notify_status_(true);
        if (g_active.load())
          start_adv_();
      }
      break;
    case ESP_GATTS_CONNECT_EVT:
      g_conn_id = param->connect.conn_id;
      g_connected = true;
      g_cccd[0] = g_cccd[1] = 0;
      g_err.clear();
      if (g_active.load()) {
        g_state.store(2);
        // Request lower connection interval for faster firmware upload
        esp_ble_conn_update_params_t p{};
        memcpy(p.bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
        p.min_int = 0x06;  // 7.5 ms
        p.max_int = 0x0C;  // 15 ms
        p.latency = 0;
        p.timeout = 400;   // 4 s
        esp_ble_gap_update_conn_params(&p);
        notify_status_(true);
      }
      break;
    case ESP_GATTS_DISCONNECT_EVT:
      g_connected = false;
      g_cccd[0] = g_cccd[1] = 0;
      if (g_ota_open) {
        ota_abort_();
        g_err = "Disconnected";
        ESP_LOGW(TAG, "Client disconnected during OTA; aborted");
      }
      if (g_active.load() && g_state.load() != 5) {
        g_state.store(1);
        start_adv_();
      } else if (!g_active.load()) {
        g_state.store(0);
      }
      break;
    case ESP_GATTS_WRITE_EVT:
      if (param->write.is_prep)
        break;
      if (param->write.handle == g_handles[IDX_CTRL_VAL]) {
        handle_ctrl_(param->write.value, param->write.len);
      } else if (param->write.handle == g_handles[IDX_DATA_VAL]) {
        handle_data_(param->write.value, param->write.len);
      } else if (param->write.handle == g_handles[IDX_STAT_CCCD] && param->write.len >= 2) {
        g_cccd[0] = param->write.value[0];
        g_cccd[1] = param->write.value[1];
        notify_status_(true);
      }
      break;
    case ESP_GATTS_READ_EVT:
      if (param->read.handle == g_handles[IDX_STAT_VAL]) {
        uint8_t buf[10];
        pack_status_(buf);
        esp_ble_gatts_set_attr_value(g_handles[IDX_STAT_VAL], sizeof(buf), buf);
      }
      break;
    default:
      break;
  }
}
#endif  // INK_BLE_OTA

void ble_ota_gap_event(int event, void * /*param*/) {
#ifdef INK_BLE_OTA
  if (event == ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT) {
    g_adv_ready |= 1;
    if (g_adv_ready == 3 && g_active.load() && !g_connected)
      esp_ble_gap_start_advertising(&g_adv_params);
  } else if (event == ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT) {
    g_adv_ready |= 2;
    if (g_adv_ready == 3 && g_active.load() && !g_connected)
      esp_ble_gap_start_advertising(&g_adv_params);
  }
#else
  (void) event;
#endif
}

bool ble_ota_start() {
#ifdef INK_BLE_OTA
  if (g_active.load())
    return true;
  if (esp_bluedroid_get_status() != ESP_BLUEDROID_STATUS_ENABLED) {
    g_err = "Bluetooth stack not ready";
    g_state.store(6);
    return false;
  }
  g_err.clear();
  g_pct.store(0);
  g_received = 0;
  g_total = 0;
  g_active.store(true);
  g_state.store(1);
  if (!g_app_registered) {
    esp_ble_gatts_register_callback(gatts_cb_);
    esp_ble_gatts_app_register(0x4F);
    g_app_registered = true;
  } else if (g_table_ready) {
    start_adv_();
    notify_status_(true);
  }
  ESP_LOGI(TAG, "BLE OTA advertising as Inkotope-OTA");
  return true;
#else
  g_err = "GATTS disabled";
  g_state.store(6);
  return false;
#endif
}

void ble_ota_stop() {
#ifdef INK_BLE_OTA
  g_active.store(false);
  g_reboot_at = 0;
  ota_abort_();
  g_err.clear();
  esp_ble_gap_stop_advertising();
  if (g_connected && g_gatts_if != ESP_GATT_IF_NONE)
    esp_ble_gatts_close(g_gatts_if, g_conn_id);
  g_state.store(0);
  ESP_LOGI(TAG, "BLE OTA stopped");
#endif
}

void ble_ota_loop() {
#ifdef INK_BLE_OTA
  if (g_reboot_at != 0 && (int32_t) (millis() - g_reboot_at) >= 0) {
    g_reboot_at = 0;
    ESP_LOGI(TAG, "Rebooting into new BLE OTA firmware");
    esp_restart();
  }
#endif
}

bool ble_ota_active() { return g_active.load(); }
int ble_ota_state() { return g_state.load(); }
int ble_ota_pct() { return g_pct.load(); }

std::string ble_ota_status_text() {
  int st = g_state.load();
  char buf[64];
  switch (st) {
    case 0: return "Off";
    case 1: return "Advertising: Inkotope-OTA";
    case 2: return "Connected, waiting for file";
    case 3:
      snprintf(buf, sizeof(buf), "Uploading %d%% (%u/%u KB)", g_pct.load(),
               (unsigned) (g_received / 1024), (unsigned) (g_total / 1024));
      return std::string(buf);
    case 4: return "Verifying firmware...";
    case 5: return "Success! Rebooting...";
    case 6: return g_err.empty() ? "OTA error" : ("Error: " + g_err);
    default: return "Off";
  }
}

}  // namespace inkapp
}  // namespace esphome
