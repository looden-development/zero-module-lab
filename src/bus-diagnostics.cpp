#include "bus-diagnostics.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace zml {
namespace {

constexpr std::array category_pages{BusPage::adapters, BusPage::spi, BusPage::uart, BusPage::ports};

template <typename Items, typename Key>
std::size_t preserve(const Items& items, std::size_t old_index, const Key& key)
{
    if (items.empty()) {
        return 0;
    }
    const auto found = std::find_if(items.begin(), items.end(), key);
    return found == items.end() ? std::min(old_index, items.size() - 1) :
                                   static_cast<std::size_t>(found - items.begin());
}

} // namespace

AddressKind address_kind(unsigned code)
{
    if (code <= 0x7f) {
        return AddressKind::seven_bit;
    }
    return code >= 0xa000 && code <= 0xa3ff ? AddressKind::ten_bit : AddressKind::unsupported;
}

std::string format_address(unsigned code)
{
    char output[24];
    switch (address_kind(code)) {
    case AddressKind::seven_bit: std::snprintf(output, sizeof output, "0x%02X", code); break;
    case AddressKind::ten_bit: std::snprintf(output, sizeof output, "0x%03X (10b)", code & 0x3ff); break;
    case AddressKind::unsupported: std::snprintf(output, sizeof output, "0x%04X (?)", code); break;
    }
    return output;
}

std::string_view internal_client_label(const BusAdapter& adapter, const BusClient& client)
{
    if (!adapter.shared_cardputer_bus || !client.name.known()) {
        return {};
    }
    struct Internal {
        unsigned address;
        std::string_view kernel_name, label;
    };
    constexpr Internal internals[]{
        {0x10, "es8390", "Internal audio codec"},
        {0x32, "rx8130", "Internal RTC"},
        {0x34, "tca8418c", "Built-in keyboard"},
        {0x4f, "m5ioe1", "Internal I/O expander"},
        {0x55, "bq27220", "Battery fuel gauge"},
        {0x68, "bmi270", "Internal IMU"},
    };
    for (const auto& entry : internals) {
        if (client.address_code == entry.address && client.name.value == entry.kernel_name) {
            return entry.label;
        }
    }
    return {};
}

std::string_view metadata_label(MetaState state)
{
    switch (state) {
    case MetaState::known: return "Available";
    case MetaState::missing: return "Missing";
    case MetaState::unreadable: return "Unreadable";
    case MetaState::unsupported: return "Unsupported";
    case MetaState::inconsistent: return "Inconsistent";
    case MetaState::limited: return "Limit reached";
    }
    return "Unknown";
}

std::string pahub_preflight(const BusSnapshot& snapshot)
{
    if (snapshot.failed) return "Snapshot failed. No registration evidence.\n";

    std::string report = "Empty hub plan only. No bus transactions.\n";
    report += "Grove mode, power, DIP address and electrical safety unverified.\n";
    report += "I2C registry: ";
    report += metadata_label(snapshot.i2c);
    if (snapshot.i2c_partial) report += " (partial)";
    report += "\nGrove control paths only: ";
    for (std::size_t i = 0; i < 2; ++i) {
        report += port_controls[i];
        report += '=';
        report += metadata_label(snapshot.controls[i]);
        report += i == 0 ? ", " : "\n";
    }

    const BusAdapter* bus = nullptr;
    for (const auto& adapter : snapshot.adapters) {
        if (adapter.number != 1) continue;
        if (bus) return report + "Duplicate i2c-1. Cannot assess registrations.\n";
        bus = &adapter;
    }
    if (!bus || !bus->shared_cardputer_bus) {
        return report + "Cardputer Zero shared i2c-1 unconfirmed. Cannot assess registrations.\n";
    }

    const auto access = [](NodeAccess value) {
        if (value == NodeAccess::allowed) return "allowed";
        if (value == NodeAccess::denied) return "denied";
        return "unknown";
    };
    report += "Shared i2c-1 node: ";
    report += metadata_label(bus->node.state);
    if (bus->node.state == MetaState::known) {
        report += std::string(" read=") + access(bus->node.read) + " write=" + access(bus->node.write);
    }
    report += "\nDirect i2c-1 registrations only. No address is proven free.\n";
    report += "Observed:";
    for (const auto& client : bus->clients) report += " " + format_address(client.address_code);
    report += "\nPaHub candidates (7-bit):\n";
    for (unsigned address = 0x70; address <= 0x77; ++address) {
        const bool registered = std::any_of(bus->clients.begin(), bus->clients.end(),
            [address](const BusClient& c) { return c.address_code == address; });
        report += "  " + format_address(address) + "  ";
        if (registered) report += "REGISTERED - conflict";
        else if (snapshot.i2c_partial || snapshot.i2c != MetaState::known) report += "UNKNOWN";
        else report += "not listed";
        if (address == 0x70) report += "  (hub default, ENV-III QMP6988)";
        if (address == 0x76) report += "  (ENV-II BMP280)";
        report += '\n';
    }
    return report;
}

BusSnapshot fixture_bus_snapshot()
{
    const auto known = [](const char* text) -> MetaText { return {MetaState::known, text}; };
    BusSnapshot result;
    result.i2c = result.dev = MetaState::known;
    result.controls.fill(MetaState::known);
    for (unsigned number : {0, 1, 2, 10, 11}) {
        BusAdapter adapter;
        adapter.number = number;
        adapter.node = {"i2c-" + std::to_string(number), MetaState::known, {},
                        NodeAccess::allowed, NodeAccess::allowed};
        if (number == 0 || number == 10) {
            adapter.name = known(number == 0 ? "i2c-11-mux (chan_id 0)" : "i2c-11-mux (chan_id 1)");
            adapter.parent = {MetaState::known, 11};
            adapter.mux = known("Platform mux");
            adapter.channel = {MetaState::known, number == 0 ? 0u : 1u};
        } else {
            adapter.name = known("bcm2835");
            adapter.controller = known(number == 1 ? "i2c@7e804000" :
                                       number == 2 ? "i2c@7e805000" : "i2c@7e205000");
        }
        if (number == 1) {
            adapter.shared_cardputer_bus = true;
            adapter.clients = {
                {0x10, known("es8390"), known("es8389")},
                {0x32, known("rx8130"), known("rtc-ds1307")},
                {0x34, known("tca8418c"), known("tca8418_keypad")},
                {0x4f, known("m5ioe1"), known("m5ioe1-gpio")},
                {0x55, known("bq27220"), known("bq27xxx-battery")},
                {0x68, known("bmi270"), known("bmi270_i2c")},
            };
        } else if (number == 10) {
            adapter.clients.push_back({0x10, {MetaState::unsupported, {}}, {MetaState::unsupported, {}}});
        }
        result.adapters.push_back(std::move(adapter));
    }
    result.spi.push_back({"spidev0.0", MetaState::known, {}, NodeAccess::allowed, NodeAccess::denied});
    result.uart.push_back({"ttyAMA0", MetaState::known, {}, NodeAccess::denied, NodeAccess::denied});
    result.uart.push_back({"serial0", MetaState::known, known("ttyAMA0"), NodeAccess::denied, NodeAccess::denied});
    return result;
}

void BusView::enter()
{
    page_ = BusPage::overview;
    selection_ = category_ = 0;
}

const BusAdapter* BusView::adapter() const
{
    return snapshot_ && adapter_index_ < snapshot_->adapters.size() ?
        &snapshot_->adapters[adapter_index_] : nullptr;
}

const BusClient* BusView::client() const
{
    const auto* bus = adapter();
    return bus && client_index_ < bus->clients.size() ? &bus->clients[client_index_] : nullptr;
}

const std::vector<BusNode>* BusView::nodes() const
{
    if (!snapshot_) {
        return nullptr;
    }
    switch (page_) {
    case BusPage::spi: case BusPage::spi_node: return &snapshot_->spi;
    case BusPage::uart: case BusPage::uart_node: return &snapshot_->uart;
    default: return nullptr;
    }
}

const BusNode* BusView::node() const
{
    const auto* list = nodes();
    return list && selection_ < list->size() ? &(*list)[selection_] : nullptr;
}

std::size_t BusView::count() const
{
    switch (page_) {
    case BusPage::overview: return category_pages.size();
    case BusPage::adapters: return snapshot_ ? snapshot_->adapters.size() : 0;
    case BusPage::clients: return adapter() ? adapter()->clients.size() : 0;
    case BusPage::spi:
    case BusPage::uart: return nodes() ? nodes()->size() : 0;
    default: return 0;
    }
}

bool BusView::move(int direction)
{
    const auto size = count();
    if (!size) {
        return false;
    }
    const auto next = std::clamp(static_cast<int>(selection_) + direction, 0,
                                 static_cast<int>(size) - 1);
    return std::exchange(selection_, static_cast<std::size_t>(next)) != static_cast<std::size_t>(next);
}

bool BusView::open()
{
    switch (page_) {
    case BusPage::overview:
        category_ = selection_;
        page_ = category_pages[category_];
        selection_ = 0;
        return true;
    case BusPage::adapters:
        if (!count()) return false;
        adapter_index_ = selection_;
        client_index_ = 0;
        page_ = BusPage::adapter;
        return true;
    case BusPage::adapter:
        page_ = BusPage::clients;
        selection_ = client_index_;
        return true;
    case BusPage::clients:
        if (!count()) return false;
        client_index_ = selection_;
        page_ = BusPage::client;
        return true;
    case BusPage::spi:
    case BusPage::uart:
        if (!count()) return false;
        page_ = page_ == BusPage::spi ? BusPage::spi_node : BusPage::uart_node;
        return true;
    case BusPage::ports:
        page_ = BusPage::controls;
        return true;
    default: return false;
    }
}

bool BusView::back()
{
    switch (page_) {
    case BusPage::overview: return false;
    case BusPage::client:
        page_ = BusPage::clients;
        selection_ = client_index_;
        break;
    case BusPage::clients:
        client_index_ = selection_;
        page_ = BusPage::adapter;
        break;
    case BusPage::adapter:
        page_ = BusPage::adapters;
        selection_ = adapter_index_;
        break;
    case BusPage::spi_node: page_ = BusPage::spi; break;
    case BusPage::uart_node: page_ = BusPage::uart; break;
    case BusPage::controls: page_ = BusPage::ports; break;
    default:
        page_ = BusPage::overview;
        selection_ = category_;
        break;
    }
    return true;
}

bool BusView::request_refresh()
{
    if (pending_) {
        return false;
    }
    pending_ = queued_ = true;
    return true;
}

bool BusView::take_request()
{
    return std::exchange(queued_, false);
}

void BusView::complete(BusSnapshot snapshot)
{
    pending_ = queued_ = false;
    const bool i2c_page = page_ == BusPage::adapters || page_ == BusPage::adapter ||
                           page_ == BusPage::clients || page_ == BusPage::client;
    if (i2c_page) {
        const auto index = page_ == BusPage::adapters ? selection_ : adapter_index_;
        const auto* old = snapshot_ && index < snapshot_->adapters.size() ?
            &snapshot_->adapters[index] : nullptr;
        const auto matches = [&](const BusAdapter& entry) { return old && entry.number == old->number; };
        adapter_index_ = preserve(snapshot.adapters, index, matches);
        if (page_ == BusPage::adapters || snapshot.adapters.empty() ||
            !matches(snapshot.adapters[adapter_index_])) {
            page_ = BusPage::adapters;
            selection_ = adapter_index_;
            client_index_ = 0;
        } else {
            const auto& clients = snapshot.adapters[adapter_index_].clients;
            const auto index_client = page_ == BusPage::clients ? selection_ : client_index_;
            const auto match_client = [&](const BusClient& item) {
                return index_client < old->clients.size() &&
                       item.address_code == old->clients[index_client].address_code;
            };
            client_index_ = preserve(clients, index_client, match_client);
            if (page_ == BusPage::client && (clients.empty() || !match_client(clients[client_index_]))) {
                page_ = BusPage::clients;
            }
            selection_ = client_index_;
        }
    } else if (page_ == BusPage::spi || page_ == BusPage::spi_node ||
               page_ == BusPage::uart || page_ == BusPage::uart_node) {
        const bool spi = page_ == BusPage::spi || page_ == BusPage::spi_node;
        const auto& list = spi ? snapshot.spi : snapshot.uart;
        const auto* old = node();
        const auto matches = [&](const BusNode& entry) { return old && entry.name == old->name; };
        selection_ = preserve(list, selection_, matches);
        if (list.empty() || !matches(list[selection_])) {
            page_ = spi ? BusPage::spi : BusPage::uart;
        }
    }
    snapshot_ = std::move(snapshot);
}

} // namespace zml
