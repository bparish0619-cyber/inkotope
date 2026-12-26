#pragma once
namespace esphome {
namespace inkapp {
void web_register();  // Register the /files web file manager on the ESPHome web server
bool web_active();    // File manager used within the last minute
}  // namespace inkapp
}  // namespace esphome
