#pragma once
// SD card for the InkApp runtime: FAT over SPI (shared bus with the display),
// file access and ZIP/EPUB reading (built-in inflate) for Lua apps.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "inkapp.h"

namespace esphome {
namespace inkapp {

struct SdEntry {
  std::string name;
  bool dir;
  uint32_t size;
  uint32_t mtime{0};  // Unix timestamp of last modification (0 = unknown)
};

// Mount card (on demand, with backoff after failure). true = ready.
bool sd_ready(bool force = false);
// Short status text for menu and apps: "ready · 12.1 GB free", "no card", ...
const std::string &sd_status_text();
// Relative card path ("/apps/x/index.lua") -> real VFS path; false if invalid path
bool sd_path(const std::string &rel, std::string &abs);
bool sd_list(const std::string &rel, std::vector<SdEntry> &out, std::string &err);
// Reads at most max bytes starting at off (appended to out)
bool sd_read(const std::string &rel, PsString &out, size_t off, size_t max, std::string &err);
bool sd_exists(const std::string &rel, bool *is_dir = nullptr);
// Register Lua primitives (fs_*, zip_*, sd_status, img_load) in the table on top of the stack
void sd_register(lua_State *L);
int l_img_load(lua_State *L);
int l_img_zip(lua_State *L);
void sd_release();
Canvas *sd_load_cover(const std::string &rel);
bool sd_write_file(const std::string &rel, const char *data, size_t n, std::string &err);
bool sd_panel_busy();
bool sd_file_create(const std::string &rel, const uint8_t *data, size_t n, std::string &err);
bool sd_file_append(const std::string &rel, const uint8_t *data, size_t n, std::string &err);
bool sd_file_patch(const std::string &rel, size_t off, const uint8_t *data, size_t n, std::string &err);
bool sd_file_read_into(const std::string &rel, size_t off, uint8_t *dst, size_t n, size_t &got, std::string &err);
bool sd_file_rename(const std::string &from_rel, const std::string &to_rel, std::string &err);
bool sd_file_remove(const std::string &rel);
bool sd_zip_read(const std::string &rel, uint32_t off, uint16_t method, uint32_t csize, uint32_t size, uint32_t crc,
                 PsString &out, std::string &err);
InkApp *inkapp_current();

// Jobs from the file web UI (http://<device>/files): submitted by the web server task,
// executed in the main loop (the card shares the SPI bus with the display).
struct SdJob {
  int kind{0};  // 1 list, 2 write file, 3 delete, 4 create folder, 5 rename/move,
                // 6 copy, 7 read chunk (download)
  std::string path, to;
  size_t off{0}, total{0};
  PsString data;
  bool ok{false};
  std::string msg;  // status message or JSON
  volatile bool done{false};
  size_t pos{0};
  void *fp{nullptr};
};
bool sd_job_submit(SdJob *j);  // false = another job is already running
bool sd_job_active();
void sd_job_step();            // called from InkApp::loop
const std::string &sd_web_last();  // last action ("x.epub uploaded")

}  // namespace inkapp
}  // namespace esphome
