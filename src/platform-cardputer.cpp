#include "app.hpp"
#include "bus-metadata.hpp"
#include "evdev-keymap.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/signalfd.h>
#include <unistd.h>
#include <thread>
#include <utility>
#include <vector>

namespace zml {
namespace {

struct File {
    explicit File(int fd) : fd(fd) {}
    ~File() { if (fd >= 0) close(fd); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    const int fd;
};

class BusRead {
public:
    ~BusRead()
    {
        if (thread_.joinable()) thread_.join();
        if (event_ >= 0) close(event_);
    }

    int event() const { return event_; }

    bool start()
    {
        if (event_ < 0) event_ = eventfd(0, EFD_CLOEXEC);
        if (event_ < 0) return false;
        try {
            thread_ = std::thread([this] {
                try {
                    result_ = linux_bus_snapshot();
                } catch (...) {
                    result_ = {};
                    result_.failed = true;
                }
                while (eventfd_write(event_, 1) != 0 && errno == EINTR) {}
            });
        } catch (...) {
            return false;
        }
        return true;
    }

    BusSnapshot finish()
    {
        eventfd_t count{};
        int rc;
        do { rc = eventfd_read(event_, &count); } while (rc != 0 && errno == EINTR);
        thread_.join();
        if (rc != 0) result_.failed = true;
        return std::move(result_);
    }

private:
    int event_ = -1;
    BusSnapshot result_;
    std::thread thread_;
};

const char* device_path(const char* override_key, const char* launcher_key, const char* fallback)
{
    const char* user = std::getenv(override_key);
    if (user && *user) {
        return user;
    }
    const char* launcher = std::getenv(launcher_key);
    return launcher && *launcher ? launcher : fallback;
}

bool valid_channel(const fb_bitfield& channel, unsigned bits)
{
    return channel.length > 0 && channel.length <= 16 && channel.msb_right == 0 &&
           channel.offset < bits && channel.length <= bits - channel.offset;
}

std::uint32_t pack_channel(unsigned value, const fb_bitfield& channel)
{
    const auto maximum = (1u << channel.length) - 1;
    return ((value * maximum + 127) / 255) << channel.offset;
}

class Framebuffer {
public:
    bool setup(int fd)
    {
        fb_fix_screeninfo fixed{};
        if (ioctl(fd, FBIOGET_FSCREENINFO, &fixed) != 0 ||
            ioctl(fd, FBIOGET_VSCREENINFO, &format_) != 0) {
            std::perror("Framebuffer information");
            return false;
        }
        const unsigned bits = format_.bits_per_pixel;
        bytes_ = bits / 8;
        stride_ = fixed.line_length;
        const std::uint64_t x_end = (std::uint64_t{format_.xoffset} + width) * bytes_;
        const std::uint64_t y_end = std::uint64_t{format_.yoffset} + height;
        const bool valid_alpha = format_.transp.length == 0 || valid_channel(format_.transp, bits);
        if (format_.xres != width || format_.yres != height ||
            fixed.type != FB_TYPE_PACKED_PIXELS || fixed.visual != FB_VISUAL_TRUECOLOR ||
            format_.nonstd != 0 || format_.grayscale != 0 ||
            (bits != 16 && bits != 24 && bits != 32) ||
            !valid_channel(format_.red, bits) || !valid_channel(format_.green, bits) ||
            !valid_channel(format_.blue, bits) || !valid_alpha ||
            x_end > stride_ || x_end > fixed.smem_len ||
            y_end - 1 > (fixed.smem_len - x_end) / stride_) {
            std::fputs("Expected a 320x170 TrueColor LCD framebuffer (16, 24 or 32 bpp).\n", stderr);
            return false;
        }
        const auto red = pack_channel(255, format_.red);
        const auto green = pack_channel(255, format_.green);
        const auto blue = pack_channel(255, format_.blue);
        alpha_ = format_.transp.length ? pack_channel(255, format_.transp) : 0;
        if ((red & green) || (red & blue) || (green & blue) || ((red | green | blue) & alpha_)) {
            std::fputs("Framebuffer channels overlap.\n", stderr);
            return false;
        }

        original_.resize(width * height * bytes_);
        size_ = fixed.smem_len;
        void* mapping = mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (mapping == MAP_FAILED) {
            std::perror("Framebuffer mapping");
            return false;
        }
        mapped_ = static_cast<std::uint8_t*>(mapping);
        start_ = mapped_ + std::size_t{format_.yoffset} * stride_ + format_.xoffset * bytes_;

        for (int y = 0; y < height; ++y) {
            std::memcpy(original_.data() + y * width * bytes_, start_ + y * stride_, width * bytes_);
        }
        return true;
    }

    ~Framebuffer()
    {
        if (mapped_) {
            for (int y = 0; y < height; ++y) {
                std::memcpy(start_ + y * stride_, original_.data() + y * width * bytes_, width * bytes_);
            }
            munmap(mapped_, size_);
        }
    }

    void present(const Frame& frame) const
    {
        for (int y = 0; y < height; ++y) {
            auto* row = start_ + y * stride_;
            for (int x = 0; x < width; ++x) {
                const auto color = frame[y * width + x];
                const auto pixel = alpha_ | pack_channel((color >> 16) & 255, format_.red) |
                                   pack_channel((color >> 8) & 255, format_.green) |
                                   pack_channel(color & 255, format_.blue);
                std::memcpy(row + x * bytes_, &pixel, bytes_);
            }
        }
    }

private:
    fb_var_screeninfo format_{};
    std::vector<std::uint8_t> original_;
    std::uint8_t* mapped_ = nullptr;
    std::uint8_t* start_ = nullptr;
    std::size_t size_ = 0;
    std::size_t stride_ = 0;
    unsigned bytes_ = 0;
    std::uint32_t alpha_ = 0;
};

int open_keyboard()
{
    const char* path = device_path("ZML_KEYBOARD", "APPLAUNCH_LINUX_KEYBOARD_DEVICE", nullptr);
    if (path) {
        const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            std::perror(path);
        }
        return fd;
    }

    path = "/dev/input/cardputer-zero-internal";
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0 && errno == ENOENT) {
        path = "/dev/input/by-path/platform-3f804000.i2c-event";
        fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    }
    if (fd < 0) {
        std::perror(path);
    }
    return fd;
}

} // namespace

int run_platform(App& app)
{
    const char* path = device_path("ZML_FRAMEBUFFER", "APPLAUNCH_LINUX_FBDEV_DEVICE", "/dev/fb_lcd");
    const File display(open(path, O_RDWR | O_CLOEXEC));
    if (display.fd < 0) {
        std::perror(path);
        return 1;
    }
    const File keyboard(open_keyboard());
    if (keyboard.fd < 0) {
        return 1;
    }
    int input_version;
    if (ioctl(keyboard.fd, EVIOCGVERSION, &input_version) != 0) {
        std::perror("Keyboard device");
        return 1;
    }

    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    struct SignalMask {
        sigset_t previous;
        ~SignalMask() { sigprocmask(SIG_SETMASK, &previous, nullptr); }
    };
    sigset_t previous;
    if (sigprocmask(SIG_BLOCK, &signals, &previous) != 0) {
        std::perror("Block shutdown signals");
        return 1;
    }
    SignalMask mask{previous};
    const File stop(signalfd(-1, &signals, SFD_CLOEXEC));
    if (stop.fd < 0) {
        std::perror("Shutdown signal descriptor");
        return 1;
    }

    BusRead bus;
    Framebuffer framebuffer;
    if (!framebuffer.setup(display.fd)) {
        return 1;
    }
    Frame frame;
    EvdevTextKeys text_keys;
    bool sync_lost = false;
    bool changed = true;
    app.use_device_metadata();
    pollfd descriptors[]{{keyboard.fd, POLLIN, 0}, {stop.fd, POLLIN, 0}, {-1, POLLIN, 0}};
    while (app.screen() != Screen::exit) {
        if (changed) {
            render(app, frame);
            framebuffer.present(frame);
        }
        changed = false;
        if (app.take_bus_request() && !bus.start()) {
            BusSnapshot failed;
            failed.failed = true;
            changed = app.complete_bus_request(std::move(failed));
            continue;
        }
        descriptors[2].fd = bus.event();
        const int ready = poll(descriptors, 3, app.wait_ms());
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            std::perror("Wait for keyboard");
            return 1;
        }
        if (descriptors[1].revents & POLLIN) {
            signalfd_siginfo signal{};
            if (read(stop.fd, &signal, sizeof signal) == sizeof signal) {
                return 0;
            }
            std::perror("Read shutdown signal");
            return 1;
        }
        if (descriptors[2].revents & POLLIN) {
            changed = app.complete_bus_request(bus.finish());
        }
        if (descriptors[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            std::fputs("Cardputer Zero keyboard is unavailable.\n", stderr);
            return 1;
        }
        if (!(descriptors[0].revents & POLLIN)) {
            changed = app.tick() || changed;
            continue;
        }

        input_event events[16];
        const auto bytes = read(keyboard.fd, events, sizeof events);
        if (bytes < 0 && (errno == EAGAIN || errno == EINTR)) {
            changed = app.tick() || changed;
            continue;
        }
        if (bytes < 0) {
            std::perror("Read keyboard");
            return 1;
        }
        if (bytes == 0 || bytes % sizeof(input_event) != 0) {
            std::fputs("Incomplete Cardputer Zero keyboard event.\n", stderr);
            return 1;
        }
        for (std::size_t i = 0; i < static_cast<std::size_t>(bytes) / sizeof(input_event); ++i) {
            const auto& event = events[i];
            if (event.type == EV_SYN && event.code == SYN_DROPPED) {
                text_keys = {};
                sync_lost = true;
            } else if (event.type == EV_SYN && event.code == SYN_REPORT) {
                sync_lost = false;
            } else if (!sync_lost && event.type == EV_KEY) {
                const auto character = text_keys.update(event.code, event.value);
                const Key key = map_evdev_key(event.code);
                if (app.wants_text() && character) {
                    changed = app.accept_text({&character, 1}) || changed;
                } else if ((!app.wants_text() || key == Key::enter || key == Key::back ||
                            key == Key::backspace) &&
                           (event.value == 1 || (event.value == 2 && app.repeats(key)))) {
                    changed = app.dispatch(key) || changed;
                }
            }
        }
        changed = app.tick() || changed;
    }
    return 0;
}

} // namespace zml
