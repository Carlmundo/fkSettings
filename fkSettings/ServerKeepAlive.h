#pragma once

namespace ServerKeepAlive
{
    // MinHook must already be initialized. Keeps authenticated room-server
    // connections active in both the room browser and modal game lobbies.
    bool Install();
    // Maintains already-authenticated connections while the frontend waits for
    // an engine to exit. Call only on the frontend thread; no UI is dispatched.
    void MaintainConnections();
}
