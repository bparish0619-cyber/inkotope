// BLE OTA firmware update server (Bluedroid GATTS) for Parchment OS (reTerminal Sticky).
// Coexists with the existing BLE HID GATT client: advertised as "Parchment-OTA" only when
// explicitly enabled from Settings -> Wireless.
//
// Threading model (prevents BTC_TASK stack overflow & flash-erase BLE disconnects):
//   - gatts_cb_ (BTC_TASK) ONLY validates frames and copies incoming chunks into a PSRAM
//     ring buffer. It never performs flash I/O or sends GATT notifications directly.
//   - A dedicated FreeRTOS task ("ink_ble_ota", 8 KB stack) performs all esp_ota_* calls
//     using OTA_WITH_SEQUENTIAL_WRITES and yields between 4 KB flash writes.
//   - ble_ota_loop() (main loop) sends throttled GATT status notifications and handles reboot.
#include "inkapp_ble_ota.h"
#include "inkapp.h"
#include "inkapp_wifi.h"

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
#include <esp_gatt_common_api.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#ifdef USE_WIFI
#include <esp_wifi.h>
#endif
#if __has_include(<esp_coex.h>)
#include <esp_coex.h>
#endif
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#define INK_BLE_OTA 1
#endif

namespace esphome {
namespace inkapp {

static const char *const TAG = "inkapp.ble_ota";

// 0 idle, 1 adv, 2 conn, 3 rx, 4 verify, 5 ok, 6 err
static std::atomic<int> g_state{0};
static std::atomic<int> g_pct{0};
static std::atomic<bool> g_active{false};
static std::atomic<bool> g_accept_data{false};
static std::atomic<uint32_t> g_rx_bytes{0};
static std::atomic<uint32_t> g_written_bytes{0};
static std::atomic<uint32_t> g_total{0};
static std::atomic<uint32_t> g_expected_crc{0};
static std::atomic<uint32_t> g_reboot_at{0};
static std::string g_err;

#ifdef INK_BLE_OTA
static SemaphoreHandle_t g_mtx = nullptr;
static TaskHandle_t g_ota_task = nullptr;

// PSRAM ring buffer (absorbs BLE bursts cleanly while QSPI flash writes happen)
static uint8_t *g_ring = nullptr;
static size_t g_ring_cap = 0;
static size_t g_ring_head = 0;
static size_t g_ring_tail = 0;
static size_t g_ring_len = 0;

// Pending control commands for the writer task (serialized by g_mtx)
static bool g_cmd_begin = false;
static bool g_cmd_finish = false;
static bool g_cmd_abort = false;
static uint32_t g_pending_total = 0;
static uint32_t g_pending_crc = 0;

static void wake_ota_task_() {
  if (g_ota_task != nullptr)
    xTaskNotifyGive(g_ota_task);
}

static bool ensure_mtx_() {
  if (g_mtx == nullptr)
    g_mtx = xSemaphoreCreateMutex();
  return g_mtx != nullptr;
}

static void set_err_(const std::string &msg) {
  ensure_mtx_();
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_err = msg;
  xSemaphoreGive(g_mtx);
}

static std::string get_err_() {
  if (g_mtx == nullptr)
    return "";
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  std::string out = g_err;
  xSemaphoreGive(g_mtx);
  return out;
}

static bool ensure_ring_() {
  if (g_ring != nullptr)
    return true;
  // 512 KB in PSRAM (with fallback to 64 KB internal RAM if PSRAM allocation fails)
  const size_t want_ps = 512 * 1024;
  g_ring = static_cast<uint8_t *>(heap_caps_malloc(want_ps, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (g_ring != nullptr) {
    g_ring_cap = want_ps;
    return true;
  }
  const size_t want_int = 64 * 1024;
  g_ring = static_cast<uint8_t *>(heap_caps_malloc(want_int, MALLOC_CAP_8BIT));
  if (g_ring != nullptr) {
    g_ring_cap = want_int;
    return true;
  }
  return false;
}

static void free_ring_() {
  ensure_mtx_();
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_ring_head = g_ring_tail = g_ring_len = 0;
  if (g_ring != nullptr) {
    free(g_ring);
    g_ring = nullptr;
    g_ring_cap = 0;
  }
  xSemaphoreGive(g_mtx);
}

static bool ring_push_(const uint8_t *data, size_t len) {
  if (len == 0)
    return false;
  ensure_mtx_();
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  if (g_ring == nullptr || len > (g_ring_cap - g_ring_len)) {
    xSemaphoreGive(g_mtx);
    return false;
  }
  size_t first = std::min(len, g_ring_cap - g_ring_head);
  memcpy(g_ring + g_ring_head, data, first);
  if (len > first)
    memcpy(g_ring, data + first, len - first);
  g_ring_head = (g_ring_head + len) % g_ring_cap;
  g_ring_len += len;
  xSemaphoreGive(g_mtx);
  return true;
}

static size_t ring_pop_(uint8_t *dst, size_t max_len) {
  if (max_len == 0)
    return 0;
  ensure_mtx_();
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  if (g_ring == nullptr) {
    xSemaphoreGive(g_mtx);
    return 0;
  }
  size_t take = std::min(max_len, g_ring_len);
  if (take > 0) {
    size_t first = std::min(take, g_ring_cap - g_ring_tail);
    memcpy(dst, g_ring + g_ring_tail, first);
    if (take > first)
      memcpy(dst + first, g_ring, take - first);
    g_ring_tail = (g_ring_tail + take) % g_ring_cap;
    g_ring_len -= take;
  }
  xSemaphoreGive(g_mtx);
  return take;
}

static void ring_clear_() {
  ensure_mtx_();
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_ring_head = g_ring_tail = g_ring_len = 0;
  xSemaphoreGive(g_mtx);
}

static uint32_t crc32_step_(uint32_t crc, const uint8_t *data, size_t len) {
  static const uint32_t LUT[16] = {
      0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
      0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
      0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
      0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu,
  };
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    crc = (crc >> 4) ^ LUT[crc & 0x0Fu];
    crc = (crc >> 4) ^ LUT[crc & 0x0Fu];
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
static std::atomic<bool> g_connected{false};
static bool g_app_registered = false;
static std::atomic<bool> g_table_ready{false};
static uint8_t g_adv_ready = 0;  // bit0 = adv data, bit1 = scan rsp
static int g_last_notify_state = -1;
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
// Raw scan response: Complete Local Name "Parchment-OTA" (15 bytes)
static const uint8_t g_scan_rsp_raw[15] = {14, 0x09, 'P', 'a', 'r', 'c', 'h', 'm', 'e', 'n', 't', '-', 'O', 'T', 'A'};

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
  uint32_t rx = g_written_bytes.load();
  uint32_t tot = g_total.load();
  memcpy(out + 2, &rx, 4);
  memcpy(out + 6, &tot, 4);
}

static void send_status_if_needed_(bool force) {
  if (!g_table_ready.load() || g_gatts_if == ESP_GATT_IF_NONE)
    return;
  int st = g_state.load();
  int pct = g_pct.load();
  uint32_t now = millis();
  if (!force && st == g_last_notify_state && pct == g_last_notify_pct && (now - g_last_notify_ms < 1500))
    return;
  if (!force && st == g_last_notify_state && (now - g_last_notify_ms < 600))
    return;
  g_last_notify_state = st;
  g_last_notify_pct = pct;
  g_last_notify_ms = now;

  uint8_t buf[10];
  pack_status_(buf);
  esp_ble_gatts_set_attr_value(g_handles[IDX_STAT_VAL], sizeof(buf), buf);
  if (g_connected.load() && (g_cccd[0] & 0x01)) {
    esp_ble_gatts_send_indicate(g_gatts_if, g_conn_id, g_handles[IDX_STAT_VAL], sizeof(buf), buf, false);
  }
}

// Dedicated FreeRTOS task: ALL esp_ota_* flash operations happen here, never in BTC_TASK
static void ota_writer_task_(void * /*arg*/) {
  esp_ota_handle_t ota_handle = 0;
  const esp_partition_t *ota_part = nullptr;
  bool ota_open = false;
  bool ota_boosted = false;
  bool wifi_paused = false;
  uint32_t crc = 0xFFFFFFFFu;
  uint32_t expected_crc = 0;
  uint32_t total = 0;
  uint32_t written = 0;
  const size_t chunk_cap = 16384;
  uint8_t *chunk = static_cast<uint8_t *>(heap_caps_malloc(chunk_cap, MALLOC_CAP_8BIT));
  size_t actual_cap = chunk ? chunk_cap : 4096;
  if (chunk == nullptr)
    chunk = static_cast<uint8_t *>(heap_caps_malloc(actual_cap, MALLOC_CAP_8BIT));

  auto set_ota_boost = [&](bool on, bool restore_wifi = true) {
    if (on == ota_boosted)
      return;
    ota_boosted = on;
    inkapp_cpu_boost(on);
#ifdef USE_WIFI
    if (on) {
      if (wifi_enabled()) {
        esp_wifi_stop();
        wifi_paused = true;
        ESP_LOGI(TAG, "Paused Wi-Fi for exclusive BLE OTA radio");
      }
    } else if (wifi_paused) {
      wifi_paused = false;
      if (restore_wifi && wifi_enabled()) {
        esp_wifi_start();
        ESP_LOGI(TAG, "Restored Wi-Fi after BLE OTA");
      }
    }
#else
    (void) restore_wifi;
    (void) wifi_paused;
#endif
  };

  auto abort_session = [&]() {
    if (ota_open) {
      esp_ota_abort(ota_handle);
      ota_open = false;
      ota_handle = 0;
    }
    set_ota_boost(false, true);
    ring_clear_();
    g_accept_data.store(false);
    crc = 0xFFFFFFFFu;
    written = 0;
    total = 0;
    g_rx_bytes.store(0);
    g_written_bytes.store(0);
    g_total.store(0);
    g_pct.store(0);
  };

  for (;;) {
    bool do_abort = false, do_begin = false, do_finish = false;
    uint32_t new_total = 0, new_crc = 0;

    ensure_mtx_();
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    if (g_cmd_abort) {
      do_abort = true;
      g_cmd_abort = false;
      g_cmd_begin = false;
      g_cmd_finish = false;
    } else if (g_cmd_begin) {
      do_begin = true;
      g_cmd_begin = false;
      g_cmd_finish = false;
      new_total = g_pending_total;
      new_crc = g_pending_crc;
    } else if (g_cmd_finish) {
      do_finish = true;
      // Leave g_cmd_finish true only if ring isn't empty yet; handled below
    }
    xSemaphoreGive(g_mtx);

    if (do_abort) {
      abort_session();
      if (g_active.load() && g_state.load() != 6)
        g_state.store(g_connected.load() ? 2 : 1);
      else if (!g_active.load())
        g_state.store(0);
      continue;
    }

    if (do_begin) {
      abort_session();
      set_err_("");
      if (!ensure_ring_() || chunk == nullptr) {
        set_err_("Out of memory");
        g_state.store(6);
        continue;
      }
      ota_part = esp_ota_get_next_update_partition(nullptr);
      if (ota_part == nullptr || new_total == 0 || new_total > ota_part->size) {
        set_err_("Invalid image size");
        g_state.store(6);
        ESP_LOGE(TAG, "OTA reject: size=%u", (unsigned) new_total);
        continue;
      }
      set_ota_boost(true);
      // Sequential writes avoid blocking the CPU for 10+ seconds erasing 3.2 MB upfront
#ifdef OTA_WITH_SEQUENTIAL_WRITES
      esp_err_t e = esp_ota_begin(ota_part, OTA_WITH_SEQUENTIAL_WRITES, &ota_handle);
#else
      esp_err_t e = esp_ota_begin(ota_part, OTA_SIZE_UNKNOWN, &ota_handle);
#endif
      if (e != ESP_OK) {
        set_ota_boost(false, true);
        set_err_(esp_err_to_name(e));
        g_state.store(6);
        ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(e));
        continue;
      }
      ota_open = true;
      total = new_total;
      expected_crc = new_crc;
      crc = 0xFFFFFFFFu;
      written = 0;
      g_total.store(total);
      g_expected_crc.store(expected_crc);
      g_rx_bytes.store(0);
      g_written_bytes.store(0);
      g_pct.store(0);
      g_accept_data.store(true);
      g_state.store(3);
      ESP_LOGI(TAG, "OTA started: %u bytes, crc=0x%08x (ring=%u KB, drain=%u KB)",
               (unsigned) total, (unsigned) expected_crc, (unsigned) (g_ring_cap / 1024),
               (unsigned) (actual_cap / 1024));
    }

    // Drain incoming BLE bytes from PSRAM ring buffer in 16 KB batches
    if (ota_open && chunk != nullptr) {
      size_t n = ring_pop_(chunk, actual_cap);
      if (n > 0) {
        if (written + n > total) {
          abort_session();
          set_err_("Overflow");
          g_state.store(6);
          continue;
        }
        esp_err_t e = esp_ota_write(ota_handle, chunk, n);
        if (e != ESP_OK) {
          ESP_LOGE(TAG, "esp_ota_write failed at %u: %s", (unsigned) written, esp_err_to_name(e));
          abort_session();
          set_err_(esp_err_to_name(e));
          g_state.store(6);
          continue;
        }
        crc = crc32_step_(crc, chunk, n);
        written += n;
        g_written_bytes.store(written);
        int pct = total ? (int) ((uint64_t) written * 100 / total) : 0;
        g_pct.store(std::min(100, pct));
        // Short 1-tick yield keeps BLE & WDT responsive without throttling flash throughput
        vTaskDelay(1);
        continue;
      }
    }

    if (do_finish) {
      // Wait until ring buffer is completely drained (checked above)
      xSemaphoreTake(g_mtx, portMAX_DELAY);
      bool still_has = (g_ring_len > 0);
      if (!still_has)
        g_cmd_finish = false;
      xSemaphoreGive(g_mtx);
      if (still_has) {
        vTaskDelay(1);
        continue;
      }
      g_accept_data.store(false);
      if (!ota_open) {
        set_ota_boost(false, true);
        set_err_("No active OTA");
        g_state.store(6);
        continue;
      }
      g_state.store(4);
      uint32_t final_crc = crc ^ 0xFFFFFFFFu;
      if (written != total) {
        ESP_LOGE(TAG, "Incomplete OTA: got %u want %u", (unsigned) written, (unsigned) total);
        abort_session();
        set_err_("Incomplete upload");
        g_state.store(6);
        continue;
      }
      if (expected_crc != 0 && final_crc != expected_crc) {
        ESP_LOGE(TAG, "CRC mismatch: got 0x%08x want 0x%08x", (unsigned) final_crc, (unsigned) expected_crc);
        abort_session();
        set_err_("CRC32 mismatch");
        g_state.store(6);
        continue;
      }
      esp_err_t e = esp_ota_end(ota_handle);
      ota_open = false;
      ota_handle = 0;
      if (e != ESP_OK) {
        abort_session();
        set_err_(std::string("Verify: ") + esp_err_to_name(e));
        g_state.store(6);
        continue;
      }
      e = esp_ota_set_boot_partition(ota_part);
      if (e != ESP_OK) {
        abort_session();
        set_err_(std::string("Boot part: ") + esp_err_to_name(e));
        g_state.store(6);
        continue;
      }
      // Rebooting in 2.2s, so no need to restart Wi-Fi
      set_ota_boost(false, false);
      g_pct.store(100);
      g_state.store(5);
      g_reboot_at.store(millis() + 2200);
      ESP_LOGI(TAG, "OTA success (%u bytes), rebooting shortly", (unsigned) written);
    }

    // Idle wait: sleep completely until notified (zero idle wakeups)
    if (!g_active.load() && !ota_open) {
      set_ota_boost(false, true);
      free_ring_();
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    } else {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
    }
  }
}

static void handle_ctrl_(const uint8_t *val, uint16_t len) {
  if (len < 1)
    return;
  uint8_t cmd = val[0];
  ensure_mtx_();
  if (cmd == 0x01) {
    // BEGIN: [0x01, uint32_le size, uint32_le crc32]
    if (len < 9) {
      set_err_("Bad BEGIN frame");
      g_state.store(6);
      return;
    }
    uint32_t tot = 0, crc = 0;
    memcpy(&tot, val + 1, 4);
    memcpy(&crc, val + 5, 4);
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    g_pending_total = tot;
    g_pending_crc = crc;
    g_cmd_begin = true;
    g_cmd_finish = false;
    g_cmd_abort = false;
    xSemaphoreGive(g_mtx);
    g_accept_data.store(false);
    g_total.store(tot);
    g_written_bytes.store(0);
    g_rx_bytes.store(0);
    g_pct.store(0);
    wake_ota_task_();
  } else if (cmd == 0x02) {
    // FINISH
    g_accept_data.store(false);
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    g_cmd_finish = true;
    xSemaphoreGive(g_mtx);
    wake_ota_task_();
  } else if (cmd == 0x03) {
    // ABORT
    g_accept_data.store(false);
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    g_cmd_abort = true;
    xSemaphoreGive(g_mtx);
    set_err_("");
    wake_ota_task_();
  }
}

static void handle_data_(const uint8_t *val, uint16_t len) {
  if (!g_accept_data.load() || len == 0)
    return;
  uint32_t rx = g_rx_bytes.load();
  uint32_t tot = g_total.load();
  if (tot == 0 || rx + len > tot) {
    g_accept_data.store(false);
    set_err_("Overflow");
    g_state.store(6);
    ensure_mtx_();
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    g_cmd_abort = true;
    xSemaphoreGive(g_mtx);
    wake_ota_task_();
    return;
  }
  if (!ring_push_(val, len)) {
    g_accept_data.store(false);
    set_err_("Buffer full");
    g_state.store(6);
    ensure_mtx_();
    xSemaphoreTake(g_mtx, portMAX_DELAY);
    g_cmd_abort = true;
    xSemaphoreGive(g_mtx);
    wake_ota_task_();
    return;
  }
  g_rx_bytes.store(rx + len);
  wake_ota_task_();
}

static void gatts_cb_(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param) {
  if (event == ESP_GATTS_REG_EVT) {
    if (param->reg.status == ESP_GATT_OK && param->reg.app_id == 0x4F) {
      g_gatts_if = gatts_if;
      esp_ble_gap_set_device_name("Parchment-OTA");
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
        g_table_ready.store(true);
        esp_ble_gatts_start_service(g_handles[IDX_SVC]);
        if (g_active.load())
          start_adv_();
      }
      break;
    case ESP_GATTS_CONNECT_EVT:
      g_conn_id = param->connect.conn_id;
      g_connected.store(true);
      g_cccd[0] = g_cccd[1] = 0;
      set_err_("");
      if (g_active.load()) {
        g_state.store(2);
        // Fast connection interval (7.5-15 ms; macOS negotiates 15 ms, Android/Linux down to 7.5 ms)
        // with generous 10 s supervision timeout so flash writes never drop the link.
        esp_ble_conn_update_params_t p{};
        memcpy(p.bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
        p.min_int = 0x06;  // 7.5 ms
        p.max_int = 0x0C;  // 15 ms
        p.latency = 0;
        p.timeout = 1000;  // 10 s
        esp_ble_gap_update_conn_params(&p);
#ifdef CONFIG_BT_BLE_50_FEATURES_SUPPORTED
        // Request BLE 2M PHY when BLE 5.0 is enabled in sdkconfig (doubles raw air rate vs 1M PHY)
        esp_ble_gap_set_preferred_phy(param->connect.remote_bda,
                                      0,  // honor both TX and RX 2M PHY masks below
                                      ESP_BLE_GAP_PHY_2M_PREF_MASK,
                                      ESP_BLE_GAP_PHY_2M_PREF_MASK,
                                      ESP_BLE_GAP_PHY_OPTIONS_NO_PREF);
#endif
      }
      break;
    case ESP_GATTS_DISCONNECT_EVT:
      g_connected.store(false);
      g_cccd[0] = g_cccd[1] = 0;
      g_accept_data.store(false);
      ensure_mtx_();
      xSemaphoreTake(g_mtx, portMAX_DELAY);
      g_cmd_abort = true;
      xSemaphoreGive(g_mtx);
      wake_ota_task_();
      if (g_state.load() != 5) {
        set_err_("Disconnected");
        if (g_active.load()) {
          g_state.store(1);
          start_adv_();
        } else {
          g_state.store(0);
        }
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
    if (g_adv_ready == 3 && g_active.load() && !g_connected.load())
      esp_ble_gap_start_advertising(&g_adv_params);
  } else if (event == ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT) {
    g_adv_ready |= 2;
    if (g_adv_ready == 3 && g_active.load() && !g_connected.load())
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
    set_err_("Bluetooth stack not ready");
    g_state.store(6);
    return false;
  }
  ensure_mtx_();
  if (g_ota_task == nullptr) {
    if (xTaskCreatePinnedToCore(ota_writer_task_, "ink_ble_ota", 8192, nullptr, 1, &g_ota_task, 1) != pdPASS) {
      g_ota_task = nullptr;
      set_err_("OTA task failed");
      g_state.store(6);
      return false;
    }
  }
  set_err_("");
  g_pct.store(0);
  g_rx_bytes.store(0);
  g_written_bytes.store(0);
  g_total.store(0);
  g_accept_data.store(false);
  g_active.store(true);
  g_state.store(1);
  esp_ble_gatt_set_local_mtu(517);
#if __has_include(<esp_coex.h>) && (defined(CONFIG_SW_COEXIST_ENABLE) || defined(CONFIG_ESP_COEX_SW_COEXIST_ENABLE))
  esp_coex_preference_set(ESP_COEX_PREFER_BT);
#endif
  if (!g_app_registered) {
    esp_ble_gatts_register_callback(gatts_cb_);
    esp_ble_gatts_app_register(0x4F);
    g_app_registered = true;
  } else if (g_table_ready.load()) {
    start_adv_();
  }
  wake_ota_task_();
  ESP_LOGI(TAG, "BLE OTA advertising as Parchment-OTA (MTU 517, 2M PHY)");
  return true;
#else
  set_err_("GATTS disabled");
  g_state.store(6);
  return false;
#endif
}

void ble_ota_stop() {
#ifdef INK_BLE_OTA
  g_active.store(false);
  g_accept_data.store(false);
  g_reboot_at.store(0);
  ensure_mtx_();
  xSemaphoreTake(g_mtx, portMAX_DELAY);
  g_cmd_abort = true;
  xSemaphoreGive(g_mtx);
  wake_ota_task_();
  set_err_("");
  esp_ble_gap_stop_advertising();
  if (g_connected.load() && g_gatts_if != ESP_GATT_IF_NONE)
    esp_ble_gatts_close(g_gatts_if, g_conn_id);
#if __has_include(<esp_coex.h>) && (defined(CONFIG_SW_COEXIST_ENABLE) || defined(CONFIG_ESP_COEX_SW_COEXIST_ENABLE))
  esp_coex_preference_set(ESP_COEX_PREFER_BALANCE);
#endif
  g_state.store(0);
  ESP_LOGI(TAG, "BLE OTA stopped");
#endif
}

void ble_ota_loop() {
#ifdef INK_BLE_OTA
  if (g_active.load() || g_state.load() == 5 || g_state.load() == 6) {
    send_status_if_needed_(false);
  }
  uint32_t rb = g_reboot_at.load();
  if (rb != 0 && (int32_t) (millis() - rb) >= 0) {
    g_reboot_at.store(0);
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
    case 1: return "Ready: Parchment-OTA";
    case 2: return "Connected · Ready";
    case 3:
      snprintf(buf, sizeof(buf), "Uploading %d%% (%u/%u KB)", g_pct.load(),
               (unsigned) (g_written_bytes.load() / 1024), (unsigned) (g_total.load() / 1024));
      return std::string(buf);
    case 4: return "Verifying CRC32...";
    case 5: return "Success! Rebooting...";
    case 6: {
      std::string e;
#ifdef INK_BLE_OTA
      e = get_err_();
#endif
      return e.empty() ? "OTA error" : ("Error: " + e);
    }
    default: return "Off";
  }
}

}  // namespace inkapp
}  // namespace esphome
