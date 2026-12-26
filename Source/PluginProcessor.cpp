#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <chrono>

namespace {
// Parámetro de JUCE que además anota cada punto de automatización (ver cmake/PatchJuce.cmake).
template <class Base> struct Timed : public Base {
    using Base::Base;
    AutomationQueue* queue = nullptr; int slot = 0;
    void setValueAt(int offset, float value)
   #if DROWZY_SAMPLE_ACCURATE
        override
   #endif
    { if (queue != nullptr) queue->push(offset, slot, value); }
};
juce::String formatValue(const dz::ParamDef& d, float v) {
    if (juce::String(d.unit) == ":1") return juce::String(v, 1) + ":1";
    if (juce::String(d.unit) == "ms") return juce::String(v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " ms";
    if (juce::String(d.unit) == "%") return juce::String(juce::roundToInt(v)) + " %";
    return juce::String(v, 1) + " " + d.unit;
}
}

juce::AudioProcessorValueTreeState::ParameterLayout DrowzyProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < dz::NumParams; ++i) {
        const auto& d = dz::kParams[i];
        const juce::ParameterID id { d.id, 1 };
        const auto options = juce::StringArray::fromTokens(d.choices, "|", "");
        if (d.type == dz::Float) {
            juce::NormalisableRange<float> range(d.min, d.max, d.step);
            if (d.mid != 0.0f) range.setSkewForCentre(d.mid);
            auto p = std::make_unique<Timed<juce::AudioParameterFloat>>(id, d.name, range, d.def,
                juce::AudioParameterFloatAttributes().withStringFromValueFunction([&d](float v, int) { return formatValue(d, v); }));
            p->queue = &events; p->slot = i; params[(size_t) i] = p.get(); layout.add(std::move(p));
        } else if (d.type == dz::Bool) {
            auto p = std::make_unique<Timed<juce::AudioParameterBool>>(id, d.name, d.def > 0.5f,
                juce::AudioParameterBoolAttributes().withStringFromValueFunction([options](bool v, int) { return options[v ? 1 : 0]; }));
            p->queue = &events; p->slot = i; params[(size_t) i] = p.get(); layout.add(std::move(p));
        } else {
            auto p = std::make_unique<Timed<juce::AudioParameterChoice>>(id, d.name, options, (int) d.def);
            p->queue = &events; p->slot = i; params[(size_t) i] = p.get(); layout.add(std::move(p));
        }
    }
    return layout;
}

DrowzyProcessor::DrowzyProcessor()
    : juce::AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)
          .withInput("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "DrowzyVCA", createLayout()) {
    for (int i = 0; i < dz::NumParams; ++i) raw[(size_t) i] = apvts.getRawParameterValue(dz::kParams[i].id);
    current = snapshot();
}

dz::Values DrowzyProcessor::snapshot() const {
    dz::Values v {};
    for (size_t i = 0; i < v.size(); ++i) v[i] = raw[i]->load();
    return v;
}

bool DrowzyProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto in = l.getMainInputChannelSet();
    if (in != l.getMainOutputChannelSet()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    if (l.inputBuses.size() > 1) {
        const auto side = l.getChannelSet(true, 1);
        return side.isDisabled() || side == juce::AudioChannelSet::mono() || side == juce::AudioChannelSet::stereo();
    }
    return true;
}

void DrowzyProcessor::prepareToPlay(double sampleRate, int) {
    sr = sampleRate;
    current = snapshot();
    events.count = 0;
    engine->prepare(sr, osFactor.load());
    engine->setValues(current);
    setLatencySamples(engine->latency());
}

void DrowzyProcessor::setOversampling(int factor) {
    if (std::find(std::begin(dz::kOsFactors), std::end(dz::kOsFactors), factor) == std::end(dz::kOsFactors)) return;
    if (factor == osFactor.load()) return;
    osFactor = factor;
    if (sr <= 0) return;
    auto next = std::make_unique<dz::Engine>();          // se construye fuera del hilo de audio
    next->prepare(sr, factor); next->setValues(snapshot()); next->fadeIn();
    { const juce::ScopedLock lock(getCallbackLock()); engine.swap(next); }
    setLatencySamples(engine->latency());
}

void DrowzyProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const auto start = std::chrono::steady_clock::now();
    const int n = buffer.getNumSamples();
    const int mainChannels = getMainBusNumInputChannels();
    if (n == 0 || mainChannels == 0) return;             // los eventos se aplican en el siguiente bloque

    const float* side0 = nullptr; const float* side1 = nullptr;
    if (auto* bus = getBus(true, 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0) {
        const int first = getChannelIndexInProcessBlockBuffer(true, 1, 0);
        if (first < buffer.getNumChannels()) {
            side0 = buffer.getReadPointer(first);
            side1 = (bus->getNumberOfChannels() > 1 && first + 1 < buffer.getNumChannels()) ? buffer.getReadPointer(first + 1) : side0;
        }
    }

    const int count = events.count;
    std::array<bool, dz::NumParams> automated {};
    for (int e = 0; e < count; ++e) {
        auto& ev = events.data[(size_t) e];
        ev.offset = juce::jlimit(0, n, ev.offset);
        automated[(size_t) ev.index] = true;
    }
    std::sort(events.data.begin(), events.data.begin() + count, [](const AutomationQueue::Event& a, const AutomationQueue::Event& b) {
        return a.offset != b.offset ? a.offset < b.offset : a.order < b.order; });
    for (size_t i = 0; i < current.size(); ++i) if (! automated[i]) current[i] = raw[i]->load();

    float* left = buffer.getWritePointer(0);
    float* right = mainChannels > 1 ? buffer.getWritePointer(1) : nullptr;
    int next = 0;
    auto applyUpTo = [this, &next, count](int position) {
        while (next < count && events.data[(size_t) next].offset <= position) {
            const auto& ev = events.data[(size_t) next++];
            current[(size_t) ev.index] = params[(size_t) ev.index]->convertFrom0to1(ev.norm);
        }
    };
    engine->resetMeters();
    for (int pos = 0; pos < n;) {
        applyUpTo(pos);
        int end = std::min(n, pos + (int) workL.size());
        if (next < count) end = std::min(end, events.data[(size_t) next].offset);
        const int len = end - pos;
        for (int i = 0; i < len; ++i) {
            workL[(size_t) i] = left[pos + i];
            workR[(size_t) i] = right != nullptr ? right[pos + i] : left[pos + i];
            if (side0 != nullptr) { scL[(size_t) i] = side0[pos + i]; scR[(size_t) i] = side1[pos + i]; }
        }
        engine->setValues(current);
        engine->process(workL.data(), workR.data(), side0 != nullptr ? scL.data() : nullptr, side0 != nullptr ? scR.data() : nullptr, len);
        for (int i = 0; i < len; ++i) {
            left[pos + i] = (float) workL[(size_t) i];
            if (right != nullptr) right[pos + i] = (float) workR[(size_t) i];
        }
        pos = end;
    }
    applyUpTo(n);
    events.count = 0;

    const auto& m = engine->meters;
    auto keepMax = [](std::atomic<float>& a, double v) { if ((float) v > a.load()) a.store((float) v); };
    keepMax(meterIn, m.inPk); keepMax(meterOut, m.outPk); keepMax(meterGr0, m.grDb[0]); keepMax(meterGr1, m.grDb[1]);
    keepMax(meterProtect, m.protectDb);
    const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const float load = isNonRealtime() ? 0.0f : (float) (used * sr / n);
    cpuLoad.store(cpuLoad.load() * 0.9f + load * 0.1f);  // solo informa: el factor nunca se cambia solo
}

juce::AudioProcessorParameter* DrowzyProcessor::getBypassParameter() const { return params[(size_t) dz::Bypass]; }

juce::ValueTree DrowzyProcessor::copyFullState() {
    auto state = apvts.copyState();
    state.setProperty("oversampling", osFactor.load(), nullptr);
    state.setProperty("uiScale", uiScale.load(), nullptr);
    return state;
}

void DrowzyProcessor::restoreFullState(const juce::ValueTree& state) {
    if (! state.isValid() || ! state.hasType(apvts.state.getType())) return;
    apvts.replaceState(state.createCopy());
    uiScale = juce::jlimit(25, 200, (int) state.getProperty("uiScale", 100));
    setOversampling((int) state.getProperty("oversampling", 4));
}

void DrowzyProcessor::getStateInformation(juce::MemoryBlock& dest) {
    if (auto xml = copyFullState().createXml()) copyXmlToBinary(*xml, dest);
}

void DrowzyProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size)) restoreFullState(juce::ValueTree::fromXml(*xml));
}

void DrowzyProcessor::applyFactoryPreset(bool neutral) {
    const auto v = dz::presetValues(neutral);
    for (size_t i = 0; i < v.size(); ++i) {
        auto* p = params[i];
        p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1(v[i])); p->endChangeGesture();
    }
    setOversampling(neutral ? 1 : 4);
}

juce::AudioProcessorEditor* DrowzyProcessor::createEditor() { return new DrowzyEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DrowzyProcessor(); }
