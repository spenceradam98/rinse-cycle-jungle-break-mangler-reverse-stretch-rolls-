// Renders the editor in every theme to PNG files (for docs). Build with -DRINSECYCLE_BUILD_SNAPSHOTS=ON;
// on Linux run under a display (e.g. xvfb-run). Usage: rinsecycle_snapshots <out-dir> [preset-index] [scale]
#include "../Source/plugin/PluginProcessor.h"
#include "../Source/plugin/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File dir (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory());
    dir.createDirectory();
    const float scale = argc > 3 ? juce::String (argv[3]).getFloatValue() : 1.0f;
    RinseCycleProcessor proc;
    proc.setCurrentProgram (argc > 2 ? juce::String (argv[2]).getIntValue() : 0);
    proc.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    // a little synthetic break (kick, snare, hats at 170 BPM) so the drum has hits on it,
    // then hold a 1/16 roll so the snapshot shows the mangler working
    const double fs = 48000, spb = 60.0 / 170.0 * fs;
    juce::Random rnd (3);
    for (int b = 0; b < 500; ++b)
    {
        if (b == 470) proc.getEngine().noteOn (47);
        for (int i = 0; i < 512; ++i)
        {
            const double n = b * 512.0 + i, pos = std::fmod (n, 4 * spb) / spb;
            const double inBeat = std::fmod (pos, 1.0) * spb / fs;
            const int beat = (int) pos;
            double x = 0;
            if (beat == 0 || (beat == 2 && pos > 2.5)) x += 0.8 * std::exp (-inBeat * 18) * std::sin (6.283 * 55 * inBeat * (1 + 2 * std::exp (-inBeat * 40)));
            if (beat == 1 || beat == 3) x += 0.5 * std::exp (-inBeat * 14) * (rnd.nextFloat() * 2 - 1);
            const double half = std::fmod (pos, 0.5) * spb / fs;
            x += 0.12 * std::exp (-half * 60) * (rnd.nextFloat() * 2 - 1);
            for (int c = 0; c < 2; ++c) buf.setSample (c, i, (float) x);
        }
        proc.processBlock (buf, midi);
    }
    const auto& list = themes();
    for (int t = 0; t < (int) list.size(); ++t)
    {
        proc.themeIndex = t;
        proc.uiScale = 1.0f;
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (RinseCycleContent::W, RinseCycleContent::H);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
        const auto name = list[(size_t) t].name.replace (" ", "-").toLowerCase();
        juce::FileOutputStream out (dir.getChildFile (juce::String (t) + "-" + name + ".png"));
        out.setPosition (0); out.truncate();
        juce::PNGImageFormat().writeImageToStream (img, out);
    }
    return 0;
}
