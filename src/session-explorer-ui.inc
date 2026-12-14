// Private to render.cpp to share its Canvas, catalog labels and themes.
Color explorer_color(const Canvas& c, Availability value)
{
    switch (value) {
    case Availability::present: return c.theme.success;
    case Availability::missing: return c.theme.error;
    case Availability::unreachable: return c.theme.warning;
    default: return c.theme.muted;
    }
}

std::string_view availability_label(Availability value) { return availability_labels[static_cast<int>(value)]; }

std::string explorer_route(const LabInstance& item, const ExplorerNode& node)
{
    std::string label;
    switch (item.route.kind) {
    case RouteKind::unspecified:
        return node.observation == Availability::local_mock ? "Unassigned / Local mock" : "Unassigned";
    case RouteKind::grove: label = "Grove"; break;
    case RouteKind::ext: label = "EXT (unverified)"; break;
    case RouteKind::parent: label = item.route.channel ? "CH" + std::to_string(*item.route.channel) : "No channel"; break;
    }
    if (node.plan == ExplorerPlan::legacy) return "Legacy " + label;
    if (!node.path_supported) return "Path warning / " + label;
    return label;
}

void explorer_header(Canvas& c, std::string_view title)
{
    c.text(11, 28, title, c.theme.text, true);
    c.right(308, 29, "SIM ONLY", c.theme.warning);
}

void topology_edge(Canvas& c, bool dashed, int x, int begin, int end, bool vertical, Color color)
{
    if (!dashed) {
        if (vertical) c.line(x, begin, x, end, color);
        else c.line(begin, x, end, x, color);
        return;
    }
    for (int p = begin; p <= end; p += 5) {
        const int stop = std::min(p + 2, end);
        if (vertical) c.line(x, p, x, stop, color);
        else c.line(p, x, stop, x, color);
    }
}

void draw_instance_row(Canvas& c, const LabSession& setup, int index, const ExplorerNode& node,
                       int x, int y, bool focused, std::string_view status, bool bright, int height)
{
    const auto& item = setup.instances[index];
    const auto* module = catalog_entry(item.type_id);
    const auto color = explorer_color(c, node.effective);
    const int status_left = 303 - text_width(c.theme.body, status);
    c.box(x, y, 310 - x, height, focused);
    const int second = y + height - 13;
    if (module) {
        const auto ink = node.effective == Availability::missing && !bright ?
                         c.theme.muted : color;
        c.bitmap(x + 5, y + (height - 16) / 2, module->icon, ink);
    } else c.text(x + 8, y + 1, "?", c.theme.muted);
    c.fit(x + 24, y - 2, status_left - x - 27, instance_label(setup, index, module), c.theme.text);
    c.right(303, y - 2, status, color);
    auto route = explorer_route(item, node);
    if (node.parent >= 0) {
        const auto& parent = setup.instances[node.parent];
        route += " via " + instance_label(setup, node.parent, catalog_entry(parent.type_id));
    }
    c.fit(x + 24, second, 268 - x - 24, route, c.theme.muted);
    c.right(303, second, node.required ? "REQ" : "OPT", c.theme.muted);
}

void draw_explorer_topology(Canvas& c, const LabSession& setup, const SessionExplorer& explorer)
{
    explorer_header(c, "Session Explorer");
    const auto scenario = explorer.scenario();
    c.box(10, 46, 159, 17, explorer.focus() == 0);
    c.fit(16, 46, 149, scenario ? explorer_scenarios[static_cast<unsigned>(*scenario)] : "Choose scenario", c.theme.text);
    c.box(174, 46, 136, 17, explorer.focus() == 1);
    c.text(180, 46, "Readiness", c.theme.text);
    c.box(10, 66, 300, 16);
    c.text(16, 65, "Cardputer Zero", c.theme.accent);
    c.fit(124, 65, 138, setup.name, c.theme.muted);
    const auto count = explorer.page_count();
    if (count) {
        c.right(304, 65, std::to_string(explorer.page_index() + 1) + "/" + std::to_string(count), c.theme.text);
    } else c.text(17, 103, "Empty setup. Add modules in Edit setup.", c.theme.muted);
    const int first = explorer.page_index() * explorer_page_rows;
    const int last = std::min(first + explorer_page_rows, explorer.size());
    const auto card_x = [](const ExplorerNode& n) { return 33 + 10 * std::min(n.depth, 3); };
    const auto row_y = [first](int row) { return 84 + 22 * (row - first); };
    for (int row = first; row < last; ++row) {
        const auto& node = explorer.node(explorer.ordered_index(row));
        if (node.plan == ExplorerPlan::unassigned) continue;
        int x = 16, start = 82;
        if (node.parent >= 0) {
            x += 10 * std::min(node.depth, 3);
            start = 88;
            for (int i = first; i < row; ++i) {
                if (explorer.ordered_index(i) == node.parent) start = row_y(i) + 10;
            }
        }
        const int y = row_y(row) + 10;
        const bool dashed = node.effective == Availability::missing || node.effective == Availability::unreachable;
        const auto color = explorer_color(c, node.effective);
        if (start == 88) { // Continuation from a parent on an earlier page.
            c.line(x - 2, start + 2, x, start, color);
            c.line(x, start, x + 2, start + 2, color);
        }
        topology_edge(c, dashed, x, start, y, true, color);
        topology_edge(c, dashed, y, x, card_x(node), false, color);
    }
    for (int row = first; row < last; ++row) {
        const int index = explorer.ordered_index(row);
        const auto& node = explorer.node(index);
        const int x = card_x(node), y = row_y(row);
        draw_instance_row(c, setup, index, node, x, y, explorer.focus() == row + explorer_toolbar_rows,
                          node.known ? availability_label(node.effective) : "Unknown type", explorer.pulse_bright(), 21);
    }
    c.footer("F/X Focus  Z/C Page  Enter Open  Esc Back");
}

void draw_explorer_scenarios(Canvas& c, const SessionExplorer& explorer)
{
    explorer_header(c, "Mock availability");
    for (unsigned i = 0; i < explorer_scenarios.size(); ++i) {
        const auto scenario = static_cast<ExplorerScenario>(i);
        const bool applies = explorer.scenario_applies(scenario);
        session_row(c, 47 + static_cast<int>(i) * 17, explorer_scenarios[i],
                    static_cast<int>(i) == explorer.scenario_focus(),
                    !applies ? "Not applicable" : explorer.scenario() == scenario ? "Active" : "", nullptr, applies);
    }
    c.text(17, 134, explorer.scenario_rejected() ? "No matching instance. Nothing changed." :
          "Custom values are edited in Inspect.", explorer.scenario_rejected() ? c.theme.warning : c.theme.muted);
    c.footer("F/X Select  Enter Apply  Esc Back");
}

void draw_explorer_instance(Canvas& c, const LabSession& setup, const SessionExplorer& explorer)
{
    const int index = explorer.inspected();
    const auto& node = explorer.node(index);
    const auto& item = setup.instances[index];
    const auto* module = catalog_entry(item.type_id);
    explorer_header(c, explorer.page() == ExplorerPage::observation ? "Edit mock observation" : "Inspect instance");
    if (module) c.bitmap(14, 46, module->icon, c.theme.accent);
    c.fit(34, 45, 205, instance_label(setup, index, module), c.theme.text, true);
    c.right(306, 47, item.required ? "Required" : "Optional", c.theme.muted);
    if (explorer.page() == ExplorerPage::observation) {
        c.text(16, 69, "Transient only. Saved setup unchanged.", c.theme.muted);
        const auto draft = explorer.observation_draft();
        session_row(c, 91, "Observation", true, availability_label(draft));
        c.text(16, 119, node.allows_local_mock ? "Local mock runs without a route." :
               "Present does not validate wiring.", c.theme.muted);
        c.footer("Z/C Change  Enter Confirm  Esc Cancel");
        return;
    }
    auto route = explorer_route(item, node);
    if (node.parent >= 0) {
        const auto& parent = setup.instances[node.parent];
        route += " via " + instance_label(setup, node.parent, catalog_entry(parent.type_id));
    }
    c.fit(14, 59, 292, module ? module->name : std::string_view(item.type_id), c.theme.muted);
    c.fit(14, 73, 292, "Plan: " + route, c.theme.muted);
    const auto status = "Obs: " + std::string(availability_label(node.observation)) +
                        "  Effective: " + std::string(availability_label(node.effective));
    c.fit(14, 87, 292, status, explorer_color(c, node.effective));
    if (const auto graph = instance_graph(item)) {
        const auto value = *graph == EnvMetric::temperature ? "Temperature" : *graph == EnvMetric::humidity ? "Humidity" : "Pressure";
        c.fit(14, 103, 292, "Saved default graph: " + std::string(value), c.theme.text);
    } else if (const auto led = instance_led_preset(item)) {
        c.fit(14, 103, 292, "Saved LED preset: " + std::string(unit_presets[*led].label), c.theme.text);
    } else if (const auto plan = instance_expansion_plan(item)) {
        c.fit(14, 103, 292, std::string(plan->label) + ": " + plan->value, c.theme.text);
    } else if (!node.known || item.configuration.version != 1 || !item.configuration.data.empty() ||
               supports_expansion_plan(item.type_id) || supports_led_plan(item.type_id) || item.type_id == "m5stack.env-ii") {
        c.fit(14, 103, 292, "Unsupported config v" + std::to_string(item.configuration.version) + " kept (" +
              std::to_string(item.configuration.data.size()) + " bytes)", c.theme.warning);
    } else c.text(14, 103, "No saved module settings", c.theme.muted);
    c.text(14, 121, node.allows_local_mock ? "Select Local mock to run unassigned." :
           node.known ? "Read-only setup. Live access blocked." : "Unknown module type. Kept as saved.", c.theme.muted);
    c.footer(node.known ? "Enter Edit mock observation  Esc Back" : "Esc/Backspace Back");
}

void draw_explorer_readiness(Canvas& c, const SessionExplorer& explorer)
{
    const bool summary = explorer.page() == ExplorerPage::summary;
    explorer_header(c, summary ? "Readiness summary" : "Session readiness");
    const auto status = explorer.readiness();
    constexpr std::array<std::string_view, 5> status_text{
        "Empty setup", "Apply a mock scenario first", "Required instances unavailable", "Optional instances unavailable", "Simulated ready"};
    c.text(13, 46, status_text[static_cast<unsigned>(status)],
           status == ExplorerReadiness::ready ? c.theme.success : status == ExplorerReadiness::blocked ? c.theme.error : c.theme.warning);
    const auto& totals = explorer.counts();
    auto count = [&](int x, int y, const char* label, int value, Color color) {
        c.text(x, y, std::string(label) + " " + std::to_string(value), color);
    };
    count(13, 66, "Total", totals.total, c.theme.text);
    count(160, 66, "Available", totals.available, c.theme.text);
    count(13, 82, "Required out", totals.required_unavailable, totals.required_unavailable ? c.theme.error : c.theme.muted);
    count(160, 82, "Optional out", totals.optional_unavailable, totals.optional_unavailable ? c.theme.warning : c.theme.muted);
    count(13, 98, "Unknown obs", totals.unknown_observations, c.theme.muted);
    count(160, 98, "Plan warnings", totals.topology_warnings, c.theme.muted);
    if (summary) {
        if (explorer.can_start()) session_row(c, 121, "Start mock session", true);
        else c.text(13, 123, "No usable mock instances", c.theme.warning);
        c.footer(explorer.can_start() ? "Enter Start  Esc Back" : "Esc/Backspace Back");
    } else if (status == ExplorerReadiness::ready || status == ExplorerReadiness::optional_gap) {
        session_row(c, 121, status == ExplorerReadiness::optional_gap ? "Continue anyway" : "Continue", true, "Summary");
        c.footer("Enter Open summary  Esc Back");
    } else {
        c.text(13, 123, "Live access blocked.", c.theme.muted);
        c.footer("Esc/Backspace Back");
    }
}

void draw_session_explorer(Canvas& c, const LabSession& setup, const SessionExplorer& explorer)
{
    switch (explorer.page()) {
    case ExplorerPage::topology: draw_explorer_topology(c, setup, explorer); break;
    case ExplorerPage::scenarios: draw_explorer_scenarios(c, explorer); break;
    case ExplorerPage::instance:
    case ExplorerPage::observation: draw_explorer_instance(c, setup, explorer); break;
    case ExplorerPage::readiness:
    case ExplorerPage::summary: draw_explorer_readiness(c, explorer); break;
    }
}
