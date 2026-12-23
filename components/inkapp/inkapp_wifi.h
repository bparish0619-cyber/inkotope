#pragma once
#include <string>
struct lua_State;
namespace esphome {
namespace inkapp {
void wifi_boot();
void wifi_register(lua_State *L);
bool wifi_enabled();
std::string wifi_ip();
void wifi_set_enabled(bool on);  // Wi-Fi off/on (quick bar); preserves saved networks
}  // namespace inkapp
}  // namespace esphome
