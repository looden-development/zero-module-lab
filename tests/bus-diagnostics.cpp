#include "app.hpp"
#include "bus-metadata.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <unistd.h>

namespace {

using namespace zml;
namespace fs = std::filesystem;
constexpr std::string_view registry = "/sys/bus/i2c/devices";
constexpr std::string_view platform = "/sys/devices/platform";
constexpr std::string_view compatible = "/sys/firmware/devicetree/base/compatible";

void check(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

struct Fixture {
    fs::path root;

    Fixture()
    {
        auto name = (fs::temp_directory_path() / "zml-bus-XXXXXX").string();
        check(mkdtemp(name.data()) != nullptr, "Create synthetic metadata root");
        root = name;
        fs::create_directories(path(registry));
        fs::create_directories(path("/dev"));
    }

    ~Fixture()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    fs::path path(std::string_view name) const { return root / name.substr(1); }

    void file(std::string_view name, std::string_view contents)
    {
        const auto dest = path(name);
        fs::create_directories(dest.parent_path());
        std::ofstream output(dest, std::ios::binary);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        check(output.good(), "Write fixture file");
    }

    void link(std::string_view name, std::string_view target)
    {
        const auto dest = path(name);
        fs::create_directories(dest.parent_path());
        fs::remove(dest);
        fs::create_symlink(path(target).lexically_relative(dest.parent_path()), dest);
    }

    std::string bus(unsigned id, std::string_view parent, std::string_view name)
    {
        const auto entry = "i2c-" + std::to_string(id);
        const auto dest = std::string(parent) + '/' + entry;
        file(dest + "/name", name);
        link(std::string(registry) + '/' + entry, dest);
        link(dest + "/device", parent);
        return dest;
    }

    std::string client(std::string_view entry, std::string_view bus_path, std::string_view name,
                       std::string_view driver = {})
    {
        const auto dest = std::string(bus_path) + '/' + std::string(entry);
        file(dest + "/name", name);
        link(std::string(registry) + '/' + std::string(entry), dest);
        if (!driver.empty()) {
            const auto directory = "/sys/bus/i2c/drivers/" + std::string(driver);
            fs::create_directories(path(directory));
            link(dest + "/driver", directory);
        }
        return dest;
    }

    void mux(std::string_view adapter, std::string_view device, unsigned channel)
    {
        link(std::string(adapter) + "/mux_device", device);
        link(std::string(device) + "/channel-" + std::to_string(channel), adapter);
    }
};

bool begins(std::string_view path, std::string_view prefix)
{
    return path.substr(0, prefix.size()) == prefix;
}

bool ends(std::string_view path, std::string_view suffix)
{
    return path.size() >= suffix.size() && path.substr(path.size() - suffix.size()) == suffix;
}

class AuditedFs final : public MetadataFs {
public:
    explicit AuditedFs(Fixture& fixture) : fixture(fixture), fs(fixture.root) {}

    MetaEntries entries(const std::string& path, std::size_t limit) override
    {
        check((path == registry || path == "/dev" || begins(path, "/sys/devices/platform/")) &&
              limit <= 512, "Only bounded entry enumeration");
        if (path == unreadable) return {MetaState::unreadable, {}};
        return fs.entries(path, limit);
    }

    MetaText resolve(const std::string& path, bool require_link) override
    {
        check((begins(path, "/sys/bus/i2c/devices/") && require_link) ||
              (begins(path, "/sys/devices/platform/") && require_link &&
               (ends(path, "/of_node") || ends(path, "/device") || ends(path, "/mux_device") ||
                ends(path, "/subsystem") || ends(path, "/driver") ||
                path.find("/channel-") != std::string::npos)) ||
              (begins(path, "/sys/class/leds/") && !require_link),
              "Only reviewed static links and LED directory existence");
        if (path == unreadable) return {MetaState::unreadable, {}};
        return fs.resolve(path, require_link);
    }

    MetaText read_static(const std::string& path) override
    {
        check(path == compatible || (begins(path, "/sys/devices/platform/") && ends(path, "/name")),
              "Only registered I2C names and compatible may be read");
        ++reads;
        if (path == unreadable) return {MetaState::unreadable, {}};
        if (path == disappear_when) {
            fs::remove(fixture.path(remove_link));
        }
        return fs.read_static(path);
    }

    BusNode inspect_node(const std::string& name) override
    {
        check(begins(name, "i2c-") || begins(name, "spidev") ||
              begins(name, "ttyAMA") || begins(name, "ttyS") || name == "serial0" || name == "serial1",
              "Only approved node names reach stat/access");
        if (name == "i2c-1" || name == "spidev2.1" || name == "ttyAMA2") {
            return {name, MetaState::known, {}, NodeAccess::allowed, NodeAccess::denied};
        }
        if (name == "i2c-2") return {name, MetaState::unreadable, {}, NodeAccess::unknown, NodeAccess::unknown};
        return fs.inspect_node(name);
    }

    Fixture& fixture;
    LinuxMetadataFs fs;
    unsigned reads = 0;
    std::string unreadable, disappear_when, remove_link;
};

struct Reference {
    Fixture fixture;
    std::string one, two, ten, eleven, zero, mux;

    Reference()
    {
        eleven = fixture.bus(11, "/sys/devices/platform/soc/3f205000.i2c", "bcm2835\n");
        mux = "/sys/devices/platform/i2c0mux";
        zero = fixture.bus(0, eleven, "i2c-11-mux (chan_id 99)\n");
        ten = fixture.bus(10, eleven, "i2c-11-mux (chan_id 99)\n");
        fixture.mux(zero, mux, 0);
        fixture.mux(ten, mux, 1);
        fs::create_directories(fixture.path("/sys/bus/platform"));
        fixture.link(mux + "/subsystem", "/sys/bus/platform");
        one = fixture.bus(1, "/sys/devices/platform/soc/3f804000.i2c", "bcm2835\n");
        two = fixture.bus(2, "/sys/devices/platform/soc/3f805000.i2c", "bcm2835\n");
        for (const auto& entry : std::array<std::pair<std::string, std::string>, 3>{
                 std::pair{one, "i2c@7e804000"}, {two, "i2c@7e805000"}, {eleven, "i2c@7e205000"}}) {
            const auto dest = "/sys/firmware/devicetree/base/soc/" + entry.second;
            fs::create_directories(fixture.path(dest));
            fixture.link(entry.first + "/of_node", dest);
        }
        static constexpr char compatibles[] = "raspberrypi,0-compute-module\0brcm,bcm2837";
        fixture.file(compatible, {compatibles, sizeof compatibles});
        fixture.client("1-0068", one, "bmi270\n", "bmi270_i2c");
        fixture.client("1-0010", one, "es8390\n", "es8389");
        fixture.client("1-0055", one, "bq27220\n", "bq27xxx-battery");
        fixture.client("1-0034", one, "tca8418c\n", "tca8418_keypad");
        fixture.client("1-004f", one, "m5ioe1\n", "m5ioe1-gpio");
        fixture.client("1-0032", one, "rx8130\n", "rtc-ds1307");
        fixture.client("10-0010", ten, "identity-unconfirmed\n");
        const std::string led = "/sys/devices/platform/leds/grove_5v_out";
        fixture.file(led + "/brightness", "DO NOT READ");
        fixture.link("/sys/class/leds/grove_5v_out", led);
    }
};

void pahub_report()
{
    auto data = fixture_bus_snapshot();
    auto& bus = data.adapters[1];
    const auto report = pahub_preflight(data);
    check(report.find("read=allowed write=allowed") != std::string::npos &&
          report.find("0x70  not listed  (hub default, ENV-III QMP6988)") != std::string::npos &&
          report.find("0x76  not listed  (ENV-II BMP280)") != std::string::npos &&
          report.find("No address is proven free") != std::string::npos &&
          report.find("electrical safety unverified") != std::string::npos,
          "The fixture cannot confirm compatibility, a DIP setting or an unused address");

    data.adapters[0].clients.push_back({0x70, {}, {}});
    bus.clients.push_back({0xa070, {}, {}});
    check(pahub_preflight(data).find("0x70  not listed") != std::string::npos,
          "Do not alias other adapters or ten-bit registrations");
    for (unsigned address = 0x70; address <= 0x77; ++address) {
        bus.clients.push_back({address, {MetaState::known, "fake\nINJECT"}, {MetaState::missing, {}}});
        const auto conflict = pahub_preflight(data);
        check(conflict.find(format_address(address) + "  REGISTERED - conflict") != std::string::npos &&
              conflict.find("INJECT") == std::string::npos,
              "Every direct registration counts even without a driver. Never echo metadata text");
        bus.clients.pop_back();
    }
    bus.clients.push_back({0x76, {}, {}});
    data.i2c_partial = true;
    const auto incomplete = pahub_preflight(data);
    check(incomplete.find("0x76  REGISTERED - conflict") != std::string::npos &&
          incomplete.find("0x70  UNKNOWN") != std::string::npos &&
          incomplete.find("not listed") == std::string::npos, "Partial evidence preserves positive conflicts");
    data.i2c_partial = false;
    data.i2c = MetaState::limited;
    check(pahub_preflight(data).find("0x77  UNKNOWN") != std::string::npos, "Inventory limit");
    bus.shared_cardputer_bus = false;
    check(pahub_preflight(data).find("0x70") == std::string::npos, "No route inferred from bus number");
    data.adapters.clear();
    check(pahub_preflight(data).find("unconfirmed") != std::string::npos, "Missing shared bus");
    data.failed = true;
    check(pahub_preflight(data).find("Snapshot failed") == 0, "Never reuse evidence on failure");
}

void reference_topology()
{
    Reference reference;
    AuditedFs fs(reference.fixture);
    const auto data = collect_bus_snapshot(fs);
    check(data.i2c == MetaState::known && data.i2c_partial && data.adapters.size() == 5,
          "Owner reference topology");
    const auto& b = data.adapters;
    check(b[0].number == 0 && b[1].number == 1 && b[2].number == 2 &&
          b[3].number == 10 && b[4].number == 11, "Numeric adapter ordering");
    check(b[0].parent.known() && b[0].parent.value == 11 && b[0].channel.known() &&
          b[0].channel.value == 0 && b[3].channel.value == 1 &&
          b[3].mux.value == "Platform i2c0mux", "Read explicit platform mux links, ignore chan_id in raw name");
    check(b[1].shared_cardputer_bus && !b[2].shared_cardputer_bus &&
          b[1].controller.value == "i2c@7e804000", "Require platform and route evidence");
    const auto& clients = b[1].clients;
    check(clients.size() == 6 && clients.front().address_code == 0x10 &&
          clients.back().address_code == 0x68 && clients[1].driver.value == "rtc-ds1307",
          "Registered clients in numeric order");
    check(b[3].clients.size() == 1 && b[3].clients.front().address_code == 0x10 &&
          b[3].clients.front().driver.state == MetaState::missing &&
          internal_client_label(b[3], b[3].clients.front()).empty(),
          "Separate address spaces, unbound driver and unknown physical identity");
    check(internal_client_label(b[1], clients[2]) == "Built-in keyboard", "Board-specific identity annotation");
    check(b[0].node.state == MetaState::missing && b[1].node.read == NodeAccess::allowed &&
          b[1].node.write == NodeAccess::denied && b[2].node.state == MetaState::unreadable,
          "Separate node presence from caller permissions");
    check(data.controls[0] == MetaState::missing && data.controls[1] == MetaState::known && fs.reads == 13,
          "Only I2C names and board compatible read as file data");
    check(fs.fs.read_static("/sys/devices/platform/leds/grove_5v_out/brightness").state ==
          MetaState::inconsistent, "Linux reader rejects LED getter even if path exists");

    const auto report = pahub_preflight(data);
    check(report.find("read=allowed write=denied") != std::string::npos &&
          report.find("grove_fun=Missing, grove_5v_out=Available") != std::string::npos &&
          report.find("0x70  UNKNOWN") != std::string::npos && fs.reads == 13,
          "Report permissions, path existence and partial registry without extra reads");

    reference.fixture.link(reference.one + "/of_node", reference.two);
    const auto no_route = collect_bus_snapshot(fs);
    check(!no_route.adapters[1].shared_cardputer_bus &&
          no_route.adapters[1].controller.state == MetaState::inconsistent,
          "Numbers and client names alone do not establish Cardputer routing");
}

void malformed_and_disappearing()
{
    Reference reference;
    auto& tree = reference.fixture;
    const auto mux = tree.client("1-0071", reference.one, "pca9548\n", "pca954x");
    const auto bus = tree.bus(15, reference.one, "unrelated name\n");
    tree.mux(bus, mux, 4);
    tree.client("1-a155", reference.one, "ten-bit fixture\n");
    const auto unsupported = tree.client("1-1044", reference.one, "encoded\n");
    tree.link(unsupported + "/driver", unsupported + "/driver");
    const auto gone = tree.client("1-0044", reference.one, "will disappear\n");
    tree.link("/sys/bus/i2c/devices/i2c-a", reference.two);
    tree.link("/sys/bus/i2c/devices/1-zzff", gone);
    tree.link("/sys/bus/i2c/devices/i2c-30", "/sys/devices/platform/missing");
    tree.link("/dev/serial1", "/dev/serial1");
    tree.file("/dev/spidev10.1", "regular file fixture");
    tree.file("/dev/spidev2.1", "instrumented node");
    tree.file("/dev/ttyAMA2", "instrumented node");
    tree.file("/dev/ttyS10", "regular file fixture");
    tree.file("/dev/ttyS2", "regular file fixture");
    tree.file("/dev/ttyAMA-invalid", "ignored");
    AuditedFs fs(tree);
    fs.disappear_when = gone + "/name";
    fs.remove_link = "/sys/bus/i2c/devices/1-0044";
    const auto data = collect_bus_snapshot(fs);
    const auto& a = data.adapters[1];
    check(data.i2c_partial && data.dev_partial && data.adapters.size() == 6, "Malformed and disappearing entries are bounded");
    check(data.adapters.back().parent.value == 1 && data.adapters.back().mux.value == "1-0071" &&
          data.adapters.back().channel.value == 4, "Explicit I2C-client mux and channel");
    check(std::none_of(a.clients.begin(), a.clients.end(), [](const auto& c) { return c.address_code == 0x44; }),
          "Vanished client cannot look registered or unbound");
    check(format_address(a.clients.back().address_code) == "0x155 (10b)" &&
          address_kind(a.clients[a.clients.size()-2].address_code) == AddressKind::unsupported &&
          a.clients[a.clients.size()-2].driver.state == MetaState::inconsistent,
          "10-bit encoding, unsupported code and cyclic driver link");
    check(data.spi.size() == 2 && data.spi.front().name == "spidev2.1" &&
          data.spi.back().state == MetaState::inconsistent, "Numeric SPI sorting and reject regular files");
    check(data.uart.size() == 4 && data.uart[1].name == "ttyS2" && data.uart[2].name == "ttyS10" &&
          data.uart.back().state == MetaState::inconsistent, "Numeric UART sorting, cyclic alias");

    tree.link(reference.zero + "/device", reference.ten);
    tree.link(reference.ten + "/device", reference.zero);
    tree.link(reference.mux + "/channel-0", "/sys/devices/platform/absent");
    const auto cycle = collect_bus_snapshot(fs);
    check(cycle.adapters[0].parent.state == MetaState::inconsistent &&
          cycle.adapters[3].parent.state == MetaState::inconsistent, "Reject logical parent cycles");

    tree.link(reference.zero + "/device", reference.eleven);
    fs.disappear_when = reference.eleven + "/name";
    fs.remove_link = "/sys/bus/i2c/devices/i2c-11";
    const auto lost_parent = collect_bus_snapshot(fs);
    check(std::none_of(lost_parent.adapters.begin(), lost_parent.adapters.end(),
                       [](const auto& entry) { return entry.number == 11; }) &&
          lost_parent.adapters.front().parent.state == MetaState::inconsistent,
          "A disappearing adapter cannot survive as a confirmed parent");

    tree.link(reference.one + "/name", unsupported + "/name");
    check(fs.fs.read_static(reference.one + "/name").state == MetaState::inconsistent,
          "Reject scope escape even within a name read");
}

void bounds_and_states()
{
    Fixture tree;
    const auto one = tree.bus(1, "/sys/devices/platform/controller", std::string(257, 'x'));
    for (unsigned i = 0; i < bus_adapter_limit + 5; ++i) {
        tree.bus(i + 10, "/sys/devices/platform/controller", "bounded\n");
    }
    for (unsigned i = 0; i < bus_client_limit + 5; ++i) {
        char entry[16];
        std::snprintf(entry, sizeof entry, "1-%04x", 0xa000 + i);
        tree.client(entry, one, "bounded\n");
    }
    for (unsigned i = 0; i < bus_node_limit + 5; ++i) {
        tree.file("/dev/spidev" + std::to_string(i) + ".0", "");
    }
    AuditedFs fs(tree);
    const auto data = collect_bus_snapshot(fs);
    check(data.i2c_partial && data.dev_partial && data.adapters.size() == bus_adapter_limit &&
          data.adapters.front().clients.size() == bus_client_limit && data.spi.size() == bus_node_limit &&
          data.adapters.front().name.state == MetaState::limited, "Hard caps on snapshot sizes and names");
    for (unsigned i = 0; i < 520; ++i) {
        tree.file(std::string(registry) + "/junk" + std::to_string(i), "");
    }
    check(collect_bus_snapshot(fs).i2c == MetaState::limited, "Bound decoded directory enumeration");
    fs.unreadable = std::string(registry);
    check(collect_bus_snapshot(fs).i2c == MetaState::unreadable, "Unreadable inventory");
    fs.unreadable.clear();
    fs::remove_all(tree.path(registry));
    check(collect_bus_snapshot(fs).i2c == MetaState::missing, "Missing inventory is not an empty scan");
    fs::create_directories(tree.path(registry));
    check(collect_bus_snapshot(fs).i2c == MetaState::known && collect_bus_snapshot(fs).adapters.empty(),
          "Known empty inventory");
}

int calls = 0;
BusSnapshot counted_fixture()
{
    ++calls;
    return fixture_bus_snapshot();
}

void navigation()
{
    App app({}, MockEnvTransport::Scenario::normal, counted_fixture);
    check(app.dispatch(Key::three) && app.diagnostics().mock() && calls == 0, "Opening is inert and MOCK");
    check(!app.repeats(Key::left) && app.repeats(Key::down), "Refresh has no key repeat");
    check(app.dispatch(Key::left) && calls == 1, "Manual refresh calls provider once");
    check(!app.tick() && app.wait_ms() == -1 && calls == 1, "No diagnostic poll or periodic read");

    App device({});
    device.use_device_metadata();
    check(device.dispatch(Key::three) && !device.diagnostics().mock(), "Device display is metadata-only");
    check(device.dispatch(Key::left) && device.take_bus_request() &&
          !device.take_bus_request() && !device.dispatch(Key::left), "One in-flight device request");
    check(device.dispatch(Key::enter) && device.dispatch(Key::back) && device.dispatch(Key::back),
          "Navigation and leaving stay responsive during refresh");
    check(!device.complete_bus_request(fixture_bus_snapshot()) && device.screen() == Screen::home,
          "Completion off the diagnostics screen does not redraw it");

    BusView view;
    auto data = fixture_bus_snapshot();
    view.enter();
    view.complete(data);
    check(view.open() && view.move(1) && view.open() && view.adapter()->number == 1,
          "Adapter selection for refresh");
    check(view.open() && view.move(1) && view.open() && view.client()->address_code == 0x32,
          "Client detail selection for refresh");
    data.adapters.erase(data.adapters.begin());
    data.adapters[0].clients.erase(data.adapters[0].clients.begin());
    view.complete(data);
    check(view.page() == BusPage::client && view.adapter()->number == 1 &&
          view.client()->address_code == 0x32, "Preserve selection by numeric identity");
    data.adapters[0].clients.erase(data.adapters[0].clients.begin());
    view.complete(data);
    check(view.page() == BusPage::clients && view.selection() == 0, "Disappearing client returns to list");
    data.adapters.erase(data.adapters.begin());
    view.complete(data);
    check(view.page() == BusPage::adapters && view.selection() == 0, "Disappearing adapter returns to list");
}

} // namespace

int main()
{
    reference_topology();
    pahub_report();
    malformed_and_disappearing();
    bounds_and_states();
    navigation();
}
