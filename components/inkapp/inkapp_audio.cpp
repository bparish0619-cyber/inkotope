// Voice note recorder (PDM microphone) + AI transcription & summary for Parchment OS.
// Hardware: Seeed Studio reTerminal Sticky (ESP32-S3)
//   Mic power enable: GPIO38 (active HIGH)
//   PDM CLK:          GPIO19
//   PDM DATA:         GPIO20
// Note: GPIO19/GPIO20 share pads with USB-Serial-JTAG on ESP32-S3, so the pins are reset
// cleanly before capture and GPIO38 is always turned LOW on stop/error/exit.
//
// Long recordings (up to 30 min):
//   - When a microSD card is inserted, PCM audio streams through a 256 KB PSRAM lock-free
//     ring buffer to /notes/_voice_tmp.wav via InkApp::loop() (SPI2-safe with e-paper).
//   - AI transcription streams from SD in 2-minute chunks (3.84 MB raw / 5.12 MB base64)
//     so recordings up to 30 min stay safely under OpenAI's 25 MB and Gemini's 20 MB limits
//     and never exhaust PSRAM/DRAM, then summarizes the combined transcript in one call.
//   - Without an SD card, recording falls back to PSRAM (up to 2 min, or 1 min if tight).
#include "inkapp_audio.h"
#include "inkapp.h"
#include "inkapp_sd.h"
#include "inkapp_wifi.h"
#include "inkapp_lua.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <string>

#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/json/json_util.h"

#if defined(USE_ESP32) && __has_include(<driver/i2s_pdm.h>)
#include <driver/i2s_pdm.h>
#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#if __has_include(<esp_crt_bundle.h>)
#include <esp_crt_bundle.h>
#define INK_AUDIO_CRT 1
#endif
#ifdef USE_WIFI
#include <esp_wifi.h>
#endif
#define INK_AUDIO 1
#endif

namespace esphome {
namespace inkapp {

static const char *const TAG = "inkapp.audio";

static const uint32_t SAMPLE_RATE = 16000;
static const uint32_t BYTES_PER_SEC = SAMPLE_RATE * 2;        // 16-bit mono PCM = 32,000 B/s
static const uint32_t MAX_SD_SEC = 1800;                      // 30 minutes when streaming to microSD
static const uint32_t MAX_PSRAM_SEC = 120;                    // 2 minutes fallback when no microSD
static const size_t WAV_HDR_SIZE = 44;
static const size_t RING_CAP = 256 * 1024;                    // 8 s of audio buffer (power of 2)
static const size_t RING_MASK = RING_CAP - 1;
static const size_t FLUSH_TRIGGER = 128 * 1024;               // flush every ~4 s during active recording
static const uint32_t CHUNK_SEC = 120;                        // 2-minute AI upload chunks
static const size_t CHUNK_PCM_BYTES = CHUNK_SEC * BYTES_PER_SEC;  // 3,840,000 bytes
static const size_t SUB_CHUNK_BYTES = 491520;                 // 480 KB (divisible by 3, 512, 4096)
static const size_t MAX_SUMMARY_TRANSCRIPT = 96 * 1024;       // 96 KB cap for summary prompt
static const char *const TEMP_WAV_PATH = "/notes/_voice_tmp.wav";

// State: "idle" | "recording" | "uploading" | "summarizing" | "done" | "error"
static std::atomic<int> g_state{0};   // 0 idle, 1 rec, 2 uploading, 3 summarizing, 4 done, 5 error
static std::atomic<bool> g_rec_stop{false};
static std::atomic<uint32_t> g_rec_ms{0};
static std::atomic<uint32_t> g_max_ms{MAX_SD_SEC * 1000};
static std::atomic<int> g_level{0};   // 0..100 RMS meter
static std::atomic<size_t> g_wav_len{0};
static std::atomic<bool> g_use_sd{false};
static std::atomic<bool> g_sd_has_temp{false};
static std::atomic<size_t> g_sd_pcm_bytes{0};
static std::atomic<size_t> g_ring_head{0};
static std::atomic<size_t> g_ring_tail{0};
static uint32_t g_last_flush_ms = 0;

static uint8_t *g_wav = nullptr;      // PSRAM fallback buffer (when g_use_sd == false)
static size_t g_wav_cap = 0;
static uint8_t *g_ring = nullptr;     // 256 KB PSRAM SPSC ring buffer (when g_use_sd == true)

static std::string g_err;
static std::string g_sd_err;
static std::string g_progress;
static std::string g_title;
static std::string g_summary;
static std::string g_actions;
static PsString g_transcript;         // PSRAM so 30-min transcripts never eat internal DRAM
static std::string g_used_provider;
static std::string g_ai_provider;

#ifdef INK_AUDIO
static TaskHandle_t g_rec_task = nullptr;
static TaskHandle_t g_ai_task = nullptr;
static SemaphoreHandle_t g_res_mtx = nullptr;

// Main-loop SD read bridge for ai_task_ (Core 0 -> InkApp::loop() on Core 1, SPI2-safe with e-paper)
struct SdReadReq {
  std::atomic<int> state{0};  // 0 idle, 1 pending, 2 done
  size_t off{0};
  size_t req_len{0};
  size_t got{0};
  uint8_t *dst{nullptr};
  bool ok{false};
  std::string err;
};
static SdReadReq g_sd_rd;

static void ensure_mtx_() {
  if (g_res_mtx == nullptr)
    g_res_mtx = xSemaphoreCreateMutex();
}

static void lock_res_() {
  ensure_mtx_();
  xSemaphoreTake(g_res_mtx, portMAX_DELAY);
}
static void unlock_res_() {
  if (g_res_mtx != nullptr)
    xSemaphoreGive(g_res_mtx);
}

static void set_error_(const std::string &msg) {
  lock_res_();
  g_err = msg;
  g_progress.clear();
  unlock_res_();
  g_state.store(5);
  ESP_LOGE(TAG, "%s", msg.c_str());
}

static void set_progress_(const std::string &msg) {
  lock_res_();
  g_progress = msg;
  unlock_res_();
}

static const char *state_name_(int s) {
  switch (s) {
    case 1: return "recording";
    case 2: return "uploading";
    case 3: return "summarizing";
    case 4: return "done";
    case 5: return "error";
    default: return "idle";
  }
}

static void write_wav_header_(uint8_t *hdr, uint32_t pcm_bytes) {
  uint32_t file_size = pcm_bytes + 36;
  uint32_t byte_rate = BYTES_PER_SEC;
  memcpy(hdr + 0, "RIFF", 4);
  memcpy(hdr + 4, &file_size, 4);
  memcpy(hdr + 8, "WAVEfmt ", 8);
  uint32_t fmt_len = 16;
  uint16_t fmt_tag = 1;  // PCM
  uint16_t channels = 1;
  uint32_t rate = SAMPLE_RATE;
  uint16_t block_align = 2;
  uint16_t bits = 16;
  memcpy(hdr + 16, &fmt_len, 4);
  memcpy(hdr + 20, &fmt_tag, 2);
  memcpy(hdr + 22, &channels, 2);
  memcpy(hdr + 24, &rate, 4);
  memcpy(hdr + 28, &byte_rate, 4);
  memcpy(hdr + 32, &block_align, 2);
  memcpy(hdr + 34, &bits, 2);
  memcpy(hdr + 36, "data", 4);
  memcpy(hdr + 40, &pcm_bytes, 4);
}

static void mic_power_(bool on) {
  gpio_config_t io{};
  io.pin_bit_mask = (1ULL << GPIO_NUM_38);
  io.mode = GPIO_MODE_OUTPUT;
  io.pull_up_en = GPIO_PULLUP_DISABLE;
  io.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&io);
  gpio_set_level(GPIO_NUM_38, on ? 1 : 0);
}

// Called only on the main loop thread (InkApp::loop / l_audio_stop)
static bool flush_ring_to_sd_(bool drain_all, std::string &err_out) {
  if (g_ring == nullptr || !g_sd_has_temp.load())
    return true;
  while (true) {
    size_t head = g_ring_head.load(std::memory_order_acquire);
    size_t tail = g_ring_tail.load(std::memory_order_relaxed);
    size_t avail = head - tail;
    if (avail == 0)
      return true;
    if (!drain_all && avail < 32768)
      return true;
    size_t start = tail & RING_MASK;
    size_t contig = std::min(avail, RING_CAP - start);
    if (!drain_all && contig > FLUSH_TRIGGER)
      contig = FLUSH_TRIGGER;
    std::string err;
    if (!sd_file_append(TEMP_WAV_PATH, g_ring + start, contig, err)) {
      err_out = err.empty() ? "SD write failed" : err;
      return false;
    }
    g_ring_tail.store(tail + contig, std::memory_order_release);
    g_sd_pcm_bytes.fetch_add(contig, std::memory_order_relaxed);
    g_last_flush_ms = millis();
    if (!drain_all)
      return true;
  }
}

static void finalize_sd_recording_() {
  if (!g_use_sd.load())
    return;
  std::string err;
  bool flush_ok = flush_ring_to_sd_(true, err);
  if (g_ring != nullptr) {
    free(g_ring);
    g_ring = nullptr;
  }
  g_ring_head.store(0);
  g_ring_tail.store(0);
  if (!flush_ok && g_sd_err.empty())
    g_sd_err = err;
  size_t pcm_bytes = g_sd_pcm_bytes.load();
  if (pcm_bytes >= 3200 && g_sd_has_temp.load()) {
    uint8_t hdr[WAV_HDR_SIZE];
    write_wav_header_(hdr, (uint32_t) pcm_bytes);
    std::string perr;
    if (sd_file_patch(TEMP_WAV_PATH, 0, hdr, WAV_HDR_SIZE, perr)) {
      g_wav_len.store(WAV_HDR_SIZE + pcm_bytes);
      g_rec_ms.store((uint32_t) ((uint64_t) pcm_bytes * 1000 / BYTES_PER_SEC));
      ESP_LOGI(TAG, "Saved SD voice temp %u bytes (%u ms)", (unsigned) (WAV_HDR_SIZE + pcm_bytes),
               (unsigned) g_rec_ms.load());
    } else {
      g_wav_len.store(0);
      g_sd_err = perr.empty() ? "Failed to finalize WAV header" : perr;
    }
  } else {
    g_wav_len.store(0);
    if (g_sd_has_temp.load()) {
      sd_file_remove(TEMP_WAV_PATH);
      g_sd_has_temp.store(false);
    }
    ESP_LOGW(TAG, "SD recording too short (%u bytes)", (unsigned) pcm_bytes);
  }
  if (!g_sd_err.empty()) {
    std::string em = g_sd_err;
    g_sd_err.clear();
    set_error_(em);
  } else if (g_state.load() == 1) {
    g_state.store(0);
  }
}

void audio_loop_step() {
  // 1. Service pending chunk read from ai_task_ (SPI2-safe with e-paper display)
  if (g_sd_rd.state.load(std::memory_order_acquire) == 1) {
    if (!sd_panel_busy()) {
      g_sd_rd.ok = sd_file_read_into(TEMP_WAV_PATH, g_sd_rd.off, g_sd_rd.dst, g_sd_rd.req_len, g_sd_rd.got, g_sd_rd.err);
      g_sd_rd.state.store(2, std::memory_order_release);
    }
    return;
  }
  // 2. Flush PSRAM ring buffer to microSD during active SD recording
  if (g_use_sd.load() && g_ring != nullptr) {
    if (g_rec_task == nullptr) {
      finalize_sd_recording_();
      return;
    }
    if (sd_panel_busy())
      return;
    size_t head = g_ring_head.load(std::memory_order_acquire);
    size_t tail = g_ring_tail.load(std::memory_order_relaxed);
    size_t avail = head - tail;
    uint32_t now = millis();
    if (avail >= FLUSH_TRIGGER || (avail >= 32768 && (now - g_last_flush_ms) >= 4000UL)) {
      std::string err;
      if (!flush_ring_to_sd_(false, err)) {
        g_sd_err = err;
        g_rec_stop.store(true);
      }
    }
  }
}

// Thread-safe SD read called from ai_task_ (Core 0)
static bool sd_read_bridge_(size_t off, uint8_t *dst, size_t len, size_t &got, std::string &err) {
  got = 0;
  for (int wait = 0; wait < 200 && g_sd_rd.state.load(std::memory_order_acquire) != 0; wait++)
    vTaskDelay(pdMS_TO_TICKS(10));
  if (g_sd_rd.state.load(std::memory_order_acquire) != 0) {
    err = "SD bridge busy";
    return false;
  }
  g_sd_rd.off = off;
  g_sd_rd.req_len = len;
  g_sd_rd.dst = dst;
  g_sd_rd.got = 0;
  g_sd_rd.ok = false;
  g_sd_rd.err.clear();
  g_sd_rd.state.store(1, std::memory_order_release);

  uint32_t t0 = millis();
  while (g_sd_rd.state.load(std::memory_order_acquire) != 2) {
    if (millis() - t0 > 15000UL) {
      g_sd_rd.state.store(0, std::memory_order_release);
      err = "SD read timeout";
      return false;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  bool ok = g_sd_rd.ok;
  got = g_sd_rd.got;
  if (!ok)
    err = g_sd_rd.err.empty() ? "SD read error" : g_sd_rd.err;
  g_sd_rd.state.store(0, std::memory_order_release);
  return ok;
}

static void rec_task_(void * /*arg*/) {
  g_rec_ms.store(0);
  g_level.store(0);
  g_wav_len.store(0);

  // Release USB-Serial-JTAG mux on GPIO19/20 and enable mic bias on GPIO38
  mic_power_(true);
  vTaskDelay(pdMS_TO_TICKS(60));
  gpio_reset_pin(GPIO_NUM_19);
  gpio_reset_pin(GPIO_NUM_20);

  i2s_chan_handle_t rx = nullptr;
  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chan_cfg.dma_desc_num = 6;
  chan_cfg.dma_frame_num = 256;
  esp_err_t e = i2s_new_channel(&chan_cfg, nullptr, &rx);
  if (e != ESP_OK || rx == nullptr) {
    mic_power_(false);
    set_error_(std::string("I2S init failed: ") + esp_err_to_name(e));
    g_rec_task = nullptr;
    vTaskDelete(nullptr);
    return;
  }

  i2s_pdm_rx_config_t pdm_cfg{};
  pdm_cfg.clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
  pdm_cfg.slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
  pdm_cfg.gpio_cfg.clk = GPIO_NUM_19;
  pdm_cfg.gpio_cfg.din = GPIO_NUM_20;
  pdm_cfg.gpio_cfg.invert_flags.clk_inv = false;

  e = i2s_channel_init_pdm_rx_mode(rx, &pdm_cfg);
  if (e != ESP_OK) {
    i2s_del_channel(rx);
    mic_power_(false);
    set_error_(std::string("PDM init failed: ") + esp_err_to_name(e));
    g_rec_task = nullptr;
    vTaskDelete(nullptr);
    return;
  }

  e = i2s_channel_enable(rx);
  if (e != ESP_OK) {
    i2s_del_channel(rx);
    mic_power_(false);
    set_error_(std::string("I2S enable failed: ") + esp_err_to_name(e));
    g_rec_task = nullptr;
    vTaskDelete(nullptr);
    return;
  }

  const bool use_sd = g_use_sd.load();
  uint8_t chunk[1024];
  size_t pcm_written = 0;
  size_t pcm_cap = (!use_sd && g_wav_cap > WAV_HDR_SIZE) ? (g_wav_cap - WAV_HDR_SIZE)
                                                         : (size_t) MAX_SD_SEC * BYTES_PER_SEC;
  // Discard first ~80ms (power-on DC settle)
  int discard = 3;
  uint32_t t0 = millis();
  uint32_t max_ms = g_max_ms.load();
  uint32_t rms_last = 0;

  while (!g_rec_stop.load() && pcm_written < pcm_cap && (millis() - t0) < max_ms) {
    size_t got = 0;
    esp_err_t re = i2s_channel_read(rx, chunk, sizeof(chunk), &got, pdMS_TO_TICKS(150));
    if (re != ESP_OK || got == 0)
      continue;
    if (discard > 0) {
      discard--;
      continue;
    }
    size_t take = std::min(got, pcm_cap - pcm_written);
    take &= ~((size_t) 1);  // keep 16-bit alignment
    if (take == 0)
      break;

    if (use_sd) {
      // Wait briefly if ring buffer is full (only happens if SD card stalls > 8 s)
      uint32_t stall_t0 = millis();
      while (!g_rec_stop.load()) {
        size_t head = g_ring_head.load(std::memory_order_relaxed);
        size_t tail = g_ring_tail.load(std::memory_order_acquire);
        size_t free_sp = RING_CAP - (head - tail);
        if (free_sp >= take) {
          size_t off = head & RING_MASK;
          size_t first = std::min(take, RING_CAP - off);
          memcpy(g_ring + off, chunk, first);
          if (take > first)
            memcpy(g_ring, chunk + first, take - first);
          g_ring_head.store(head + take, std::memory_order_release);
          break;
        }
        if (millis() - stall_t0 > 5000UL) {
          g_sd_err = "SD card write stalled (card slow or full)";
          g_rec_stop.store(true);
          break;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
      }
      if (g_rec_stop.load())
        break;
    } else {
      memcpy(g_wav + WAV_HDR_SIZE + pcm_written, chunk, take);
    }
    pcm_written += take;

    // Update RMS level meter at most ~10 Hz (low CPU overhead over 30-min recordings)
    uint32_t now = millis();
    if (now - rms_last >= 100) {
      rms_last = now;
      const int16_t *s = reinterpret_cast<const int16_t *>(chunk);
      size_t ns = take / 2;
      if (ns > 0) {
        uint64_t acc = 0;
        for (size_t i = 0; i < ns; i++) {
          int32_t v = s[i];
          acc += (uint64_t) (v * v);
        }
        float rms = sqrtf((float) acc / (float) ns) * (380.0f / 32768.0f);
        g_level.store((int) std::min(100.0f, rms));
      }
    }
    g_rec_ms.store((uint32_t) ((uint64_t) pcm_written * 1000 / BYTES_PER_SEC));
  }

  i2s_channel_disable(rx);
  i2s_del_channel(rx);
  mic_power_(false);

  if (!use_sd) {
    if (pcm_written >= 3200) {
      write_wav_header_(g_wav, (uint32_t) pcm_written);
      g_wav_len.store(WAV_HDR_SIZE + pcm_written);
      g_rec_ms.store((uint32_t) ((uint64_t) pcm_written * 1000 / BYTES_PER_SEC));
      ESP_LOGI(TAG, "Recorded %u bytes (%u ms) in PSRAM", (unsigned) (WAV_HDR_SIZE + pcm_written),
               (unsigned) g_rec_ms.load());
    } else {
      g_wav_len.store(0);
      ESP_LOGW(TAG, "Recording too short (%u bytes)", (unsigned) pcm_written);
    }
    if (g_state.load() == 1)
      g_state.store(0);
  }
  // Note: for SD mode, audio_loop_step() / l_audio_stop() flushes the ring and patches the WAV header on main loop.
  g_level.store(0);
  g_rec_task = nullptr;
  vTaskDelete(nullptr);
}

static bool write_all_(esp_http_client_handle_t c, const char *data, size_t len, std::string *err_out = nullptr) {
  size_t off = 0;
  int retries = 0;
  while (off < len) {
    int n = esp_http_client_write(c, data + off, (int) std::min<size_t>(4096, len - off));
    if (n > 0) {
      off += (size_t) n;
      retries = 0;
      continue;
    }
    if ((n == 0 || n == -ESP_ERR_HTTP_EAGAIN) && retries < 150) {
      retries++;
      vTaskDelay(pdMS_TO_TICKS(25));
      continue;
    }
    if (err_out != nullptr) {
      *err_out = "write err " + std::to_string(n) + " at " + std::to_string(off / 1024) + "/" +
                 std::to_string(len / 1024) + " KB";
    }
    ESP_LOGE(TAG, "HTTP write failed: n=%d off=%u/%u", n, (unsigned) off, (unsigned) len);
    return false;
  }
  return true;
}

static bool read_resp_(esp_http_client_handle_t c, int &status, PsString &resp, std::string &err) {
  resp.clear();
  int64_t hdr = esp_http_client_fetch_headers(c);
  if (hdr < 0) {
    err = "Response header error (" + std::to_string((int) hdr) + ")";
    ESP_LOGE(TAG, "fetch_headers failed: %lld", (long long) hdr);
    return false;
  }
  status = esp_http_client_get_status_code(c);
  char buf[1024];
  int n = 0;
  int retries = 0;
  for (;;) {
    n = esp_http_client_read(c, buf, sizeof(buf));
    if (n > 0) {
      resp.append(buf, n);
      retries = 0;
      if (resp.size() > 512 * 1024) {
        err = "Response too large";
        return false;
      }
      continue;
    }
    if (n == -ESP_ERR_HTTP_EAGAIN && retries < 80) {
      retries++;
      vTaskDelay(pdMS_TO_TICKS(25));
      continue;
    }
    break;
  }
  if (n < 0) {
    err = "Network read failed (" + std::to_string(n) + ")";
    ESP_LOGE(TAG, "esp_http_client_read failed: %d (status=%d, got=%u)", n, status, (unsigned) resp.size());
    return false;
  }
  return true;
}

static esp_http_client_handle_t open_https_(const std::string &url, int timeout_ms) {
  esp_http_client_config_t cfg{};
  cfg.url = url.c_str();
  cfg.timeout_ms = timeout_ms;
  cfg.buffer_size = 4096;
  cfg.buffer_size_tx = 4096;
#ifdef INK_AUDIO_CRT
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
#endif
  return esp_http_client_init(&cfg);
}

template <typename S>
static PsString json_escape_ps_(const S &s) {
  PsString out;
  out.reserve(s.size() + 32);
  for (size_t i = 0; i < s.size(); i++) {
    unsigned char c = (unsigned char) s[i];
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char b[8];
          snprintf(b, sizeof(b), "\\u%04x", c);
          out += b;
        } else {
          out += (char) c;
        }
    }
  }
  return out;
}

static std::string json_escape_(const std::string &s) {
  std::string out;
  out.reserve(s.size() + 16);
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char b[8];
          snprintf(b, sizeof(b), "\\u%04x", c);
          out += b;
        } else {
          out += (char) c;
        }
    }
  }
  return out;
}

// Streaming RFC 4648 base64 encoder with carryover across WAV header + SD sub-chunks
struct B64Stream {
  uint8_t carry[2]{0, 0};
  size_t carry_len{0};
  char *out{nullptr};
  char stack_fb[1024];
  size_t bcap{0};
  size_t oi{0};

  B64Stream() {
    out = static_cast<char *>(heap_caps_malloc(4096, MALLOC_CAP_8BIT));
    bcap = out ? 4096 : sizeof(stack_fb);
  }
  ~B64Stream() {
    if (out)
      free(out);
  }
  char *buf() { return out ? out : stack_fb; }

  bool emit_triplet_(esp_http_client_handle_t c, uint8_t a, uint8_t b, uint8_t d, std::string *err_out) {
    static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t v = ((uint32_t) a << 16) | ((uint32_t) b << 8) | (uint32_t) d;
    char *p = buf();
    p[oi++] = B64[(v >> 18) & 0x3F];
    p[oi++] = B64[(v >> 12) & 0x3F];
    p[oi++] = B64[(v >> 6) & 0x3F];
    p[oi++] = B64[v & 0x3F];
    if (oi >= bcap - 4) {
      if (!write_all_(c, p, oi, err_out))
        return false;
      oi = 0;
    }
    return true;
  }

  bool feed(esp_http_client_handle_t c, const uint8_t *data, size_t len, std::string *err_out) {
    size_t i = 0;
    while (carry_len > 0 && i < len) {
      carry[carry_len++] = data[i++];
      if (carry_len == 3) {
        if (!emit_triplet_(c, carry[0], carry[1], carry[2], err_out))
          return false;
        carry_len = 0;
      }
    }
    while (i + 3 <= len) {
      if (!emit_triplet_(c, data[i], data[i + 1], data[i + 2], err_out))
        return false;
      i += 3;
    }
    while (i < len)
      carry[carry_len++] = data[i++];
    return true;
  }

  bool finish(esp_http_client_handle_t c, std::string *err_out) {
    static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *p = buf();
    if (carry_len > 0) {
      uint32_t v = ((uint32_t) carry[0]) << 16;
      if (carry_len > 1)
        v |= ((uint32_t) carry[1]) << 8;
      p[oi++] = B64[(v >> 18) & 0x3F];
      p[oi++] = B64[(v >> 12) & 0x3F];
      p[oi++] = (carry_len > 1) ? B64[(v >> 6) & 0x3F] : '=';
      p[oi++] = '=';
      carry_len = 0;
    }
    if (oi > 0) {
      if (!write_all_(c, p, oi, err_out))
        return false;
      oi = 0;
    }
    return true;
  }
};

// Virtual single-chunk WAV source (either RAM buffer or microSD slice streamed via read bridge)
struct AudioChunkSource {
  bool from_sd{false};
  const uint8_t *ram_pcm{nullptr};
  uint8_t *sd_buf{nullptr};
  size_t pcm_off{0};
  size_t pcm_bytes{0};
  uint8_t hdr[WAV_HDR_SIZE]{0};

  void build_hdr() { write_wav_header_(hdr, (uint32_t) pcm_bytes); }
  size_t total_len() const { return WAV_HDR_SIZE + pcm_bytes; }

  bool stream_raw(esp_http_client_handle_t c, std::string *err_out) const {
    if (!write_all_(c, reinterpret_cast<const char *>(hdr), WAV_HDR_SIZE, err_out))
      return false;
    if (!from_sd)
      return write_all_(c, reinterpret_cast<const char *>(ram_pcm + pcm_off), pcm_bytes, err_out);
    size_t sent = 0;
    while (sent < pcm_bytes) {
      size_t want = std::min(SUB_CHUNK_BYTES, pcm_bytes - sent);
      size_t got = 0;
      std::string rerr;
      if (!sd_read_bridge_(WAV_HDR_SIZE + pcm_off + sent, sd_buf, want, got, rerr) || got == 0) {
        if (err_out) *err_out = rerr.empty() ? "SD read EOF" : rerr;
        return false;
      }
      if (!write_all_(c, reinterpret_cast<const char *>(sd_buf), got, err_out))
        return false;
      sent += got;
    }
    return true;
  }

  bool stream_b64(esp_http_client_handle_t c, std::string *err_out) const {
    B64Stream b64;
    if (!b64.feed(c, hdr, WAV_HDR_SIZE, err_out))
      return false;
    if (!from_sd) {
      if (!b64.feed(c, ram_pcm + pcm_off, pcm_bytes, err_out))
        return false;
    } else {
      size_t sent = 0;
      while (sent < pcm_bytes) {
        size_t want = std::min(SUB_CHUNK_BYTES, pcm_bytes - sent);
        size_t got = 0;
        std::string rerr;
        if (!sd_read_bridge_(WAV_HDR_SIZE + pcm_off + sent, sd_buf, want, got, rerr) || got == 0) {
          if (err_out) *err_out = rerr.empty() ? "SD read EOF" : rerr;
          return false;
        }
        if (!b64.feed(c, sd_buf, got, err_out))
          return false;
        sent += got;
      }
    }
    return b64.finish(c, err_out);
  }
};

static std::string trim_(std::string s) {
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
    s.pop_back();
  size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n'))
    i++;
  return i ? s.substr(i) : s;
}

static void parse_sections_(const std::string &raw, std::string &title, std::string &summary, std::string &actions,
                            PsString *transcript_out) {
  auto find_hdr = [&](const char *name, size_t from) -> size_t {
    return raw.find(name, from);
  };
  size_t p_t = find_hdr("TITLE:", 0);
  size_t p_s = find_hdr("SUMMARY:", 0);
  size_t p_a = find_hdr("ACTION ITEMS:", 0);
  size_t p_tr = find_hdr("TRANSCRIPT:", 0);
  auto end_after = [&](size_t start) {
    size_t e = raw.size();
    for (size_t cand : {p_t, p_s, p_a, p_tr}) {
      if (cand != std::string::npos && cand > start && cand < e)
        e = cand;
    }
    return e;
  };
  if (p_t != std::string::npos)
    title = trim_(raw.substr(p_t + 6, end_after(p_t + 6) - (p_t + 6)));
  if (p_s != std::string::npos)
    summary = trim_(raw.substr(p_s + 8, end_after(p_s + 8) - (p_s + 8)));
  if (p_a != std::string::npos)
    actions = trim_(raw.substr(p_a + 13, end_after(p_a + 13) - (p_a + 13)));
  if (transcript_out && p_tr != std::string::npos) {
    std::string tr = trim_(raw.substr(p_tr + 11, end_after(p_tr + 11) - (p_tr + 11)));
    transcript_out->assign(tr.data(), tr.size());
  }
  if (title.empty())
    title = "Voice Note";
  if (summary.empty() && p_s == std::string::npos && p_t == std::string::npos)
    summary = trim_(raw);
}

static std::string extract_api_err_(const PsString &resp, int status) {
  if (!resp.empty()) {
    JsonDocument doc = json::parse_json(reinterpret_cast<const uint8_t *>(resp.data()), resp.size());
    const char *m = doc["error"]["message"] | "";
    if (m && *m)
      return std::string(m);
    std::string snip(resp.data(), std::min<size_t>(resp.size(), 80));
    for (char &ch : snip) {
      if ((unsigned char) ch < 0x20) ch = ' ';
    }
    return "HTTP " + std::to_string(status) + " (" + trim_(snip) + ")";
  }
  return "HTTP " + std::to_string(status);
}

static bool openai_transcribe_(const std::string &key, const std::string &stt_model, const AudioChunkSource &src,
                               std::string &transcript, std::string &err) {
  const std::string boundary = "----ParchmentBoundary9f3a";
  std::string head = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n" + stt_model +
                     "\r\n--" + boundary +
                     "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"voice.wav\"\r\n"
                     "Content-Type: audio/wav\r\n\r\n";
  std::string tail = "\r\n--" + boundary + "--\r\n";
  size_t total = head.size() + src.total_len() + tail.size();

  esp_http_client_handle_t c = open_https_("https://api.openai.com/v1/audio/transcriptions", 90000);
  if (c == nullptr) {
    err = "HTTP init failed";
    return false;
  }
  esp_http_client_set_method(c, HTTP_METHOD_POST);
  std::string auth = "Bearer " + key;
  std::string ctype = "multipart/form-data; boundary=" + boundary;
  esp_http_client_set_header(c, "Authorization", auth.c_str());
  esp_http_client_set_header(c, "Content-Type", ctype.c_str());

  esp_err_t e = esp_http_client_open(c, (int) total);
  if (e != ESP_OK) {
    err = "OpenAI connect failed";
    esp_http_client_cleanup(c);
    return false;
  }
  std::string werr;
  bool ok = write_all_(c, head.data(), head.size(), &werr) &&
            src.stream_raw(c, &werr) &&
            write_all_(c, tail.data(), tail.size(), &werr);
  int status = 0;
  PsString resp;
  if (ok)
    ok = read_resp_(c, status, resp, err);
  else
    err = werr.empty() ? "OpenAI upload failed" : ("OpenAI " + werr);
  esp_http_client_close(c);
  esp_http_client_cleanup(c);
  if (!ok)
    return false;
  if (status < 200 || status >= 300) {
    err = "OpenAI STT: " + extract_api_err_(resp, status);
    return false;
  }
  JsonDocument doc = json::parse_json(reinterpret_cast<const uint8_t *>(resp.data()), resp.size());
  transcript = doc["text"] | "";
  transcript = trim_(transcript);
  if (transcript.empty()) {
    err = "Empty transcript returned";
    return false;
  }
  return true;
}

static PsString make_summary_prompt_(const PsString &transcript) {
  PsString prompt;
  prompt.reserve(std::min(transcript.size(), MAX_SUMMARY_TRANSCRIPT) + 256);
  prompt += "Summarize this voice note transcript. Reply in EXACTLY this plain-text format:\n"
            "TITLE: <3-6 word title>\n"
            "SUMMARY: <2-5 concise sentences>\n"
            "ACTION ITEMS:\n"
            "- <item or None>\n\n"
            "Transcript:\n";
  size_t take = std::min(transcript.size(), MAX_SUMMARY_TRANSCRIPT);
  prompt.append(transcript.data(), take);
  return prompt;
}

static bool openai_summarize_(const std::string &key, const std::string &model, const PsString &transcript,
                              std::string &out_text, std::string &err) {
  PsString prompt = make_summary_prompt_(transcript);
  PsString body;
  body += "{\"model\":\"";
  body += json_escape_(model).c_str();
  body += "\",\"messages\":[{\"role\":\"user\",\"content\":\"";
  body += json_escape_ps_(prompt);
  body += "\"}],\"max_completion_tokens\":2048}";
  esp_http_client_handle_t c = open_https_("https://api.openai.com/v1/chat/completions", 60000);
  if (c == nullptr) {
    err = "HTTP init failed";
    return false;
  }
  esp_http_client_set_method(c, HTTP_METHOD_POST);
  std::string auth = "Bearer " + key;
  esp_http_client_set_header(c, "Authorization", auth.c_str());
  esp_http_client_set_header(c, "Content-Type", "application/json");
  if (esp_http_client_open(c, (int) body.size()) != ESP_OK) {
    err = "OpenAI summary connect failed";
    esp_http_client_cleanup(c);
    return false;
  }
  bool ok = write_all_(c, body.data(), body.size());
  int status = 0;
  PsString resp;
  if (ok)
    ok = read_resp_(c, status, resp, err);
  else
    err = "OpenAI summary send failed";
  esp_http_client_close(c);
  esp_http_client_cleanup(c);
  if (!ok)
    return false;
  if (status < 200 || status >= 300) {
    err = "OpenAI Summary: " + extract_api_err_(resp, status);
    return false;
  }
  JsonDocument doc = json::parse_json(reinterpret_cast<const uint8_t *>(resp.data()), resp.size());
  out_text = doc["choices"][0]["message"]["content"] | "";
  return !out_text.empty();
}

static std::string gemini_gen_cfg_(const std::string &model) {
  // Gemini Helium defaults to HIGH thinking (slow & risk of timeout on audio memos).
  // Use MINIMAL on gemini-helium* and LOW on gemini-4-* (MINIMAL is rejected on other Gemini 4 models).
  if (model.rfind("gemini-helium", 0) == 0)
    return ",\"generationConfig\":{\"thinkingConfig\":{\"thinkingLevel\":\"MINIMAL\"}}";
  if (model.rfind("gemini-4-", 0) == 0)
    return ",\"generationConfig\":{\"thinkingConfig\":{\"thinkingLevel\":\"LOW\"}}";
  return "";
}

static bool gemini_parse_text_(const PsString &resp, const std::string &model, std::string &out_text, std::string &err) {
  JsonDocument doc = json::parse_json(reinterpret_cast<const uint8_t *>(resp.data()), resp.size());
  out_text.clear();
  JsonArray parts = doc["candidates"][0]["content"]["parts"].as<JsonArray>();
  for (JsonObject part : parts) {
    if (part["thought"].as<bool>()) continue;
    const char *txt = part["text"] | "";
    if (txt && *txt) {
      if (!out_text.empty()) out_text += "\n";
      out_text += txt;
    }
  }
  out_text = trim_(out_text);
  if (out_text.empty()) {
    const char *block = doc["promptFeedback"]["blockReason"] | "";
    const char *finish = doc["candidates"][0]["finishReason"] | "";
    if (block && *block)
      err = std::string("Gemini blocked: ") + block;
    else if (finish && *finish && strcmp(finish, "STOP") != 0)
      err = std::string("Gemini empty (finishReason: ") + finish + ")";
    else
      err = "Gemini returned empty text (" + model + ")";
    ESP_LOGW(TAG, "%s", err.c_str());
    return false;
  }
  return true;
}

static bool gemini_audio_call_(const std::string &raw_key, const std::string &raw_model, const AudioChunkSource &src,
                               bool transcript_only, std::string &out_text, std::string &err) {
  std::string key = trim_(raw_key);
  std::string model = trim_(raw_model);
  if (model.rfind("models/", 0) == 0)
    model = model.substr(7);
  if (model.empty())
    model = "gemini-helium";

  std::string prompt =
      transcript_only
          ? "Transcribe this audio clip verbatim. Reply with the transcript text only, no extra labels."
          : "Listen to this voice note and reply in EXACTLY this plain-text format:\n"
            "TITLE: <3-6 word title>\n"
            "SUMMARY: <1-3 concise sentences>\n"
            "ACTION ITEMS:\n"
            "- <item or None>\n"
            "TRANSCRIPT:\n"
            "<verbatim transcript>";

  std::string gen_cfg = gemini_gen_cfg_(model);
  std::string prefix = "{\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":\"" + json_escape_(prompt) +
                       "\"},{\"inlineData\":{\"mimeType\":\"audio/wav\",\"data\":\"";
  std::string suffix = "\"}}]}]" + gen_cfg + "}";
  size_t b64_len = ((src.total_len() + 2) / 3) * 4;
  size_t total = prefix.size() + b64_len + suffix.size();
  std::string url = "https://generativelanguage.googleapis.com/v1beta/models/" + model + ":generateContent";

  int status = 0;
  PsString resp;
  bool ok = false;
  for (int attempt = 0; attempt < 2; attempt++) {
    err.clear();
    resp.clear();
    status = 0;
    esp_http_client_handle_t c = open_https_(url, 90000);
    if (c == nullptr) {
      err = "Gemini HTTP init failed";
      return false;
    }
    esp_http_client_set_method(c, HTTP_METHOD_POST);
    esp_http_client_set_header(c, "x-goog-api-key", key.c_str());
    esp_http_client_set_header(c, "Content-Type", "application/json");
    esp_err_t oe = esp_http_client_open(c, (int) total);
    if (oe != ESP_OK) {
      err = std::string("Gemini connect: ") + esp_err_to_name(oe);
      ESP_LOGE(TAG, "Gemini open failed (%s, len=%u)", esp_err_to_name(oe), (unsigned) total);
      esp_http_client_cleanup(c);
      if (attempt == 0) {
        vTaskDelay(pdMS_TO_TICKS(1200));
        continue;
      }
      return false;
    }
    std::string werr;
    ok = write_all_(c, prefix.data(), prefix.size(), &werr) &&
         src.stream_b64(c, &werr) &&
         write_all_(c, suffix.data(), suffix.size(), &werr);
    if (ok) {
      ok = read_resp_(c, status, resp, err);
    } else {
      err = werr.empty() ? "Gemini upload failed" : ("Gemini " + werr);
    }
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    if (!ok) {
      if (attempt == 0) {
        vTaskDelay(pdMS_TO_TICKS(1200));
        continue;
      }
      return false;
    }
    if ((status == 503 || status == 429) && attempt == 0) {
      ESP_LOGW(TAG, "Gemini HTTP %d, retrying once...", status);
      vTaskDelay(pdMS_TO_TICKS(1500));
      continue;
    }
    break;
  }

  if (status < 200 || status >= 300) {
    err = "Gemini: " + extract_api_err_(resp, status);
    return false;
  }
  return gemini_parse_text_(resp, model, out_text, err);
}

static bool gemini_summarize_(const std::string &raw_key, const std::string &raw_model, const PsString &transcript,
                              std::string &out_text, std::string &err) {
  std::string key = trim_(raw_key);
  std::string model = trim_(raw_model);
  if (model.rfind("models/", 0) == 0)
    model = model.substr(7);
  if (model.empty())
    model = "gemini-helium";

  PsString prompt = make_summary_prompt_(transcript);
  PsString body;
  body += "{\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":\"";
  body += json_escape_ps_(prompt);
  body += "\"}]}]";
  body += gemini_gen_cfg_(model).c_str();
  body += "}";
  std::string url = "https://generativelanguage.googleapis.com/v1beta/models/" + model + ":generateContent";

  int status = 0;
  PsString resp;
  for (int attempt = 0; attempt < 2; attempt++) {
    err.clear();
    resp.clear();
    status = 0;
    esp_http_client_handle_t c = open_https_(url, 60000);
    if (c == nullptr) {
      err = "Gemini HTTP init failed";
      return false;
    }
    esp_http_client_set_method(c, HTTP_METHOD_POST);
    esp_http_client_set_header(c, "x-goog-api-key", key.c_str());
    esp_http_client_set_header(c, "Content-Type", "application/json");
    if (esp_http_client_open(c, (int) body.size()) != ESP_OK) {
      err = "Gemini summary connect failed";
      esp_http_client_cleanup(c);
      if (attempt == 0) {
        vTaskDelay(pdMS_TO_TICKS(1200));
        continue;
      }
      return false;
    }
    bool ok = write_all_(c, body.data(), body.size());
    if (ok)
      ok = read_resp_(c, status, resp, err);
    else
      err = "Gemini summary send failed";
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    if (!ok) {
      if (attempt == 0) {
        vTaskDelay(pdMS_TO_TICKS(1200));
        continue;
      }
      return false;
    }
    if ((status == 503 || status == 429) && attempt == 0) {
      vTaskDelay(pdMS_TO_TICKS(1500));
      continue;
    }
    break;
  }
  if (status < 200 || status >= 300) {
    err = "Gemini Summary: " + extract_api_err_(resp, status);
    return false;
  }
  return gemini_parse_text_(resp, model, out_text, err);
}

static bool claude_summarize_(const std::string &key, const std::string &model, const PsString &transcript,
                              std::string &out_text, std::string &err) {
  PsString prompt = make_summary_prompt_(transcript);
  PsString body;
  body += "{\"model\":\"";
  body += json_escape_(model).c_str();
  body += "\",\"max_tokens\":2048,\"messages\":[{\"role\":\"user\",\"content\":\"";
  body += json_escape_ps_(prompt);
  body += "\"}]}";
  esp_http_client_handle_t c = open_https_("https://api.anthropic.com/v1/messages", 60000);
  if (c == nullptr) {
    err = "HTTP init failed";
    return false;
  }
  esp_http_client_set_method(c, HTTP_METHOD_POST);
  esp_http_client_set_header(c, "x-api-key", key.c_str());
  esp_http_client_set_header(c, "anthropic-version", "2023-06-01");
  esp_http_client_set_header(c, "Content-Type", "application/json");
  if (esp_http_client_open(c, (int) body.size()) != ESP_OK) {
    err = "Claude connect failed";
    esp_http_client_cleanup(c);
    return false;
  }
  bool ok = write_all_(c, body.data(), body.size());
  int status = 0;
  PsString resp;
  if (ok)
    ok = read_resp_(c, status, resp, err);
  else
    err = "Claude send failed";
  esp_http_client_close(c);
  esp_http_client_cleanup(c);
  if (!ok)
    return false;
  if (status < 200 || status >= 300) {
    err = "Claude: " + extract_api_err_(resp, status);
    return false;
  }
  JsonDocument doc = json::parse_json(reinterpret_cast<const uint8_t *>(resp.data()), resp.size());
  out_text.clear();
  JsonArray blocks = doc["content"].as<JsonArray>();
  for (JsonObject blk : blocks) {
    const char *tp = blk["type"] | "";
    if (tp && strcmp(tp, "text") == 0) {
      const char *txt = blk["text"] | "";
      if (txt && *txt) {
        if (!out_text.empty()) out_text += "\n";
        out_text += txt;
      }
    }
  }
  out_text = trim_(out_text);
  return !out_text.empty();
}

static void ai_task_(void * /*arg*/) {
  InkApp *app = inkapp_current();
  if (app == nullptr) {
    set_error_("Runtime unavailable");
    g_ai_task = nullptr;
    vTaskDelete(nullptr);
    return;
  }
  const bool from_sd = g_use_sd.load() && g_sd_has_temp.load();
  size_t wav_len = g_wav_len.load();
  if ((!from_sd && g_wav == nullptr) || wav_len <= WAV_HDR_SIZE) {
    set_error_("No audio recorded");
    g_ai_task = nullptr;
    vTaskDelete(nullptr);
    return;
  }
  size_t pcm_total = wav_len - WAV_HDR_SIZE;

  std::string prov = g_ai_provider;
  if (prov.empty())
    prov = app->pref_get("ai_provider");
  if (prov != "openai" && prov != "gemini" && prov != "claude")
    prov = "openai";

  std::string k_openai = app->pref_get("ai_openai_key");
  std::string k_gemini = app->pref_get("ai_gemini_key");
  std::string k_claude = app->pref_get("ai_claude_key");
  std::string m_ostt = app->pref_get("ai_openai_stt_model");
  if (m_ostt.empty()) m_ostt = "gpt-transcribe";
  std::string m_o = app->pref_get("ai_openai_model");
  if (m_o.empty()) m_o = "gpt-5.6-luna";
  std::string m_g = app->pref_get("ai_gemini_model");
  if (m_g.empty()) m_g = "gemini-helium";
  std::string m_c = app->pref_get("ai_claude_model");
  if (m_c.empty()) m_c = "claude-sonnet-5-6";

#ifdef USE_WIFI
  if (!wifi_enabled()) {
    set_error_("Wi-Fi is off. Enable Wi-Fi in Quick Bar or Settings -> Wireless.");
    g_ai_task = nullptr;
    vTaskDelete(nullptr);
    return;
  }
  bool restore_ps = wifi_power_save();
  if (restore_ps)
    esp_wifi_set_ps(WIFI_PS_NONE);
#endif
  inkapp_cpu_boost(true);

  std::string err, title, summary, actions, raw_out, used;
  PsString transcript;
  bool ok = false;
  uint8_t *sd_buf = nullptr;

#ifdef USE_WIFI
  if (wifi_ip().empty()) {
    uint32_t wt = millis();
    while (wifi_ip().empty() && (millis() - wt) < 6000UL) {
      vTaskDelay(pdMS_TO_TICKS(250));
    }
    if (wifi_ip().empty()) {
      inkapp_cpu_boost(false);
      if (restore_ps && wifi_power_save())
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
      set_error_("Wi-Fi not connected. Check signal in Settings -> Wireless.");
      g_ai_task = nullptr;
      vTaskDelete(nullptr);
      return;
    }
  }
#endif

  if (from_sd) {
    sd_buf = static_cast<uint8_t *>(heap_caps_malloc(SUB_CHUNK_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (sd_buf == nullptr) {
      inkapp_cpu_boost(false);
#ifdef USE_WIFI
      if (restore_ps && wifi_power_save())
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
#endif
      set_error_("Out of PSRAM for SD upload buffer");
      g_ai_task = nullptr;
      vTaskDelete(nullptr);
      return;
    }
  }

  auto make_src = [&](size_t off, size_t len) -> AudioChunkSource {
    AudioChunkSource s;
    s.from_sd = from_sd;
    s.ram_pcm = from_sd ? nullptr : (g_wav + WAV_HDR_SIZE);
    s.sd_buf = sd_buf;
    s.pcm_off = off;
    s.pcm_bytes = len;
    s.build_hdr();
    return s;
  };

  size_t n_chunks = (pcm_total + CHUNK_PCM_BYTES - 1) / CHUNK_PCM_BYTES;
  auto transcribe_all_chunks = [&](bool use_openai_stt) -> bool {
    transcript.clear();
    for (size_t ci = 0; ci < n_chunks; ci++) {
      size_t off = ci * CHUNK_PCM_BYTES;
      size_t len = std::min(CHUNK_PCM_BYTES, pcm_total - off);
      if (n_chunks > 1) {
        set_progress_("Transcribing part " + std::to_string(ci + 1) + "/" + std::to_string(n_chunks) + "...");
      } else {
        set_progress_("Uploading audio...");
      }
      AudioChunkSource src = make_src(off, len);
      std::string part_txt;
      bool cok = use_openai_stt
                     ? openai_transcribe_(k_openai, m_ostt, src, part_txt, err)
                     : gemini_audio_call_(k_gemini, m_g, src, true, part_txt, err);
      if (!cok) {
        if (n_chunks > 1)
          err = "Part " + std::to_string(ci + 1) + "/" + std::to_string(n_chunks) + ": " + err;
        return false;
      }
      if (!transcript.empty() && !part_txt.empty())
        transcript += "\n\n";
      transcript.append(part_txt.data(), part_txt.size());
    }
    return !transcript.empty();
  };

  if (prov == "openai") {
    used = "openai";
    if (k_openai.empty()) {
      err = "OpenAI API key missing. Set it in Voice AI Settings (/files).";
    } else {
      g_state.store(2);
      if (transcribe_all_chunks(true)) {
        g_state.store(3);
        set_progress_("Summarizing with OpenAI...");
        if (openai_summarize_(k_openai, m_o, transcript, raw_out, err)) {
          parse_sections_(raw_out, title, summary, actions, nullptr);
          ok = true;
        } else {
          title = "Voice Note";
          summary = "(Summary failed: " + err + ")";
          ok = true;
        }
      }
    }
  } else if (prov == "gemini") {
    used = "gemini";
    if (k_gemini.empty()) {
      err = "Gemini API key missing. Set it in Voice AI Settings (/files).";
    } else if (n_chunks == 1) {
      g_state.store(2);
      set_progress_("Uploading audio to Gemini...");
      AudioChunkSource src = make_src(0, pcm_total);
      if (gemini_audio_call_(k_gemini, m_g, src, false, raw_out, err)) {
        parse_sections_(raw_out, title, summary, actions, &transcript);
        if (transcript.empty())
          transcript.assign(raw_out.data(), raw_out.size());
        ok = true;
      }
    } else {
      g_state.store(2);
      if (transcribe_all_chunks(false)) {
        g_state.store(3);
        set_progress_("Summarizing with Gemini...");
        if (gemini_summarize_(k_gemini, m_g, transcript, raw_out, err)) {
          parse_sections_(raw_out, title, summary, actions, nullptr);
          ok = true;
        } else {
          title = "Voice Note";
          summary = "(Gemini summary failed: " + err + ")";
          ok = true;
        }
      }
    }
  } else {
    // Claude Messages API does not accept raw audio; transcribe via OpenAI or Gemini first
    if (k_claude.empty()) {
      err = "Claude API key missing. Set it in Voice AI Settings (/files).";
    } else if (k_openai.empty() && k_gemini.empty()) {
      err = "Claude needs an OpenAI or Gemini key for audio transcription (/files).";
    } else {
      g_state.store(2);
      bool use_o = !k_openai.empty();
      used = use_o ? "claude+openai" : "claude+gemini";
      if (transcribe_all_chunks(use_o)) {
        g_state.store(3);
        set_progress_("Summarizing with Claude...");
        if (claude_summarize_(k_claude, m_c, transcript, raw_out, err)) {
          parse_sections_(raw_out, title, summary, actions, nullptr);
          ok = true;
        } else {
          title = "Voice Note";
          summary = "(Claude summary failed: " + err + ")";
          ok = true;
        }
      }
    }
  }

  if (sd_buf != nullptr)
    free(sd_buf);

  inkapp_cpu_boost(false);
#ifdef USE_WIFI
  if (restore_ps && wifi_power_save())
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
#endif

  if (ok) {
    lock_res_();
    g_title = title;
    g_summary = summary;
    g_actions = actions;
    g_transcript = transcript;
    g_used_provider = used;
    g_progress.clear();
    g_err.clear();
    unlock_res_();
    g_state.store(4);
  } else {
    set_error_(err.empty() ? "AI processing failed" : err);
  }
  g_ai_task = nullptr;
  vTaskDelete(nullptr);
}
#endif

void audio_stop_if_active() {
#ifdef INK_AUDIO
  if (g_rec_task != nullptr) {
    g_rec_stop.store(true);
    for (int i = 0; i < 60 && g_rec_task != nullptr; i++)
      vTaskDelay(pdMS_TO_TICKS(25));
  }
  mic_power_(false);
  if (g_use_sd.load() && g_ring != nullptr)
    finalize_sd_recording_();
#endif
}

bool audio_busy() {
  const int s = g_state.load(std::memory_order_relaxed);
  return s >= 1 && s <= 3;
}

// ------------------------------------------------------------------ Lua API

// sys.audio_start(max_sec) -> true | nil, err
static int l_audio_start(lua_State *L) {
#ifdef INK_AUDIO
  if (g_rec_task != nullptr || g_ai_task != nullptr) {
    lua_pushnil(L);
    lua_pushstring(L, "busy");
    return 2;
  }
  // Clean up any previous temporary SD file or PSRAM buffer
  if (g_sd_has_temp.load()) {
    sd_file_remove(TEMP_WAV_PATH);
    g_sd_has_temp.store(false);
  }
  if (g_ring != nullptr) {
    free(g_ring);
    g_ring = nullptr;
  }
  g_sd_err.clear();
  g_sd_pcm_bytes.store(0);
  g_ring_head.store(0);
  g_ring_tail.store(0);

  bool has_sd = sd_ready();
  int req_sec = (int) luaL_optinteger(L, 1, has_sd ? (int) MAX_SD_SEC : (int) MAX_PSRAM_SEC);
  if (req_sec < 3) req_sec = 3;

  if (has_sd) {
    if (req_sec > (int) MAX_SD_SEC) req_sec = (int) MAX_SD_SEC;
    uint8_t hdr[WAV_HDR_SIZE];
    write_wav_header_(hdr, 0);
    std::string err;
    if (!sd_file_create(TEMP_WAV_PATH, hdr, WAV_HDR_SIZE, err)) {
      ESP_LOGW(TAG, "SD audio temp failed (%s), falling back to PSRAM", err.c_str());
      has_sd = false;
    } else {
      g_ring = static_cast<uint8_t *>(heap_caps_malloc(RING_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (g_ring == nullptr) {
        sd_file_remove(TEMP_WAV_PATH);
        has_sd = false;
      } else {
        if (g_wav != nullptr) {
          free(g_wav);
          g_wav = nullptr;
          g_wav_cap = 0;
        }
        g_use_sd.store(true);
        g_sd_has_temp.store(true);
        g_last_flush_ms = millis();
      }
    }
  }

  if (!has_sd) {
    g_use_sd.store(false);
    int max_ps = (int) MAX_PSRAM_SEC;
    size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (largest < WAV_HDR_SIZE + (size_t) max_ps * BYTES_PER_SEC + 256 * 1024)
      max_ps = 60;
    if (req_sec > max_ps) req_sec = max_ps;
    size_t need = WAV_HDR_SIZE + (size_t) req_sec * BYTES_PER_SEC;
    if (g_wav == nullptr || g_wav_cap < need) {
      if (g_wav != nullptr) {
        free(g_wav);
        g_wav = nullptr;
        g_wav_cap = 0;
      }
      g_wav = static_cast<uint8_t *>(heap_caps_malloc(need, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (g_wav == nullptr) {
        lua_pushnil(L);
        lua_pushstring(L, "Out of PSRAM for audio buffer");
        return 2;
      }
      g_wav_cap = need;
    }
  }

  lock_res_();
  g_err.clear();
  g_progress.clear();
  g_title.clear();
  g_summary.clear();
  g_actions.clear();
  g_transcript.clear();
  unlock_res_();
  g_max_ms.store((uint32_t) req_sec * 1000);
  g_rec_stop.store(false);
  g_wav_len.store(0);
  g_state.store(1);
  if (xTaskCreatePinnedToCore(rec_task_, "ink_rec", 6144, nullptr, 3, &g_rec_task, 1) != pdPASS) {
    g_rec_task = nullptr;
    g_state.store(5);
    if (g_ring != nullptr) {
      free(g_ring);
      g_ring = nullptr;
    }
    if (g_sd_has_temp.load()) {
      sd_file_remove(TEMP_WAV_PATH);
      g_sd_has_temp.store(false);
    }
    lua_pushnil(L);
    lua_pushstring(L, "Failed to start audio task");
    return 2;
  }
  lua_pushboolean(L, 1);
  return 1;
#else
  (void) L;
  lua_pushnil(L);
  lua_pushstring(L, "Audio not supported on this build");
  return 2;
#endif
}

// sys.audio_stop() -> bytes_recorded
static int l_audio_stop(lua_State *L) {
#ifdef INK_AUDIO
  if (g_rec_task != nullptr) {
    g_rec_stop.store(true);
    for (int i = 0; i < 80 && g_rec_task != nullptr; i++)
      vTaskDelay(pdMS_TO_TICKS(25));
  }
  if (g_use_sd.load() && g_ring != nullptr)
    finalize_sd_recording_();
  lua_pushinteger(L, (lua_Integer) g_wav_len.load());
  return 1;
#else
  lua_pushinteger(L, 0);
  return 1;
#endif
}

// sys.audio_save(path) -> true | nil, err
static int l_audio_save(lua_State *L) {
#ifdef INK_AUDIO
  const char *path = luaL_checkstring(L, 1);
  size_t len = g_wav_len.load();
  if (len <= WAV_HDR_SIZE) {
    lua_pushnil(L);
    lua_pushstring(L, "No recording");
    return 2;
  }
  std::string err;
  if (g_use_sd.load()) {
    if (!g_sd_has_temp.load()) {
      lua_pushnil(L);
      lua_pushstring(L, "Recording already moved");
      return 2;
    }
    if (!sd_file_rename(TEMP_WAV_PATH, path, err)) {
      lua_pushnil(L);
      lua_pushstring(L, err.c_str());
      return 2;
    }
    g_sd_has_temp.store(false);
    lua_pushboolean(L, 1);
    return 1;
  }
  if (g_wav == nullptr) {
    lua_pushnil(L);
    lua_pushstring(L, "No recording");
    return 2;
  }
  if (!sd_write_file(path, reinterpret_cast<const char *>(g_wav), len, err)) {
    lua_pushnil(L);
    lua_pushstring(L, err.c_str());
    return 2;
  }
  lua_pushboolean(L, 1);
  return 1;
#else
  (void) L;
  lua_pushnil(L);
  lua_pushstring(L, "Audio not supported");
  return 2;
#endif
}

// sys.audio_transcribe(provider) -> true | nil, err
static int l_audio_transcribe(lua_State *L) {
#ifdef INK_AUDIO
  if (g_rec_task != nullptr || g_ai_task != nullptr) {
    lua_pushnil(L);
    lua_pushstring(L, "busy");
    return 2;
  }
  const bool from_sd = g_use_sd.load() && g_sd_has_temp.load();
  if ((!from_sd && g_wav == nullptr) || g_wav_len.load() <= WAV_HDR_SIZE) {
    lua_pushnil(L);
    lua_pushstring(L, "No recording available");
    return 2;
  }
  g_ai_provider = luaL_optstring(L, 1, "");
  lock_res_();
  g_err.clear();
  g_progress.clear();
  unlock_res_();
  g_state.store(2);
  if (xTaskCreatePinnedToCore(ai_task_, "ink_ai", 16384, nullptr, 2, &g_ai_task, 0) != pdPASS) {
    g_ai_task = nullptr;
    g_state.store(5);
    lua_pushnil(L);
    lua_pushstring(L, "Failed to start AI task");
    return 2;
  }
  lua_pushboolean(L, 1);
  return 1;
#else
  (void) L;
  lua_pushnil(L);
  lua_pushstring(L, "Audio not supported");
  return 2;
#endif
}

// sys.audio_status() -> { state=, ms=, max_ms=, level=, bytes=, sd_mode=, progress=, provider=, title=, summary=, actions=, transcript=, error= }
static int l_audio_status(lua_State *L) {
  lua_createtable(L, 0, 13);
#ifdef INK_AUDIO
  lua_pushstring(L, state_name_(g_state.load()));
  lua_setfield(L, -2, "state");
  lua_pushinteger(L, (lua_Integer) g_rec_ms.load());
  lua_setfield(L, -2, "ms");
  lua_pushinteger(L, (lua_Integer) g_max_ms.load());
  lua_setfield(L, -2, "max_ms");
  lua_pushinteger(L, (lua_Integer) g_level.load());
  lua_setfield(L, -2, "level");
  lua_pushinteger(L, (lua_Integer) g_wav_len.load());
  lua_setfield(L, -2, "bytes");
  lua_pushboolean(L, g_use_sd.load() ? 1 : 0);
  lua_setfield(L, -2, "sd_mode");
  lock_res_();
  lua_pushstring(L, g_progress.c_str());
  lua_setfield(L, -2, "progress");
  lua_pushstring(L, g_used_provider.c_str());
  lua_setfield(L, -2, "provider");
  lua_pushstring(L, g_title.c_str());
  lua_setfield(L, -2, "title");
  lua_pushstring(L, g_summary.c_str());
  lua_setfield(L, -2, "summary");
  lua_pushstring(L, g_actions.c_str());
  lua_setfield(L, -2, "actions");
  lua_pushlstring(L, g_transcript.data(), g_transcript.size());
  lua_setfield(L, -2, "transcript");
  lua_pushstring(L, g_err.c_str());
  lua_setfield(L, -2, "error");
  unlock_res_();
#else
  lua_pushstring(L, "idle");
  lua_setfield(L, -2, "state");
  lua_pushinteger(L, 0);
  lua_setfield(L, -2, "ms");
  lua_pushinteger(L, (lua_Integer) (MAX_SD_SEC * 1000));
  lua_setfield(L, -2, "max_ms");
  lua_pushinteger(L, 0);
  lua_setfield(L, -2, "level");
  lua_pushinteger(L, 0);
  lua_setfield(L, -2, "bytes");
  lua_pushboolean(L, 0);
  lua_setfield(L, -2, "sd_mode");
  lua_pushstring(L, "");
  lua_setfield(L, -2, "progress");
  lua_pushstring(L, "");
  lua_setfield(L, -2, "error");
#endif
  return 1;
}

// sys.audio_clear() -> frees PSRAM buffer & removes temporary SD recording
static int l_audio_clear(lua_State *L) {
#ifdef INK_AUDIO
  audio_stop_if_active();
  if (g_ai_task == nullptr) {
    if (g_wav != nullptr) {
      free(g_wav);
      g_wav = nullptr;
      g_wav_cap = 0;
    }
    if (g_ring != nullptr) {
      free(g_ring);
      g_ring = nullptr;
    }
    if (g_sd_has_temp.load()) {
      sd_file_remove(TEMP_WAV_PATH);
      g_sd_has_temp.store(false);
    }
    g_use_sd.store(false);
    g_sd_pcm_bytes.store(0);
    g_sd_err.clear();
    g_wav_len.store(0);
    g_rec_ms.store(0);
    g_level.store(0);
    g_state.store(0);
    lock_res_();
    g_err.clear();
    g_progress.clear();
    g_title.clear();
    g_summary.clear();
    g_actions.clear();
    g_transcript.clear();
    unlock_res_();
  }
#endif
  lua_pushboolean(L, 1);
  return 1;
}

void audio_register(lua_State *L) {
  static const luaL_Reg F[] = {
      {"audio_start", l_audio_start},
      {"audio_stop", l_audio_stop},
      {"audio_save", l_audio_save},
      {"audio_transcribe", l_audio_transcribe},
      {"audio_status", l_audio_status},
      {"audio_clear", l_audio_clear},
      {nullptr, nullptr},
  };
  luaL_setfuncs(L, F, 0);
}

}  // namespace inkapp
}  // namespace esphome
