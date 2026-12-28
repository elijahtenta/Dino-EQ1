#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DynamicEqEngine.h"

class DynamicEqProcessor final : public juce::AudioProcessor
{
public:
    enum BandParam { freq, gain, width, threshold, range, attack, release, shelf, on, numBandParams };

    DynamicEqProcessor();

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::String bandParamID (int band, BandParam);
    juce::RangedAudioParameter& param (int band, BandParam p) const { return *bandParams[(size_t) band][(size_t) p]; }
    juce::RangedAudioParameter& output() const { return *outputParam; }
    juce::RangedAudioParameter& bypass() const { return *bypassParam; }
    dyneq::BandSettings bandSettings (int band) const;

    static juce::StringArray presetNames();
    void loadPreset (int index);          // 0 is Neutral, which is also what Reset loads
    juce::String presetLabel() const;     // adds "(edited)" once a control has moved

    void setSolo (int band) { solo.store (band); }
    int getSolo() const { return solo.load(); }
    float getMovement (int band) const { return engine.getMovement (band); }
    float getOutputRmsDb() const { return outputRmsDb.load(); }
    double getRate() const { return currentRate.load(); }
    int readScope (float* dest, int maxSamples);

    juce::AudioProcessorValueTreeState state;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
    static std::vector<std::pair<juce::String, float>> presetValues (int index);
    void pushScope (const juce::AudioBuffer<float>&, int channels);

    dyneq::Engine engine;
    std::array<std::array<juce::RangedAudioParameter*, numBandParams>, dyneq::numBands> bandParams {};
    std::array<std::array<std::atomic<float>*, numBandParams>, dyneq::numBands> bandValues {};
    juce::RangedAudioParameter* outputParam = nullptr;
    juce::RangedAudioParameter* bypassParam = nullptr;
    std::atomic<float>* outputValue = nullptr;
    std::atomic<float>* bypassValue = nullptr;

    std::atomic<int> solo { -1 };
    std::atomic<float> outputRmsDb { -100.0f };
    std::atomic<double> currentRate { 48000.0 };
    double meterPower = 0.0;

    juce::AbstractFifo scopeFifo { 16384 };
    std::array<float, 16384> scopeData {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DynamicEqProcessor)
};
