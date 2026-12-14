#pragma once

namespace TabOrder { class Batch; }

namespace FrontendDialogs
{
    bool Install(TabOrder::Batch& order);
    void Shutdown();
}
