// Private to render.cpp, using its Canvas, UnitRows and bitmap typography.
std::string unit_hex(unsigned value)
{
    char text[16];
    std::snprintf(text, sizeof text, "0x%02X", value);
    return text;
}

void unit_bar(Canvas& c, int x, int y, int w, unsigned value, unsigned limit)
{
    c.fill(x, y, w, 7, c.theme.line);
    c.fill(x + 1, y + 1, (w - 2) * std::min(value, limit) / limit, 5, c.theme.accent);
}

void draw_unit(Canvas& c, UnitRows& rows, const PaHubMock& model)
{
    const auto mask = model.mask();
    for (unsigned i = 0; i < pahub_channels; ++i) {
        const int x = 16 + (i % 3) * 35, y = 57 + (i / 3) * 29;
        c.box(x, y, 34, 24, i == model.channel());
        c.text(x + 5, y, "CH" + std::to_string(i), c.theme.text);
        const auto color = !mask ? c.theme.error : (*mask & (1U << i)) ? c.theme.accent : c.theme.line;
        c.fill(x + 6, y + 17, 22, 3, color);
    }
    c.text(17, 118, mask ? "Mask " + unit_hex(*mask) : "No reply", mask ? c.theme.text : c.theme.error);
    rows.row(0, "Channel", "CH" + std::to_string(model.channel()));
    rows.row(1, "All channels off", "Enter");
    rows.row(2, "Fixture link", model.online() ? "OK" : "Fault");
    c.text(136, 108, "Enter toggles channel", c.theme.muted);
    c.text(136, 129, "Presence unknown", c.theme.muted);
}

std::string ext_value(ExtMode mode, unsigned value)
{
    if (mode == ExtMode::input || mode == ExtMode::output) return value ? "High" : "Low";
    if (mode == ExtMode::servo) return std::to_string(value) + " deg";
    if (mode == ExtMode::pwm) return std::to_string(value) + "%";
    return std::to_string(value);
}

void draw_unit(Canvas& c, UnitRows& rows, const ExtIoMock& model)
{
    constexpr std::array<std::string_view, 6> short_modes{"IN", "OUT", "ADC", "SRV", "RGB", "PWM"};
    for (unsigned i = 0; i < ext_channels; ++i) {
        const int x = 14 + (i % 4) * 27, y = 55 + (i / 4) * 26;
        const auto mode = model.channels()[i].mode;
        c.box(x, y, 26, 25, i == model.selected());
        c.text(x + 9, y - 2, std::to_string(i), c.theme.text);
        c.fit(x + 3, y + 10, 22, model.online() ? short_modes[static_cast<unsigned>(mode)] : "--", c.theme.muted);
    }
    const auto& ch = model.channel();
    const auto current = model.input(model.selected());
    if (!model.online()) {
        c.text(17, 110, "No reply", c.theme.error);
    } else if (current) {
        c.fit(16, 105, 108, "SIM " + ext_value(ch.mode, *current), c.theme.text);
        unit_bar(c, 17, 125, 102, *current, ch.mode == ExtMode::adc ? 4095 : 1);
    } else if (ch.applied) {
        c.fit(16, 105, 108, "SIM " + (ch.mode == ExtMode::rgb ? unit_hex(*ch.applied) : ext_value(ch.mode, *ch.applied)), c.theme.text);
        if (ch.mode == ExtMode::rgb) unit_lamp(c, 17, 125, 102, *ch.applied);
        else unit_bar(c, 17, 125, 102, *ch.applied, ch.mode == ExtMode::servo ? 180 : ch.mode == ExtMode::pwm ? 100 : 1);
    } else c.text(16, 110, "Not applied", c.theme.muted);
    rows.row(0, "Channel", "IO" + std::to_string(model.selected()));
    rows.row(1, "Mode draft", ext_modes[static_cast<unsigned>(ch.draft_mode)]);
    rows.row(2, ch.mode == ExtMode::adc ? "Stimulus raw" : "Stimulus", current ? ext_value(ch.mode, *current) : "--");
    rows.row(3, "Output draft", current || !model.online() ? "--" : ch.mode == ExtMode::rgb ?
             std::string(unit_presets[ch.draft].label) : ext_value(ch.mode, ch.draft));
    rows.row(4, "Fixture link", model.online() ? "OK" : "Fault");
    if (model.online() && model.result() != ExtIoMock::Result::ready) {
        const bool ok = model.result() == ExtIoMock::Result::applied;
        c.text(136, 135, ok ? "Applied in mock" : "Invalid for mode", ok ? c.theme.success : c.theme.error);
    }
}
