#include "runtime.h"

#include <config/state.h>
#include <cpu/functions.h>
#include <cpu/state.h>
#include <emuenv/state.h>
#include <io/functions.h>
#include <io/state.h>
#include <io/vfs.h>
#include <kernel/state.h>
#include <kernel/thread/thread_state.h>
#include <mem/functions.h>
#include <module/load_module.h>
#include <modules/module_parent.h>
#include <packages/sfo.h>
#include <util/log.h>

#include <miniz.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace shacc_host {
namespace {

constexpr uint64_t MaximumServiceBytes = 64ull * 1024ull * 1024ull;
constexpr mz_uint MaximumServiceEntries = 256;

struct ZipCloser {
    void operator()(mz_zip_archive *zip) const {
        if (zip) {
            mz_zip_reader_end(zip);
            delete zip;
        }
    }
};

using Zip = std::unique_ptr<mz_zip_archive, ZipCloser>;

bool safe_relative_path(std::string_view name) {
    if (name.empty() || name.front() == '/' || name.front() == '\\' ||
        name.find('\\') != std::string_view::npos)
        return false;
    size_t begin = 0;
    while (begin <= name.size()) {
        const size_t end = name.find('/', begin);
        const std::string_view component = name.substr(
            begin, end == std::string_view::npos ? name.size() - begin : end - begin);
        if (component == "..")
            return false;
        if (end == std::string_view::npos)
            break;
        begin = end + 1;
    }
    return true;
}

} // namespace

bool install_service(const fs::path &vita_fs_path, const fs::path &vpk, std::string &error) {
    Zip zip(new mz_zip_archive{});
    const std::string archive_name = fs_utils::path_to_utf8(vpk);
    if (!mz_zip_reader_init_file(zip.get(), archive_name.c_str(), 0)) {
        error = "could not open compiler service VPK";
        return false;
    }

    const mz_uint entries = mz_zip_reader_get_num_files(zip.get());
    if (entries == 0 || entries > MaximumServiceEntries) {
        error = "compiler service VPK has an invalid entry count";
        return false;
    }

    const fs::path app_root = vita_fs_path / "ux0/app";
    const fs::path staging = app_root / "V3KSHACC1.installing";
    const fs::path destination = app_root / ServiceTitleId;
    fs::remove_all(staging);
    fs::create_directories(staging);

    uint64_t extracted_bytes = 0;
    for (mz_uint index = 0; index < entries; ++index) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(zip.get(), index, &stat) ||
            !safe_relative_path(stat.m_filename)) {
            error = "compiler service VPK contains an unsafe path";
            fs::remove_all(staging);
            return false;
        }
        extracted_bytes += stat.m_uncomp_size;
        if (extracted_bytes > MaximumServiceBytes) {
            error = "compiler service VPK exceeds the extraction limit";
            fs::remove_all(staging);
            return false;
        }

        const fs::path output = staging / fs_utils::utf8_to_path(stat.m_filename);
        if (mz_zip_reader_is_file_a_directory(zip.get(), index)) {
            fs::create_directories(output);
            continue;
        }
        fs::create_directories(output.parent_path());
        const std::string output_name = fs_utils::path_to_utf8(output);
        if (!mz_zip_reader_extract_to_file(zip.get(), index, output_name.c_str(), 0)) {
            error = "failed to extract compiler service VPK";
            fs::remove_all(staging);
            return false;
        }
    }

    if (!fs::is_regular_file(staging / "eboot.bin") ||
        !fs::is_regular_file(staging / "sce_sys/param.sfo")) {
        error = "compiler service VPK is missing eboot.bin or param.sfo";
        fs::remove_all(staging);
        return false;
    }

    fs::remove_all(destination);
    fs::rename(staging, destination);
    return true;
}

bool initialize_environment(
    EmuEnvState &emuenv,
    const fs::path &root,
    bool trace_imports,
    std::string &error) {
    Root roots;
    roots.set_vita_fs_path(root / "fs");
    roots.set_config_path(root / "config");
    roots.set_cache_path(root / "cache");
    roots.set_log_path(root / "logs");
    roots.set_shared_path(root / "shared");
    roots.set_patch_path(root / "patch");
    roots.set_static_assets_path(root / "assets");
    fs::create_directories(roots.get_vita_fs_path());
    fs::create_directories(roots.get_config_path());
    fs::create_directories(roots.get_cache_path());
    fs::create_directories(roots.get_log_path());

    if (logging::init(roots, true) != Success) {
        error = "failed to initialize logging";
        return false;
    }
    if (trace_imports)
        logging::set_level(spdlog::level::trace);

    emuenv.vita_fs_path = roots.get_vita_fs_path();
    emuenv.cache_path = roots.get_cache_path();
    emuenv.log_path = roots.get_log_path();
    emuenv.cfg.console = true;
    emuenv.cfg.current_config.cpu_opt = true;
    emuenv.cfg.set_vita_fs_path(emuenv.vita_fs_path);
    if (!init(emuenv.io, emuenv.cache_path, emuenv.log_path, emuenv.vita_fs_path, false)) {
        error = "failed to initialize Vita filesystem devices";
        return false;
    }

    emuenv.io.app_path = ServiceTitleId;
    emuenv.io.title_id = ServiceTitleId;
    emuenv.io.user_id = "00";
    init_device_paths(emuenv.io);
    init_libraries(emuenv);
    emuenv.kernel.debugger.watch_import_calls = trace_imports;
    emuenv.kernel.debugger.log_imports = trace_imports;
    return true;
}

bool boot_service(EmuEnvState &emuenv, std::string &error) {
    const auto dispatch_import = [&emuenv](CPUState &cpu, uint32_t nid, SceUID thread_id) {
        call_import(emuenv, cpu, nid, thread_id);
    };
    emuenv.kernel.process_exit_callback = [&emuenv](int, std::optional<AppLaunchRequest> request) {
        emuenv.post_app_launch_request(request.value_or(AppLaunchRequest{
            .reason = AppLaunchReason::ProcessExit,
        }));
    };
    if (!emuenv.kernel.init(emuenv.mem, dispatch_import, true)) {
        error = "failed to initialize guest kernel";
        return false;
    }

    vfs::FileBuffer param_sfo;
    if (vfs::read_app_file(
            param_sfo, emuenv.vita_fs_path, ServiceTitleId, "sce_sys/param.sfo"))
        sfo::load(emuenv.sfo_handle, param_sfo);
    init_exported_vars(emuenv);

    emuenv.self_path = EBOOT_PATH;
    const SceUID module_id = load_module(emuenv, "app0:eboot.bin");
    if (module_id < 0) {
        error = "failed to load compiler service executable";
        return false;
    }
    emuenv.self_name = EBOOT_PATH;

    const auto module = emuenv.kernel.loaded_modules.find(module_id);
    if (module == emuenv.kernel.loaded_modules.end()) {
        error = "compiler service module disappeared after loading";
        return false;
    }
    const auto entry_point = module->second->info.start_entry;
    auto process_param = emuenv.kernel.process_param.get(emuenv.mem);
    SceInt32 priority = SCE_KERNEL_DEFAULT_PRIORITY_USER;
    SceInt32 stack_size = SCE_KERNEL_STACK_SIZE_USER_MAIN;
    SceInt32 affinity = SCE_KERNEL_THREAD_CPU_AFFINITY_MASK_DEFAULT;
    if (process_param) {
        if (const auto value = Ptr<int32_t>(process_param->main_thread_priority))
            priority = *value.get(emuenv.mem);
        if (const auto value = Ptr<int32_t>(process_param->main_thread_stacksize))
            stack_size = *value.get(emuenv.mem);
        if (const auto value = Ptr<SceInt32>(process_param->main_thread_cpu_affinity_mask))
            affinity = *value.get(emuenv.mem);
    }

    const ThreadStatePtr main_thread = emuenv.kernel.create_thread(
        emuenv.mem, ServiceTitleId, entry_point, priority, affinity, stack_size, nullptr);
    if (!main_thread) {
        error = "failed to create compiler service main thread";
        return false;
    }
    emuenv.main_thread_id = main_thread->id;
    if (main_thread->start(0, Ptr<void>{}, true) < 0) {
        error = "failed to start compiler service main thread";
        return false;
    }
    return true;
}

void shutdown_environment(EmuEnvState &emuenv, bool memory_initialized,
    bool capture_timeout_context) {
    // Keep the CPU and guest stack alive while process_exit stops the guest
    // and waits for its host-thread owner to leave the kernel thread map.
    // Never read the running Dynarmic register file from this host thread.
    ThreadStatePtr failed_thread = capture_timeout_context && memory_initialized
        ? emuenv.kernel.get_thread(emuenv.main_thread_id) : nullptr;
    emuenv.kernel.process_exit();
    if (failed_thread) {
        auto context = save_context(*failed_thread->cpu);
        LOG_ERROR("Compiler timeout context after guest stop: TID={} stack=0x{:08x}+0x{:x}\n{}",
            failed_thread->id, failed_thread->stack.get(), failed_thread->stack_size,
            context.description());
        for (const auto &[label, address] : {std::pair{ "PC", context.get_pc() },
                 std::pair{ "LR", context.get_lr() & ~1u }}) {
            if (const auto module = emuenv.kernel.find_module_by_addr(address)) {
                for (unsigned segment_index = 0; segment_index < 4; ++segment_index) {
                    const auto &segment = module->segments[segment_index];
                    const Address base = segment.vaddr.address();
                    if (segment.memsz && address >= base && address - base < segment.memsz)
                        LOG_ERROR("Compiler timeout {}: {} segment={} base=0x{:08x} offset=0x{:x}",
                            label, module->module_name, segment_index, base, address - base);
                }
            }
        }
        // A bounded stack scan is attribution evidence, not an unwind.
        const Address sp = context.get_sp();
        const Address base = failed_thread->stack.get();
        if (sp >= base && sp < failed_thread->stack_top() && !(sp & 3u)) {
            const unsigned words = std::min(256u, (failed_thread->stack_top() - sp) / 4u);
            for (unsigned index = 0; index < words; ++index) {
                const auto word = Ptr<uint32_t>(sp + index * 4u);
                if (!word.valid(emuenv.mem))
                    break;
                const Address address = *word.get(emuenv.mem);
                if (const auto module = emuenv.kernel.find_module_by_addr(address & ~1u))
                    LOG_ERROR("Compiler timeout stack-scan sp+0x{:x}=0x{:08x} module={}",
                        index * 4u, address, module->module_name);
            }
        }
    }
    // ThreadState's stack and CPU destructors must run before MemState dies.
    failed_thread.reset();
    if (memory_initialized) {
        emuenv.kernel.deinit(emuenv.mem);
        deinit_mem(emuenv.mem);
    }
    io_deinit(emuenv.io);
}

} // namespace shacc_host
