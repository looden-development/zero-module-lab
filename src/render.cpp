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

void session_row(Canvas& c, int y, std::string_view text, bool active, std::string_view value = {},
                 const Icon* icon = nullptr, bool enabled = true)
{
    c.box(10, y, 300, 17, active);
    if (icon) c.bitmap(17, y + 1, *icon, active ? c.theme.accent : c.theme.muted);
    const int left = icon ? 38 : 19;
    const int right = 287 - (value.empty() ? 0 : text_width(c.theme.body, value) + 10);
    c.fit(left, y + 1, right - left, text, enabled ? c.theme.text : c.theme.muted);
    if (!value.empty()) c.right(287, y + 1, value, active && enabled ? c.theme.accent : c.theme.muted);
    if (active) c.right(299, y + 1, ">", c.theme.accent);
}

void scroll_thumb(Canvas& c, int x, int y, int track, int total, int visible, int first)
{
    if (total <= visible) return;
    const int thumb = track * visible / total;
    c.fill(x, y, 3, track, c.theme.line);
    c.fill(x, y + (track - thumb) * first / (total - visible), 3, thumb, c.theme.accent);
}

std::string_view without_prefix(std::string_view name, std::string_view prefix)
{
    if (name.substr(0, prefix.size()) == prefix) name.remove_prefix(prefix.size());
    return name;
}

void draw_module_rows(Canvas& c, int selected, int first, bool show_status)
{
    for (int row = 0; row < catalog_rows; ++row) {
        const int index = first + row;
        const int y = 46 + 20 * row;
        const bool active = index == selected;
        const auto& module = modules[index];
        c.box(10, y, 291, 18, active);
        c.bitmap(16, y + 1, module.icon, active ? c.theme.accent : c.theme.muted);
        const auto label = without_prefix(module.name, "M5Stack ");
        const auto status = module.type != ModuleType::catalog_only ? "Experimental" : module_status;
        const int room = show_status ? 246 - text_width(c.theme.body, status) : 254;
        c.fit(37, y + 1, room, label, c.theme.text);
        if (show_status) c.right(291, y + 1, status, c.theme.warning);
    }
    scroll_thumb(c, 306, 46, 98, static_cast<int>(modules.size()), catalog_rows, first);
}

std::string instance_label(const LabSession& setup, int index, const Module* module)
{
    const auto& item = setup.instances[index];
    if (!module) return "#" + std::to_string(index + 1) + " " + item.type_id;
    const auto ordinal = 1 + std::count_if(setup.instances.begin(), setup.instances.begin() + index,
                              [&](const auto& other) { return other.type_id == item.type_id; });
    return std::string(without_prefix(without_prefix(module->name, "M5Stack "), "Unit ")) +
           " #" + std::to_string(ordinal);
}

std::string planned_route(const SessionView& view)
{
    if (!view.supported_plan()) return "Legacy (unverified)";
    const auto& route = view.instance().route;
    switch (route.kind) {
    case RouteKind::unspecified: return "Unassigned";
    case RouteKind::grove: return "Grove";
    case RouteKind::ext: return "EXT (unverified)";
    case RouteKind::parent: {
        const auto& items = view.setup().instances;
        const auto parent = std::find_if(items.begin(), items.end(),
                                          [&](const auto& item) { return item.id == route.parent_id; });
        if (parent != items.end()) {
            return instance_label(view.setup(), static_cast<int>(parent - items.begin()),
                                  catalog_entry(parent->type_id));
        }
        break;
    }
    }
    return "Unassigned";
}

void draw_setup(Canvas& c, const SessionView& view)
{
    const auto& setup = view.setup();
    const int size = static_cast<int>(setup.instances.size());
    c.text(11, 28, "Session Builder", c.theme.text, true);
    if (view.published()) c.right(308, 28, "Sync unconfirmed", c.theme.warning);
    else if (view.setup_dirty()) c.right(308, 28, "Unsaved changes", c.theme.warning);
    c.fit(12, 45, 217, setup.name, c.theme.accent);
    c.right(308, 45, std::to_string(size) + "/" + std::to_string(session_instance_limit), c.theme.muted);
    const bool full = setup.instances.size() == session_instance_limit;
    for (int row = view.setup_first(); row <= size + 1 && row < view.setup_first() + setup_rows; ++row) {
        const int y = 62 + 17 * (row - view.setup_first());
        const bool active = row == view.setup_row();
        if (row == 0) {
            session_row(c, y, "+ Add module", active, full ? "Limit reached" : "", nullptr, !full);
        } else if (row == size + 1) {
            session_row(c, y, "Save session", active);
        } else {
            const auto& instance = setup.instances[row - 1];
            const auto* module = catalog_entry(instance.type_id);
            session_row(c, y, instance_label(setup, row - 1, module), active,
                        instance.required ? "Required" : "Optional", module ? &module->icon : nullptr);
        }
    }
    scroll_thumb(c, 313, 62, 68, size + 2, setup_rows, view.setup_first());
    c.fit(12, 132, 296, view.notice().empty() ? "Offline plans only. No execution." : view.notice(),
          view.notice().empty() ? c.theme.muted : view.published() ? c.theme.warning : c.theme.error);
    c.footer(view.published() ? "Enter  Retry sync     Esc  Reload" :
             "F/X Move  Enter Open  Esc/Backspace Back");
}

void draw_instance(Canvas& c, const SessionView& view)
{
    const auto& instance = view.instance();
    const auto* module = catalog_entry(instance.type_id);
    c.text(11, 28, "Edit module", c.theme.text, true);
    if (module) c.bitmap(115, 28, module->icon, c.theme.accent);
    c.fit(137, 28, 173, instance_label(view.setup(), view.setup_row() - 1, module), c.theme.accent);
    const auto active = [&](InstanceField field) { return view.action() == static_cast<int>(field); };
    session_row(c, 47, "Role", active(InstanceField::role), instance.required ? "Required" : "Optional");
    session_row(c, 64, "Planned route", active(InstanceField::route), planned_route(view));
    const auto channel = instance.route.channel;
    session_row(c, 81, "PaHub channel", active(InstanceField::channel),
                channel ? "CH" + std::to_string(*channel) : "-", nullptr, view.editable_channel());
    if (const auto graph = instance_graph(instance)) {
        const auto value = *graph == EnvMetric::temperature ? "Temperature" :
                           *graph == EnvMetric::humidity ? "Humidity" : "Pressure";
        session_row(c, 98, "Default graph", active(InstanceField::setting), value);
    } else if (const auto preset = instance_led_preset(instance)) {
        session_row(c, 98, "LED preset plan", active(InstanceField::setting), unit_presets[*preset].label);
    } else if (const auto plan = instance_expansion_plan(instance)) {
        session_row(c, 98, plan->label, active(InstanceField::setting), plan->value);
    } else {
        const auto info = (module && module->type == ModuleType::envii) || (supports_led_plan(instance.type_id) || supports_expansion_plan(instance.type_id)) ?
                          "Unsupported settings kept" : "Settings not available";
        session_row(c, 98, info, active(InstanceField::setting), {}, nullptr, false);
    }
    session_row(c, 115, "Remove module", active(InstanceField::remove));
    c.text(12, 133, "Plans only. No hardware access.", c.theme.muted);
    c.footer(active(InstanceField::remove) ? "F/X  Select   Enter  Remove   Esc  Back" :
                                          "F/X  Select   Z/C  Change   Esc  Back");
}

void draw_setup_confirmation(Canvas& c, const SessionView& view)
{
    const bool remove = view.page() == SessionPage::remove_instance_confirm;
    c.text(11, 28, remove ? "Remove module?" : "Discard setup changes?", c.theme.text, true);
    const auto label = remove ? instance_label(view.setup(), view.setup_row() - 1,
                                               catalog_entry(view.instance().type_id)) : view.setup().name;
    c.fit(12, 48, 296, label, c.theme.warning);
    const auto children = remove ? view.dependent_count() : 0;
    const auto explanation = children == 1 ? std::string("1 dependent becomes Unassigned.") :
        children > 1 ? std::to_string(children) + " dependents become Unassigned." :
        remove ? "Remove from this draft setup." : "Unsaved edits will be lost.";
    c.fit(12, 67, 296, explanation, c.theme.muted);
    session_row(c, 91, remove ? "Cancel" : "Keep editing", view.action() == 0);
    session_row(c, 112, children ? "Remove and unassign" : remove ? "Remove module" : "Discard changes",
                view.action() == 1);
    c.footer("F/X Move  Enter Confirm  Esc/Backspace Back");
}

#include "session-explorer-ui.inc"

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
        } else if (view.result() == SessionResult::unavailable) {
            c.text(15, 133, "Saved session no longer available.", c.theme.warning);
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
        c.right(308, 28, std::to_string(record->instances.size()) + " instances", c.theme.muted);
        c.fit(12, 45, 294, record->name, c.theme.accent, true);
        for (int i = 0; i < static_cast<int>(session_actions.size()); ++i) {
            session_row(c, 63 + 17 * i, session_actions[i], view.action() == i,
                        i == static_cast<int>(SessionAction::open) ? "Offline" : "");
        }
        c.footer("F/X  Select    Enter  Open    Esc  Back");
        break;
    }
    case SessionPage::explorer:
        draw_session_explorer(c, *record, *view.explorer());
        break;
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
                 view.edit() == SessionEdit::duplicate ? "Enter Duplicate  Backspace Del  Esc Cancel" :
                 "Enter Save  Backspace Delete  Esc Cancel");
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
    case SessionPage::setup:
        draw_setup(c, view);
        break;
    case SessionPage::module_picker:
        c.text(11, 28, "Add module", c.theme.text, true);
        c.right(308, 28, std::to_string(view.picker_row() + 1) + " / " + std::to_string(modules.size()),
                c.theme.muted);
        draw_module_rows(c, view.picker_row(), view.picker_first(), false);
        c.footer("F/X  Scroll     Enter  Add     Esc  Back");
        break;
    case SessionPage::instance_editor:
        draw_instance(c, view);
        break;
    case SessionPage::remove_instance_confirm:
    case SessionPage::discard_setup_confirm:
        draw_setup_confirmation(c, view);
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

    draw_module_rows(c, app.module_index(), app.first_module(), true);
    c.footer("F/X Scroll  Enter Open  Esc/Backspace Back");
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
    if (module.type != ModuleType::catalog_only) {
        c.text(37, 49, "Experimental / Mock only", c.theme.warning);
        c.box(10, 70, 300, 28, true);
        c.text(20, 75, "Open MOCK diagnostics", c.theme.text, true);
        c.box(10, 105, 300, 28);
        c.text(20, 110, "Live access", c.theme.text, true);
        c.right(297, 111, "BLOCKED", c.theme.error);
        c.footer("Enter Open MOCK   Esc/Backspace Back");
        return;
    }
    c.text(37, 49, module_status, c.theme.warning);
    c.box(10, 70, 300, 68);
    c.text(20, 74, "Intended function", c.theme.muted);
    c.text(20, 90, module.description, c.theme.text);
    c.text(20, 115, module_limitation, c.theme.muted);
    c.footer("Esc  Module catalog");
}

// Use the catalog/theme primitives and keep all diagnostics within the shared frame.
class UnitRows {
public:
    UnitRows(Canvas& canvas, int focus, int count) : c(canvas), focus_(focus), first_(std::max(0, focus - 4))
    {
        scroll_thumb(c, 315, 52, 85, count, 5, first_);
    }
    int focus() const { return focus_; }

    void row(int index, std::string_view label, std::string_view value)
    {
        if (index < first_ || index >= first_ + 5) return;
        const int y = 52 + (index - first_) * 17;
        c.box(132, y, 178, 17, index == focus_);
        const int space = std::max(54, 163 - text_width(c.theme.body, value));
        c.fit(138, y, space, label, c.theme.text);
        c.right(304, y, value, index == focus_ ? c.theme.accent : c.theme.muted);
    }

private:
    Canvas& c;
    int focus_, first_;
};

void unit_lamp(Canvas& c, int x, int y, int w, std::uint32_t color)
{
    c.fill(x, y, w, 10, c.theme.line);
    c.fill(x + 1, y + 1, w - 2, 8, color);
}

void draw_unit(Canvas& c, UnitRows& rows, const JoystickMock& model)
{
    const auto& reading = model.reading();
    const int x = reading ? joystick_percent(reading->x) : 0;
    const int y = reading ? joystick_percent(reading->y) : 0;
    if (reading) {
        c.fill(38, 57, 55, 55, c.theme.line);
        c.fill(39, 58, 53, 53, c.theme.background);
        c.line(39, 84, 91, 84, c.theme.line);
        c.line(65, 58, 65, 110, c.theme.line);
        c.fill(62 + x / 4, 81 + y / 4, 7, 7, c.theme.accent, 3);
        c.text(17, 113, "X raw " + std::to_string(reading->x), c.theme.text);
        c.text(17, 129, "Y raw " + std::to_string(reading->y), c.theme.text);
        c.fit(136, 111, 170, "Display " + std::to_string(x) + "% / " + std::to_string(y) + "%", c.theme.muted);
        unit_lamp(c, 137, 133, 34, model.color());
    } else {
        c.text(18, 83, "No sample", c.theme.error);
        c.text(136, 111, "MOCK short read", c.theme.error);
    }
    rows.row(0, "Scenario", JoystickMock::scenarios[model.scenario()]);
    rows.row(1, "Button", !reading ? "--" : reading->pressed ? "Pressed" : "Released");
    rows.row(2, "LED preset", unit_presets[model.preset()].label);
}

void draw_unit(Canvas& c, UnitRows& rows, const ScrollMock& model)
{
    const auto position = model.position();
    if (position) {
        c.text(18, 57, "Signed count", c.theme.muted);
        c.text(18, 76, std::to_string(*position), c.theme.text, true);
        const int move = model.movement();
        c.text(18, 100, move > 0 ? "CW +1" : move < 0 ? "CCW -1" : "No movement", c.theme.accent);
        unit_lamp(c, 18, 130, 46, model.color());
    } else {
        c.text(18, 66, "No sample", c.theme.error);
        c.text(18, 89, "Short read", c.theme.error);
    }
    rows.row(0, "Scenario", ScrollMock::scenarios[model.scenario()]);
    rows.row(1, "Rotate", "Z / C");
    rows.row(2, "Button", !position ? "--" : model.pressed() ? "Pressed" : "Released");
    rows.row(3, "Reset count", "Enter");
    rows.row(4, "LED preset", unit_presets[model.preset()].label);
}

void draw_unit(Canvas& c, UnitRows& rows, const Step16Mock& model)
{
    constexpr std::array<int, 16> dial_x{0, 9, 16, 21, 22, 21, 16, 9, 0, -9, -16, -21, -22, -21, -16, -9};
    const auto position = model.position();
    for (unsigned i = 0; i < dial_x.size(); ++i) {
        const int x = 42 + dial_x[i];
        const int y = 81 + dial_x[(i + 12) % 16];
        c.fill(x - 1, y - 1, 3, 3, i == position ? c.theme.accent : c.theme.line);
    }
    c.line(42, 81, 42 + dial_x[position] * 3 / 4, 81 + dial_x[(position + 12) % 16] * 3 / 4, c.theme.accent);
    // Seven-segment panel dimming is a software preview, not measured luminance.
    constexpr std::array<int, 7> sx{79, 99, 99, 79, 75, 75, 79}, sy{60, 64, 82, 98, 82, 64, 79};
    const auto segments = model.display() ? step16_segments(position) : 0;
    const auto mix = [&](Color color, unsigned level) {
        const auto channel = [&](unsigned shift) {
            const auto base = (c.theme.panel >> shift) & 255U;
            const auto lit = (color >> shift) & 255U;
            return (base * (100 - level) + lit * level) / 100;
        };
        return (channel(16) << 16) | (channel(8) << 8) | channel(0);
    };
    const auto unlit = mix(c.theme.line, 28);
    const auto level_color = mix(c.theme.accent, model.display_level());
    for (int i = 0; i < 7; ++i) {
        const bool horizontal = i == 0 || i == 3 || i == 6;
        c.fill(sx[i], sy[i], horizontal ? 20 : 4, horizontal ? 4 : 15,
               segments & (1 << i) ? level_color : unlit);
    }
    const std::string hex = std::string("0x") + "0123456789ABCDEF"[position];
    c.text(18, 109, std::to_string(position) + " / " + hex, c.theme.text);
    c.text(18, 127, "LED", c.theme.muted);
    unit_lamp(c, 56, 130, 48, model.indicator());
    rows.row(0, "Position", hex);
    rows.row(1, "Display", model.display() ? "On" : "Off");
    rows.row(2, "Display level", std::to_string(model.display_level()) + "%");
    rows.row(3, "LED preset", unit_presets[model.preset()].label);
    rows.row(4, "LED level", std::to_string(model.led_level()) + "%");
}

void draw_unit(Canvas& c, UnitRows& rows, const ByteButtonMock& model)
{
    const auto mask = model.pressed();
    for (int i = 0; i < ByteButtonMock::buttons; ++i) {
        const int x = 16 + (i % 4) * 26, y = 57 + (i / 4) * 30;
        const bool pressed = mask && (*mask & (1U << i));
        c.box(x, y, 22, 17, i == model.button());
        c.text(x + 7, y, std::to_string(i), pressed ? c.theme.accent : c.theme.muted);
        if (pressed) c.fill(x + 3, y + 3, 3, 10, c.theme.accent);
        if (model.changed() & (1U << i)) c.fill(x + 16, y + 3, 3, 10, c.theme.warning);
        unit_lamp(c, x, y + 18, 22, mask ? model.preview(i) : 0);
    }
    c.text(17, 119, mask ? "LED 8" : "No reply", mask ? c.theme.muted : c.theme.error);
    if (mask) unit_lamp(c, 76, 122, 34, model.preview(8));
    rows.row(0, "Fixture", ByteButtonMock::scenarios[model.scenario()]);
    rows.row(1, "Button", std::to_string(model.button()) + (!mask ? " --" : (*mask & (1U << model.button())) ? " Down" : " Up"));
    rows.row(2, "User LED", std::to_string(model.led()));
    rows.row(3, "LED preset", unit_presets[model.pixel().preset].label);
    rows.row(4, "LED level", std::to_string(model.pixel().level));
}

void draw_unit(Canvas& c, UnitRows& rows, const DualButtonMock& model)
{
    constexpr std::array<std::string_view, 2> tags{"Red", "Blue"};
    const auto& buttons = model.buttons();
    for (unsigned i = 0; i < buttons.size(); ++i) {
        const auto& button = buttons[i];
        const int y = 55 + i * 41;
        c.text(18, y, tags[i], button.pressed ? c.theme.accent : c.theme.muted, true);
        c.right(118, y + 1, button.count <= 99999 ? std::to_string(button.count) : "99k+", c.theme.text);
        const auto tenths = button.held.count() / 100;
        const auto duration = tenths < 100000 ? std::to_string(tenths / 10) + "." +
                                               std::to_string(tenths % 10) + " s" : "9999 s+";
        c.text(18, y + 19, duration, c.theme.text);
        rows.row(i, tags[i], button.pressed ? "Pressed" : "Released");
    }
    rows.row(2, "Reset stats", "Enter");
    c.text(136, 110, "Counts + hold by ZML", c.theme.muted);
    c.text(136, 130, "Enter toggles input", c.theme.muted);
}

void draw_unit(Canvas& c, UnitRows& rows, const RgbMock& model)
{
    c.text(18, 55, "SIM applied", c.theme.muted);
    for (int i = 0; i < RgbMock::leds; ++i) {
        const int x = 16 + i * 35;
        c.box(x, 74, 30, 26, i == model.led());
        c.text(x + 11, 72, std::to_string(i + 1), c.theme.text);
        unit_lamp(c, x + 3, 89, 24, model.applied()[i]);
    }
    c.text(18, 108, "Draft preview", c.theme.muted);
    unit_lamp(c, 18, 128, 99, model.preview());
    rows.row(0, "LED", std::to_string(model.led() + 1));
    rows.row(1, "Preset", model.preset_label());
    rows.row(2, "Red", std::to_string(model.channel(0)));
    rows.row(3, "Green", std::to_string(model.channel(1)));
    rows.row(4, "Blue", std::to_string(model.channel(2)));
    rows.row(5, "Brightness", std::to_string(model.draft().level));
    rows.row(6, "Apply LED", "Enter");
    rows.row(7, "All off", "Enter");
    c.text(136, 136, "One LED per apply", c.theme.muted);
}

#include "unit-expansion-ui.inc"

void draw_unit_mock(Canvas& c, const Module& module, const UnitMock& mock, std::string_view instance = {})
{
    c.bitmap(11, 28, module.icon, c.theme.accent);
    const auto title = !instance.empty() ? instance :
                       module.type == ModuleType::flashlight ? without_prefix(module.name, "M5Stack ") : module.name;
    c.fit(34, 28, 228, title, c.theme.text, true);
    c.right(309, 28, "MOCK", c.theme.warning);
    c.box(10, 52, 116, 95);
    std::visit([&](const auto& model) {
        UnitRows rows(c, mock.row(), model.fields);
        draw_unit(c, rows, model);
    }, mock.state());
    c.footer("F/X Focus  Z/C Change  Enter Act  Esc Back");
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

void draw_envii(Canvas& c, const Module& module, const EnvSession& session, EnvMetric graph,
                std::string_view instance = {})
{
    const auto state = session.state();
    c.bitmap(11, 28, module.icon, c.theme.accent);
    c.text(33, 28, instance.empty() ? "ENV-II" : instance, c.theme.text, true);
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
        const bool selected = graph == metric;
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
    draw_env_graph(c, session, graph);
    switch (state) {
    case EnvState::ready: c.footer("Z/C Graph   Enter Start   Esc Back"); break;
    case EnvState::running: c.footer(instance.empty() ? "Z/C Graph   Enter Pause   Esc Stop" : "Z/C Graph   Enter Pause   Esc Back"); break;
    case EnvState::paused: c.footer(instance.empty() ? "Z/C Graph   Enter Resume   Esc Stop" : "Z/C Graph   Enter Resume   Esc Back"); break;
    case EnvState::failed: c.footer("Z/C Graph   Enter Retry   Esc Back"); break;
    case EnvState::blocked: break;
    }
}

void draw_runtime(Canvas& c, const LabSession& setup, const SessionRuntime& runtime)
{
    if (runtime.page() == RuntimePage::module) {
        const auto& row = runtime.row(runtime.focus());
        const auto* module = catalog_entry(setup.instances[row.saved_index].type_id);
        const auto label = instance_label(setup, row.saved_index, module);
        if (const auto* env = row.env()) draw_envii(c, *module, env->session, env->metric, label);
        else draw_unit_mock(c, *module, *row.unit(), label);
        return;
    }
    const bool stopping = runtime.page() == RuntimePage::stop;
    c.right(308, 29, "MOCK", c.theme.warning);
    if (stopping) {
        c.text(11, 28, "Stop session?", c.theme.text, true);
        c.fit(12, 46, 296, setup.name, c.theme.accent);
        c.text(12, 67, "Discard all mock changes and history?", c.theme.warning);
        session_row(c, 91, "Cancel", !runtime.confirm_stop());
        session_row(c, 112, "Stop session", runtime.confirm_stop());
        c.footer("F/X Select  Enter Confirm  Esc Cancel");
        return;
    }
    const int size = runtime.size();
    c.fit(11, 28, 246, setup.name, c.theme.text, true);
    c.box(10, 47, 108, 18, runtime.focus() == -1);
    c.text(16, 48, "Stop session", c.theme.text);
    c.text(128, 48, std::to_string(runtime.available()) + "/" + std::to_string(size) + " available", c.theme.accent);
    c.right(308, 48, "Page " + std::to_string(runtime.first() / explorer_page_rows + 1) + "/" +
            std::to_string((size + explorer_page_rows - 1) / explorer_page_rows), c.theme.muted);
    for (int i = runtime.first(); i < std::min(runtime.first() + explorer_page_rows, size); ++i) {
        const auto& row = runtime.row(i);
        draw_instance_row(c, setup, row.saved_index, row.node, 10, 68 + 27 * (i - runtime.first()),
                          i == runtime.focus(), row.status(), true, 26);
    }
    if (runtime.focus() == -1) c.footer("F/X Focus  Enter Stop  Esc Stop");
    else if (runtime.row(runtime.focus()).node.effective != Availability::present)
        c.footer("F/X Focus  Z/C Page  Unavailable  Esc Stop");
    else c.footer("F/X Focus  Z/C Page  Enter Open  Esc Stop");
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
    c.footer("Esc/Backspace  Home");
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
    case Screen::envii: draw_envii(c, modules[app.module_index()], app.env_session(), app.env_metric()); break;
    case Screen::unit_mock: draw_unit_mock(c, modules[app.module_index()], *app.unit_mock()); break;
    case Screen::diagnostics: draw_diagnostics(c, app.diagnostics()); break;
    case Screen::sessions:
        if (const auto* runtime = app.sessions().runtime()) draw_runtime(c, *app.sessions().selected(), *runtime);
        else draw_sessions(c, app.sessions());
        break;
    case Screen::settings: draw_settings(c, app); break;
    case Screen::about: draw_about(c); break;
    case Screen::exit: break;
    }
}

} // namespace zml
