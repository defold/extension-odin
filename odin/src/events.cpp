#include "events.h"

#include <limits.h>
#include <math.h>

static int g_InitialPeers = LUA_NOREF;
static bool g_Joined;

// Release the initial peer roster from the Lua registry and reset the join state.
void ResetRoomEvents(lua_State* L)
{
    luaL_unref(L, LUA_REGISTRYINDEX, g_InitialPeers);
    g_InitialPeers = LUA_NOREF;
    g_Joined = false;
}

// Push the roster indexed by peer ID, creating it in the Lua registry on first use.
static void PushInitialPeers(lua_State* L)
{
    if (g_InitialPeers == LUA_NOREF)
    {
        lua_newtable(L);
        lua_pushvalue(L, -1);
        g_InitialPeers = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    else
    {
        lua_rawgeti(L, LUA_REGISTRYINDEX, g_InitialPeers);
    }
}

// Return true for a Lua number with an integer value in the inclusive range [0, maximum].
static bool IsUnsigned(lua_State* L, int index, double maximum)
{
    double value = lua_tonumber(L, index);
    return lua_type(L, index) == LUA_TNUMBER && value >= 0 && value <= maximum && floor(value) == value;
}

// Check the table at an absolute stack index for consecutive keys starting at 1
// and integer values in [0, max_value]. An empty table is valid.
bool IsUnsignedArray(lua_State* L, int index, uint32_t max_value)
{
    if (!lua_istable(L, index))
    {
        return false;
    }
    size_t length = lua_objlen(L, index);
    size_t count = 0;
    lua_pushnil(L);
    while (lua_next(L, index))
    {
        bool valid = IsUnsigned(L, -2, length) && lua_tonumber(L, -2) >= 1 && IsUnsigned(L, -1, max_value);
        lua_pop(L, 1);
        if (!valid)
        {
            lua_pop(L, 1);
            return false;
        }
        ++count;
    }
    return count == length && length <= INT_MAX;
}

// Copy a field between two Lua tables at absolute stack indices, using name as the destination key.
static void CopyField(lua_State* L, int from, const char* field, int to, const char* name)
{
    lua_getfield(L, from, field);
    lua_setfield(L, to, name);
}

// Set the update's kind and return the two Lua results "RoomUpdated" and { updates = { update } }.
static int RoomUpdate(lua_State* L, const char* kind, int update)
{
    lua_pushstring(L, kind);
    lua_setfield(L, update, "kind");
    lua_pushliteral(L, "RoomUpdated");
    lua_createtable(L, 0, 1);
    lua_createtable(L, 1, 0);
    lua_pushvalue(L, update);
    lua_rawseti(L, -2, 1);
    lua_setfield(L, -2, "updates");
    return 2;
}

// Build the Joined update with the peers already in the room, then enable live peer events.
static int Joined(lua_State* L, int data)
{
    lua_newtable(L);
    int room = lua_gettop(L);
    CopyField(L, data, "room_id", room, "id");
    CopyField(L, data, "customer", room, "customer");
    lua_newtable(L);
    int peers = lua_gettop(L);
    PushInitialPeers(L);
    int initial = lua_gettop(L);
    int count = 0;
    lua_pushnil(L);
    while (lua_next(L, initial))
    {
        lua_rawseti(L, peers, ++count);
    }
    lua_pop(L, 1);
    lua_setfield(L, room, "peers");
    lua_setfield(L, data, "room");

    ResetRoomEvents(L);
    g_Joined = true;
    return RoomUpdate(L, "Joined", data);
}

// Apply peer events to the initial roster until Joined arrives. Afterward, return
// joins and leaves as room updates and forward PeerChanged directly to the listener.
static int PeerEvent(lua_State* L, const char* event, int data)
{
    lua_getfield(L, data, "peer_id");
    if (!IsUnsigned(L, -1, UINT32_MAX))
    {
        return luaL_error(L, "invalid peer_id in %s", event);
    }
    int id = lua_gettop(L);
    bool joined = strcmp(event, "PeerJoined") == 0;
    bool left = strcmp(event, "PeerLeft") == 0;
    if (joined)
    {
        lua_pushvalue(L, id);
        lua_setfield(L, data, "id");
    }

    if (!g_Joined)
    {
        PushInitialPeers(L);
        int peers = lua_gettop(L);
        lua_pushvalue(L, id);
        if (joined || left)
        {
            if (joined)
            {
                lua_pushvalue(L, data);
            }
            else
            {
                lua_pushnil(L);
            }
            lua_rawset(L, peers);
        }
        else
        {
            lua_rawget(L, peers);
            int peer = lua_gettop(L);
            if (lua_istable(L, peer))
            {
                lua_pushnil(L);
                while (lua_next(L, data))
                {
                    lua_pushvalue(L, -2);
                    lua_insert(L, -2);
                    lua_rawset(L, peer);
                }
            }
        }
        return 0;
    }
    if (joined)
    {
        lua_newtable(L);
        int update = lua_gettop(L);
        lua_pushvalue(L, data);
        lua_setfield(L, update, "peer");
        lua_pushvalue(L, id);
        lua_setfield(L, update, "peer_id");
        return RoomUpdate(L, event, update);
    }
    if (left)
    {
        return RoomUpdate(L, event, data);
    }
    lua_pushstring(L, event);
    lua_pushvalue(L, data);
    return 2;
}

// Convert data.message in place. Byte arrays become binary Lua strings, including
// embedded NULs, and other values become JSON text.
static void DecodeMessage(lua_State* L, int data)
{
    lua_getfield(L, data, "message");
    int message = lua_gettop(L);
    if (IsUnsignedArray(L, message, 255))
    {
        int length = (int)lua_objlen(L, message);
        luaL_Buffer buffer;
        luaL_buffinit(L, &buffer);
        for (int i = 1; i <= length; ++i)
        {
            lua_rawgeti(L, message, i);
            char byte = (char)(uint8_t)lua_tonumber(L, -1);
            lua_pop(L, 1);
            luaL_addchar(&buffer, byte);
        }
        luaL_pushresult(&buffer);
    }
    else
    {
        // Other SDK clients can also send structured JSON.
        lua_getglobal(L, "json");
        lua_getfield(L, -1, "encode");
        lua_pushvalue(L, message);
        lua_call(L, 1, 1);
    }
    lua_setfield(L, data, "message");
}

// Decode the ODIN JSON envelope at stack index 1 into the listener's event name
// and data table. Buffered peer events yield zero Lua results.
int DecodeRoomEvent(lua_State* L)
{
    size_t size;
    const char* json = luaL_checklstring(L, 1, &size);
    if (dmScript::JsonToLua(L, 2, json, size) != 1 || !lua_istable(L, -1))
    {
        return luaL_error(L, "invalid ODIN event");
    }
    int envelope = lua_gettop(L);
    lua_pushnil(L);
    if (!lua_next(L, envelope) || lua_type(L, -2) != LUA_TSTRING || !lua_istable(L, -1))
    {
        return luaL_error(L, "invalid ODIN event envelope");
    }
    const char* event = lua_tostring(L, -2);
    int data = lua_gettop(L);

    if (strcmp(event, "Joined") == 0)
    {
        return Joined(L, data);
    }
    if (strcmp(event, "PeerJoined") == 0 || strcmp(event, "PeerLeft") == 0 || strcmp(event, "PeerChanged") == 0)
    {
        return PeerEvent(L, event, data);
    }
    if (strcmp(event, "Left") == 0)
    {
        return RoomUpdate(L, event, data);
    }
    if (strcmp(event, "RoomStatusChanged") == 0)
    {
        lua_getfield(L, data, "status");
        const char* status = luaL_checkstring(L, -1);
        if (strcmp(status, "joining") == 0)
        {
            ResetRoomEvents(L);
            lua_pushliteral(L, "Joining");
        }
        else if (strcmp(status, "joined") == 0)
        {
            lua_pushliteral(L, "Joined");
        }
        else if (strcmp(status, "closed") == 0)
        {
            lua_pushliteral(L, "Closed");
        }
        else
        {
            lua_pushvalue(L, -1);
        }
        lua_setfield(L, data, "status");
    }
    else if (strcmp(event, "MessageReceived") == 0)
    {
        DecodeMessage(L, data);
    }
    else if (strcmp(event, "Error") == 0)
    {
        event = "rpc_error";
    }
    lua_pushstring(L, event);
    lua_pushvalue(L, data);
    return 2;
}
