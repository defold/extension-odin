/** ODIN Voice
 * Functions and constants for interacting with ODIN Voice
 * @document
 * @namespace odin
 */

#define EXTENSION_NAME ODIN
#define LIB_NAME "ODIN"
#define MODULE_NAME "odin"

#ifndef DLIB_LOG_DOMAIN
#define DLIB_LOG_DOMAIN "odin"
#endif

#include <dmsdk/sdk.h>

#if defined(DM_PLATFORM_MACOS) || defined(DM_PLATFORM_OSX) || defined(DM_PLATFORM_WINDOWS) || defined(DM_PLATFORM_LINUX) || defined(DM_PLATFORM_ANDROID) || defined(DM_PLATFORM_IOS)

#include "events.h"
#include "queue.h"
#include "odin.h"

#include <limits.h>

static const char* g_OdinServer;
static const char* g_OdinAccessKey;
static lua_State* g_L;
static dmScript::LuaCallbackInfo* g_Listener;
static MessageQueue* g_Queue;
static OdinRoom* g_Room;
static uintptr_t g_Generation;

static bool CheckOdin(OdinError error, const char* operation)
{
    if (error == ODIN_ERROR_SUCCESS)
    {
        return true;
    }
    dmLogError("%s failed (%d): %s", operation, error, odin_error_get_last_error());
    return false;
}

static int Result(lua_State* L, bool success)
{
    lua_pushboolean(L, success);
    return 1;
}

// The SDK can call this before odin_room_create returns and from a worker thread.
static void OnRpc(OdinRoom*, const char* json, void* user_data)
{
    QueuePush(g_Queue, (uintptr_t)user_data, json);
}

static void FreeRoom()
{
    odin_room_free(g_Room);
    g_Room = 0;
    ResetRoomEvents(g_L);
}

static void LeaveRoom()
{
    odin_room_close(g_Room);
    FreeRoom();
    // Freeing the handle can cancel its pending callbacks. Emit one terminal
    // status in queue order, before a replacement room can publish any events.
    QueuePush(g_Queue, 0, R"({"RoomStatusChanged":{"status":"closed","message":"room closed by user request"}})");
}

static void HandleRpc(const RpcMessage& message)
{
    if (message.m_Generation && (!g_Room || message.m_Generation != g_Generation))
    {
        return;
    }

    lua_State* L = g_L;
    int top = lua_gettop(L);
    lua_pushcfunction(L, DecodeRoomEvent);
    lua_pushstring(L, message.m_Json);
    if (lua_pcall(L, 1, 2, 0))
    {
        dmLogError("Failed to decode ODIN event: %s", lua_tostring(L, -1));
        lua_pop(L, 1);
        return;
    }
    const char* event = lua_tostring(L, top + 1);
    if (event && message.m_Generation && strcmp(event, "RoomStatusChanged") == 0)
    {
        lua_getfield(L, top + 2, "status");
        if (strcmp(lua_tostring(L, -1), "Closed") == 0)
        {
            FreeRoom();
        }
        lua_pop(L, 1);
    }
    if (event && dmScript::IsCallbackValid(g_Listener) && dmScript::SetupCallback(g_Listener))
    {
        lua_pushvalue(L, top + 1);
        lua_pushvalue(L, top + 2);
        lua_pushnil(L);
        dmScript::PCall(L, 4, 0);
        dmScript::TeardownCallback(g_Listener);
    }
    lua_settop(L, top);
}

static int Init(lua_State* L)
{
    // Older Defold versions discover a deleted script instance during setup.
    if (g_Listener && dmScript::IsCallbackValid(g_Listener) && dmScript::SetupCallback(g_Listener))
    {
        dmScript::TeardownCallback(g_Listener);
        return Result(L, true);
    }
    luaL_checktype(L, 1, LUA_TFUNCTION);
    dmScript::LuaCallbackInfo* listener = dmScript::CreateCallback(L, 1);
    if (!listener)
    {
        return Result(L, false);
    }
    if (!g_Queue)
    {
        if (!CheckOdin(odin_initialize(ODIN_VERSION), "Odin initialization"))
        {
            dmScript::DestroyCallback(listener);
            return Result(L, false);
        }
        g_Queue = QueueCreate();
    }
    lua_State* context = dmScript::GetCallbackLuaContext(listener);
    if (g_Listener)
    {
        // The pending peer roster belongs to the previous listener's Lua registry.
        if (g_Room && context != g_L)
        {
            FreeRoom();
        }
        dmScript::DestroyCallback(g_Listener);
    }
    g_Listener = listener;
    g_L = context;
    return Result(L, true);
}

// Encode a Lua table on the stack, including empty byte and peer ID arrays.
// Calling Defold's encoder in its own frame also supports the older SDKs.
static int EncodeJson(lua_State* L)
{
    lua_newtable(L);
    lua_pushboolean(L, false);
    lua_setfield(L, -2, "encode_empty_table_as_object");
    char* json = 0;
    size_t size = 0;
    if (!dmScript::LuaToJson(L, &json, &size))
    {
        return luaL_error(L, "could not encode ODIN JSON");
    }
    lua_pushlstring(L, json, size);
    free(json);
    return 1;
}

static bool EncodeTable(lua_State* L)
{
    lua_pushcfunction(L, EncodeJson);
    lua_insert(L, -2);
    if (lua_pcall(L, 1, 1, 0))
    {
        dmLogError("Failed to encode ODIN JSON: %s", lua_tostring(L, -1));
        lua_pop(L, 1);
        return false;
    }
    return true;
}

static int CreateRoom(lua_State* L)
{
    DM_LUA_STACK_CHECK(L, 1);
    if (!g_Queue)
    {
        dmLogError("Call odin.init before creating a room");
        return Result(L, false);
    }
    luaL_checktype(L, 1, LUA_TSTRING);
    luaL_checktype(L, 2, LUA_TSTRING);
    const char* access_key = luaL_optstring(L, 3, g_OdinAccessKey);
    if (!*access_key)
    {
        dmLogError("Set odin.access_key or pass an access key to create_room");
        return Result(L, false);
    }

    lua_Number now = (lua_Number)(dmTime::GetTime() / 1000000);
    lua_createtable(L, 0, 4);
    lua_pushvalue(L, 1);
    lua_setfield(L, -2, "rid");
    lua_pushvalue(L, 2);
    lua_setfield(L, -2, "uid");
    lua_pushnumber(L, now);
    lua_setfield(L, -2, "nbf");
    lua_pushnumber(L, now + 300);
    lua_setfield(L, -2, "exp");
    if (!EncodeTable(L))
    {
        return Result(L, false);
    }

    size_t length;
    const char* claims = lua_tolstring(L, -1, &length);
    // Base64url claims plus the JWT header, signature, separators and terminator.
    if (length > (UINT32_MAX - 512) / 2)
    {
        lua_pop(L, 1);
        return Result(L, false);
    }
    OdinTokenGenerator* generator;
    if (!CheckOdin(odin_token_generator_create(access_key, &generator), "Creating token generator"))
    {
        lua_pop(L, 1);
        return Result(L, false);
    }
    uint32_t capacity = (uint32_t)(length * 2 + 512);
    dmArray<char> token;
    token.SetCapacity(capacity);
    bool signed_token = CheckOdin(odin_token_generator_sign(generator, claims, token.Begin(), &capacity), "Signing room token");
    odin_token_generator_free(generator);
    lua_pop(L, 1);
    if (!signed_token)
    {
        return Result(L, false);
    }

    if (g_Room)
    {
        LeaveRoom();
    }
    if (++g_Generation == 0)
    {
        ++g_Generation;
    }
    OdinRoomEvents events = {};
    events.on_rpc = OnRpc;
    events.user_data = (void*)g_Generation;
    return Result(L, CheckOdin(odin_room_create(g_OdinServer, token.Begin(), &events, 0, &g_Room), "Creating room"));
}

static int CloseRoom(lua_State* L)
{
    if (!g_Room)
    {
        return Result(L, false);
    }
    LeaveRoom();
    return Result(L, true);
}

static int Send(lua_State* L)
{
    DM_LUA_STACK_CHECK(L, 1);
    if (!lua_isnoneornil(L, 3))
    {
        dmLogError("Odin 2 removed send acknowledgements. Omit the msgid argument.");
        return Result(L, false);
    }
    if (!g_Room)
    {
        return Result(L, false);
    }
    size_t size;
    const uint8_t* bytes = (const uint8_t*)luaL_checklstring(L, 1, &size);
    if (size > INT_MAX)
    {
        return Result(L, false);
    }
    bool targeted = !lua_isnoneornil(L, 2);
    if (targeted && !IsUnsignedArray(L, 2, UINT32_MAX))
    {
        dmLogError("target_peer_ids must be an array of unsigned 32-bit peer IDs");
        return Result(L, false);
    }

    lua_createtable(L, 0, 1);
    lua_createtable(L, 0, 2);
    lua_createtable(L, (int)size, 0);
    for (size_t i = 0; i < size; ++i)
    {
        lua_pushinteger(L, bytes[i]);
        lua_rawseti(L, -2, (int)i + 1);
    }
    lua_setfield(L, -2, "message");
    if (targeted)
    {
        lua_pushvalue(L, 2);
        lua_setfield(L, -2, "peer_ids");
    }
    lua_setfield(L, -2, "SendMessage");
    if (!EncodeTable(L))
    {
        return Result(L, false);
    }
    bool sent = CheckOdin(odin_room_send_rpc(g_Room, lua_tostring(L, -1)), "Sending message");
    lua_pop(L, 1);
    return Result(L, sent);
}

static const luaL_reg Module_methods[] = {
    { "init", Init },
    { "create_room", CreateRoom },
    { "close_room", CloseRoom },
    { "send", Send },
    { 0, 0 }
};

static dmExtension::Result AppInitializeODIN(dmExtension::AppParams* params)
{
    g_OdinServer = dmConfigFile::GetString(params->m_ConfigFile, "odin.server", "https://gateway.odin.4players.io");
    g_OdinAccessKey = dmConfigFile::GetString(params->m_ConfigFile, "odin.access_key", "");
    return dmExtension::RESULT_OK;
}

static dmExtension::Result InitializeODIN(dmExtension::Params* params)
{
    luaL_register(params->m_L, MODULE_NAME, Module_methods);
    lua_pop(params->m_L, 1);
    return dmExtension::RESULT_OK;
}

static dmExtension::Result AppFinalizeODIN(dmExtension::AppParams*)
{
    return dmExtension::RESULT_OK;
}

static dmExtension::Result FinalizeODIN(dmExtension::Params* params)
{
    if (g_Queue && dmScript::GetMainThread(params->m_L) == g_L)
    {
        if (g_Room)
        {
            LeaveRoom();
        }
        odin_shutdown();
        QueueDestroy(g_Queue);
        dmScript::DestroyCallback(g_Listener);
        g_Queue = 0;
        g_Listener = 0;
        g_L = 0;
    }
    return dmExtension::RESULT_OK;
}

static dmExtension::Result UpdateODIN(dmExtension::Params*)
{
    if (g_Queue)
    {
        QueueFlush(g_Queue, HandleRpc);
    }
    return dmExtension::RESULT_OK;
}


#else

static dmExtension::Result AppInitializeODIN(dmExtension::AppParams* params)
{
    dmLogWarning("Registered %s (null) Extension", MODULE_NAME);
    return dmExtension::RESULT_OK;
}

static dmExtension::Result InitializeODIN(dmExtension::Params* params)
{
    return dmExtension::RESULT_OK;
}

static dmExtension::Result AppFinalizeODIN(dmExtension::AppParams* params)
{
    return dmExtension::RESULT_OK;
}

static dmExtension::Result FinalizeODIN(dmExtension::Params* params)
{
    return dmExtension::RESULT_OK;
}

static dmExtension::Result UpdateODIN(dmExtension::Params* params)
{
    return dmExtension::RESULT_OK;
}

#endif

DM_DECLARE_EXTENSION(EXTENSION_NAME, LIB_NAME, AppInitializeODIN, AppFinalizeODIN, InitializeODIN, UpdateODIN, 0, FinalizeODIN)
