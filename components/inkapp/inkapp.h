#pragma once
// InkApp runtime for the reTerminal Sticky: Xteink-style Lua apps.
// Apps are either built-in, on the SD card, or loaded from Home Assistant (/local/sticky/apps/).

#include "esphome/core/component.h"
#include "esphome/components/display/display.h"
#include "esphome/components/font/font.h"
#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "inkapp_lua.h"
#include "inkapp_i18n.h"
#include "inkapp_sleep.h"

#ifdef USE_ESP32
#include <esp_heap_caps.h>
#endif

namespace esphome {
namespace inkapp {

// Allocate in PSRAM (8 MB) instead of scarce internal RAM: for app files and network responses
template<class T> struct PsAlloc {
  using value_type = T;
  PsAlloc() = default;
  template<class U> PsAlloc(const PsAlloc<U> &) {}
  T *allocate(size_t n) {
#ifdef USE_ESP32
    void *p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p == nullptr)
      p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_8BIT);
#else
    void *p = malloc(n * sizeof(T));
#endif
    return static_cast<T *>(p);
  }
  void deallocate(T *p, size_t) { free(p); }
};
template<class T, class U> bool operator==(const PsAlloc<T> &, const PsAlloc<U> &) { return true; }
template<class T, class U> bool operator!=(const PsAlloc<T> &, const PsAlloc<U> &) { return false; }
using PsString = std::basic_string<char, std::char_traits<char>, PsAlloc<char>>;

// Offscreen layer (ctx.layers): 1 bit per pixel in PSRAM, draws like a display
class Canvas : public display::Display {
 public:
  Canvas(int w, int h);
  virtual ~Canvas();
  bool ok() const { return this->buf_ != nullptr; }
  void update() override {}
  void fill(Color c) override;
  void draw_pixel_at(int x, int y, Color c) override;
  void hspan(int x, int y, int w, bool on);   // fast, without clipping
  static bool is_canvas(display::Display *d);
  display::DisplayType get_display_type() override { return display::DISPLAY_TYPE_BINARY; }
  int get_width_internal() override { return this->w_; }
  int get_height_internal() override { return this->h_; }
  inline bool black(int x, int y) const {
    return (this->buf_[(y * this->w_ + x) >> 3] >> ((y * this->w_ + x) & 7)) & 1;
  }
  int w_, h_;
  uint8_t *buf_{nullptr};
};

// HTTP(S) request (blocking, call only from background tasks)
bool http_request(const std::string &url, const std::string &method, const std::string &body,
                  const std::string &headers, int timeout, int &status, PsString &resp, std::string &err);

// Fast fill: fill rectangles row-by-row instead of pixel-by-pixel (e-paper buffer or canvas)
void fast_fill(display::Display &it, int x, int y, int w, int h, Color c);
void fast_rrect(display::Display &it, int x, int y, int w, int h, int r, Color c);

struct FontEntry {
  font::Font *font;
  int px;
  bool bold;
  std::string family;  // "" = default (Inter), otherwise e.g. "lexend"
};

struct AppInfo {
  std::string id, name, version, desc, entry{"index.lua"};
  std::vector<std::string> files;
  const char *builtin_src{nullptr};  // built-in source code (index.lua)
  std::vector<std::pair<std::string, const char *>> builtin_files;  // additional built-in files
  bool remote{false};                // (also) hosted in Home Assistant
  int orientation{0};                // 0 any, 1 portrait, 2 landscape
  std::string sd_dir;                // located on the SD card (e.g. "/apps/foo")
};

// Bookshelf for the menu: recently read books (title and progress in NVS, cover in PSRAM)
struct ShelfItem {
  std::string path, title;
  int pct{0};
  Canvas *cover{nullptr};
};

struct Job {
  int kind{0};  // 1 list, 2 app files, 3 network request
  std::string url, method, body, headers;
  int timeout{8000};
  std::vector<std::string> files;
  // Result
  int status{0};
  PsString resp;
  std::string err;
  std::map<std::string, PsString> out;
};

class InkApp : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::LATE; }

  // Configuration
  void set_display(display::Display *d) { this->display_ = d; }
  display::Display *screen_display() const { return this->it_ != nullptr ? this->it_ : this->display_; }
  void add_font(font::Font *f, int px, bool bold, const char *family = "") { this->fonts_.push_back({f, px, bold, family}); }
  void set_base_url(const std::string &u) { this->base_url_ = u; }
  void set_prelude(const char *p) { this->prelude_ = p; }
  void set_memory_limit(size_t b) { this->mem_limit_ = b; }
  void add_builtin(const char *id, const char *name, const char *version, const char *desc, const char *src);
  void add_builtin_file(const char *id, const char *path, const char *src);
  void set_redraw_callback(std::function<bool(bool)> cb) { this->redraw_cb_ = std::move(cb); }
  void set_quit_callback(std::function<void()> cb) { this->quit_cb_ = std::move(cb); }
  void set_battery_callback(std::function<float()> cb) { this->battery_cb_ = std::move(cb); }
  void set_time_callback(std::function<void()> cb) { this->time_cb_ = std::move(cb); }
  void notify_time_set() { if (this->time_cb_) this->time_cb_(); }
  void set_catalogue_callback(std::function<void()> cb) { this->catalogue_cb_ = std::move(cb); }
  // App requests an orientation: 0 any, 1 portrait, 2 landscape
  void set_orientation_callback(std::function<void(int)> cb) { this->orient_cb_ = std::move(cb); }
  void set_builtin_orientation(const char *id, int o);
  void want_orientation(int o) {
    if (o != this->orient_now_ && this->orient_cb_) this->orient_cb_(o);
    this->orient_now_ = o;
  }

  // App catalogue
  void refresh_catalogue();
  bool catalogue_busy() const { return this->catalogue_loading_; }
  const std::vector<AppInfo> &apps() const { return this->apps_; }
  const std::string &catalogue_status() const { return this->catalogue_status_; }

  // Running app
  bool start(const std::string &id);
  void stop();                       // on_leave, save state, exit
  bool active() const { return this->L_ != nullptr || this->loading_ || !this->error_.empty(); }
  bool running() const { return this->L_ != nullptr; }
  // Motion sensor for apps: the app enables it; the YAML supplies readings and the "shake" event
  bool motion_wanted_{false};
  float motion_[3]{0.0f, 0.0f, 0.0f};   // gravity in g, screen axes (x right, y down, z out of screen)
  const std::string &current_name() const { return this->cur_name_; }
  const std::string &current_id() const { return this->app_id_; }
  // Launch another app from inside an app (id or SD folder "/apps/x"); returns afterward
  void launch(const std::string &target) { this->launch_pending_ = target; }
  // SD card: short status string for the menu
  std::string sd_status();
  // Bookshelf
  const std::vector<ShelfItem> &shelf() const { return this->shelf_; }
  void draw_cover(display::Display &it, int idx, int x, int y, int w, int h, bool invert = false);
  // Launch argument for the next app (e.g. "shelf" or "open:/books/x.epub"), consumed once by the app
  void set_launch_arg(const std::string &a) { this->launch_arg_ = a; }
  std::string take_launch_arg() {
    std::string a = std::move(this->launch_arg_);
    this->launch_arg_.clear();
    return a;
  }
  void shelf_put(const std::string &path, const std::string &title, int pct, Canvas *cover);
  void shelf_remove(const std::string &path);
  void draw(display::Display &it);   // full screen
  void pointer(const char *phase, int x, int y, const char *gesture);
  // Device-wide preferences (NVS)
  std::string pref_get(const std::string &k);
  bool pref_set(const std::string &k, const std::string &v);
  // Remote Home Assistant (inkapp_ha.cpp)
  void ha_link(const std::string &entity, const std::string &attr, std::function<void(const std::string &)> set);
  bool ha_remote() const;
  bool ha_configure(const std::string &url, const std::string &token);
  std::string ha_state() const;
  void ha_call(const std::string &service, const std::vector<std::pair<std::string, std::string>> &data);
  // Local Wi-Fi IP address ("192.168.…", empty when disconnected) and last web file-browser action
  std::string local_ip() const;
  const std::string &web_last() const;
  // Wi-Fi on/off and RF mode (quick bar / Settings / diagnostics)
  bool wifi_on() const;
  void wifi_toggle();
  void wifi_set_enabled(bool on);
  int wifi_rssi() const;
  bool wifi_power_save() const;
  void wifi_set_power_save(bool on);
  bool audio_busy() const;
  // Work that deep sleep must not interrupt: audio, network or SD jobs, web file manager or setup access point in use
  bool busy() const;
  bool is_builtin(const std::string &id) const;
  // BLE OTA GATT server (Settings -> Wireless)
  bool ble_ota_start();
  void ble_ota_stop();
  bool ble_ota_active() const;
  int ble_ota_state() const;
  int ble_ota_pct() const;
  std::string ble_ota_status() const;
  void ble_ota_gap_event(int event, void *param);
  // Finger stroke for handwriting: start on down, append on move; "up" event receives it as points
  void stroke_begin(int x, int y) {
    this->stroke_.clear();
    this->stroke_add(x, y);
  }
  void stroke_add(int x, int y) {
    if (this->stroke_.size() >= 2 * 600)
      return;
    if (!this->stroke_.empty()) {
      int dx = x - this->stroke_[this->stroke_.size() - 2], dy = y - this->stroke_.back();
      if (dx * dx + dy * dy < 9)
        return;  // under 3 pixels: nothing new
    }
    this->stroke_.push_back((int16_t) x);
    this->stroke_.push_back((int16_t) y);
  }
  void key(const char *key, const char *phase);
  void back();                       // Back: ask app, otherwise exit

  // For Lua primitives
  display::Display *it_{nullptr};
  display::Display *target_{nullptr};       // currently active canvas (nullptr = screen)
  std::map<int, Canvas *> layers_;
  int next_layer_{1};
  size_t layer_bytes_{0};
  std::vector<FontEntry> fonts_;
  size_t mem_{0};
  size_t mem_limit_{2 * 1024 * 1024};
  uint32_t deadline_{0};
  uint32_t call_start_{0};
  std::string app_id_;
  std::map<std::string, PsString> files_;
  std::vector<int16_t> stroke_;
  std::string sd_dir_;  // app from the SD card: load files on demand
  std::function<float()> battery_cb_;
  std::function<void()> time_cb_;
  bool submit_net(const std::string &url, const std::string &method, const std::string &body,
                  const std::string &headers, int timeout);
  bool store_get(const std::string &key, std::string &out);
  bool store_set(const std::string &key, const std::string &val);
  bool store_del(const std::string &key);
  void extend(int ms);

  // Background worker (network)
  std::atomic<int> job_state_{0};  // 0 idle, 1 pending, 2 running, 3 done
  Job job_;
  void run_job_();
  void *task_ptr() const { return this->task_; }

 protected:
  bool dispatch_(const char *what, int nargs, uint32_t budget, bool *handled);
  void begin_();
  void fail_(const std::string &msg);
  void close_();
  void request_redraw_(bool full) {
    this->want_redraw_ = true;
    this->want_full_ |= full;
  }
  void job_done_();
  void finish_();
  font::Font *font_near_(int px, bool bold);
  void draw_message_(display::Display &it, const std::string &title, const std::string &text);

  display::Display *display_{nullptr};
  const char *prelude_{nullptr};
  std::string base_url_;
  std::vector<AppInfo> builtins_;
  std::vector<AppInfo> apps_;
  std::string catalogue_status_;
  bool catalogue_loading_{false};

  lua_State *L_{nullptr};
  bool loading_{false};
  std::string error_;
  std::string cur_name_, cur_version_, cur_entry_;
  std::string pending_id_;
  std::vector<std::string> pending_files_;
  bool pending_sent_{false};
  bool quit_pending_{false};
  bool catalogue_wanted_{false};
  std::function<void()> catalogue_cb_;
  std::function<void(int)> orient_cb_;
  int orient_now_{0};
  int cur_orientation_{0};
  int64_t next_deadline_{-1};
  bool want_redraw_{false};
  bool want_full_{false};
  std::function<bool(bool)> redraw_cb_;
  std::function<void()> quit_cb_;
  void *task_{nullptr};
  std::string launch_pending_;
  std::string launch_arg_;
  std::vector<ShelfItem> shelf_;
  void shelf_save_();
  void shelf_load_();
  void shelf_covers_load_();
  std::string return_to_;
  void add_sd_apps_(std::vector<AppInfo> &list);
};

InkApp *inkapp_current();
void inkapp_cpu_boost(bool on);

}  // namespace inkapp
}  // namespace esphome
