#include "app.hpp"
#include "font-bitmaps.hpp"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>

namespace zml {

extern const std::array<Icon, home_items.size()> home_icons;

namespace {

using Color = std::uint32_t;

struct Theme {
    Color background, panel, line, focus, text, muted, accent, warning, error, success;
    int radius;
    const Font& body;
    const Font& heading;
};

constexpr Theme themes[][2]{
    {
        {0x0b1620, 0x142632, 0x344c5b, 0x19404a, 0xe7f4f6, 0xaac6cd, 0x68e4e0,
         0xffce84, 0xffa3a9, 0x9fe0ad, 4, sans, sans_title},
        {0xe8f2f5, 0xf9fcfd, 0x9cb5bf, 0xcbebee, 0x142630, 0x3f5965, 0x005963,
         0x774300, 0x9e2641, 0x175e34, 4, sans, sans_title},
    },
    {
        {0x1c1d1b, 0x292a27, 0x54554e, 0x43341f, 0xf5f2e9, 0xc3bdb0, 0xffc674,
         0xffdb9c, 0xff9b9f, 0xa7dda0, 0, sans, sans_title},
        {0xece9df, 0xf9f7ef, 0xa9a397, 0xf4deb7, 0x25231e, 0x514b3d, 0x754500,
         0x754500, 0x9f2736, 0x246237, 0, sans, sans_title},
    },
    {
        {0x0a1710, 0x11251a, 0x3f6149, 0x1e3927, 0xcdeed1, 0x9ac4a2, 0x92f4a6,
         0xffd990, 0xffa0aa, 0xa1f5b5, 0, mono, mono_title},
        {0xe3eee1, 0xf0f8ed, 0x91ab90, 0xc9e3cb, 0x183022, 0x405e46, 0x215d33,
         0x714600, 0x99283f, 0x1d6035, 0, mono, mono_title},
    },
};

const Glyph& glyph(const Font& font, char ch)
{
    constexpr static Glyph degree{5, {0, 0, 0, 0x0c, 0x12, 0x12, 0x0c}};
    if (static_cast<unsigned char>(ch) == 0xb0) {
        return degree;
    }
    return font[ch >= ' ' && ch <= '~' ? ch - ' ' : '?' - ' '];
}

int text_width(const Font& font, std::string_view text)
{
    int extent = 0;
    for (char ch : text) {
        extent += glyph(font, ch).advance;
    }
    return extent;
}

class Canvas {
public:
    Canvas(Frame& frame, const Theme& theme) : theme(theme), frame_(frame) {}

    const Theme& theme;

    void fill(int x, int y, int w, int h, Color color, int radius = 0)
    {
        for (int dy = 0; dy < h; ++dy) {
            const int inset = std::max(0, radius - std::min(dy, h - 1 - dy) - 1);
            const int row = y + dy;
            if (row >= 0 && row < height) {
                const auto begin = frame_.begin() + row * width;
                const int left = std::clamp(x + inset, 0, width);
                const int right = std::clamp(x + w - inset, left, width);
                std::fill(begin + left, begin + right, color);
            }
        }
    }

    void text(int x, int y, std::string_view value, Color color, bool heading = false)
    {
        const auto& font = heading ? theme.heading : theme.body;
        assert(x >= 0 && x + text_width(font, value) <= width);
        assert(y >= 0 && y + 16 <= height);
        for (char ch : value) {
            const auto& shape = glyph(font, ch);
            bitmap(x, y, shape.rows, color);
            x += shape.advance;
        }
    }

    void fit(int x, int y, int space, std::string_view value, Color color, bool heading = false)
    {
        const auto& font = heading ? theme.heading : theme.body;
        if (text_width(font, value) <= space) {
            text(x, y, value, color, heading);
            return;
        }
        constexpr std::string_view ellipsis = "...";
        const int tail = text_width(font, ellipsis);
        if (space < tail) return;
        int used = 0;
        std::size_t length = 0;
        while (length < value.size() && used + glyph(font, value[length]).advance <= space - tail) {
            used += glyph(font, value[length++]).advance;
        }
        text(x, y, value.substr(0, length), color, heading);
        text(x + used, y, ellipsis, color, heading);
    }

    void right(int x, int y, std::string_view value, Color color)
    {
        text(x - text_width(theme.body, value), y, value, color);
    }

    void bitmap(int x, int y, const Icon& shape, Color color)
    {
        for (int dy = 0; dy < 16; ++dy) {
            auto bits = shape[dy];
            for (int dx = 0; bits != 0; ++dx, bits >>= 1) {
                if ((bits & 1) && x + dx >= 0 && x + dx < width && y + dy >= 0 && y + dy < height) {
                    frame_[(y + dy) * width + x + dx] = color;
                }
            }
        }
    }

    void box(int x, int y, int w, int h, bool selected = false)
    {
        fill(x, y, w, h, selected ? theme.accent : theme.line, theme.radius);
        fill(x + 1, y + 1, w - 2, h - 2, selected ? theme.focus : theme.panel,
             std::max(theme.radius - 1, 0));
        if (selected) {
            fill(x + 1, y + 3, 2, h - 6, theme.accent);
        }
    }

    void footer(std::string_view hint)
    {
        fill(0, 151, width, 19, theme.panel);
        fill(0, 151, width, 1, theme.line);
        text(11, 152, hint, theme.muted);
    }

    void line(int x, int y, int end_x, int end_y, Color color)
    {
        const int dx = std::abs(end_x - x);
        const int dy = -std::abs(end_y - y);
        const int x_step = end_x > x ? 1 : -1;
        const int y_step = end_y > y ? 1 : -1;
        int error = dx + dy;
        for (;;) {
            fill(x, y, 1, 1, color);
            if (x == end_x && y == end_y) {
                return;
            }
            const int next = 2 * error;
            if (next >= dy) {
                error += dy;
                x += x_step;
            }
            if (next <= dx) {
                error += dx;
                y += y_step;
            }
        }
    }

private:
    Frame& frame_;
};

void draw_home(Canvas& c, int selected)
{
    for (int i = 0; i < static_cast<int>(home_items.size()); ++i) {
        const int y = 30 + 20 * i;
        const bool active = i == selected;
        c.box(10, y, 300, 18, active);
        const auto color = active ? c.theme.accent : c.theme.muted;
        c.bitmap(20, y + 1, home_icons[i], color);
        c.text(45, y + 1, home_items[i].label, c.theme.text, true);
        c.right(297, y + 1, home_shortcuts.substr(i, 1), color);
        if (active) c.right(278, y + 1, ">", color);
    }
    c.footer("F/X  Move     Enter  Open     1-6  Jump");
}

void session_row(Canvas& c, int y, std::string_view text, bool active)
{
    c.box(10, y, 300, 17, active);
    c.fit(19, y + 1, 268, text, c.theme.text);
    if (active) c.right(299, y + 1, ">", c.theme.accent);
}

void draw_sessions(Canvas& c, const SessionView& view)
{
    const auto* record = view.selected();
    switch (view.page()) {
    case SessionPage::list: {
        const auto& inventory = view.inventory();
        c.text(11, 28, "Lab Sessions", c.theme.text, true);
        const int size = static_cast<int>(inventory.records.size());
        for (int i = view.first(); i <= size && i < view.first() + 5; ++i) {
            session_row(c, 47 + 17 * (i - view.first()),
                        i == 0 ? "+ New session" : std::string_view(inventory.records[i - 1].name),
                        i == view.row());
        }
        if (inventory.unavailable) {
            c.text(15, size ? 133 : 72, "Could not load session storage.", c.theme.error);
        } else if (inventory.limited || inventory.skipped) {
            c.text(15, size ? 133 : 72, "Partial list. Some records hidden.", c.theme.warning);
        } else if (!size) {
            c.text(15, 72, "No saved sessions.", c.theme.muted);
        }
        c.footer("F/X  Select    Enter  Open    Esc  Home");
        break;
    }
    case SessionPage::details: {
        c.text(11, 28, "Session details", c.theme.text, true);
        c.fit(12, 46, 294, record->name, c.theme.accent, true);
        if (record->instances.empty()) {
            c.text(12, 65, "Empty template. No modules configured.", c.theme.muted);
        } else {
            const auto count = "Saved instances: " + std::to_string(record->instances.size());
            c.text(12, 65, count, c.theme.muted);
        }
        c.text(12, 80, "Session execution is unavailable.", c.theme.muted);
        session_row(c, 96, "Rename", view.action() == 0);
        session_row(c, 114, "Duplicate", view.action() == 1);
        session_row(c, 132, "Delete", view.action() == 2);
        c.footer("F/X  Select    Enter  Open    Esc  Back");
        break;
    }
    case SessionPage::editor: {
        const auto title = view.edit() == SessionEdit::create ? "New session" :
                           view.edit() == SessionEdit::rename ? "Rename session" : "Duplicate session";
        c.text(11, 28, title, c.theme.text, true);
        c.text(12, 47, "Session name", c.theme.muted);
        const std::string_view name = view.name();
        c.right(308, 47, std::to_string(name.size()) + "/32", c.theme.muted);
        c.box(10, 64, 300, 40, true);
        int extent = 0;
        std::size_t split = 0;
        while (split < name.size() && extent + glyph(c.theme.body, name[split]).advance <= 277) {
            extent += glyph(c.theme.body, name[split++]).advance;
        }
        const auto first = name.substr(0, split);
        const auto rest = name.substr(split);
        c.text(19, 66, first, c.theme.text);
        c.text(19, 84, rest, c.theme.text);
        if (!view.published()) {
            const int x = 19 + (rest.empty() ? extent : text_width(c.theme.body, rest));
            c.fill(x + 1, rest.empty() ? 70 : 88, 1, 9, c.theme.accent);
        }
        c.text(12, 109, "Letters, digits, space, - and _", c.theme.muted);
        c.fit(12, 130, 296, view.notice().empty() ? "No leading or trailing spaces." : view.notice(),
              view.notice().empty() ? c.theme.muted : c.theme.error);
        c.footer(view.published() ? "Enter  Retry sync     Esc  Reload" :
                 view.edit() == SessionEdit::duplicate ? "Enter  Duplicate     Esc  Cancel" :
                 "Enter  Save     Esc  Cancel");
        break;
    }
    case SessionPage::delete_confirm:
        c.text(11, 28, "Delete session?", c.theme.text, true);
        c.fit(12, 49, 296, record->name, c.theme.warning);
        c.text(12, 68, "This removes the saved template.", c.theme.muted);
        session_row(c, 89, "Cancel", view.action() == 0);
        session_row(c, 109, "Delete saved session", view.action() == 1);
        c.fit(12, 130, 296, view.notice(), c.theme.error);
        c.footer(view.published() ? "Enter  Retry sync     Esc  Reload" :
                 "F/X  Select    Enter  Confirm    Esc  Back");
        break;
    }
}

void draw_catalog(Canvas& c, const App& app)
{
    c.text(11, 28, "Module catalog", c.theme.text, true);
    char counter[24];
    std::snprintf(counter, sizeof counter, "%02d / %02d", app.module_index() + 1,
                  static_cast<int>(modules.size()));
    c.right(309, 28, counter, c.theme.muted);

    for (int row = 0; row < catalog_rows; ++row) {
        const int index = app.first_module() + row;
        const int y = 46 + 20 * row;
        const bool active = index == app.module_index();
        const auto& module = modules[index];
        c.box(10, y, 291, 18, active);
        c.bitmap(16, y + 1, module.icon, active ? c.theme.accent : c.theme.muted);
        auto label = module.name;
        constexpr std::string_view brand = "M5Stack ";
        if (label.substr(0, brand.size()) == brand) {
            label.remove_prefix(brand.size());
        }
        const auto status = module.type == ModuleType::envii ? "Experimental" : module_status;
        assert(37 + text_width(c.theme.body, label) + 8 < 291 - text_width(c.theme.body, status));
        c.text(37, y + 1, label, c.theme.text);
        c.right(291, y + 1, status, c.theme.warning);
    }

    constexpr int track = 98;
    constexpr int total = static_cast<int>(modules.size());
    constexpr int thumb = track * catalog_rows / total;
    c.fill(306, 46, 3, track, c.theme.line);
    c.fill(306, 46 + (track - thumb) * app.first_module() / (total - catalog_rows),
           3, thumb, c.theme.accent);
    c.footer("F/X  Scroll     Enter  Details     Esc  Back");
}

void draw_details(Canvas& c, const Module& module, EnvRoute chosen)
{
    c.bitmap(12, 35, module.icon, c.theme.accent);
    c.text(36, 31, module.name, c.theme.text, true);
    if (module.type == ModuleType::envii) {
        c.text(37, 49, "Experimental / Mock only", c.theme.warning);
        c.box(10, 70, 300, 28, chosen == EnvRoute::mock);
        c.text(20, 75, "Mock demo", c.theme.text, true);
        c.right(297, 76, "Simulated", c.theme.accent);
        c.box(10, 105, 300, 28, chosen == EnvRoute::grove);
        c.text(20, 110, "Live Grove", c.theme.text, true);
        c.right(297, 111, "Blocked", c.theme.error);
        c.footer("F/X Select   Enter Open   Esc Back");
        return;
    }
    c.text(37, 49, module_status, c.theme.warning);
    c.box(10, 70, 300, 68);
    c.text(20, 74, "Intended function", c.theme.muted);
    c.text(20, 90, module.description, c.theme.text);
    c.text(20, 115, module_limitation, c.theme.muted);
    c.footer("Esc  Module catalog");
}

void draw_env_graph(Canvas& c, const EnvSession& session, EnvMetric metric)
{
    c.box(10, 103, 300, 32);
    const auto range = session.range(metric);
    if (!range) {
        c.text(20, 110, "No valid samples", c.theme.muted);
        return;
    }

    const auto start = session.window_start();
    const auto span = session.now() - start;
    const auto y_span = range->max - range->min;
    const EnvSample* previous = nullptr;
    int last_x = 0, last_y = 0;
    for (const auto& sample : session.history()) {
        const auto value = sample.values[static_cast<std::size_t>(metric)];
        if (value) {
            const double fraction = span.count() == 0 ? 1.0 :
                static_cast<double>((sample.at - start).count()) / static_cast<double>(span.count());
            const int x = 14 + static_cast<int>(291 * fraction);
            const int y = y_span == 0.0 ? 119 : 130 - static_cast<int>(22 * (*value - range->min) / y_span);
            if (previous && env_connects(*previous, sample, metric)) {
                c.line(last_x, last_y, x, y, c.theme.accent);
            }
            c.fill(x, y, 2, 2, c.theme.accent);
            last_x = x;
            last_y = y;
        }
        previous = &sample;
    }

    char stats[48];
    std::snprintf(stats, sizeof stats, "Min %.1f  Max %.1f", range->min, range->max);
    c.text(12, 135, stats, c.theme.muted);
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(span).count();
    char duration[24];
    std::snprintf(duration, sizeof duration, "%llds", static_cast<long long>(seconds));
    c.right(309, 135, duration, c.theme.muted);
}

void draw_envii(Canvas& c, const App& app)
{
    const auto& session = app.env_session();
    const auto state = session.state();
    c.bitmap(11, 28, modules[app.module_index()].icon, c.theme.accent);
    c.text(33, 28, "ENV-II", c.theme.text, true);
    if (state == EnvState::blocked) {
        c.right(309, 29, "BLOCKED", c.theme.error);
        c.box(10, 52, 300, 78);
        c.text(20, 59, "Live Grove unavailable", c.theme.error, true);
        c.text(20, 82, "Electrical safety unverified.", c.theme.text);
        c.text(20, 101, "Port state unverified.", c.theme.text);
        c.footer("Esc Back");
        return;
    }
    c.right(309, 29, "MOCK", c.theme.warning);
    constexpr std::array labels{"Temp", "Humidity", "Pressure"};
    constexpr std::array units{"\xb0" "C", "% RH", "hPa"};
    bool stale = false;
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const auto metric = static_cast<EnvMetric>(i);
        const auto reading = session.reading(metric);
        const auto health = metric == EnvMetric::pressure ? session.bmp_health() : session.sht_health();
        const bool selected = app.env_metric() == metric;
        const int x = 10 + 101 * static_cast<int>(i);
        c.box(x, 48, 98, 36, selected);
        c.text(x + 9, 49, labels[i], selected ? c.theme.accent : c.theme.muted);
        if (reading.value) {
            char text[24];
            std::snprintf(text, sizeof text, "%.1f %s", *reading.value, units[i]);
            c.text(x + 9, 66, text, reading.stale ? c.theme.warning : c.theme.text);
            stale |= reading.stale;
        } else {
            c.text(x + 9, 66, health == EnvHealth::error ? "Error" : "Unavailable",
                   health == EnvHealth::error ? c.theme.error : c.theme.muted);
        }
    }

    const bool partial = (session.sht_health() == EnvHealth::error) !=
                         (session.bmp_health() == EnvHealth::error);
    const char* status = "Sampling";
    Color color = c.theme.success;
    if (state == EnvState::ready) {
        status = "Ready to start";
        color = c.theme.muted;
    } else if (state == EnvState::failed) {
        status = "Sensor error";
        color = c.theme.error;
    } else if (state == EnvState::paused) {
        status = stale ? "Paused - stale" : "Paused";
        color = c.theme.warning;
    } else if (partial) {
        status = stale ? "Partial - stale" : "Partial";
        color = c.theme.warning;
    } else if (stale) {
        status = "Stale";
        color = c.theme.warning;
    }
    c.text(12, 85, status, color);
    draw_env_graph(c, session, app.env_metric());
    switch (state) {
    case EnvState::ready: c.footer("Z/C Graph   Enter Start   Esc Back"); break;
    case EnvState::running: c.footer("Z/C Graph   Enter Pause   Esc Stop"); break;
    case EnvState::paused: c.footer("Z/C Graph   Enter Resume   Esc Stop"); break;
    case EnvState::failed: c.footer("Z/C Graph   Enter Retry   Esc Back"); break;
    case EnvState::blocked: break;
    }
}

std::string_view field(const MetaText& value)
{
    return value.known() ? std::string_view(value.value) : metadata_label(value.state);
}

std::string bus_name(unsigned number)
{
    return "i2c-" + std::to_string(number);
}

std::string_view access_label(NodeAccess access)
{
    switch (access) {
    case NodeAccess::allowed: return "Allowed";
    case NodeAccess::denied: return "Denied";
    case NodeAccess::unknown: return "Unknown";
    }
    return "Unknown";
}

void diag_title(Canvas& c, const BusView& view, std::string_view title)
{
    const std::string_view badge = view.mock() ? "MOCK / METADATA ONLY" : "METADATA ONLY";
    c.fit(11, 28, 287 - text_width(c.theme.body, badge), title, c.theme.text, true);
    c.right(309, 28, badge, c.theme.warning);
}

void diag_field(Canvas& c, int y, std::string_view label, std::string_view value,
                bool warning = false)
{
    c.text(12, y, label, c.theme.muted);
    const int x = 20 + text_width(c.theme.body, label);
    c.fit(x, y, 309 - x, value, warning ? c.theme.warning : c.theme.text);
}

std::string_view section_status(MetaState state, bool partial, bool empty)
{
    if (state == MetaState::missing) return "Missing";
    if (state == MetaState::unreadable) return "Unreadable";
    if (state == MetaState::inconsistent) return "Error";
    if (state == MetaState::unsupported) return "Unsupported";
    if (partial || state == MetaState::limited) return "Partial";
    return empty ? "Empty" : "Available";
}

void diag_row(Canvas& c, int y, std::string_view label, std::string_view status, bool selected)
{
    c.box(10, y, 300, 17, selected);
    const int status_width = std::min(152, text_width(c.theme.body, status));
    c.fit(20, y, 269 - status_width, label, c.theme.text);
    c.fit(298 - status_width, y, status_width, status, selected ? c.theme.accent : c.theme.muted);
}

void draw_bus_overview(Canvas& c, const BusView& view)
{
    constexpr std::array labels{"I2C adapters", "SPI nodes", "UART nodes", "Grove / EXT safety"};
    const auto* data = view.snapshot();
    std::array<std::string_view, labels.size()> states{"-", "-", "-", "Info"};
    std::string_view line = "Press Z to collect a snapshot.";
    Color color = c.theme.muted;
    if (data && data->failed) {
        line = "Could not collect metadata.";
        color = c.theme.error;
    } else if (data) {
        states[0] = section_status(data->i2c, data->i2c_partial, data->adapters.empty());
        states[1] = section_status(data->dev, data->dev_partial, data->spi.empty());
        states[2] = section_status(data->dev, data->dev_partial, data->uart.empty());
        line = data->i2c_partial || data->dev_partial || data->ports_partial ?
            "Some metadata is incomplete." : "Presence and safety unverified.";
    }
    for (std::size_t row = 0; row < labels.size(); ++row) {
        diag_row(c, 47 + static_cast<int>(row) * 18, labels[row], states[row], row == view.selection());
    }
    c.text(12, 125, line, color);
}

void empty_bus_list(Canvas& c, const BusView& view, MetaState status, bool partial,
                    std::string_view empty, std::string_view limitation)
{
    const auto* data = view.snapshot();
    c.box(10, 54, 300, 65);
    if (!data) {
        c.text(20, 61, "No snapshot. Press Z.", c.theme.muted);
    } else if (data->failed) {
        c.text(20, 61, "Could not collect metadata.", c.theme.error);
    } else if (status != MetaState::known) {
        diag_field(c, 62, "Metadata unavailable", metadata_label(status), true);
    } else if (partial) {
        c.text(20, 62, "No entries in partial snapshot.", c.theme.warning);
    } else {
        c.text(20, 62, empty, c.theme.text);
    }
    c.text(20, 85, limitation, c.theme.muted);
}

void draw_bus_list(Canvas& c, const BusView& view)
{
    const auto* data = view.snapshot();
    const auto page = view.page();
    const bool i2c = page == BusPage::adapters || page == BusPage::clients;
    const bool partial = data && (i2c ? data->i2c_partial : data->dev_partial);
    const auto size = view.count();
    if (!size) {
        if (page == BusPage::clients) {
            empty_bus_list(c, view, MetaState::known, partial, "No registered clients.",
                           "Physical occupancy unknown.");
        } else if (page == BusPage::adapters) {
            empty_bus_list(c, view, data ? data->i2c : MetaState::missing, partial,
                           "No registered I2C adapters.", "Physical occupancy unknown.");
        } else {
            empty_bus_list(c, view, data ? data->dev : MetaState::missing, partial,
                           "No matching character nodes.", "Connector availability unknown.");
        }
        return;
    }
    constexpr std::size_t rows = 5;
    const auto selected = view.selection();
    const auto first = selected >= rows ? selected - rows + 1 : 0;
    for (std::size_t i = first; i < std::min(first + rows, size); ++i) {
        const int y = 47 + static_cast<int>(i - first) * 17;
        if (page == BusPage::adapters) {
            const auto& adapter = data->adapters[i];
            const auto context = adapter.mux.known() && adapter.parent.known() ? "Mux child" :
                adapter.parent.known() ? "Parent link" : adapter.controller.known() ? "Controller" : "Route unknown";
            diag_row(c, y, bus_name(adapter.number), context, selected == i);
        } else if (page == BusPage::clients) {
            const auto& client = view.adapter()->clients[i];
            diag_row(c, y, format_address(client.address_code), field(client.name), selected == i);
        } else {
            const auto& node = (*view.nodes())[i];
            diag_row(c, y, "/dev/" + node.name, node.state == MetaState::known ? "Node" :
                     metadata_label(node.state), selected == i);
        }
    }
    const auto counter = std::to_string(selected + 1) + " / " + std::to_string(size);
    c.right(309, 133, counter, c.theme.muted);
    c.text(12, 133, partial ? "Partial snapshot" :
           page == BusPage::clients ? "Registered kernel clients" : "Metadata snapshot",
           partial ? c.theme.warning : c.theme.muted);
}

void draw_adapter(Canvas& c, const BusAdapter& adapter)
{
    diag_field(c, 46, "Kernel", field(adapter.name));
    if (adapter.parent.known()) {
        diag_field(c, 63, "Parent", bus_name(adapter.parent.value));
    } else if (adapter.controller.known()) {
        diag_field(c, 63, "Controller", adapter.controller.value);
    } else {
        const auto status = adapter.controller.state != MetaState::unsupported ?
            adapter.controller.state : adapter.parent.state;
        diag_field(c, 63, "Parent / controller", metadata_label(status), true);
    }
    const auto channel = adapter.channel.known() ? "Ch " + std::to_string(adapter.channel.value) +
        " / " : adapter.mux.known() ? "Ch " + std::string(metadata_label(adapter.channel.state)) + " / " : "";
    diag_field(c, 80, "Mux", channel + std::string(field(adapter.mux)));
    diag_field(c, 97, "Node", "/dev/" + adapter.node.name + "  " + std::string(metadata_label(adapter.node.state)));
    diag_field(c, 114, "Access", "R " + std::string(access_label(adapter.node.read)) + " / W " +
               std::string(access_label(adapter.node.write)));
    c.text(12, 131, adapter.shared_cardputer_bus ? "Shared I2C1. Grove mode unknown." :
           "Occupancy and safety unknown.", c.theme.warning);
}

void draw_client(Canvas& c, const BusAdapter& bus, const BusClient& client)
{
    diag_field(c, 46, "Registration", bus_name(bus.number) + " / " + format_address(client.address_code));
    diag_field(c, 63, "Kernel name", field(client.name));
    diag_field(c, 80, "Driver", client.driver.state == MetaState::missing ? "Unbound" : field(client.driver));
    const auto internal = internal_client_label(bus, client);
    diag_field(c, 97, "Board context", internal.empty() ? "Identity unverified" : internal);
    c.text(12, 115, "Physical presence unverified.", c.theme.warning);
    c.text(12, 132, "Electrical compatibility unverified.", c.theme.warning);
}

void draw_bus_node(Canvas& c, const BusNode& node)
{
    diag_field(c, 46, "Path", "/dev/" + node.name);
    diag_field(c, 63, "Node", metadata_label(node.state));
    if (node.alias_target.state != MetaState::unsupported) {
        diag_field(c, 80, "Alias target", field(node.alias_target));
    }
    diag_field(c, 97, "Access", "R " + std::string(access_label(node.read)) +
               " / W " + std::string(access_label(node.write)));
    c.text(12, 115, "Connector routing unverified.", c.theme.warning);
    c.text(12, 132, "Permissions do not establish safety.", c.theme.warning);
}

void draw_bus_ports(Canvas& c, const BusView& view)
{
    const auto* data = view.snapshot();
    const bool shared = data && std::any_of(data->adapters.begin(), data->adapters.end(),
                                         [](const auto& bus) { return bus.shared_cardputer_bus; });
    c.box(10, 48, 300, 93);
    c.text(20, 53, "Mode / power: Not verified", c.theme.text);
    c.text(20, 71, shared ? "Grove I2C shares I2C1 with EXT." : "Check shared-bus routing before use.", c.theme.warning);
    c.text(20, 89, "Metadata does not authorize access.", c.theme.muted);
    c.text(20, 107, "Live ENV-II: BLOCKED", c.theme.error, true);
    c.text(20, 125, "Control values not read.", c.theme.muted);
}

void draw_bus_controls(Canvas& c, const BusView& view)
{
    const auto* data = view.snapshot();
    for (std::size_t i = 0; i < port_controls.size(); ++i) {
        const auto state = data ? metadata_label(data->controls[i]) : "No snapshot";
        diag_field(c, 48 + static_cast<int>(i) * 18, port_controls[i], state);
    }
    c.text(12, 128, "Mode / power: Not verified", c.theme.warning);
}

void draw_diagnostics(Canvas& c, const BusView& view)
{
    const auto page = view.page();
    const auto* adapter = view.adapter();
    const auto* client = view.client();
    const auto* node = view.node();
    std::string_view hint = "Z Refresh    Esc Back";
    switch (page) {
    case BusPage::overview:
        diag_title(c, view, "Bus Diagnostics");
        draw_bus_overview(c, view);
        hint = "F/X Move  Enter Open  Z Refresh  Esc";
        break;
    case BusPage::adapters:
    case BusPage::clients:
    case BusPage::spi:
    case BusPage::uart:
        diag_title(c, view, page == BusPage::adapters ? "I2C adapters" :
                   page == BusPage::clients ? "Kernel clients" :
                   page == BusPage::spi ? "SPI nodes" : "UART nodes");
        draw_bus_list(c, view);
        hint = "F/X Move  Enter Open  Z Refresh  Esc";
        break;
    case BusPage::adapter:
        diag_title(c, view, bus_name(adapter->number));
        draw_adapter(c, *adapter);
        hint = "Enter Clients  Z Refresh  Esc Back";
        break;
    case BusPage::client:
        diag_title(c, view, "Client detail");
        draw_client(c, *adapter, *client);
        break;
    case BusPage::spi_node:
    case BusPage::uart_node:
        diag_title(c, view, "Node detail");
        draw_bus_node(c, *node);
        break;
    case BusPage::ports:
        diag_title(c, view, "Grove / EXT");
        draw_bus_ports(c, view);
        hint = "Enter Controls  Z Refresh  Esc Back";
        break;
    case BusPage::controls:
        diag_title(c, view, "Port controls");
        draw_bus_controls(c, view);
        break;
    }
    c.footer(view.pending() ? "Collecting metadata...   Esc Back" : hint);
}

void draw_settings(Canvas& c, const App& app)
{
    c.text(11, 31, "Appearance", c.theme.text, true);
    const auto appearance = app.appearance();
    const std::array values{skin_names[static_cast<int>(appearance.skin)],
                            mode_names[static_cast<int>(appearance.mode)]};
    constexpr std::array labels{"Skin", "Color mode"};
    for (int i = 0; i < 2; ++i) {
        const int y = 53 + i * 31;
        const bool active = i == app.setting_index();
        c.box(10, y, 300, 26, active);
        c.text(20, y + 5, labels[i], c.theme.text, true);
        c.right(278, y + 5, values[i], active ? c.theme.accent : c.theme.text);
        if (active) {
            c.text(284, y + 5, "< >", c.theme.accent);
        }
    }

    switch (app.save_status()) {
    case SaveStatus::none:
        if (app.has_preview()) {
            c.text(12, 118, "Unsaved preview", c.theme.warning);
        }
        break;
    case SaveStatus::saved:
        c.text(12, 118, "Preferences saved", c.theme.success);
        break;
    case SaveStatus::failed:
        c.text(12, 118, "Could not save preferences", c.theme.error);
        break;
    case SaveStatus::unchanged:
        c.text(12, 118, "No changes to save", c.theme.muted);
        break;
    }
    c.footer("F/X Select  Z/C Edit  Enter Save  Esc Back");
}

void draw_about(Canvas& c)
{
    c.text(11, 30, "Zero Module Lab (ZML)", c.theme.text, true);
    c.text(12, 48, "Connect. Test. Explore.", c.theme.accent);
    c.box(10, 68, 300, 57);
    c.text(20, 71, "Looden Development", c.theme.text);
    c.right(298, 71, "MIT license", c.theme.muted);
    c.text(20, 88, "github.com/looden-development/", c.theme.muted);
    c.text(20, 103, "zero-module-lab", c.theme.accent);
    c.text(12, 130, "Independent community project.", c.theme.muted);
    c.footer("Esc  Home");
}

} // namespace

void render(const App& app, Frame& frame)
{
    const auto appearance = app.appearance();
    const auto& theme = themes[static_cast<int>(appearance.skin)][static_cast<int>(appearance.mode)];
    frame.fill(theme.background);
    Canvas c(frame, theme);
    c.fill(0, 0, width, 26, theme.panel);
    c.fill(0, 26, width, 1, theme.line);
    c.fill(11, 8, 3, 11, theme.accent);
    c.text(21, 4, "ZERO MODULE LAB", theme.text, true);
    c.right(309, 5, version, theme.accent);

    switch (app.screen()) {
    case Screen::home: draw_home(c, app.home_index()); break;
    case Screen::catalog: draw_catalog(c, app); break;
    case Screen::details: draw_details(c, modules[app.module_index()], app.env_route_choice()); break;
    case Screen::envii: draw_envii(c, app); break;
    case Screen::diagnostics: draw_diagnostics(c, app.diagnostics()); break;
    case Screen::sessions: draw_sessions(c, app.sessions()); break;
    case Screen::settings: draw_settings(c, app); break;
    case Screen::about: draw_about(c); break;
    case Screen::exit: break;
    }
}

} // namespace zml
