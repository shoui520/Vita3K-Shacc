#pragma once

#include <util/fs.h>

#include <cstdint>
#include <string>

struct EmuEnvState;

namespace shacc_host {

constexpr const char *ServiceTitleId = "V3KSHACC1";

bool install_service(const fs::path &vita_fs_path, const fs::path &vpk, std::string &error);
bool initialize_environment(
    EmuEnvState &emuenv,
    const fs::path &root,
    bool trace_imports,
    std::string &error);
bool boot_service(EmuEnvState &emuenv, std::string &error);
void shutdown_environment(EmuEnvState &emuenv, bool memory_initialized,
    bool capture_timeout_context = false);

} // namespace shacc_host
