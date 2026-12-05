#pragma once

namespace FrontendFocus
{
    // MinHook must be initialized. Unsupported frontend builds are left alone.
    bool Install();
    // Called on the frontend thread while its normal timers are paused by an
    // engine-exit wait. The callback must not dispatch frontend UI messages.
    void SetEngineWaitCallback(void (*callback)());
}
