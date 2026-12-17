---
title: ODIN Voice
brief: This manual covers how to integrate a game with the ODIN Voice SDK.
---

# Defold ODIN Voice extension API documentation

ODIN is a versatile cross-platform SDK engineered to seamlessly integrate real-time voice chat into multiplayer games. This extension adds a Lua interface, enabling seamless integration of ODIN Voice into your Defold game.

## Installation

This extension requires Defold 1.14.2 or newer.

To use ODIN Voice in your Defold project, add a version of the ODIN Voice extension to your `game.project` dependencies from the list of available [Releases](https://github.com/defold/extension-odin/releases). Find the version you want, copy the URL to ZIP archive of the release and add it to the project dependencies.

![](add-dependency.png)

Select `Project->Fetch Libraries` once you have added the version to `game.project` to download the version and make it available in your project.

Android builds require API level 21 or later.

On 64-bit Windows, Defold bundles `odin.dll` and `odin_crypto.dll` beside the game executable.

## Usage

The extension uses the ODIN 2.2.9 Core SDK for room membership and reliable peer messages. Self-hosted deployments need ODIN Server 2.1.0 or later. [ODIN server compatibility](https://github.com/4Players/odin-sdk/releases/tag/v2.2.0)

Set `odin.access_key` for local testing, or pass a demo access key as the third argument to `create_room`. All clients joining a test room need the same key. `odin.server` defaults to `https://gateway.odin.4players.io`. The demo signs short-lived tokens on the client. Keep production access keys on your server. [ODIN authentication](https://github.com/4Players/odin-sdk/blob/v2.2.9/README.md#authentication)

```lua
local function on_odin_event(self, event, data, msgid)
    if event == "RoomUpdated" then
        for _, update in ipairs(data.updates) do
            if update.kind == "Joined" then
                print("My peer ID", update.own_peer_id)
                for _, peer in ipairs(update.room.peers) do
                    print("Already in room", peer.id)
                end
                odin.send("Hello!")
            elseif update.kind == "PeerJoined" then
                print("Joined", update.peer.id)
            elseif update.kind == "PeerLeft" then
                print("Left", update.peer_id)
            end
        end
    elseif event == "RoomStatusChanged" then
        print(data.status, data.message)
    elseif event == "MessageReceived" then
        print(data.sender_peer_id, data.message)
    elseif event == "rpc_error" then
        print(data.message)
    end
end

function init(self)
    if odin and odin.init(on_odin_event) then
        odin.create_room("lobby", "player-one")
    end
end

function final(self)
    if odin then odin.close_room() end
end
```

## Example

[Refer to the example project](https://github.com/defold/extension-odin/blob/master/example) to see a complete example of how the integration works.

## Source code

The source code is available on [GitHub](https://github.com/defold/extension-odin)
