#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

struct Look
{
    juce::Image background;
    juce::Typeface::Ptr oswald, josefin;
    Look();
    juce::Font label (float size) const { return juce::Font (juce::FontOptions (oswald).withPointHeight (size)); }
};

// A push button drawn like an enamel key.
class KeyButton final : public juce::Button
{
public:
    KeyButton (const Look& l, const juce::String& text) : Button (text), look (l) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    const Look& look;
};

// The knob bodies are part of the background picture, so only the pointer is drawn.
class PointerKnob final : public juce::Slider
{
public:
    explicit PointerKnob (bool dynamicControl);
    void paint (juce::Graphics&) override;
private:
    juce::Colour colour;
};

class ScopeView final : public juce::Component
{
public:
    ScopeView (DynamicEqProcessor&, const Look&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void refresh();

    std::function<void (int)> onSelect;
    int selected = 0;

private:
    struct Hit { int band = -1; bool range = false; };
    float xFor (double f) const;
    double freqAt (float x) const;
    float yFor (double db) const;
    double dbAt (float y) const;
    double curveDb (double f, double rangeAmount, bool live) const;
    juce::Point<float> node (int band, bool rangeEnd) const;
    Hit hitAt (juce::Point<float>) const;
    void updateSpectrum();

    DynamicEqProcessor& processor;
    const Look& look;
    Hit drag;
    juce::Point<float> grab;
    std::array<dyneq::BandSettings, dyneq::numBands> bands;
    std::array<float, dyneq::numBands> moved {};

    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, fftSize> ring {};
    std::array<float, fftSize * 2> work {};
    std::array<float, 401> spectrum {};
    int ringPos = 0;
};

class NeedleMeter final : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    explicit NeedleMeter (float rest) : shown (rest) {}
    void moveTo (float position);   // 0 is the left end of the scale, 1 the right
private:
    float shown;
};

class DynamicEqEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int baseWidth = 1180, baseHeight = 720;

    explicit DynamicEqEditor (DynamicEqProcessor&);
    ~DynamicEqEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override;
    void selectBand (int);
    int getSelectedBand() const { return scope.selected; }
    void refresh();

private:
    struct Panel final : juce::Component
    {
        explicit Panel (const Look& l) : look (l) { setOpaque (true); }
        void paint (juce::Graphics& g) override { g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImage (look.background, getLocalBounds().toFloat()); paintTitle (g); }
        void paintTitle (juce::Graphics&);
        const Look& look;
    };

    void timerCallback() override { refresh(); }
    void showPresets();

    DynamicEqProcessor& processor;
    Look look;
    Panel panel { look };
    ScopeView scope;
    NeedleMeter moveMeter { 12.0f / 18.0f }, outputMeter { 0.0f };
    juce::OwnedArray<KeyButton> bandKeys;
    KeyButton bell { look, "BELL" }, shelf { look, "SHELF" }, bandOn { look, "BAND ON" }, soloKey { look, "SOLO" }, resetKey { look, "RESET" }, bypassKey { look, "BYPASS" };
    juce::Label presetName;
    juce::Component presetClick;
    juce::OwnedArray<PointerKnob> knobs;
    juce::OwnedArray<juce::Label> values;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> attachments;
    std::vector<juce::RangedAudioParameter*> knobParams;
    std::unique_ptr<juce::MouseListener> presetListener;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DynamicEqEditor)
};
