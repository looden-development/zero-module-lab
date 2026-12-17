#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace zml {

enum class MetaState { known, missing, unreadable, unsupported, inconsistent, limited };

template <typename T>
struct Metadata {
    MetaState state = MetaState::unsupported;
    T value{};
    bool known() const { return state == MetaState::known; }
};

using MetaText = Metadata<std::string>;
using MetaNumber = Metadata<unsigned>;

enum class NodeAccess { unknown, allowed, denied };

struct BusNode {
    std::string name;
    MetaState state = MetaState::missing;
    MetaText alias_target;
    NodeAccess read = NodeAccess::unknown;
    NodeAccess write = NodeAccess::unknown;
};

struct BusClient {
    unsigned address_code = 0;
    MetaText name;
    MetaText driver;
};

struct BusAdapter {
    unsigned number = 0;
    MetaText name;
    MetaText controller;
    MetaNumber parent;
    MetaText mux;
    MetaNumber channel;
    BusNode node;
    std::vector<BusClient> clients;
    bool shared_cardputer_bus = false;
};

inline constexpr std::array<std::string_view, 4> port_controls{
    "grove_fun", "grove_5v_out", "ext_usb_gpio_fun", "ext_5v_out",
};
inline constexpr std::size_t bus_adapter_limit = 32;
inline constexpr std::size_t bus_client_limit = 128;
inline constexpr std::size_t bus_node_limit = 32;

struct BusSnapshot {
    MetaState i2c = MetaState::missing;
    MetaState dev = MetaState::missing;
    bool i2c_partial = false;
    bool dev_partial = false;
    bool ports_partial = false;
    bool failed = false;
    std::array<MetaState, port_controls.size()> controls{
        MetaState::missing, MetaState::missing, MetaState::missing, MetaState::missing,
    };
    std::vector<BusAdapter> adapters;
    std::vector<BusNode> spi;
    std::vector<BusNode> uart;
};

enum class AddressKind { seven_bit, ten_bit, unsupported };
AddressKind address_kind(unsigned code);
std::string format_address(unsigned code);
std::string_view internal_client_label(const BusAdapter& adapter, const BusClient& client);
std::string_view metadata_label(MetaState state);

std::string pahub_preflight(const BusSnapshot& snapshot);
BusSnapshot fixture_bus_snapshot();
using BusProvider = BusSnapshot (*)();

enum class BusPage { overview, adapters, adapter, clients, client, spi, spi_node, uart, uart_node,
                     ports, controls };

class BusView {
public:
    void enter();
    bool move(int direction);
    bool open();
    bool back();
    bool request_refresh();
    bool take_request();
    void complete(BusSnapshot snapshot);

    BusPage page() const { return page_; }
    const BusSnapshot* snapshot() const { return snapshot_ ? &*snapshot_ : nullptr; }
    bool pending() const { return pending_; }
    bool mock() const { return mock_; }
    void use_device_metadata() { mock_ = false; }
    std::size_t selection() const { return selection_; }
    std::size_t count() const;
    const BusAdapter* adapter() const;
    const BusClient* client() const;
    const BusNode* node() const;
    const std::vector<BusNode>* nodes() const;

private:
    std::optional<BusSnapshot> snapshot_;
    BusPage page_ = BusPage::overview;
    bool mock_ = true;
    bool queued_ = false;
    bool pending_ = false;
    std::size_t category_ = 0;
    std::size_t selection_ = 0;
    std::size_t adapter_index_ = 0;
    std::size_t client_index_ = 0;
};

} // namespace zml
