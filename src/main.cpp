#include "app.hpp"
#ifdef ZML_CARDPUTER_METADATA
#include "bus-metadata.hpp"
#endif

#include <cstdio>
#include <string_view>

namespace {

int report_pahub()
{
    try {
#ifdef ZML_CARDPUTER_METADATA
        std::puts("PaHub v2.1 | LINUX METADATA ONLY | Active access BLOCKED");
        const auto snapshot = zml::linux_bus_snapshot();
#else
        std::puts("PaHub v2.1 | MOCK FIXTURE ONLY | Active access BLOCKED");
        const auto snapshot = zml::fixture_bus_snapshot();
#endif
        const auto report = zml::pahub_preflight(snapshot);
        if (std::fputs(report.c_str(), stdout) != EOF && std::fflush(stdout) == 0) {
            return snapshot.failed ? 1 : 0;
        }
    } catch (...) {
        // A failed Linux snapshot must never fall back to simulated data.
    }
    std::fputs("Report failed. Active access BLOCKED.\n", stderr);
    return 1;
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc == 1) {
        zml::App app(zml::user_config_path(), zml::user_sessions_path());
        return zml::run_platform(app);
    }

    if (argc == 2) {
        const std::string_view option = argv[1];
        if (option == "--help") {
            std::puts("Usage: zero-module-lab [--help | --version | --pahub-preflight]\n"
                      "  --help     Show this help\n"
                      "  --version  Show the application version\n"
                      "  --pahub-preflight  Report metadata only (desktop fixture). Live access blocked.");
            return 0;
        }
        if (option == "--pahub-preflight") {
            return report_pahub();
        }
        if (option == "--version") {
            std::puts("zero-module-lab " ZML_VERSION);
            return 0;
        }
    }

    std::fputs("Invalid arguments. Use --help for usage.\n", stderr);
    return 2;
}
