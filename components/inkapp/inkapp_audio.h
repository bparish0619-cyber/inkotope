#pragma once
#include <string>

struct lua_State;

namespace esphome {
namespace inkapp {

void audio_register(lua_State *L);
void audio_stop_if_active();
void audio_loop_step();
bool audio_busy();

}  // namespace inkapp
}  // namespace esphome
