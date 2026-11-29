#include "ch12/options.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>

namespace ch12 {

namespace {

unsigned parse_unsigned(std::string_view flag, std::string_view value) {
    try {
        const unsigned long parsed = std::stoul(std::string(value));
        return static_cast<unsigned>(parsed);
    } catch (const std::exception&) {
        throw std::runtime_error("invalid value for " + std::string(flag) + ": '" + std::string(value) + "'");
    }
}

void apply_env_overrides(Options& options) {
    if (const char* iterations = std::getenv("IPC_ITERATIONS")) {
        if (const auto parsed = std::strtoull(iterations, nullptr, 10); parsed > 0) {
            options.iterations = parsed;
        }
    }
    if (const char* warmup = std::getenv("IPC_WARMUP")) {
        // IPC_WARMUP=0 is a legitimate choice (no warmup at all), unlike
        // IPC_ITERATIONS/IPC_RECORD_BYTES where 0 would be nonsensical;
        // strtoull still distinguishes "0" from "unparsable" via endptr.
        char* end = nullptr;
        const auto parsed = std::strtoull(warmup, &end, 10);
        if (end != warmup) {
            options.warmup = parsed;
        }
    }
    if (const char* record_bytes = std::getenv("IPC_RECORD_BYTES")) {
        if (const auto parsed = std::strtoull(record_bytes, nullptr, 10); parsed > 0) {
            options.record_bytes = parsed;
        }
    }
}

}  // namespace

Options parse_options(const std::string& mode, int argc, char** argv) {
    Options options;
    options.mode = mode;

    for (int i = 2; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--dir" && i + 1 < argc) {
            options.dir = std::filesystem::path(argv[++i]);
        } else if (arg == "--cid" && i + 1 < argc) {
            options.cid = parse_unsigned("--cid", argv[++i]);
        } else if (arg == "--port" && i + 1 < argc) {
            options.port = parse_unsigned("--port", argv[++i]);
        } else {
            throw std::runtime_error("unrecognized argument '" + std::string(arg) + "'");
        }
    }

    apply_env_overrides(options);
    return options;
}

}  // namespace ch12
