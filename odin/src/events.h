#pragma once

#include <dmsdk/sdk.h>

void ResetRoomEvents(lua_State* L);
int DecodeRoomEvent(lua_State* L);
bool IsUnsignedArray(lua_State* L, int index, uint32_t max_value);
