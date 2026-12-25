// Voice note recorder (PDM microphone) + AI transcription & summary for Parchment OS.
// Hardware: Seeed Studio reTerminal Sticky (ESP32-S3)
//   Mic power enable: GPIO38 (active HIGH)
//   PDM CLK:          GPIO19
//   PDM DATA:         GPIO20
// Note: GPIO19/GPIO20 share pads with USB-Serial-JTAG on ESP32-S3, so the pins are reset
// cleanly before capture and GPIO38 is always turned LOW on stop/error/exit.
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
static const uint32_t MAX_ALLOWED_SEC = 60;
static const size_t WAV_HDR_SIZE = 44;

// State: "idle" | "recording" | "uploading" | "summarizing" | "done" | "error"
static std::atomic<int> g_state{0};   // 0 idle, 1 rec, 2 uploading, 3 summarizing, 4 done, 5 error
static std::atomic<bool> g_rec_stop{false};
static std::atomic<uint32_t> g_rec_ms{0};
static std::atomic<uint32_t> g_max_ms{30000};
static std::atomic<int> g_level{0};   // 0..100 RMS meter
static std::atomic<size_t> g_wav_len{0};

static uint8_t *g_wav = nullptr;
static size_t g_wav_cap = 0;

static std::string g_err;
static std::string g_title;
static std::string g_summary;
static std::string g_actions;
static std::string g_transcript;
static std::string g_used_provider;
static std::string g_ai_provider;

#ifdef INK_AUDIO
static TaskHandle_t g_rec_task = nullptr;
static TaskHandle_t g_ai_task = nullptr;
static SemaphoreHandle_t g_res_mtx = nullptr;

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
  unlock_res_();
  g_state.store(5);
  ESP_LOGE(TAG, "%s", msg.c_str());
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
  uint32_t byte_rate = SAMPLE_RATE * 2;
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

  uint8_t chunk[1024];
  size_t pcm_written = 0;
  size_t pcm_cap = g_wav_cap > WAV_HDR_SIZE ? (g_wav_cap - WAV_HDR_SIZE) : 0;
  // Discard first ~80ms (power-on DC settle)
  int discard = 3;
  uint32_t t0 = millis();
  uint32_t max_ms = g_max_ms.load();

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
    memcpy(g_wav + WAV_HDR_SIZE + pcm_written, chunk, take);
    pcm_written += take;

    // Quick RMS level (0..100) for UI bar using integer sum-of-squares (ESP32-S3 FPU is single-precision only)
    const int16_t *s = reinterpret_cast<const int16_t *>(chunk);
    size_t ns = take / 2;
    if (ns > 0) {
      uint64_t acc = 0;
      for (size_t i = 0; i < ns; i++) {
        int32_t v = s[i];
        acc += (uint64_t) (v * v);
      }
      float rms = sqrtf((float) acc / (float) ns) * (380.0f / 32768.0f);
      int lv = (int) std::min(100.0f, rms);
      g_level.store(lv);
    }
    g_rec_ms.store((uint32_t) ((uint64_t) pcm_written * 1000 / (SAMPLE_RATE * 2)));
  }

  i2s_channel_disable(rx);
  i2s_del_channel(rx);
  mic_power_(false);

  if (pcm_written >= 3200) {
    write_wav_header_(g_wav, (uint32_t) pcm_written);
    g_wav_len.store(WAV_HDR_SIZE + pcm_written);
    g_rec_ms.store((uint32_t) ((uint64_t) pcm_written * 1000 / (SAMPLE_RATE * 2)));
    ESP_LOGI(TAG, "Recorded %u bytes (%u ms)", (unsigned) (WAV_HDR_SIZE + pcm_written), (unsigned) g_rec_ms.load());
  } else {
    g_wav_len.store(0);
    ESP_LOGW(TAG, "Recording too short (%u bytes)", (unsigned) pcm_written);
  }
  g_level.store(0);
  if (g_state.load() == 1)
    g_state.store(0);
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

static bool write_base64_stream_(esp_http_client_handle_t c, const uint8_t *data, size_t len, std::string *err_out = nullptr) {
  static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const size_t cap = 4096;
  char *out = static_cast<char *>(heap_caps_malloc(cap, MALLOC_CAP_8BIT));
  char stack_fallback[1024];
  char *buf = out ? out : stack_fallback;
  const size_t bcap = out ? cap : sizeof(stack_fallback);
  size_t oi = 0;
  bool ok = true;
  for (size_t i = 0; i < len; i += 3) {
    uint32_t v = ((uint32_t) data[i]) << 16;
    if (i + 1 < len) v |= ((uint32_t) data[i + 1]) << 8;
    if (i + 2 < len) v |= ((uint32_t) data[i + 2]);
    buf[oi++] = B64[(v >> 18) & 0x3F];
    buf[oi++] = B64[(v >> 12) & 0x3F];
    buf[oi++] = (i + 1 < len) ? B64[(v >> 6) & 0x3F] : '=';
    buf[oi++] = (i + 2 < len) ? B64[v & 0x3F] : '=';
    if (oi >= bcap - 4) {
      if (!write_all_(c, buf, oi, err_out)) {
        ok = false;
        break;
      }
      oi = 0;
    }
  }
  if (ok && oi > 0)
    ok = write_all_(c, buf, oi, err_out);
  if (out)
    free(out);
  return ok;
}

static std::string trim_(std::string s) {
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
    s.pop_back();
  size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n'))
    i++;
  return i ? s.substr(i) : s;
}

static void parse_sections_(const std::string &raw, std::string &title, std::string &summary, std::string &actions,
                            std::string *transcript_out) {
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
  if (transcript_out && p_tr != std::string::npos)
    *transcript_out = trim_(raw.substr(p_tr + 11, end_after(p_tr + 11) - (p_tr + 11)));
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

static bool openai_transcribe_(const std::string &key, const std::string &stt_model, const uint8_t *wav, size_t wav_len,
                               std::string &transcript, std::string &err) {
  const std::string boundary = "----ParchmentBoundary9f3a";
  std::string head = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n" + stt_model +
                     "\r\n--" + boundary +
                     "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"voice.wav\"\r\n"
                     "Content-Type: audio/wav\r\n\r\n";
  std::string tail = "\r\n--" + boundary + "--\r\n";
  size_t total = head.size() + wav_len + tail.size();

  esp_http_client_handle_t c = open_https_("https://api.openai.com/v1/audio/transcriptions", 60000);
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
  bool ok = write_all_(c, head.data(), head.size()) &&
            write_all_(c, reinterpret_cast<const char *>(wav), wav_len) &&
            write_all_(c, tail.data(), tail.size());
  int status = 0;
  PsString resp;
  if (ok)
    ok = read_resp_(c, status, resp, err);
  else
    err = "OpenAI upload failed";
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

static bool openai_summarize_(const std::string &key, const std::string &model, const std::string &transcript,
                              std::string &out_text, std::string &err) {
  std::string prompt =
      "Summarize this voice note transcript. Reply in EXACTLY this plain-text format:\n"
      "TITLE: <3-6 word title>\n"
      "SUMMARY: <1-3 concise sentences>\n"
      "ACTION ITEMS:\n"
      "- <item or None>\n\n"
      "Transcript:\n" +
      transcript;
  std::string body = "{\"model\":\"" + json_escape_(model) +
                     "\",\"messages\":[{\"role\":\"user\",\"content\":\"" + json_escape_(prompt) +
                     "\"}],\"max_completion_tokens\":1024}";
  esp_http_client_handle_t c = open_https_("https://api.openai.com/v1/chat/completions", 45000);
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

static bool gemini_audio_call_(const std::string &raw_key, const std::string &raw_model, const uint8_t *wav, size_t wav_len,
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

  // Gemini Helium defaults to HIGH thinking (slow & risk of timeout on audio memos).
  // Use MINIMAL on gemini-helium* and LOW on gemini-4-* (MINIMAL is rejected on other Gemini 4 models).
  std::string gen_cfg;
  if (model.rfind("gemini-helium", 0) == 0)
    gen_cfg = ",\"generationConfig\":{\"thinkingConfig\":{\"thinkingLevel\":\"MINIMAL\"}}";
  else if (model.rfind("gemini-4-", 0) == 0)
    gen_cfg = ",\"generationConfig\":{\"thinkingConfig\":{\"thinkingLevel\":\"LOW\"}}";

  std::string prefix = "{\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":\"" + json_escape_(prompt) +
                       "\"},{\"inlineData\":{\"mimeType\":\"audio/wav\",\"data\":\"";
  std::string suffix = "\"}}]}]" + gen_cfg + "}";
  size_t b64_len = ((wav_len + 2) / 3) * 4;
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
         write_base64_stream_(c, wav, wav_len, &werr) &&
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
    // Retry once on transient overload / rate-limit errors (common on Gemini free tier)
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

static bool claude_summarize_(const std::string &key, const std::string &model, const std::string &transcript,
                              std::string &out_text, std::string &err) {
  std::string prompt =
      "Summarize this voice note transcript. Reply in EXACTLY this plain-text format:\n"
      "TITLE: <3-6 word title>\n"
      "SUMMARY: <1-3 concise sentences>\n"
      "ACTION ITEMS:\n"
      "- <item or None>\n\n"
      "Transcript:\n" +
      transcript;
  std::string body = "{\"model\":\"" + json_escape_(model) +
                     "\",\"max_tokens\":1536,\"messages\":[{\"role\":\"user\",\"content\":\"" + json_escape_(prompt) +
                     "\"}]}";
  esp_http_client_handle_t c = open_https_("https://api.anthropic.com/v1/messages", 45000);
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
  size_t wav_len = g_wav_len.load();
  if (g_wav == nullptr || wav_len <= WAV_HDR_SIZE) {
    set_error_("No audio recorded");
    g_ai_task = nullptr;
    vTaskDelete(nullptr);
    return;
  }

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

  std::string err, title, summary, actions, transcript, raw_out, used;
  bool ok = false;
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
  if (prov == "openai") {
    used = "openai";
    if (k_openai.empty()) {
      err = "OpenAI API key missing. Set it in Voice AI Settings (/files).";
    } else {
      g_state.store(2);
      if (openai_transcribe_(k_openai, m_ostt, g_wav, wav_len, transcript, err)) {
        g_state.store(3);
        if (openai_summarize_(k_openai, m_o, transcript, raw_out, err)) {
          parse_sections_(raw_out, title, summary, actions, nullptr);
          ok = true;
        } else {
          // Preserve transcript even if summary call fails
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
    } else {
      g_state.store(2);
      if (gemini_audio_call_(k_gemini, m_g, g_wav, wav_len, false, raw_out, err)) {
        parse_sections_(raw_out, title, summary, actions, &transcript);
        if (transcript.empty())
          transcript = raw_out;
        ok = true;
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
      bool stt_ok = false;
      if (!k_openai.empty()) {
        used = "claude+openai";
        stt_ok = openai_transcribe_(k_openai, m_ostt, g_wav, wav_len, transcript, err);
      } else {
        used = "claude+gemini";
        stt_ok = gemini_audio_call_(k_gemini, m_g, g_wav, wav_len, true, transcript, err);
      }
      if (stt_ok) {
        g_state.store(3);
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
    for (int i = 0; i < 40 && g_rec_task != nullptr; i++)
      vTaskDelay(pdMS_TO_TICKS(25));
  }
  mic_power_(false);
#endif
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
  int max_sec = (int) luaL_optinteger(L, 1, 30);
  if (max_sec < 3) max_sec = 3;
  if (max_sec > (int) MAX_ALLOWED_SEC) max_sec = (int) MAX_ALLOWED_SEC;
  size_t need = WAV_HDR_SIZE + (size_t) max_sec * SAMPLE_RATE * 2;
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
  lock_res_();
  g_err.clear();
  g_title.clear();
  g_summary.clear();
  g_actions.clear();
  g_transcript.clear();
  unlock_res_();
  g_max_ms.store((uint32_t) max_sec * 1000);
  g_rec_stop.store(false);
  g_wav_len.store(0);
  g_state.store(1);
  if (xTaskCreatePinnedToCore(rec_task_, "ink_rec", 6144, nullptr, 3, &g_rec_task, 1) != pdPASS) {
    g_rec_task = nullptr;
    g_state.store(5);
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
    for (int i = 0; i < 60 && g_rec_task != nullptr; i++)
      vTaskDelay(pdMS_TO_TICKS(25));
  }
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
  if (g_wav == nullptr || len <= WAV_HDR_SIZE) {
    lua_pushnil(L);
    lua_pushstring(L, "No recording");
    return 2;
  }
  std::string err;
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
  if (g_wav == nullptr || g_wav_len.load() <= WAV_HDR_SIZE) {
    lua_pushnil(L);
    lua_pushstring(L, "No recording available");
    return 2;
  }
  g_ai_provider = luaL_optstring(L, 1, "");
  lock_res_();
  g_err.clear();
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

// sys.audio_status() -> { state=, ms=, max_ms=, level=, bytes=, provider=, title=, summary=, actions=, transcript=, error= }
static int l_audio_status(lua_State *L) {
  lua_createtable(L, 0, 11);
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
  lock_res_();
  lua_pushstring(L, g_used_provider.c_str());
  lua_setfield(L, -2, "provider");
  lua_pushstring(L, g_title.c_str());
  lua_setfield(L, -2, "title");
  lua_pushstring(L, g_summary.c_str());
  lua_setfield(L, -2, "summary");
  lua_pushstring(L, g_actions.c_str());
  lua_setfield(L, -2, "actions");
  lua_pushstring(L, g_transcript.c_str());
  lua_setfield(L, -2, "transcript");
  lua_pushstring(L, g_err.c_str());
  lua_setfield(L, -2, "error");
  unlock_res_();
#else
  lua_pushstring(L, "idle");
  lua_setfield(L, -2, "state");
  lua_pushinteger(L, 0);
  lua_setfield(L, -2, "ms");
  lua_pushinteger(L, 30000);
  lua_setfield(L, -2, "max_ms");
  lua_pushinteger(L, 0);
  lua_setfield(L, -2, "level");
  lua_pushinteger(L, 0);
  lua_setfield(L, -2, "bytes");
  lua_pushstring(L, "");
  lua_setfield(L, -2, "error");
#endif
  return 1;
}

// sys.audio_clear() -> frees PSRAM recording buffer
static int l_audio_clear(lua_State *L) {
#ifdef INK_AUDIO
  audio_stop_if_active();
  if (g_ai_task == nullptr) {
    if (g_wav != nullptr) {
      free(g_wav);
      g_wav = nullptr;
      g_wav_cap = 0;
    }
    g_wav_len.store(0);
    g_rec_ms.store(0);
    g_level.store(0);
    g_state.store(0);
    lock_res_();
    g_err.clear();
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
