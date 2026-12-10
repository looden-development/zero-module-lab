#include "session-view.hpp"
#include "unit-i2c-mocks.hpp"

#include <array>

namespace zml {
namespace {
struct Choice { std::string_view token, label; };
constexpr std::array io_modes{
    Choice{"", "No plan"}, Choice{"input", ext_modes[0]}, Choice{"output", ext_modes[1]},
    Choice{"adc", ext_modes[2]}, Choice{"servo", ext_modes[3]}, Choice{"rgb", ext_modes[4]},
    Choice{"pwm", ext_modes[5]},
};
constexpr std::array light_modes{Choice{"", "No plan"}, Choice{"torch", "Torch"}, Choice{"flash", "Flash"}};
constexpr std::array radio_bw{Choice{"", "No plan"}, Choice{"125", "125 kHz"}, Choice{"250", "250 kHz"},
                              Choice{"500", "500 kHz"}};
constexpr unsigned mask_count = 1U << pahub_channels;
struct Schema {
    std::string_view type, label, prefix;
    const Choice* choices; // Null means the six-bit PaHub mask.
    unsigned count;
};
constexpr std::array schemas{
    Schema{"m5stack.pahub-2-1", "Channel mask plan", "mask=", nullptr, mask_count},
    Schema{"m5stack.ext-io2", "Uniform mode plan", "io=", io_modes.data(), io_modes.size()},
    Schema{"m5stack.flashlight-aw3641", "Light mode plan", "light=", light_modes.data(), light_modes.size()},
    Schema{"m5stack.lora-1262", "LoRa BW plan", "bw=", radio_bw.data(), radio_bw.size()},
};
constexpr std::string_view hex = "0123456789abcdef";

const Schema* schema_for(std::string_view type)
{
    for (const auto& schema : schemas) if (schema.type == type) return &schema;
    return nullptr;
}

std::optional<unsigned> decode(const Schema& schema, const ModuleConfiguration& config)
{
    if (config.version != 1) return {};
    if (config.data.empty()) return 0;
    const std::string_view data = config.data;
    if (data.substr(0, schema.prefix.size()) != schema.prefix) return {};
    const auto token = data.substr(schema.prefix.size());
    if (schema.choices) {
        for (unsigned i = 1; i < schema.count; ++i) if (token == schema.choices[i].token) return i;
        return {};
    }
    if (token.size() != 2) return {};
    const auto hi = hex.find(token[0]), lo = hex.find(token[1]);
    if (hi >= mask_count / 16 || lo == hex.npos) return {};
    return static_cast<unsigned>(hi * 16 + lo);
}

std::string mask_token(unsigned value) { return {hex[value / 16], hex[value % 16]}; }
}

bool supports_expansion_plan(std::string_view type_id) { return schema_for(type_id) != nullptr; }

std::optional<ExpansionPlan> instance_expansion_plan(const LabInstance& instance)
{
    const auto* schema = schema_for(instance.type_id);
    if (!schema) return {};
    const auto value = decode(*schema, instance.configuration);
    if (!value) return {};
    return ExpansionPlan{schema->label, schema->choices ? std::string(schema->choices[*value].label) :
                                                          "0x" + mask_token(*value)};
}

bool change_expansion_plan(LabInstance& instance, int direction)
{
    const auto* schema = schema_for(instance.type_id);
    if (!schema || (direction != -1 && direction != 1)) return false;
    const auto value = decode(*schema, instance.configuration);
    if (!value) return false;
    const auto next = (*value + schema->count + direction) % schema->count;
    // These are record payloads only. Opening or saving never feeds a mock or driver.
    instance.configuration.data = next == 0 ? std::string{} : std::string(schema->prefix) +
        (schema->choices ? std::string(schema->choices[next].token) : mask_token(next));
    return true;
}

} // namespace zml
