#pragma once

#include <util/fs.h>

#include <string>
#include <vector>

enum ModulesMode {
    AUTOMATIC,
    AUTOMATIC_MANUAL,
    MANUAL,
};

// Configuration that remains architecturally observable to the retained
// Vita3K CPU, module loader, and compiler-service HLE imports.
struct Config {
    struct CurrentConfig {
        bool cpu_opt = true;
        int modules_mode = ModulesMode::AUTOMATIC;
        std::vector<std::string> lle_modules;
        int file_loading_delay = 0;
        bool pstv_mode = false;
    } current_config;

    bool console = true;
    std::string vita_fs_path;

    fs::path get_vita_fs_path() const {
        return fs_utils::utf8_to_path(vita_fs_path);
    }

    void set_vita_fs_path(const fs::path &path) {
        vita_fs_path = fs_utils::path_to_utf8(path);
    }
};
