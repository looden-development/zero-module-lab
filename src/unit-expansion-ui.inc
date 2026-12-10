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
    constexpr std::array<std::string_view, 6> short_modes{"IN", "DO", "AD", "SV", "RG", "PW"};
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
    if (model.online()) c.fit(16, 132, 108, "Mode " + std::string(ext_modes[static_cast<unsigned>(ch.mode)]), c.theme.muted);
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

void draw_unit(Canvas& c, UnitRows& rows, const FlashLightMock& model)
{
    const auto state = model.light();
    const auto light = state == LightState::flash ? c.theme.warning :
                       state == LightState::reduced ? c.theme.muted :
                       state == LightState::torch ? c.theme.accent : c.theme.line;
    c.fill(19, 76, 33, 29, c.theme.line, 4);
    c.fill(22, 79, 27, 23, c.theme.panel, 3);
    c.fill(48, 77, 9, 27, light, 2);
    if (model.requested_on()) {
        c.line(61, 90, 113, 90, light);
        c.line(61, 83, 106, 65, light);
        c.line(61, 97, 106, 115, light);
        if (state == LightState::flash) {
            c.line(64, 87, 111, 77, light);
            c.line(64, 93, 111, 103, light);
        }
    }
    c.text(17, 119, state == LightState::reduced ? "Reduced" : state == LightState::off ? "Off" :
                    state == LightState::flash ? "Flash" : "Torch", c.theme.text);
    rows.row(0, "Mode (SIM S1)", model.mode() == FlashMode::torch ? "Torch" : "Flash");
    rows.row(1, "Request on", model.requested_on() ? "EN high" : "Enter");
    rows.row(2, "Request off", model.requested_on() ? "Enter" : "EN low");
    c.fit(137, 110, 169, model.mode() == FlashMode::flash ? "220 ms typ. then dim" : "No torch timeout", c.theme.muted);
    c.text(137, 130, "No physical output", c.theme.muted);
}

void draw_unit(Canvas& c, UnitRows& rows, const InfraredMock& model)
{
    const auto& capture = model.frame();
    constexpr std::string_view modes[]{"RX fixture", "TX preview"};
    c.text(17, 55, modes[model.transmit()], c.theme.muted);
    if (capture.size) {
        constexpr unsigned span = 18000;
        unsigned elapsed = 0;
        int x = 17;
        for (unsigned i = 0; i < capture.size && elapsed < span; ++i) {
            const int y = i % 2 ? 96 : 78;
            if (i) c.line(x, y, x, i % 2 ? 78 : 96, c.theme.accent);
            elapsed = std::min(span, elapsed + capture.microseconds[i]);
            const int stop = 17 + 100 * elapsed / span;
            c.line(x, y, stop, y, c.theme.accent);
            x = stop;
        }
        c.text(17, 100, "First 18 ms", c.theme.muted);
        if (const auto data = model.decoded()) {
            c.fit(17, 122, 102, unit_hex(data->address) + " / " + unit_hex(data->command), c.theme.text);
        } else c.text(17, 122, std::to_string(capture.size) + " pulses", c.theme.text);
    } else c.text(17, 86, "No capture", c.theme.text);
    rows.row(0, "Mode", modes[model.transmit()]);
    rows.row(1, "Fixture", InfraredMock::fixtures[model.fixture()]);
    constexpr std::string_view status[]{"Ready", "Previewed", "Decoded", "Rejected"};
    rows.row(2, model.transmit() ? "Preview TX" : "Inject RX", status[static_cast<unsigned>(model.status())]);
    rows.row(3, "Clear capture", "Enter");
    rows.row(4, "Reset", "Enter");
}

void draw_unit(Canvas& c, UnitRows& rows, const LoraMock& model)
{
    const auto radio = model.radio();
    const auto fix = model.gnss();
    const auto stats = model.counters();
    constexpr std::array<std::string_view, 7> states{
        "Radio idle", "TX pending", "RX pending", "TX complete", "RX complete", "RX timeout", "RX error"};
    if (rows.focus() == 5) {
        c.text(17, 55, "SIM GNSS", c.theme.accent);
        c.text(17, 73, fix ? "Fix" : "No fix", c.theme.text);
        if (fix) {
            c.text(17, 91, "Lat " + std::string(fix->latitude), c.theme.text);
            c.text(17, 107, "Lon " + std::string(fix->longitude), c.theme.text);
            c.text(17, 126, "Sats " + std::to_string(fix->satellites), c.theme.muted);
        }
    } else {
        const bool error = radio == LoraMock::Radio::rx_error || radio == LoraMock::Radio::timeout;
        c.text(17, 55, states[static_cast<unsigned>(radio)], error ? c.theme.error : c.theme.accent);
        c.fit(17, 73, 105, "TX " + std::to_string(stats.tx) + " RX " + std::to_string(stats.rx), c.theme.text);
        c.fit(17, 89, 105, "TO " + std::to_string(stats.timeouts) + " Err " + std::to_string(stats.errors), c.theme.muted);
        if (const auto packet = model.packet()) {
            c.text(17, 105, "RSSI " + std::to_string(packet->rssi) + " dBm", c.theme.text);
            c.text(17, 122, "SNR " + std::to_string(packet->snr) + " dB", c.theme.muted);
        } else if (radio == LoraMock::Radio::tx_pending || radio == LoraMock::Radio::tx_done) {
            c.text(17, 105, "ZML-TX 01", c.theme.text);
        } else if (model.wakeup()) c.text(17, 105, "Fixture wait", c.theme.muted);
    }
    rows.row(0, "LoRa BW", std::to_string(model.bandwidth()) + " kHz");
    rows.row(1, "Spreading factor", std::to_string(model.spreading_factor()));
    rows.row(2, "RX fixture", LoraMock::rx_fixtures[model.fixture()]);
    rows.row(3, "Simulate TX", "Enter");
    rows.row(4, "Simulate RX", "Enter");
    rows.row(5, "GNSS fixture", fix ? "Fix" : "No fix");
    rows.row(6, "Reset mock", "Enter");
    if (rows.focus() == 5) c.text(136, 135, "Synthetic position", c.theme.muted);
    else if (const auto packet = model.packet()) c.text(136, 135, "SIM " + std::string(packet->text), c.theme.muted);
    else c.text(136, 135, "Synthetic radio data", c.theme.muted);
}
