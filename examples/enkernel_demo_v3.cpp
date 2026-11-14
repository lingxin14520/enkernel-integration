#include "enkernel_kernel.h"

#include <array>
#include <charconv>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string_view>

namespace {

constexpr uint64_t kDefaultBytes = 32;
constexpr size_t kMaxBytes = 256;

void usage(const char* program) {
    std::printf(
        "Usage:\n"
        "  %s                           Connect and test against this process\n"
        "  %s --status                  Test the DFM connection only\n"
        "  %s PID MODULE [OFFSET [BYTES]]\n\n"
        "MODULE is a mapped filename or substring. OFFSET is relative to the\n"
        "base returned by DFM. OFFSET and BYTES accept decimal or 0x-prefixed\n"
        "hexadecimal values. BYTES defaults to 32 and can be 1 through 256.\n",
        program, program, program);
}

bool parse_number(std::string_view text, uint64_t& value, bool allow_hex = false) {
    int base = 10;
    if (allow_hex && text.size() >= 2 && text[0] == '0' &&
        (text[1] == 'x' || text[1] == 'X')) {
        text.remove_prefix(2);
        base = 16;
    }
    if (text.empty())
        return false;
    const char* end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value, base);
    return result.ec == std::errc{} && result.ptr == end;
}

int driver_failure(const char* operation, const enkernel::c_driver& driver, int exit_code) {
    const int error = driver.last_error();
    std::fprintf(stderr, "[FAIL] %s (errno=%d, %s)\n",
                 operation, error, std::strerror(error));
    return exit_code;
}

void hex_dump(uintptr_t address, const uint8_t* bytes, size_t count) {
    for (size_t row = 0; row < count; row += 16) {
        std::printf("  0x%016" PRIxPTR "  ", address + row);
        for (size_t col = 0; col < 16; ++col) {
            if (row + col < count)
                std::printf("%02x ", static_cast<unsigned>(bytes[row + col]));
            else
                std::fputs("   ", stdout);
        }
        std::fputs(" |", stdout);
        for (size_t col = 0; col < 16 && row + col < count; ++col) {
            const unsigned ch = bytes[row + col];
            std::putchar(ch >= 32 && ch <= 126 ? static_cast<int>(ch) : '.');
        }
        std::puts("|");
    }
}

int test_self_marker(enkernel::c_driver& driver) {
    constexpr uint64_t expected = 0x1122334455667788ULL;
    alignas(64) volatile uint64_t marker = expected;
    const uintptr_t address = reinterpret_cast<uintptr_t>(&marker);
    const uint64_t local = marker;
    if (local != expected) {
        std::fprintf(stderr, "[FAIL] Local marker at 0x%016" PRIxPTR
                     ": expected=0x%016" PRIx64 " actual=0x%016" PRIx64 "\n",
                     address, expected, local);
        return 6;
    }

    uint64_t actual = ~expected;
    if (!driver.read(address, actual))
        return driver_failure("Read self marker via READ_CACHE", driver, 5);
    const bool matches = actual == expected;
    std::printf("[%s] Self marker via READ_CACHE at 0x%016" PRIxPTR
                ": expected=0x%016" PRIx64 " actual=0x%016" PRIx64 "\n",
                matches ? "OK" : "FAIL", address, expected, actual);
    if (!matches)
        return 6;
    std::puts("[OK] Self-test passed with READ_CACHE");
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && (std::strcmp(argv[1], "--help") == 0 ||
                      std::strcmp(argv[1], "-h") == 0)) {
        usage(argv[0]);
        return 0;
    }

    const bool self_test = argc == 1;
    const bool status_only = argc == 2 && std::strcmp(argv[1], "--status") == 0;
    uint64_t offset = 0;
    uint64_t byte_count = kDefaultBytes;
    pid_t pid = ::getpid();
    const char* module = nullptr;
    std::array<char, 4096> executable{};

    if (self_test) {
        const ssize_t length = ::readlink("/proc/self/exe", executable.data(),
                                         executable.size() - 1);
        if (length <= 0 || static_cast<size_t>(length) == executable.size() - 1) {
            std::fputs("[FAIL] Cannot determine the current executable's filename\n", stderr);
            return 4;
        }
        const char* slash = std::strrchr(executable.data(), '/');
        module = slash ? slash + 1 : executable.data();
    } else if (!status_only) {
        uint64_t parsed_pid = 0;
        if (argc < 3 || argc > 5 ||
            !parse_number(argv[1], parsed_pid) || parsed_pid == 0 ||
            parsed_pid > static_cast<uint64_t>(std::numeric_limits<int32_t>::max()) ||
            argv[2][0] == '\0' ||
            (argc >= 4 && !parse_number(argv[3], offset, true)) ||
            (argc == 5 && !parse_number(argv[4], byte_count, true)) ||
            byte_count == 0 || byte_count > kMaxBytes) {
            usage(argv[0]);
            return 2;
        }
        pid = static_cast<pid_t>(parsed_pid);
        module = argv[2];
    }

    enkernel::c_driver driver;
    if (!driver.Probe())
        return driver_failure("DFM connection. Run dfm_loader first", driver, 3);
    std::printf("[OK] DFM connection: fd=%d\n", driver.fd_handle());
    if (status_only)
        return 0;

    if (!driver.initialize(pid))
        return driver_failure("Set target PID", driver, 3);

    uint64_t base = 0;
    uint64_t span = 0;
    if (!driver.get_module_base(module, base, span))
        return driver_failure("Module lookup", driver, 4);
    std::printf("[OK] Module: pid=%d name=%s base=0x%016" PRIx64 " span=0x%" PRIx64 "\n",
                static_cast<int>(pid), module, base, span);

    if (offset >= span || byte_count > span - offset ||
        offset > UINTPTR_MAX - base || byte_count > UINTPTR_MAX - (base + offset)) {
        std::fputs("[FAIL] Requested range is outside the module span or overflows\n", stderr);
        return 5;
    }
    const auto address = static_cast<uintptr_t>(base + offset);
    const auto count = static_cast<size_t>(byte_count);
    std::array<uint8_t, kMaxBytes> bytes{};
    if (!driver.read(address, bytes.data(), count))
        return driver_failure("Read target memory", driver, 5);
    std::printf("[OK] Read %zu bytes via READ_CACHE at 0x%016" PRIxPTR "\n", count, address);
    hex_dump(address, bytes.data(), count);

    if (count >= 4 && std::memcmp(bytes.data(), "\x7f" "ELF", 4) == 0) {
        std::puts("[OK] ELF magic at the requested address");
    } else if (self_test) {
        std::fputs("[FAIL] Expected ELF magic at the self module base\n", stderr);
        return 6;
    }

    return self_test ? test_self_marker(driver) : 0;
}
