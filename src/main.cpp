#include "app.hpp"

#include <cstdio>
#include <string_view>

int main(int argc, char* argv[])
{
    if (argc == 1) {
        zml::App app(zml::user_config_path(), zml::user_sessions_path());
        return zml::run_platform(app);
    }

    if (argc == 2) {
        const std::string_view option = argv[1];
        if (option == "--help") {
            std::puts("Usage: zero-module-lab [--help | --version]\n"
                      "  --help     Show this help\n"
                      "  --version  Show the application version");
            return 0;
        }
        if (option == "--version") {
            std::puts("zero-module-lab " ZML_VERSION);
            return 0;
        }
    }

    std::fputs("Invalid arguments. Use --help for usage.\n", stderr);
    return 2;
}
