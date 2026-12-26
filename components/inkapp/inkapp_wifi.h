#pragma once
#include <string>
struct lua_State;
namespace esphome {
namespace inkapp {
void wifi_boot();
void wifi_register(lua_State *L);
bool wifi_enabled();
bool wifi_setup_in_use();  // a phone is connected to the "Parchment-Setup" access point
std::string wifi_ip();
int wifi_rssi();                     // RSSI in dBm (0 if disconnected)
bool wifi_power_save();              // false = max performance (WIFI_PS_NONE), true = power save
void wifi_set_power_save(bool on);   // sets esp_wifi power-save mode immediately
void wifi_set_enabled(bool on);      // Wi-Fi off/on (quick bar); preserves saved networks
}  // namespace inkapp
}  // namespace esphome
