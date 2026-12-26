#include "PluginEditor.h"
#include <cmath>

namespace {
const juce::Colour navy { 0xff182135 }, navyDark { 0xff0e1424 }, gold { 0xffd7a86a }, cream { 0xfff1e6d0 },
                   brass { 0xffc59a5f }, brassDark { 0xff6e5231 }, electric { 0xff46a0ff }, ledOff { 0xff3a2c20 };
constexpr int kW = 1200, kH = 780;
juce::Font serif(float size) { return juce::Font(juce::FontOptions("Georgia", size, juce::Font::bold)); }
float dbOf(float linear) { return linear > 1.0e-6f ? 20.0f * std::log10(linear) : -120.0f; }
void screw(juce::Graphics& g, float x, float y) {
    g.setColour(brassDark); g.fillEllipse(x - 10, y - 10, 20, 20);
    g.setColour(brass); g.fillEllipse(x - 8, y - 8, 16, 16);
    g.setColour(navyDark); g.drawLine(x - 5, y + 3, x + 5, y - 3, 2.5f);
}
void led(juce::Graphics& g, float x, float y, bool on, juce::Colour colour) {
    if (on) { g.setColour(colour.withAlpha(0.35f)); g.fillEllipse(x - 9, y - 9, 18, 18); }
    g.setColour(on ? colour : ledOff); g.fillEllipse(x - 5, y - 5, 10, 10);
}
}

DrowzyLook::DrowzyLook() {
    setColour(juce::Slider::textBoxTextColourId, cream);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::ComboBox::backgroundColourId, navyDark);
    setColour(juce::ComboBox::textColourId, cream);
    setColour(juce::ComboBox::outlineColourId, brassDark);
    setColour(juce::ComboBox::arrowColourId, gold);
    setColour(juce::TextButton::buttonColourId, navyDark);
    setColour(juce::TextButton::textColourOffId, gold);
    setColour(juce::PopupMenu::backgroundColourId, navyDark);
    setColour(juce::PopupMenu::textColourId, cream);
}

void DrowzyLook::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float pos,
                                  float start, float end, juce::Slider& s) {
    const float cx = x + width * 0.5f, cy = y + height * 0.5f;
    const float r = juce::jmax(10.0f, juce::jmin(width * 0.5f, height * 0.5f) - 18.0f);
    // Escala impresa: las posiciones salen del rango real del parámetro
    g.setFont(serif(11.0f));
    for (const auto& item : juce::StringArray::fromTokens(s.getProperties()["ticks"].toString(), "|", "")) {
        const auto value = item.upToFirstOccurrenceOf("=", false, false).getDoubleValue();
        const auto text = item.fromFirstOccurrenceOf("=", false, false);
        const float a = start + (float) s.valueToProportionOfLength(value) * (end - start);
        const float dx = std::sin(a), dy = -std::cos(a);
        g.setColour(gold); g.drawLine(cx + dx * (r + 3), cy + dy * (r + 3), cx + dx * (r + 8), cy + dy * (r + 8), 1.5f);
        g.drawText(text, juce::Rectangle<float>(34.0f, 12.0f).withCentre({ cx + dx * (r + 19), cy + dy * (r + 15) }), juce::Justification::centred, false);
    }
    g.setColour(juce::Colours::black.withAlpha(0.45f)); g.fillEllipse(cx - r + 2, cy - r + 5, r * 2, r * 2);
    g.setColour(navyDark); g.fillEllipse(cx - r, cy - r, r * 2, r * 2);
    const float c = r * 0.8f;
    g.setGradientFill(juce::ColourGradient(cream.interpolatedWith(brass, 0.4f), cx - c, cy - c, brassDark, cx + c, cy + c, false));
    g.fillEllipse(cx - c, cy - c, c * 2, c * 2);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    for (float k = c * 0.2f; k < c; k += 3.0f) g.drawEllipse(cx - k, cy - k, k * 2, k * 2, 0.8f);
    const float a = start + pos * (end - start);
    g.setColour(juce::Colours::white);
    g.drawLine(cx + std::sin(a) * c * 0.25f, cy - std::cos(a) * c * 0.25f, cx + std::sin(a) * c * 0.95f, cy - std::cos(a) * c * 0.95f, 3.0f);
}

void DrowzyLook::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) {
    const bool topMeansOn = b.getProperties()["topMeansOn"];
    const bool up = topMeansOn ? b.getToggleState() : ! b.getToggleState();
    const float cx = b.getWidth() * 0.5f, cy = b.getHeight() * 0.5f;
    g.setFont(serif(11.0f));
    g.setColour(up ? cream : gold.withAlpha(0.6f));
    g.drawText(b.getProperties()["top"].toString(), 0, 0, b.getWidth(), 13, juce::Justification::centred, false);
    g.setColour(up ? gold.withAlpha(0.6f) : cream);
    g.drawText(b.getProperties()["bottom"].toString(), 0, b.getHeight() - 13, b.getWidth(), 13, juce::Justification::centred, false);
    const float travel = juce::jlimit(5.0f, 14.0f, cy - 18.0f);   // la palanca nunca tapa los rotulos
    g.setColour(brassDark); g.fillEllipse(cx - 9, cy - 9, 18, 18);
    g.setColour(navyDark); g.fillEllipse(cx - 6, cy - 6, 12, 12);
    const float tip = up ? cy - travel : cy + travel;
    g.setColour(brass); g.drawLine(cx, cy, cx, tip, 6.0f);
    g.setColour(highlighted ? juce::Colours::white : cream); g.fillEllipse(cx - 5, tip - 5, 10, 10);
}

float VuMeter::position(float db) const {
    static const float grDb[] { -60, -40, -30, -20, -10, -6, -3, 0 };
    static const float grAt[] { 0.0f, 0.12f, 0.22f, 0.36f, 0.57f, 0.72f, 0.85f, 1.0f };
    static const float pkDb[] { -60, -40, -20, -10, -7, -3, 0 };
    static const float pkAt[] { 0.0f, 0.17f, 0.37f, 0.52f, 0.65f, 0.80f, 1.0f };
    const float* d = gr ? grDb : pkDb; const float* p = gr ? grAt : pkAt; const int n = gr ? 8 : 7;
    if (db <= d[0]) return p[0];
    for (int i = 1; i < n; ++i) if (db <= d[i]) return juce::jmap(db, d[i - 1], d[i], p[i - 1], p[i]);
    return p[n - 1];
}

void VuMeter::setValues(float a, float b, bool showSecond) {
    second = showSecond;
    if (gr) {   // a, b = reducción en dB (positiva); se dibuja en negativo
        auto follow = [](float shown, float target) { return target < shown ? target : shown + (target - shown) * 0.25f; };
        shownA = follow(juce::jlimit(-60.0f, 0.0f, shownA), -juce::jmin(a, 60.0f));
        shownB = follow(juce::jlimit(-60.0f, 0.0f, shownB), -juce::jmin(b, 60.0f));
    } else {    // subida inmediata, caída de unos 20 dB/s
        shownA = juce::jmax(dbOf(a), shownA - 0.7f);
        shownB = juce::jmax(dbOf(b), shownB - 0.7f);
    }
    repaint();
}

void VuMeter::paint(juce::Graphics& g) {
    const auto area = getLocalBounds().toFloat();
    g.setColour(navyDark); g.fillRoundedRectangle(area, 8.0f);
    const auto face = area.reduced(8.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffb9dcff), face.getCentreX(), face.getCentreY(),
                                           juce::Colour(0xff4f7fd6), face.getX(), face.getY(), true));
    g.fillRoundedRectangle(face, 4.0f);
    const float cx = face.getCentreX(), cy = face.getBottom() + 45.0f, r = face.getHeight() * 1.02f;
    auto angle = [](float p) { return -0.82f + 1.64f * p; };
    auto point = [cx, cy](float a, float radius) { return juce::Point<float>(cx + std::sin(a) * radius, cy - std::cos(a) * radius); };
    juce::Path arc; arc.addCentredArc(cx, cy, r, r, 0.0f, angle(0.0f), angle(1.0f), true);
    g.setColour(navyDark); g.strokePath(arc, juce::PathStrokeType(2.0f));
    g.setFont(serif(13.0f));
    const std::vector<float> marks = gr ? std::vector<float> { -60, -40, -20, -10, -6, -3, 0 } : std::vector<float> { -60, -40, -20, -10, -7, -3, 0 };
    for (float m : marks) {
        const float a = angle(position(m));
        g.drawLine({ point(a, r), point(a, r + 9) }, 2.0f);
        g.drawText(juce::String((int) m), juce::Rectangle<float>(30, 14).withCentre(point(a, r + 21)), juce::Justification::centred, false);
    }
    auto needle = [&](float value, juce::Colour colour) {
        g.setColour(colour); g.drawLine({ point(angle(position(value)), 75.0f), point(angle(position(value)), r + 4) }, 2.5f);
    };
    needle(shownA, navyDark);
    if (second) needle(shownB, juce::Colour(0xffa8202c));
    g.setColour(navyDark); g.setFont(serif(14.0f));
    juce::String caption = gr ? juce::String("GAIN REDUCTION  ") + juce::String(shownA, 1) + " dB"
                              : juce::String("IN ") + (shownA > -90 ? juce::String(shownA, 1) : juce::String("-inf"))
                                + "    OUT " + (shownB > -90 ? juce::String(shownB, 1) : juce::String("-inf")) + " dB";
    g.drawText(caption, face.withTop(face.getBottom() - 24.0f), juce::Justification::centred, false);
}

DrowzyEditor::DrowzyEditor(DrowzyProcessor& p) : juce::AudioProcessorEditor(p), proc(p) {
    setLookAndFeel(&look);
    addAndMakeVisible(content);
    content.setBounds(0, 0, kW, kH);
    content.addAndMakeVisible(grMeter); content.addAndMakeVisible(peakMeter);
    grMeter.setBounds(245, 100, 350, 190); peakMeter.setBounds(605, 100, 350, 190);

    addKnob(dz::InputGain, { 60, 100, 140, 150 }, "INPUT", "-24=-24|-12=-12|0=0|12=+12");
    addKnob(dz::Makeup, { 995, 85, 140, 140 }, "MAKEUP GAIN", "-12=-12|0=0|12=+12");
    addSwitch(dz::MakeupAuto, { 1020, 243, 90, 56 }, "", "Auto", "Manual", true);

    addSwitch(dz::Topology, { 50, 345, 110, 76 }, "TOPOLOGY", "Feed-Fwd", "Feed-Back", false);
    addKnob(dz::Threshold, { 165, 320, 128, 160 }, "THRESHOLD", "-40=-40|-30=-30|-20=-20|-10=-10|0=0|10=+10");
    addKnob(dz::Ratio, { 295, 320, 128, 160 }, "RATIO", "1=1:1|2=2:1|4=4:1|8=8:1|20=20:1");
    addKnob(dz::Attack, { 425, 320, 128, 160 }, "ATTACK", "0.1=0.1|1=1|3=3|10=10|30=30|100=100");
    addKnob(dz::Release, { 555, 320, 128, 160 }, "RELEASE", "10=10|50=50|150=150|500=500|2000=2000");
    addKnob(dz::Knee, { 685, 320, 128, 160 }, "KNEE", "0=Hard|1=Med|2=Soft");
    addKnob(dz::Curve, { 815, 320, 128, 160 }, "CURVE", "0=Clean|1=Vint|2=Punch|3=Limit");
    addSwitch(dz::AutoRelease, { 960, 340, 90, 70 }, "AUTO RELEASE", "On", "Off", true);
    addSwitch(dz::Lookahead, { 1055, 340, 90, 70 }, "LOOKAHEAD", "On", "Off", true);

    addSwitch(dz::PreOn, { 50, 534, 60, 60 }, "PRE", "On", "Off", true);
    addSwitch(dz::PreModel, { 110, 534, 60, 60 }, "", "Tape", "Tube", false);
    addKnob(dz::PreAmount, { 55, 608, 110, 100 }, "PRE AMOUNT", "0=0|100=100");
    addSwitch(dz::PostOn, { 188, 534, 60, 60 }, "POST", "On", "Off", true);
    addSwitch(dz::PostModel, { 248, 534, 60, 60 }, "", "Tape", "Tube", false);
    addKnob(dz::PostAmount, { 193, 608, 110, 100 }, "POST AMOUNT", "0=0|100=100");
    addKnob(dz::Drive, { 325, 534, 120, 125 }, "DRIVE", "0=Min|100=Max");
    addSwitch(dz::SatAuto, { 340, 674, 90, 48 }, "", "Auto", "Manual", true);
    addKnob(dz::Mix, { 465, 560, 120, 140 }, "DRY / WET", "0=0%|50=50|100=100%");

    addSwitch(dz::ScHpf, { 600, 534, 70, 60 }, "HPF 120", "On", "Off", true);
    addSwitch(dz::ScLpf, { 680, 534, 70, 60 }, "LPF 18k", "On", "Off", true);
    addSwitch(dz::Listen, { 760, 534, 70, 60 }, "LISTEN", "On", "Off", true);
    addKnob(dz::Blend, { 600, 609, 115, 99 }, "INT / EXT", "0=Int|100=Ext");
    addKnob(dz::ScGain, { 720, 609, 115, 99 }, "SC GAIN", "-24=-24|0=0|24=+24");

    addSwitch(dz::DualMono, { 858, 545, 80, 70 }, "LINK", "Stereo", "Dual", false);
    addSwitch(dz::MidSide, { 938, 545, 80, 70 }, "M/S", "Stereo", "Mid/Side", false);

    // Oversampling: giratorio manual, fuera de la automatización (no es un parámetro del host)
    osKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    osKnob.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    osKnob.setRange(0.0, 8.0, 1.0);
    osKnob.setRotaryParameters(3.77f, 8.8f, true);
    auto applyOs = [this] { proc.setOversampling(dz::kOsFactors[juce::jlimit(0, 8, (int) std::lround(osKnob.getValue()))]); content.repaint(); };
    osKnob.onValueChange = [this, applyOs] { if (! osKnob.isMouseButtonDown()) applyOs(); };
    osKnob.onDragEnd = applyOs;
    osKnob.setBounds(1040, 600, 100, 100);
    content.addAndMakeVisible(osKnob);

    addSwitch(dz::Bypass, { 1040, 726, 80, 50 }, "", "Bypass", "Activo", true);

    presetBox.addItem("Drowzy Vintage - Default", 1);
    presetBox.addItem("Neutral - Clean", 2);
    presetBox.setTextWhenNothingSelected("Presets de fabrica");
    presetBox.onChange = [this] { if (presetBox.getSelectedId() > 0) proc.applyFactoryPreset(presetBox.getSelectedId() == 2); };
    presetBox.setBounds(915, 18, 200, 24);
    saveButton.onClick = [this] { savePreset(); };
    loadButton.onClick = [this] { loadPreset(); };
    saveButton.setBounds(915, 48, 62, 22); loadButton.setBounds(981, 48, 62, 22);
    for (int pct = 25; pct <= 200; pct += 25) scaleBox.addItem(juce::String(pct) + " %", pct);
    scaleBox.onChange = [this] { setScale(scaleBox.getSelectedId()); };
    scaleBox.setBounds(1047, 48, 68, 22);
    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &saveButton, &loadButton, &scaleBox })
        content.addAndMakeVisible(c);

    setScale(proc.uiScale.load());
    startTimerHz(30);
}

DrowzyEditor::~DrowzyEditor() { stopTimer(); setLookAndFeel(nullptr); }

void DrowzyEditor::addKnob(int pid, juce::Rectangle<int> area, const juce::String& name, const juce::String& ticks) {
    auto s = std::make_unique<juce::Slider>(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
    s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 90, 15);
    s->setRotaryParameters(3.77f, 8.8f, true);
    s->getProperties().set("ticks", ticks);
    s->setBounds(area);
    content.addAndMakeVisible(*s);
    sliderLinks.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, dz::kParams[pid].id, *s));
    labels.push_back({ name, { area.getX() - 10, area.getBottom(), area.getWidth() + 20, 16 }, 13.0f });   // nombre debajo
    knobs[(size_t) pid] = s.get();
    sliders.push_back(std::move(s));
}

void DrowzyEditor::addSwitch(int pid, juce::Rectangle<int> area, const juce::String& name, const juce::String& top,
                             const juce::String& bottom, bool topMeansOn) {
    auto b = std::make_unique<juce::ToggleButton>();
    b->getProperties().set("top", top);
    b->getProperties().set("bottom", bottom);
    b->getProperties().set("topMeansOn", topMeansOn);
    b->setBounds(area);
    content.addAndMakeVisible(*b);
    buttonLinks.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, dz::kParams[pid].id, *b));
    if (name.isNotEmpty()) labels.push_back({ name, { area.getX() - 15, area.getBottom(), area.getWidth() + 30, 15 }, 12.0f });
    switches.push_back(std::move(b));
}

void DrowzyEditor::paintPanel(juce::Graphics& g) {
    g.fillAll(navyDark);
    for (int side = 0; side < 2; ++side) {               // laterales de madera
        const float x = side == 0 ? 0.0f : kW - 34.0f;
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff8a5327), x, 0, juce::Colour(0xff4a2812), x + 34, 0, false));
        g.fillRect(x, 0.0f, 34.0f, (float) kH);
        g.setColour(juce::Colours::black.withAlpha(0.18f));
        for (int i = 0; i < 9; ++i) g.drawLine(x + 3 + i * 3.6f, 0, x + 3 + i * 3.6f + (i % 3) * 2.0f, (float) kH, 1.0f);
    }
    g.setColour(navy); g.fillRoundedRectangle(36, 6, kW - 72, kH - 12, 8);
    g.setColour(juce::Colours::white.withAlpha(0.018f));
    for (int y = 8; y < kH - 8; y += 3) g.drawHorizontalLine(y, 38.0f, kW - 38.0f);
    g.setColour(brass.withAlpha(0.8f)); g.drawRoundedRectangle(36, 6, kW - 72, kH - 12, 8, 1.5f);
    for (float x : { 56.0f, kW - 56.0f }) for (float y : { 26.0f, kH - 24.0f }) screw(g, x, y);
    for (int y : { 78, 312, 508, 724 }) g.drawLine(48, (float) y, kW - 48.0f, (float) y, 1.0f);
    for (int x : { 177, 315, 458, 592, 848, 1026 }) g.drawLine((float) x, 512, (float) x, 720, 0.6f);
    g.drawRoundedRectangle(236, 90, 728, 210, 10, 2.0f);

    g.setColour(gold);
    g.setFont(juce::Font(juce::FontOptions("Segoe Script", 40.0f, juce::Font::bold | juce::Font::italic)));
    g.drawText("Drowzy", 80, 12, 200, 46, juce::Justification::centred, false);
    g.setFont(serif(13.0f)); g.drawText("- The Producer", 110, 56, 170, 16, juce::Justification::centred, false);
    g.setFont(serif(32.0f)); g.drawText("Drowzy Vintage VCA Comp", 320, 22, 560, 40, juce::Justification::centred, false);
    g.setFont(serif(14.0f));
    g.drawText("SATURATION", 50, 514, 390, 18, juce::Justification::centred, false);
    g.drawText("MIX", 465, 514, 120, 18, juce::Justification::centred, false);
    g.drawText("SIDECHAIN", 600, 514, 240, 18, juce::Justification::centred, false);
    g.drawText("STEREO", 858, 514, 160, 18, juce::Justification::centred, false);
    g.drawText("OVERSAMPLING", 1028, 514, 128, 18, juce::Justification::centred, false);
    g.drawEllipse(578, 289, 44, 20, 1.5f); g.drawText("JG", 578, 289, 44, 20, juce::Justification::centred, false);

    for (const auto& l : labels) { g.setColour(gold); g.setFont(serif(l.size)); g.drawText(l.text, l.area, juce::Justification::centred, false); }

    const auto lcd = juce::Rectangle<float>(1040, 542, 100, 48);
    g.setColour(juce::Colour(0xff060a14)); g.fillRoundedRectangle(lcd, 5); g.setColour(brassDark); g.drawRoundedRectangle(lcd, 5, 1.5f);
    g.setColour(electric); g.setFont(serif(28.0f));
    g.drawText(juce::String(proc.getOversampling()) + "x", lcd, juce::Justification::centred, false);
    const float load = proc.cpuLoad.load();
    g.setFont(serif(11.0f)); g.setColour(load > 0.9f ? juce::Colours::orangered : gold);
    g.drawText(juce::String("CPU ") + juce::String(juce::roundToInt(load * 100)) + " %" + (load > 0.9f ? " CORTES" : ""), 1028, 704, 128, 14, juce::Justification::centred, false);

    auto on = [this](int pid) { return proc.apvts.getRawParameterValue(dz::kParams[pid].id)->load() > 0.5f; };
    struct Lamp { const char* text; bool lit; juce::Colour colour; };
    const Lamp lamps[] { { "POWER", ! on(dz::Bypass), juce::Colours::orange }, { "PROTECT", protectHold > 0, juce::Colours::red },
        { "PRE", on(dz::PreOn), electric }, { "POST", on(dz::PostOn), electric }, { "LOOKAHEAD", on(dz::Lookahead), electric },
        { "LISTEN", on(dz::Listen), juce::Colours::yellow }, { "BYPASS", on(dz::Bypass), juce::Colours::red } };
    float x = 90;
    g.setFont(serif(12.0f));
    for (const auto& l : lamps) { led(g, x, 748, l.lit, l.colour); g.setColour(gold); g.drawText(l.text, (int) x + 12, 740, 90, 16, juce::Justification::centredLeft, false); x += 105; }
    const juce::String mode = juce::String(on(dz::Topology) ? "FB" : "FF") + " / " + (on(dz::MidSide) ? "MID-SIDE" : on(dz::DualMono) ? "DUAL MONO" : "STEREO LINK");
    g.setColour(electric); g.drawText(mode, 835, 740, 190, 16, juce::Justification::centred, false);
}

void DrowzyEditor::timerCallback() {
    const float in = proc.meterIn.exchange(0.0f), out = proc.meterOut.exchange(0.0f);
    const float g0 = proc.meterGr0.exchange(0.0f), g1 = proc.meterGr1.exchange(0.0f);
    const float prot = proc.meterProtect.exchange(0.0f);
    protectHold = prot > 0.01f ? 1.0f : juce::jmax(0.0f, protectHold - 0.07f);
    const bool split = proc.apvts.getRawParameterValue("mid_side")->load() > 0.5f || proc.apvts.getRawParameterValue("stereo_link")->load() > 0.5f;
    grMeter.setValues(g0, g1, split);
    peakMeter.setValues(in, out, true);

    const bool autoRel = proc.apvts.getRawParameterValue("auto_release")->load() > 0.5f;
    if (auto* s = knobs[dz::Release]; s != nullptr && autoRel != autoReleaseShown) {
        autoReleaseShown = autoRel;
        s->setAlpha(autoRel ? 0.35f : 1.0f);             // en Auto la perilla queda ignorada por el motor
        s->textFromValueFunction = [autoRel](double v) { return autoRel ? juce::String("AUTO") : juce::String(juce::roundToInt(v)) + " ms"; };
        s->updateText();
    }
    if (! osKnob.isMouseButtonDown())
        for (int i = 0; i < 9; ++i) if (dz::kOsFactors[i] == proc.getOversampling()) osKnob.setValue(i, juce::dontSendNotification);
    if (scaleBox.getSelectedId() != proc.uiScale.load()) setScale(proc.uiScale.load());
    content.repaint(48, 724, kW - 96, 50);
    content.repaint(1028, 540, 128, 180);
}

void DrowzyEditor::setScale(int percent) {
    percent = juce::jlimit(25, 200, percent);
    proc.uiScale = percent;
    scaleBox.setSelectedId(percent, juce::dontSendNotification);
    const float s = percent / 100.0f;
    content.setTransform(juce::AffineTransform::scale(s));
    setSize(juce::roundToInt(kW * s), juce::roundToInt(kH * s));
}

void DrowzyEditor::showScaleMenu() {          // clic derecho: recupera el tamaño aunque esté al 25 %
    juce::PopupMenu menu;
    for (int pct = 25; pct <= 200; pct += 25)
        menu.addItem(pct, juce::String(pct) + " %" + (pct < 75 ? " (texto poco legible)" : ""), true, pct == proc.uiScale.load());
    menu.showMenuAsync(juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<DrowzyEditor>(this)](int result) {
        if (safe != nullptr && result > 0) safe->setScale(result); });
}

void DrowzyEditor::savePreset() {
    chooser = std::make_unique<juce::FileChooser>("Guardar preset", juce::File(), "*.drowzy");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                             | juce::FileBrowserComponent::warnAboutOverwriting, [this](const juce::FileChooser& fc) {
        const auto file = fc.getResult();
        if (file == juce::File()) return;
        if (auto xml = proc.copyFullState().createXml()) file.withFileExtension("drowzy").replaceWithText(xml->toString());
    });
}

void DrowzyEditor::loadPreset() {
    chooser = std::make_unique<juce::FileChooser>("Cargar preset", juce::File(), "*.drowzy");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& fc) {
        const auto file = fc.getResult();
        if (! file.existsAsFile()) return;
        if (auto xml = juce::parseXML(file)) proc.restoreFullState(juce::ValueTree::fromXml(*xml));
    });
}
