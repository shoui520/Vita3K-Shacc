// Vita3K Shacc compiler appliance
// Derived from Vita3K under the GPL-2.0 license.

#include <emuenv/state.h>

#include <config/state.h>
#include <io/state.h>
#include <kernel/state.h>
#include <mem/state.h>
#include <packages/license.h>
#include <packages/sfo.h>

EmuEnvState::EmuEnvState()
    : _cfg(std::make_unique<Config>())
    , _mem(std::make_unique<MemState>())
    , _kernel(std::make_unique<KernelState>())
    , _io(std::make_unique<IOState>())
    , _license(std::make_unique<License>())
    , _sfo_handle(std::make_unique<SfoFile>())
    , cfg(*_cfg)
    , mem(*_mem)
    , kernel(*_kernel)
    , io(*_io)
    , license(*_license)
    , sfo_handle(*_sfo_handle) {
}

EmuEnvState::~EmuEnvState() = default;
