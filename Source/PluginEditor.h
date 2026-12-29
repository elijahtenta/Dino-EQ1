#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "Trace.h"

// The window is a photograph-like picture of the panel. Whatever moves or lights up has pictures of its own, all twice the size of the window's points.
struct Look
{
    juce::Image background, litKeys, litTopKeys, ribs;   // ribs: the row of knobs with their ribbed edges in eight positions, one under the other
    juce::Typeface::Ptr oswald;
    Look();
    juce::Font label (float size) const { return juce::Font (juce::FontOptions (oswald).withPointHeight (size)); }
};

// A glass key. It is dark in the background picture, and shows its lit picture when it is on.
class KeyButton final : public juce::Button
{
public:
    KeyButton (const Look& l, const juce::String& text) : Button (text), look (l) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void placeAround (juce::Rectangle<int> key);
private:
    const Look& look;
    juce::Image lit;
};

// The ribbed edge comes from a picture that fits how far the knob is turned, and the pointer is drawn over it.
class PointerKnob final : public juce::Slider
{
public:
    PointerKnob (const Look&, bool dynamicControl);
    void paint (juce::Graphics&) override;
private:
    const Look& look;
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
    void select (int band);

    std::function<void (int)> onSelect;
    int selected = 0;

private:
    struct Hit { int band = -1; bool range = false; };
    float xFor (double f) const;
    double freqAt (float x) const;
    float yFor (double db) const;
    double dbAt (float y) const;
    juce::Point<float> node (int band, bool rangeEnd) const;
    Hit hitAt (juce::Point<float>) const;
    bool updateSpectrum();
    void drawStill();
    void drawLive();
    void composePixel (int index, juce::PixelARGB top);
    void markStale (juce::Range<int> lines);
    void traceCurve (juce::Path&, double rangeAmount, bool live, bool backwards) const;

    DynamicEqProcessor& processor;
    const Look& look;
    Hit drag;
    juce::Point<float> grab;
    std::array<dyneq::BandSettings, dyneq::numBands> bands;
    std::array<float, dyneq::numBands> moved {}, movedShown {};

    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder, points = 401;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, fftSize> ring {};
    std::array<float, fftSize * 2> work {};
    std::array<float, points> spectrum {}, spectrumShown {}, tilt {};
    std::array<int, points + 1> bin {};
    std::array<float, points> binPart {};
    double tableRate = 0.0;
    int ringPos = 0;
    bool settled = false;

    // The screen is kept as finished pixels. <above> is what shows over the spectrum's edge and <below> what shows under it,
    // so a new spectrum only has to pick between the two. They change only when a control or a band's gain moves.
    PixelFrame frame;
    juce::Image base, under, over, corners;
    std::vector<juce::PixelARGB> glass, glassLit, above, below, live;
    Trace glow, core;
    bool haveCurve = false;
    struct Finished { juce::Image image; std::vector<float> edge; juce::Range<int> stale; };
    std::array<Finished, 2> finished;
    int current = 0;
    bool stillChanged = true, liveChanged = true;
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
    // The artwork, scaled to the window once and kept.
    struct Artwork final : juce::Component
    {
        explicit Artwork (const Look& l) : look (l) { setOpaque (true); setInterceptsMouseClicks (false, false); setBufferedToImage (true); }
        void paint (juce::Graphics& g) override { g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImage (look.background, getLocalBounds().toFloat()); }
        const Look& look;
    };
    // Everything that stands still, kept as one picture. The scope and the needles move over it. macOS joins all the areas that
    // change in one frame into a single large rectangle, so whatever lies between them has to cost next to nothing.
    struct Still final : juce::Component
    {
        Still() { setOpaque (true); setBufferedToImage (true); }
    };

    static constexpr int framesPerSecond = 24;
    void timerCallback() override;
    void showControls();
    bool controlsMoved();
    void showPresets();

    DynamicEqProcessor& processor;
    Look look;
    juce::GlowEffect warmth;   // the light around the amber figures
    juce::Component panel;
    Still still;
    Artwork artwork { look };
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
    std::vector<float> lastValues;
    int lastSolo = -2, lastPreset = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DynamicEqEditor)
};
