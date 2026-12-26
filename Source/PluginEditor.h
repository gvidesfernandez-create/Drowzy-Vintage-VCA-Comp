#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <vector>
#include "PluginProcessor.h"

class DrowzyLook : public juce::LookAndFeel_V4 {
public:
    DrowzyLook();
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

// Medidor VU de aguja. gr = true: reducción 0..-60 dB; false: picos de entrada y salida.
class VuMeter : public juce::Component {
public:
    explicit VuMeter(bool isGainReduction) : gr(isGainReduction) {}
    void paint(juce::Graphics&) override;
    void setValues(float a, float b, bool showSecond);
private:
    float position(float db) const;
    bool gr, second = true;
    float shownA = -100.0f, shownB = -100.0f;
};

class DrowzyEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit DrowzyEditor(DrowzyProcessor&);
    ~DrowzyEditor() override;
    void resized() override {}

private:
    struct Content : public juce::Component {
        explicit Content(DrowzyEditor& e) : owner(e) {}
        void paint(juce::Graphics& g) override { owner.paintPanel(g); }
        void mouseDown(const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) owner.showScaleMenu(); }
        DrowzyEditor& owner;
    };
    struct Label { juce::String text; juce::Rectangle<int> area; float size; };

    void timerCallback() override;
    void paintPanel(juce::Graphics&);
    void showScaleMenu();
    void setScale(int percent);
    void addKnob(int pid, juce::Rectangle<int> area, const juce::String& name, const juce::String& ticks);
    void addSwitch(int pid, juce::Rectangle<int> area, const juce::String& name, const juce::String& top,
                   const juce::String& bottom, bool topMeansOn);
    void savePreset();
    void loadPreset();

    DrowzyProcessor& proc;
    DrowzyLook look;
    Content content { *this };
    VuMeter grMeter { true }, peakMeter { false };
    juce::Slider osKnob;
    juce::ComboBox presetBox, scaleBox;
    juce::TextButton saveButton { "Guardar" }, loadButton { "Cargar" };
    std::array<juce::Slider*, dz::NumParams> knobs {};
    std::vector<std::unique_ptr<juce::Slider>> sliders;
    std::vector<std::unique_ptr<juce::ToggleButton>> switches;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderLinks;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonLinks;
    std::vector<Label> labels;
    std::unique_ptr<juce::FileChooser> chooser;
    bool autoReleaseShown = false;
    float protectHold = 0.0f;
};
