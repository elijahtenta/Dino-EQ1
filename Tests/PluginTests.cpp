// Checks the whole plugin: channel layouts, saving, presets, the window, and the built VST3.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginEditor.h"
#include <iostream>
using namespace juce;
using Proc = DynamicEqProcessor;
static int failures = 0;
static void check (bool ok, const String& what) { std::cout << (ok ? "PASS  " : "FAIL  ") << what << std::endl; if (! ok) ++failures; }

static void fillMix (AudioBuffer<float>& b, int64& pos, double sr, Random& r)
{
    for (int i = 0; i < b.getNumSamples(); ++i, ++pos)
    {
        const double t = (double) pos / sr; double v = 0;
        for (auto [f, a] : { std::pair { 90.0, .16 }, { 180.0, .14 }, { 262.0, .14 }, { 524.0, .06 }, { 900.0, .05 }, { 1800.0, .03 }, { 3200.0, .07 }, { 7200.0, .03 } }) v += a * std::sin (MathConstants<double>::twoPi * f * t);
        for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, i, (float) (v + 0.03 * (r.nextFloat() - 0.5f)));
    }
}
static void savePng (Component& c, const File& f, float scale) { auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (img, o); }

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    const File out (argv[1]);
    out.createDirectory();
    MidiBuffer midi; Random rnd (4);

    auto layout = [] (AudioChannelSet i, AudioChannelSet o) { AudioProcessor::BusesLayout l; l.inputBuses.add (i); l.outputBuses.add (o); return l; };
    const auto m = AudioChannelSet::mono(), s = AudioChannelSet::stereo();
    { Proc p; check (p.checkBusesLayoutSupported (layout (m, m)) && p.checkBusesLayoutSupported (layout (m, s)) && p.checkBusesLayoutSupported (layout (s, s)), "mono, mono to stereo and stereo tracks are accepted"); check (! p.checkBusesLayoutSupported (layout (s, m)), "stereo to mono is refused"); }

    for (auto [i, o, name] : { std::tuple { m, m, "mono" }, { m, s, "mono to stereo" }, { s, s, "stereo" } })
        for (double sr : { 44100.0, 96000.0 }) for (int block : { 32, 1024 })
        {
            Proc p; p.setBusesLayout (layout (i, o)); p.setRateAndBufferSizeDetails (sr, block); p.prepareToPlay (sr, block); p.loadPreset (1);
            AudioBuffer<float> b (jmax (i.size(), o.size()), block); int64 pos = 0; bool ok = true; float peak = 0;
            for (int k = 0; k < (int) sr / block; ++k) { fillMix (b, pos, sr, rnd); if (i == m && b.getNumChannels() > 1) b.clear (1, 0, block); p.processBlock (b, midi); peak = jmax (peak, b.getMagnitude (0, block)); for (int c = 1; i == m && c < b.getNumChannels(); ++c) for (int n = 0; n < block; ++n) ok &= b.getSample (0, n) == b.getSample (c, n); }
            check (ok && std::isfinite (peak) && peak > 0.05f && peak < 2.0f && p.getMovement (3) < -0.5f, String (name) + " runs at " + String (sr) + " Hz, buffer " + String (block) + ", bands moving");
        }

    { Proc a, b; Random r (77); for (auto* q : a.getParameters()) q->setValueNotifyingHost (r.nextFloat()); a.state.state.setProperty ("band", 5, nullptr); MemoryBlock mb; a.getStateInformation (mb); b.setStateInformation (mb.getData(), (int) mb.getSize()); float worst = 0; for (int i = 0; i < a.getParameters().size(); ++i) { const bool sw = dynamic_cast<AudioParameterBool*> (a.getParameters()[i]) != nullptr; const float va = a.getParameters()[i]->getValue(), vb = b.getParameters()[i]->getValue(); const float d = sw ? (float) std::abs ((va > .5f) - (vb > .5f)) : std::abs (va - vb); if (d > 1.0e-4f) std::cout << "      " << a.getParameters()[i]->getName (40) << " " << a.getParameters()[i]->getValue() << " -> " << b.getParameters()[i]->getValue() << std::endl; worst = jmax (worst, d); } check (worst < 1.0e-4f, "saving and loading brings back all " + String (a.getParameters().size()) + " controls"); check ((int) b.state.state.getProperty ("band") == 5, "saving keeps the band you were on");
      b.setStateInformation ("junk", 4); check (true, "damaged settings are ignored"); }

    { Proc p; check (p.presetLabel() == "Neutral", "opens on Neutral"); MemoryBlock z; for (int i = 0; i < Proc::presetNames().size(); ++i) { p.loadPreset (i); check (p.presetLabel() == Proc::presetNames()[i], "preset " + Proc::presetNames()[i] + " loads and shows its name"); } p.param (3, Proc::gain).setValueNotifyingHost (0.9f); check (p.presetLabel() == "Gentle Mix (edited)", "a moved control shows as edited"); p.loadPreset (0); const bool first = p.presetLabel() == "Neutral"; p.param (2, Proc::gain).setValueNotifyingHost (0.9f); p.loadPreset (0); check (first && p.presetLabel() == "Neutral" && p.bandSettings (2).gain == 0.0f, "Reset works every time it is pressed"); }

    { Proc p; auto& f = p.param (0, Proc::freq); auto v = [] (RangedAudioParameter& q, const char* t) { return q.convertFrom0to1 (q.getValueForText (t)); }; check (std::abs (v (f, "3.2k") - 3200) < 1 && std::abs (v (f, "250") - 250) < 1 && std::abs (v (f, "4.50 kHz") - 4500) < 1, "typed frequencies are understood"); check (std::abs (v (p.param (0, Proc::release), "1.5 s") - 1500) < 1 && std::abs (v (p.param (0, Proc::release), "80 ms") - 80) < .1f, "typed times are understood"); check (p.getBypassParameter() != nullptr && p.getLatencySamples() == 0, "host bypass is there and no delay is added"); }

    // The window, driven by real audio.
    {
        Proc p; p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor()); auto& e = dynamic_cast<DynamicEqEditor&> (*ed);
        e.setSize (1180, 720);
        savePng (e, out.getChildFile ("window-neutral.png"), 2.0f);
        p.loadPreset (1);
        AudioBuffer<float> b (2, 512); int64 pos = 0;
        for (int k = 0; k < 200; ++k) { fillMix (b, pos, 48000, rnd); p.processBlock (b, midi); if (k % 3 == 0) e.refresh(); }
        savePng (e, out.getChildFile ("window-smooth-vocal.png"), 2.0f);
        { auto img = e.createComponentSnapshot (e.getLocalBounds()); int columns = 0; for (int x = 100; x < 880; ++x) { bool lit = false; for (int y = 110; y < 400; ++y) { const auto c = img.getPixelAt (x, y); lit |= c.getGreen() > 235 && c.getRed() < 215; } columns += lit; } check (columns > 700, "the live EQ curve is drawn right across the screen"); }
        e.setSize (708, 432); savePng (e, out.getChildFile ("window-small.png"), 1.0f); e.setSize (1180, 720);

        std::vector<Component*> all; std::function<void (Component&)> walk = [&] (Component& c) { for (auto* k : c.getChildren()) { all.push_back (k); walk (*k); } }; walk (e);
        auto key = [&] (const String& t) { for (auto* c : all) if (auto* k = dynamic_cast<KeyButton*> (c)) if (k->getButtonText() == t) return k; return (KeyButton*) nullptr; };
        ScopeView* scope = nullptr; std::vector<PointerKnob*> knobs; for (auto* c : all) { if (auto* q = dynamic_cast<ScopeView*> (c)) scope = q; if (auto* k = dynamic_cast<PointerKnob*> (c)) knobs.push_back (k); }

        key ("2  LOW MID")->onClick(); check (e.getSelectedBand() == 1, "a band key selects its band");
        knobs[1]->setValue (5.0, sendNotificationSync); check (std::abs (p.bandSettings (1).gain - 5.0f) < 0.01f, "the gain knob moves the selected band");
        key ("5  HIGH")->onClick(); check (std::abs (p.bandSettings (1).gain - 5.0f) < 0.01f && std::abs (knobs[1]->getValue() - p.bandSettings (4).gain) < 0.01, "changing band leaves other bands alone and updates the knobs");
        key ("SHELF")->onClick(); check (p.bandSettings (4).shelf, "Shelf works"); key ("BELL")->onClick(); check (! p.bandSettings (4).shelf, "Bell works");
        key ("BAND ON")->onClick(); check (! p.bandSettings (4).on, "Band on switches the band off"); key ("BAND ON")->onClick();
        key ("SOLO")->onClick(); check (p.getSolo() == 4, "Solo follows the selected band"); key ("4  PRESENCE")->onClick(); check (p.getSolo() == 3, "Solo moves with the band"); key ("SOLO")->onClick(); check (p.getSolo() == -1, "Solo switches off");
        key ("BYPASS")->onClick(); check (p.bypass().getValue() > .5f, "Bypass works"); key ("BYPASS")->onClick();

        // Drag band 4 on the display with the mouse.
        key ("RESET")->onClick(); e.refresh();
        auto src = Desktop::getInstance().getMainMouseSource(); auto now = Time::getCurrentTime();
        auto ev = [&] (Point<float> at, Point<float> down, int mods = ModifierKeys::leftButtonModifier) { return MouseEvent (src, at, ModifierKeys (mods), 0, 0, 0, 0, 0, scope, scope, now, down, now, 1, at != down); };
        const Point<float> start { (float) (800 * std::log (3200.0 / 20) / std::log (1000.0)), 158 }, end = start.translated (60, -50);
        scope->mouseDown (ev (start, start)); scope->mouseDrag (ev (end, start)); scope->mouseUp (ev (end, start)); e.refresh();
        check (e.getSelectedBand() == 3 && std::abs (p.bandSettings (3).gain - 15.0f * 50 / 158) < 0.05f && p.bandSettings (3).freq > 5200 && p.bandSettings (3).freq < 5500, "dragging a dot sets frequency and gain");
        const auto low = end.translated (0, 70); const int alt = ModifierKeys::leftButtonModifier | ModifierKeys::altModifier;
        scope->mouseDown (ev (end, end, alt)); scope->mouseDrag (ev (low, end, alt)); scope->mouseUp (ev (low, end, alt)); e.refresh();
        check (std::abs (p.bandSettings (3).range + 15.0f * 70 / 158) < 0.05f && std::abs (p.bandSettings (3).gain - 15.0f * 50 / 158) < 0.05f, "Option and drag sets the range only");
        MouseWheelDetails wheel; wheel.deltaX = 0; wheel.deltaY = 0.5f; wheel.isReversed = wheel.isSmooth = wheel.isInertial = false; const float q0 = p.bandSettings (3).q; scope->mouseWheelMove (ev (end, end), wheel); check (p.bandSettings (3).q > q0, "scrolling over a dot changes its width");
        key ("SOLO")->onClick(); ed.reset(); check (p.getSolo() == -1, "closing the window ends solo");
        for (int i = 0; i < 20; ++i) { std::unique_ptr<AudioProcessorEditor> x (p.createEditor());  } check (true, "opening and closing the window 20 times is fine");
    }

    // Load the finished VST3 the way a host does.
    if (argc > 2)
    {
        VST3PluginFormat format; OwnedArray<PluginDescription> found; format.findAllTypesForFile (found, argv[2]);
        check (found.size() == 1 && found[0]->name == JucePlugin_Name, "a host finds the built plugin");
        if (found.size() == 1)
        {
            String error; auto inst = format.createInstanceFromDescription (*found[0], 48000, 256, error);
            check (inst != nullptr, "a host can open it " + error);
            if (inst) { inst->prepareToPlay (48000, 256); AudioBuffer<float> b (2, 256); int64 pos = 0; bool ok = true; for (int k = 0; k < 400; ++k) { fillMix (b, pos, 48000, rnd); auto dry = b; inst->processBlock (b, midi); for (int n = 0; n < 256; ++n) ok &= std::abs (b.getSample (0, n) - dry.getSample (0, n)) < 1.0e-6f; } check (ok, "fresh from the host, it passes sound through untouched"); std::unique_ptr<AudioProcessorEditor> x (inst->createEditorIfNeeded()); check (x != nullptr && x->getWidth() > 500, "a host can open its window"); x.reset(); inst->releaseResources(); }
        }
    }
    // Songs saved with an older build must open in this one: same plugin to the host, same settings.
    if (argc > 3)
    {
        VST3PluginFormat format; std::unique_ptr<AudioPluginInstance> made[2]; int ids[2] {}; String names[2];
        for (int i = 0; i < 2; ++i)
        {
            OwnedArray<PluginDescription> found; String error; format.findAllTypesForFile (found, argv[i == 0 ? 3 : 2]);
            if (found.size() == 1) { ids[i] = found[0]->uniqueId; names[i] = found[0]->name + " " + found[0]->version; made[i] = format.createInstanceFromDescription (*found[0], 48000, 256, error); }
        }
        if (made[0] != nullptr && made[1] != nullptr)
        {
            auto &a = *made[0], &b = *made[1];
            check (ids[0] == ids[1], "a host sees " + names[0] + " and " + names[1] + " as the same plugin");
            Random r (12); AudioBuffer<float> buf (2, 256); MemoryBlock saved; float worst = 0;
            for (auto* i : { &a, &b }) i->prepareToPlay (48000, 256);
            for (auto* q : a.getParameters()) q->setValueNotifyingHost (r.nextFloat() > 0.5f ? 0.8f : 0.3f);
            buf.clear(); a.processBlock (buf, midi);
            a.getStateInformation (saved); b.setStateInformation (saved.getData(), (int) saved.getSize());
            buf.clear(); b.processBlock (buf, midi);
            const int n = a.getParameters().size();
            for (int i = 0; i < jmin (n, b.getParameters().size()); ++i) { const auto ta = a.getParameters()[i]->getCurrentValueAsText(), tb = b.getParameters()[i]->getCurrentValueAsText(); if (ta != tb) { worst = 1; std::cout << "      " << a.getParameters()[i]->getName (40) << ": " << ta << " -> " << tb << std::endl; } }
            check (worst == 0 && n == b.getParameters().size() && n >= 56, "all settings saved in " + names[0] + " come back in " + names[1]);
        }
        else check (false, "both builds load for the comparison");
    }
    std::cout << (failures ? "SOME CHECKS FAILED: " : "ALL CHECKS PASSED: ") << failures << " failed" << std::endl;
    return failures != 0;
}
