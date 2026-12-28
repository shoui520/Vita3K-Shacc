#include "protocol.h"
#include "runtime.h"

#include <emuenv/state.h>
#include <mem/functions.h>
#include <packages/functions.h>
#include <util/fs.h>
#include <util/log.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

constexpr std::string_view ConfigSchema = "1";
constexpr uint64_t MaximumResponseBytes = 128ull * 1024ull * 1024ull;

struct ApplianceConfig {
    fs::path root;
    fs::path service_vpk;
};

struct CommandLine {
    fs::path config_path;
    bool setup = false;
    fs::path root;
    fs::path pre_pup;
    fs::path firmware_pup;
    fs::path font_pup;
    fs::path libshacccg;
    fs::path service_vpk;
    fs::path source;
    fs::path output;
    std::string profile;
    std::string entry = "main";
    uint32_t optimization = 1;
    uint32_t warning_level = 1;
    uint32_t flags = SHACC_HOST_FLAG_EXTENSIONS;
    uint32_t timeout_seconds = 0;
    bool trace_imports = false;
    bool show_help = false;
};

struct ParsedResponse {
    ShaccHostResponseHeader header{};
    std::string compiler_version;
    struct Diagnostic {
        ShaccHostDiagnosticHeader header{};
        std::string message;
    };
    std::vector<Diagnostic> diagnostics;
    std::vector<uint8_t> program;
};

void print_usage() {
    std::cout
        << "vita3k-shacc --config <file> --setup [setup paths]\n"
        << "vita3k-shacc --config <file> -profile <sce_vp_psp2|sce_fp_psp2> "
           "[-entry main] [-O0..3] [-o output.gxp] input.cg\n\n"
        << "Setup paths (prompted when omitted):\n"
        << "  --root <dir> --pre-pup <file> --firmware-pup <file>\n"
        << "  --font-pup <file> --libshacccg <file> --service-vpk <file>\n\n"
        << "Compiler flags:\n"
        << "  -fastmath -fastprecision -fastint -W0..4 --pedantic\n"
        << "  --performance-warnings --no-extensions --timeout <seconds>\n"
        << "  --trace-imports (appliance diagnostics)\n";
}

bool parse_u32(std::string_view text, uint32_t &value) {
    if (text.empty())
        return false;
    uint64_t parsed = 0;
    for (const char c : text) {
        if (c < '0' || c > '9')
            return false;
        parsed = parsed * 10u + static_cast<uint32_t>(c - '0');
        if (parsed > std::numeric_limits<uint32_t>::max())
            return false;
    }
    value = static_cast<uint32_t>(parsed);
    return true;
}

bool take_value(int &index, int argc, char **argv, std::string &value) {
    if (index + 1 >= argc)
        return false;
    value = argv[++index];
    return true;
}

bool parse_command_line(int argc, char **argv, CommandLine &command) {
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        std::string value;
        if (argument == "--help" || argument == "-h") {
            command.show_help = true;
        } else if (argument == "--setup") {
            command.setup = true;
        } else if (argument == "--config") {
            if (!take_value(index, argc, argv, value))
                return false;
            command.config_path = value;
        } else if (argument == "--root") {
            if (!take_value(index, argc, argv, value))
                return false;
            command.root = value;
        } else if (argument == "--pre-pup") {
            if (!take_value(index, argc, argv, value))
                return false;
            command.pre_pup = value;
        } else if (argument == "--firmware-pup") {
            if (!take_value(index, argc, argv, value))
                return false;
            command.firmware_pup = value;
        } else if (argument == "--font-pup") {
            if (!take_value(index, argc, argv, value))
                return false;
            command.font_pup = value;
        } else if (argument == "--libshacccg") {
            if (!take_value(index, argc, argv, value))
                return false;
            command.libshacccg = value;
        } else if (argument == "--service-vpk") {
            if (!take_value(index, argc, argv, value))
                return false;
            command.service_vpk = value;
        } else if (argument == "-profile" || argument == "--profile") {
            if (!take_value(index, argc, argv, command.profile))
                return false;
        } else if (argument == "-entry" || argument == "--entry") {
            if (!take_value(index, argc, argv, command.entry))
                return false;
        } else if (argument == "-o" || argument == "--output") {
            if (!take_value(index, argc, argv, value))
                return false;
            command.output = value;
        } else if (argument == "-fastmath" || argument == "--fastmath") {
            command.flags |= SHACC_HOST_FLAG_FAST_MATH;
        } else if (argument == "-fastprecision" || argument == "--fastprecision") {
            command.flags |= SHACC_HOST_FLAG_FAST_PRECISION;
        } else if (argument == "-fastint" || argument == "--fastint") {
            command.flags |= SHACC_HOST_FLAG_FAST_INT;
        } else if (argument == "--pedantic") {
            command.flags |= SHACC_HOST_FLAG_PEDANTIC;
        } else if (argument == "--performance-warnings") {
            command.flags |= SHACC_HOST_FLAG_PERFORMANCE_WARNINGS;
        } else if (argument == "--no-extensions") {
            command.flags &= ~SHACC_HOST_FLAG_EXTENSIONS;
        } else if (argument == "--trace-imports") {
            command.trace_imports = true;
        } else if (argument == "--timeout") {
            if (!take_value(index, argc, argv, value) ||
                !parse_u32(value, command.timeout_seconds))
                return false;
        } else if (argument.size() >= 3 && argument.starts_with("-O")) {
            if (!parse_u32(std::string_view(argument).substr(2), command.optimization) ||
                command.optimization > 3)
                return false;
        } else if (argument.size() >= 3 && argument.starts_with("-W")) {
            if (!parse_u32(std::string_view(argument).substr(2), command.warning_level) ||
                command.warning_level > 4)
                return false;
        } else if (!argument.empty() && argument[0] == '-') {
            std::cerr << "Unsupported option: " << argument << '\n';
            return false;
        } else if (command.source.empty()) {
            command.source = argument;
        } else {
            std::cerr << "Only one input source is supported per invocation.\n";
            return false;
        }
    }
    if (!command.show_help && command.config_path.empty()) {
        std::cerr << "--config is mandatory; no default appdata directory is used.\n";
        return false;
    }
    return true;
}

std::string trim(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

bool load_config(const fs::path &path, ApplianceConfig &config) {
    fs::ifstream input(path);
    if (!input)
        return false;
    std::string schema;
    std::string line;
    while (std::getline(input, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#')
            continue;
        const auto separator = line.find('=');
        if (separator == std::string::npos)
            return false;
        const std::string key = trim(line.substr(0, separator));
        const std::string value = trim(line.substr(separator + 1));
        if (key == "schema")
            schema = value;
        else if (key == "root")
            config.root = fs_utils::utf8_to_path(value);
        else if (key == "service-vpk")
            config.service_vpk = fs_utils::utf8_to_path(value);
        else
            return false;
    }
    return schema == ConfigSchema && !config.root.empty() &&
        config.root.is_absolute() && !config.service_vpk.empty() &&
        config.service_vpk.is_absolute();
}

bool save_config(const fs::path &path, const ApplianceConfig &config) {
    fs::create_directories(path.parent_path());
    fs::ofstream output(path, std::ios::trunc);
    if (!output)
        return false;
    output << "schema=" << ConfigSchema << '\n'
           << "root=" << fs_utils::path_to_utf8(config.root) << '\n'
           << "service-vpk=" << fs_utils::path_to_utf8(config.service_vpk) << '\n';
    return static_cast<bool>(output);
}

fs::path prompt_path(std::string_view prompt, fs::path current) {
    if (!current.empty())
        return fs::absolute(current);
    std::cout << prompt << ": " << std::flush;
    std::string value;
    std::getline(std::cin, value);
    return value.empty() ? fs::path{} : fs::absolute(fs_utils::utf8_to_path(value));
}

bool require_file(const fs::path &path, std::string_view label) {
    if (path.is_absolute() && fs::is_regular_file(path))
        return true;
    std::cerr << label << " must be an existing absolute file: " << path << '\n';
    return false;
}

int run_setup(CommandLine command) {
    ApplianceConfig config;
    if (fs::exists(command.config_path) && !load_config(command.config_path, config)) {
        std::cerr << "Existing config is invalid: " << command.config_path << '\n';
        return 2;
    }
    config.root = prompt_path("Isolated Vita3K Shacc root", command.root.empty() ? config.root : command.root);
    config.service_vpk = prompt_path(
        "Compiler service VPK", command.service_vpk.empty() ? config.service_vpk : command.service_vpk);
    command.pre_pup = prompt_path("Pre-installation PUP", command.pre_pup);
    command.firmware_pup = prompt_path("Firmware PUP", command.firmware_pup);
    command.font_pup = prompt_path("Font PUP", command.font_pup);
    command.libshacccg = prompt_path("libshacccg.suprx", command.libshacccg);

    if (config.root.empty() || !config.root.is_absolute()) {
        std::cerr << "The isolated root must be an absolute path.\n";
        return 2;
    }
    if (!require_file(config.service_vpk, "Service VPK") ||
        !require_file(command.pre_pup, "Pre-installation PUP") ||
        !require_file(command.firmware_pup, "Firmware PUP") ||
        !require_file(command.font_pup, "Font PUP") ||
        !require_file(command.libshacccg, "libshacccg.suprx"))
        return 2;

    const fs::path vita_fs_path = config.root / "fs";
    fs::create_directories(vita_fs_path);
    const auto install = [&](std::string_view label, const fs::path &pup, const fs::path &partition) {
        std::cout << "Installing " << label << " from " << pup << '\n';
        const std::string version = install_pup(
            vita_fs_path, pup, [label](uint32_t progress) {
                std::cout << '\r' << label << ": " << progress << "%" << std::flush;
            });
        std::cout << '\n';
        const fs::path installed_partition = vita_fs_path / partition;
        if (version.empty()) {
            std::cerr << label << " did not report a firmware version.\n";
            return false;
        }
        std::cout << label << " version: " << version << '\n';
        return fs::is_directory(installed_partition) && !fs::is_empty(installed_partition);
    };
    if (!install("pre-installation PUP", command.pre_pup, "pd0") ||
        !install("firmware PUP", command.firmware_pup, "vs0") ||
        !install("font PUP", command.font_pup, "sa0")) {
        std::cerr << "A PUP installation failed.\n";
        return 3;
    }

    const fs::path compiler_destination =
        vita_fs_path / "ur0/data/external/libshacccg.suprx";
    fs::create_directories(compiler_destination.parent_path());
    fs::copy_file(
        command.libshacccg,
        compiler_destination,
        fs::copy_options::overwrite_existing);

    std::string install_error;
    if (!shacc_host::install_service(
            vita_fs_path, config.service_vpk, install_error)) {
        std::cerr << "Failed to install the compiler service VPK: "
                  << install_error << '\n';
        return 4;
    }
    if (!save_config(command.config_path, config)) {
        std::cerr << "Failed to save config: " << command.config_path << '\n';
        return 4;
    }
    std::cout << "Setup complete. Isolated root: " << config.root << '\n';
    return 0;
}

template <typename T>
bool read_exact(std::istream &input, T &value) {
    return static_cast<bool>(input.read(reinterpret_cast<char *>(&value), sizeof(value)));
}

bool read_bytes(std::istream &input, std::vector<uint8_t> &bytes, uint32_t size) {
    bytes.resize(size);
    return size == 0 || static_cast<bool>(input.read(
        reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(size)));
}

bool read_string(std::istream &input, std::string &text, uint32_t size) {
    text.resize(size);
    return size == 0 || static_cast<bool>(input.read(text.data(), static_cast<std::streamsize>(size)));
}

bool parse_response(const fs::path &path, ParsedResponse &response) {
    if (!fs::is_regular_file(path) || fs::file_size(path) > MaximumResponseBytes)
        return false;
    fs::ifstream input(path, std::ios::binary);
    if (!read_exact(input, response.header) ||
        response.header.magic != SHACC_HOST_RESPONSE_MAGIC ||
        response.header.version != SHACC_HOST_PROTOCOL_VERSION ||
        response.header.header_size != sizeof(response.header) ||
        response.header.compiler_version_size > 1024u ||
        response.header.diagnostic_count > 65536u ||
        response.header.program_size > MaximumResponseBytes)
        return false;
    if (!read_string(input, response.compiler_version, response.header.compiler_version_size))
        return false;
    response.diagnostics.resize(response.header.diagnostic_count);
    for (auto &diagnostic : response.diagnostics) {
        if (!read_exact(input, diagnostic.header) ||
            diagnostic.header.message_size > 64u * 1024u ||
            !read_string(input, diagnostic.message, diagnostic.header.message_size))
            return false;
    }
    return read_bytes(input, response.program, response.header.program_size) &&
        input.peek() == std::char_traits<char>::eof();
}

void print_response_diagnostics(const ParsedResponse &response, const fs::path &source,
    std::ostream &stream = std::cerr) {
    stream << "libshacccg " << response.compiler_version
              << " module=" << response.header.module_load_result
              << " extensions=" << response.header.extension_result
              << " allocator=" << response.header.allocator_result << '\n';
    for (const auto &diagnostic : response.diagnostics) {
        static constexpr const char *levels[] = { "info", "warning", "error" };
        const uint32_t level = std::min<uint32_t>(diagnostic.header.level, 2u);
        stream << source << ':' << diagnostic.header.line << ':'
                  << diagnostic.header.column << ": " << levels[level]
                  << ' ' << diagnostic.header.code << ": "
                  << diagnostic.message << '\n';
    }
}

bool write_request(const fs::path &path, const CommandLine &command) {
    fs::ifstream source_input(command.source, std::ios::binary | std::ios::ate);
    if (!source_input)
        return false;
    const auto source_size = source_input.tellg();
    if (source_size <= 0 || source_size > static_cast<std::streamoff>(1024u * 1024u))
        return false;
    source_input.seekg(0);
    std::vector<char> source(static_cast<size_t>(source_size));
    if (!source_input.read(source.data(), source_size))
        return false;
    const std::string source_name = fs_utils::path_to_utf8(command.source.filename());

    ShaccHostRequestHeader header{};
    header.magic = SHACC_HOST_REQUEST_MAGIC;
    header.version = SHACC_HOST_PROTOCOL_VERSION;
    header.header_size = sizeof(header);
    header.profile = command.profile == "sce_fp_psp2" ? 1u : 0u;
    header.optimization_level = command.optimization;
    header.flags = command.flags;
    header.warning_level = command.warning_level;
    header.entry_size = static_cast<uint32_t>(command.entry.size());
    header.source_name_size = static_cast<uint32_t>(source_name.size());
    header.source_size = static_cast<uint32_t>(source.size());

    fs::create_directories(path.parent_path());
    fs::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char *>(&header), sizeof(header));
    output.write(command.entry.data(), static_cast<std::streamsize>(command.entry.size()));
    output.write(source_name.data(), static_cast<std::streamsize>(source_name.size()));
    output.write(source.data(), static_cast<std::streamsize>(source.size()));
    return static_cast<bool>(output);
}

int run_compile(const CommandLine &command) {
    ApplianceConfig config;
    if (!load_config(command.config_path, config)) {
        std::cerr << "Invalid or missing config. Run --setup first: "
                  << command.config_path << '\n';
        return 2;
    }
    if (command.source.empty() || !fs::is_regular_file(command.source)) {
        std::cerr << "An existing input Cg source is required.\n";
        return 2;
    }
    if (command.profile != "sce_vp_psp2" && command.profile != "sce_fp_psp2") {
        std::cerr << "-profile must be sce_vp_psp2 or sce_fp_psp2.\n";
        return 2;
    }
    if (command.entry.empty() || command.entry.size() > 1024u) {
        std::cerr << "Invalid entry point.\n";
        return 2;
    }

    CommandLine resolved = command;
    if (resolved.output.empty()) {
        resolved.output = resolved.source;
        resolved.output.replace_extension(".gxp");
    }

    const fs::path job_directory =
        config.root / "fs/ux0/data/vita3k-shacc";
    const fs::path request_path = job_directory / "request.bin";
    const fs::path response_path = job_directory / "response.bin";
    fs::create_directories(job_directory);
    fs::remove(response_path);
    if (!write_request(request_path, resolved)) {
        std::cerr << "Failed to stage compiler request.\n";
        return 3;
    }

    EmuEnvState emuenv;
    std::string runtime_error;
    if (!shacc_host::initialize_environment(
            emuenv, config.root, command.trace_imports, runtime_error)) {
        std::cerr << "Failed to initialize the isolated Vita environment: "
                  << runtime_error << '\n';
        return 4;
    }
    bool memory_initialized = init(emuenv.mem, false);
    if (!memory_initialized || !shacc_host::boot_service(emuenv, runtime_error)) {
        std::cerr << "Failed to boot the compiler service: " << runtime_error << '\n';
        shacc_host::shutdown_environment(emuenv, memory_initialized);
        return 4;
    }

    const auto start = std::chrono::steady_clock::now();
    bool process_exited = false;
    while (!process_exited) {
        if (const auto request = emuenv.take_app_launch_request())
            process_exited = request->reason == AppLaunchReason::ProcessExit;
        if (!process_exited && resolved.timeout_seconds != 0 &&
            std::chrono::steady_clock::now() - start >=
                std::chrono::seconds(resolved.timeout_seconds)) {
            std::cerr << "Compiler service timed out.\n";
            shacc_host::shutdown_environment(emuenv, memory_initialized, true);
            // The service writes its compiler result before library teardown.
            // A teardown failure must not hide that earlier error. Read only
            // after the guest has stopped; never accept a pre-teardown GXP.
            ParsedResponse unfinished;
            if (parse_response(response_path, unfinished)) {
                std::ostringstream report;
                report << "Compiler response before timeout: status="
                          << unfinished.header.status << " program_bytes="
                          << unfinished.program.size() << "; output not accepted.\n";
                print_response_diagnostics(unfinished, resolved.source, report);
                // Queue after the stopped guest's async diagnostics. Direct
                // stderr would precede their remaining backlog and disappear
                // from a bounded head/tail log during an invalid-access storm.
                LOG_ERROR("{}", report.str());
            }
            return 5;
        }
        if (!process_exited)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    shacc_host::shutdown_environment(emuenv, memory_initialized);

    ParsedResponse response;
    if (!parse_response(response_path, response)) {
        std::cerr << "Compiler service exited without a valid response.\n";
        return 5;
    }
    print_response_diagnostics(response, resolved.source);
    if (response.header.status != SHACC_HOST_STATUS_SUCCESS || response.program.empty()) {
        std::cerr << "Shacc compilation failed with service status "
                  << response.header.status << ".\n";
        return 1;
    }
    if (!resolved.output.parent_path().empty())
        fs::create_directories(resolved.output.parent_path());
    fs::ofstream output(resolved.output, std::ios::binary | std::ios::trunc);
    output.write(
        reinterpret_cast<const char *>(response.program.data()),
        static_cast<std::streamsize>(response.program.size()));
    if (!output) {
        std::cerr << "Failed to write GXP: " << resolved.output << '\n';
        return 3;
    }
    std::cout << resolved.output << " (" << response.program.size() << " bytes)\n";
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    CommandLine command;
    if (!parse_command_line(argc, argv, command))
        return argc > 1 ? 2 : (print_usage(), 2);
    if (command.show_help) {
        print_usage();
        return 0;
    }
    try {
        return command.setup ? run_setup(std::move(command)) : run_compile(command);
    } catch (const std::exception &error) {
        std::cerr << "fatal: " << error.what() << '\n';
        return 6;
    }
}
