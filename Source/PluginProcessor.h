#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <memory>
#include "dsp/Engine.h"

// Puntos de automatización del bloque, con su posición en muestras.
struct AutomationQueue {
    struct Event { int offset, order, index; float norm; };
    std::array<Event, 8192> data; int count = 0;
    void push(int offset, int index, float norm) { if (count < (int) data.size()) { data[(size_t) count] = { offset, count, index, norm }; ++count; } }
};

class DrowzyProcessor : public juce::AudioProcessor {
public:
    DrowzyProcessor();
    void prepareToPlay(double sampleRate, int blockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Drowzy Vintage VCA Comp"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return sr > 0 ? getLatencySamples() / sr : 0.0; }
    int getNumPrograms() override { return 1; }          // los presets se gestionan en la interfaz
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    void setOversampling(int factor);                    // solo lo llaman la interfaz y la carga de estado
    int getOversampling() const { return osFactor.load(); }
    void applyFactoryPreset(bool neutral);
    juce::ValueTree copyFullState();
    void restoreFullState(const juce::ValueTree&);

    // events y params deben declararse antes que apvts: createLayout() los usa al construirlo
    std::array<juce::RangedAudioParameter*, dz::NumParams> params {};
    AutomationQueue events;
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> meterIn { 0 }, meterOut { 0 }, meterGr0 { 0 }, meterGr1 { 0 }, meterProtect { 0 }, cpuLoad { 0 };
    std::atomic<int> uiScale { 100 };

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    dz::Values snapshot() const;
    std::unique_ptr<dz::Engine> engine { std::make_unique<dz::Engine>() };
    std::array<std::atomic<float>*, dz::NumParams> raw {};
    dz::Values current {};
    std::atomic<int> osFactor { 4 };
    double sr = 0;
    std::array<double, 512> workL {}, workR {}, scL {}, scR {};
};
