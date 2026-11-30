set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

# Use the compiler's bundled GNU/Linux sysroot and target the CM0 CPU.
set(CMAKE_CXX_COMPILER aarch64-none-linux-gnu-g++)
set(CMAKE_CXX_FLAGS_INIT "-mcpu=cortex-a53")
