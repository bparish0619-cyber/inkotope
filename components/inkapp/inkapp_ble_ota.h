#pragma once
#include <cstdint>
#include <string>

namespace esphome {
namespace inkapp {

// BLE OTA GATT server states
// 0 = idle/off, 1 = advertising, 2 = connected, 3 = receiving, 4 = verifying, 5 = success/rebooting, 6 = error
bool ble_ota_start();
void ble_ota_stop();
void ble_ota_loop();
bool ble_ota_active();
int ble_ota_state();
int ble_ota_pct();
std::string ble_ota_status_text();

// Forward GAP advertising events from the shared Bluedroid GAP callback
void ble_ota_gap_event(int event, void *param);

}  // namespace inkapp
}  // namespace esphome
