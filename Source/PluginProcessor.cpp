#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;
using P = DynamicEqProcessor;

namespace
{
const char* const suffixes[] { "freq", "gain", "width", "threshold", "range", "attack", "release", "shelf", "on" };
const char* const bandNames[] { "Low", "Low Mid", "Mid", "Presence", "High", "Air" };
const float defaultFreqs[] { 85.0f, 260.0f, 900.0f, 3200.0f, 7200.0f, 11500.0f };

NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float a, float b, float t) { return a * std::pow (b / a, t); },
             [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); },
             [] (float a, float b, float v) { return jlimit (a, b, v); } };
}

String freqText (float v, int)  { return v < 1000.0f ? String (roundToInt (v)) + " Hz" : String (v / 1000.0f, v < 10000.0f ? 2 : 1) + " kHz"; }
float freqValue (const String& s) { const auto v = s.getFloatValue(); return s.containsIgnoreCase ("k") ? v * 1000.0f : v; }
String dbText (float v, int)    { const auto r = std::round (v * 10.0f) / 10.0f; return (r > 0.0f ? "+" : "") + String (r == 0.0f ? 0.0f : r, 1) + " dB"; }
String msText (float v, int)    { return v < 10.0f ? String (v, 1) + " ms" : v < 1000.0f ? String (roundToInt (v)) + " ms" : String (v / 1000.0f, 2) + " s"; }
float msValue (const String& s) { const auto v = s.getFloatValue(); return s.containsIgnoreCase ("s") && ! s.containsIgnoreCase ("ms") ? v * 1000.0f : v; }
String widthText (float v, int) { return String (v, v < 10.0f ? 2 : 1); }
float plainValue (const String& s) { return s.getFloatValue(); }
}

DynamicEqProcessor::DynamicEqProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "DinoEQ", makeLayout())
{
    for (int b = 0; b < dyneq::numBands; ++b)
        for (int p = 0; p < numBandParams; ++p)
        {
            const auto id = bandParamID (b, (BandParam) p);
            bandParams[(size_t) b][(size_t) p] = state.getParameter (id);
            bandValues[(size_t) b][(size_t) p] = state.getRawParameterValue (id);
        }

    outputParam = state.getParameter ("output");
    bypassParam = state.getParameter ("bypass");
    outputValue = state.getRawParameterValue ("output");
    bypassValue = state.getRawParameterValue ("bypass");
    state.state.setProperty ("preset", 0, nullptr);
}

String DynamicEqProcessor::bandParamID (int band, BandParam p) { return "b" + String (band + 1) + "_" + suffixes[p]; }

AudioProcessorValueTreeState::ParameterLayout DynamicEqProcessor::makeLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    using F = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    for (int b = 0; b < dyneq::numBands; ++b)
    {
        const String name = String (b + 1) + " " + bandNames[b] + " ";
        auto id = [b] (BandParam p) { return ParameterID { bandParamID (b, p), 1 }; };
        auto group = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1), bandNames[b], "|");
        const auto db = A().withStringFromValueFunction (dbText).withValueFromStringFunction (plainValue);
        const auto ms = A().withStringFromValueFunction (msText).withValueFromStringFunction (msValue);

        group->addChild (std::make_unique<F> (id (freq), name + "Freq", logRange (20.0f, 20000.0f), defaultFreqs[b],
                                              A().withStringFromValueFunction (freqText).withValueFromStringFunction (freqValue)),
                         std::make_unique<F> (id (gain), name + "Gain", NormalisableRange<float> (-15.0f, 15.0f), 0.0f, db),
                         std::make_unique<F> (id (width), name + "Width", logRange (0.1f, 12.0f), b == 0 || b == 5 ? 0.71f : 1.0f,
                                              A().withStringFromValueFunction (widthText).withValueFromStringFunction (plainValue)),
                         std::make_unique<F> (id (threshold), name + "Threshold", NormalisableRange<float> (-60.0f, 0.0f), -24.0f, db),
                         std::make_unique<F> (id (range), name + "Range", NormalisableRange<float> (-15.0f, 15.0f), 0.0f, db),
                         std::make_unique<F> (id (attack), name + "Attack", logRange (0.5f, 200.0f), 10.0f, ms),
                         std::make_unique<F> (id (release), name + "Release", logRange (10.0f, 2000.0f), 150.0f, ms),
                         std::make_unique<AudioParameterBool> (id (shelf), name + "Shelf", b == 0 || b == 5),
                         std::make_unique<AudioParameterBool> (id (on), name + "On", true));
        layout.add (std::move (group));
    }

    layout.add (std::make_unique<F> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-18.0f, 18.0f), 0.0f,
                                     A().withStringFromValueFunction (dbText).withValueFromStringFunction (plainValue)),
                std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return layout;
}

dyneq::BandSettings DynamicEqProcessor::bandSettings (int band) const
{
    const auto& v = bandValues[(size_t) band];
    auto get = [&v] (BandParam p) { return v[(size_t) p]->load (std::memory_order_relaxed); };
    dyneq::BandSettings s;
    s.freq = get (freq); s.gain = get (gain); s.q = get (width); s.threshold = get (threshold); s.range = get (range);
    s.attackMs = get (attack); s.releaseMs = get (release); s.shelf = get (shelf) > 0.5f; s.on = get (on) > 0.5f;
    return s;
}

bool DynamicEqProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = AudioChannelSet::mono(), stereo = AudioChannelSet::stereo();
    return (in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo);
}

void DynamicEqProcessor::prepareToPlay (double rate, int)
{
    currentRate = rate;
    engine.prepare (rate);
    meterPower = 0.0;
}

void DynamicEqProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), ins = getTotalNumInputChannels(), outs = getTotalNumOutputChannels();
    if (n == 0 || outs == 0 || buffer.getNumChannels() < jmax (ins, outs)) return;

    dyneq::Settings s;
    for (int b = 0; b < dyneq::numBands; ++b) s.bands[(size_t) b] = bandSettings (b);
    s.outputDb = outputValue->load();
    s.bypass = bypassValue->load() > 0.5f;
    s.solo = solo.load();
    engine.setSettings (s);

    engine.process (buffer.getWritePointer (0), ins > 1 ? buffer.getWritePointer (1) : nullptr, n);
    if (ins == 1 && outs > 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    double sum = 0.0;
    for (int c = 0; c < outs; ++c) { const double r = buffer.getRMSLevel (c, 0, n); sum = jmax (sum, r * r); }
    meterPower += (1.0 - std::exp (-n / (0.15 * currentRate.load()))) * (sum - meterPower);
    outputRmsDb = (float) (10.0 * std::log10 (meterPower + 1.0e-10));

    pushScope (buffer, outs);
}

void DynamicEqProcessor::pushScope (const AudioBuffer<float>& buffer, int channels)
{
    int s1, n1, s2, n2;
    scopeFifo.prepareToWrite (jmin (buffer.getNumSamples(), scopeFifo.getFreeSpace()), s1, n1, s2, n2);
    auto copy = [&] (int start, int count, int from)
    {
        for (int i = 0; i < count; ++i)
        {
            float v = 0.0f;
            for (int c = 0; c < channels; ++c) v += buffer.getSample (c, from + i);
            scopeData[(size_t) (start + i)] = v / (float) channels;
        }
    };
    copy (s1, n1, 0);
    copy (s2, n2, n1);
    scopeFifo.finishedWrite (n1 + n2);
}

int DynamicEqProcessor::readScope (float* dest, int maxSamples)
{
    int s1, n1, s2, n2;
    scopeFifo.prepareToRead (jmin (maxSamples, scopeFifo.getNumReady()), s1, n1, s2, n2);
    std::copy_n (scopeData.data() + s1, n1, dest);
    std::copy_n (scopeData.data() + s2, n2, dest + n1);
    scopeFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

//==============================================================================
StringArray DynamicEqProcessor::presetNames()
{
    return { "Neutral", "Smooth Vocal", "Tame Harshness", "Soften S Sounds", "Clear Low Mids", "Tighten Bass", "Punchy Drums", "Gentle Mix" };
}

std::vector<std::pair<String, float>> DynamicEqProcessor::presetValues (int index)
{
    auto b = [] (int band, BandParam p) { return bandParamID (band - 1, p); };
    switch (index)
    {
        case 1: return { { b (1, freq), 100 }, { b (1, gain), -2 }, { b (2, gain), -1.5f }, { b (2, range), -4 }, { b (2, threshold), -28 },
                         { b (3, gain), 1 }, { b (4, width), 1.8f }, { b (4, range), -6 }, { b (4, threshold), -30 }, { b (4, attack), 8 }, { b (4, release), 120 },
                         { b (5, width), 2.4f }, { b (5, range), -5 }, { b (5, threshold), -34 }, { b (5, attack), 2 }, { b (5, release), 70 }, { b (6, gain), 2.5f } };
        case 2: return { { b (4, width), 1.4f }, { b (4, range), -8 }, { b (4, threshold), -32 }, { b (4, attack), 5 }, { b (4, release), 100 },
                         { b (5, freq), 5600 }, { b (5, width), 2 }, { b (5, range), -5 }, { b (5, threshold), -34 }, { b (5, attack), 4 }, { b (5, release), 90 } };
        case 3: return { { b (5, width), 1.6f }, { b (5, range), -10 }, { b (5, threshold), -36 }, { b (5, attack), 1 }, { b (5, release), 60 } };
        case 4: return { { b (2, freq), 280 }, { b (2, width), 1.2f }, { b (2, range), -6 }, { b (2, threshold), -28 }, { b (2, attack), 15 }, { b (2, release), 180 } };
        case 5: return { { b (1, range), -6 }, { b (1, threshold), -20 }, { b (1, attack), 20 }, { b (1, release), 160 }, { b (2, freq), 220 }, { b (2, gain), -1.5f } };
        case 6: return { { b (1, freq), 75 }, { b (1, shelf), 0 }, { b (1, range), 4 }, { b (1, threshold), -22 }, { b (1, attack), 3 }, { b (1, release), 90 },
                         { b (2, freq), 350 }, { b (2, gain), -2.5f }, { b (4, freq), 4000 }, { b (4, range), 4 }, { b (4, threshold), -28 }, { b (4, attack), 1 }, { b (4, release), 80 } };
        case 7: return { { b (1, range), -2 }, { b (1, threshold), -18 }, { b (1, attack), 30 }, { b (2, range), -2 }, { b (2, threshold), -24 }, { b (2, attack), 25 },
                         { b (4, range), -2.5f }, { b (4, threshold), -28 }, { b (4, attack), 12 }, { b (6, gain), 1 } };
        default: return {};
    }
}

void DynamicEqProcessor::loadPreset (int index)
{
    std::map<String, float> wanted;
    for (auto& [id, v] : presetValues (index)) wanted[id] = v;

    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (p))
        {
            if (r == bypassParam) continue;
            const auto it = wanted.find (r->paramID);
            const float v = it != wanted.end() ? r->convertTo0to1 (it->second) : r->getDefaultValue();
            if (r->getValue() == v) continue;
            r->beginChangeGesture();
            r->setValueNotifyingHost (v);
            r->endChangeGesture();
        }
    state.state.setProperty ("preset", index, nullptr);
}

String DynamicEqProcessor::presetLabel() const
{
    const int index = jlimit (0, presetNames().size() - 1, (int) state.state.getProperty ("preset", 0));
    std::map<String, float> wanted;
    for (auto& [id, v] : presetValues (index)) wanted[id] = v;

    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (p))
        {
            if (r == bypassParam) continue;
            const auto it = wanted.find (r->paramID);
            const float v = it != wanted.end() ? r->convertTo0to1 (it->second) : r->getDefaultValue();
            if (std::abs (r->getValue() - v) > 1.0e-4f) return index == 0 ? String ("Custom") : presetNames()[index] + " (edited)";
        }
    return presetNames()[index];
}

//==============================================================================
void DynamicEqProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void DynamicEqProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* DynamicEqProcessor::createEditor() { return new DynamicEqEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DynamicEqProcessor(); }
