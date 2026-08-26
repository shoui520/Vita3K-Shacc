// Vita3K Shacc compiler appliance
// Derived from Vita3K under the GPL-2.0 license.

#pragma once

#include <emuenv/app_launch_request.h>
#include <util/fs.h>

#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>

struct Config;
struct MemState;
struct KernelState;
struct IOState;
struct License;
struct SfoFile;

using SceUID = int;
using NIDSet = std::set<uint32_t>;

// Only the state required to boot the compiler service and service
// libshacccg imports is retained. Frontend, renderer, audio, input, network,
// trophy, and update state deliberately do not exist in this appliance.
struct EmuEnvState {
private:
    std::unique_ptr<Config> _cfg;
    std::unique_ptr<MemState> _mem;
    std::unique_ptr<KernelState> _kernel;
    std::unique_ptr<IOState> _io;
    std::unique_ptr<License> _license;
    std::unique_ptr<SfoFile> _sfo_handle;
    mutable std::mutex _launch_request_mutex;
    std::optional<AppLaunchRequest> _pending_launch_request;

public:
    Config &cfg;
    MemState &mem;
    KernelState &kernel;
    IOState &io;
    License &license;
    SfoFile &sfo_handle;

    fs::path vita_fs_path;
    fs::path log_path;
    fs::path cache_path;
    std::string self_path;
    std::string self_name;
    SceUID main_thread_id{};
    NIDSet missing_nids;

    EmuEnvState();
    ~EmuEnvState();

    EmuEnvState(const EmuEnvState &) = delete;
    EmuEnvState &operator=(const EmuEnvState &) = delete;

    void post_app_launch_request(AppLaunchRequest request) {
        std::scoped_lock lock(_launch_request_mutex);
        _pending_launch_request = std::move(request);
    }

    std::optional<AppLaunchRequest> take_app_launch_request() {
        std::scoped_lock lock(_launch_request_mutex);
        if (!_pending_launch_request)
            return std::nullopt;
        auto request = std::move(_pending_launch_request);
        _pending_launch_request.reset();
        return request;
    }
};
