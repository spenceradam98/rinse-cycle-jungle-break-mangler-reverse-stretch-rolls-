#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
String formatValue (const rc::ParamDef& d, float v)
{
    const String unit (d.unit);
    if (unit == "dB") return (v > 0 ? "+" : "") + String (v, 1) + " dB";
    if (unit == "Hz") return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (v, v < 10.0f ? 2 : 0) + " Hz";
    if (unit == "ms") return String (roundToInt (v)) + " ms";
    if (unit == "s") return String (v, v < 10.0f ? 1 : 0) + " s";
    if (unit == "st") return (v > 0.05f ? "+" : "") + String (v, 1) + " st";
    if (unit == "x") return String (v, v < 1.0f ? 2 : 1) + "x";
    if (unit == "bits") return String (v, 1) + " bit";
    return String (roundToInt (v * 100.0f)) + "%";
}
} // namespace

AudioProcessorValueTreeState::ParameterLayout RinseCycleProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    const auto* defs = rc::paramDefs();
    for (int i = 0; i < rc::NumParams; ++i)
    {
        const auto& d = defs[i];
        const ParameterID pid { d.id, 1 };
        switch (d.kind)
        {
            case rc::Kind::Bool:
                p.push_back (std::make_unique<AudioParameterBool> (pid, d.name, d.def > 0.5f));
                break;
            case rc::Kind::Choice:
                p.push_back (std::make_unique<AudioParameterChoice> (pid, d.name, StringArray::fromTokens (d.choices, "|", ""), (int) d.def));
                break;
            case rc::Kind::Float:
            default:
            {
                NormalisableRange<float> range (d.min, d.max);
                if (d.centre > d.min && d.centre < d.max) range.setSkewForCentre (d.centre);
                const auto attrs = AudioParameterFloatAttributes()
                                       .withLabel (d.unit)
                                       .withStringFromValueFunction ([d] (float v, int) { return formatValue (d, v); });
                p.push_back (std::make_unique<AudioParameterFloat> (pid, d.name, range, d.def, attrs));
                break;
            }
        }
    }
    return { p.begin(), p.end() };
}

RinseCycleProcessor::RinseCycleProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Rinse Cycle", createLayout())
{
    const auto* defs = rc::paramDefs();
    for (int i = 0; i < rc::NumParams; ++i) raw[(size_t) i] = apvts.getRawParameterValue (defs[i].id);
    loadFactoryPreset (0);
}

bool RinseCycleProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet(), in = layouts.getMainInputChannelSet();
    const bool okOut = out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
    const bool okIn = in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
    return okOut && okIn;
}

void RinseCycleProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    for (int i = 0; i < rc::NumParams; ++i) engine.setParam (i, raw[(size_t) i]->load());
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (0);
    scratchL.assign ((size_t) jmax (1, samplesPerBlock), 0.0f);
    scratchR.assign ((size_t) jmax (1, samplesPerBlock), 0.0f);
    silence.assign ((size_t) jmax (1, samplesPerBlock), 0.0f);
}

void RinseCycleProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    if (n == 0 || outCh == 0) return;
    if ((int) scratchL.size() < n) { scratchL.resize ((size_t) n); scratchR.resize ((size_t) n); silence.assign ((size_t) n, 0.0f); }   // hosts may exceed the announced size

    for (int i = 0; i < rc::NumParams; ++i) engine.setParam (i, raw[(size_t) i]->load());
    double bpm = 120, ppq = -1;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
            playing = pos->getIsPlaying();
        }
    engine.setTransport (bpm, playing, ppq);

    const float* inL = inCh > 0 ? buffer.getReadPointer (0) : silence.data();
    const float* inR = inCh > 1 ? buffer.getReadPointer (1) : inL;

    // split the block at each MIDI event so note triggers land on the right sample
    int done = 0;
    auto run = [&] (int upTo)
    {
        if (upTo > done) engine.process (inL + done, inR + done, scratchL.data() + done, scratchR.data() + done, upTo - done);
        done = jmax (done, upTo);
    };
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        run (jlimit (0, n, meta.samplePosition));
        if (m.isNoteOn()) engine.noteOn (m.getNoteNumber());
        else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
    }
    run (n);

    if (outCh == 1)
    {
        auto* o = buffer.getWritePointer (0);
        for (int i = 0; i < n; ++i) o[i] = 0.5f * (scratchL[(size_t) i] + scratchR[(size_t) i]);
    }
    else
    {
        buffer.copyFrom (0, 0, scratchL.data(), n);
        buffer.copyFrom (1, 0, scratchR.data(), n);
        for (int c = 2; c < outCh; ++c) buffer.clear (c, 0, n);
    }
}

void RinseCycleProcessor::setTrigger (int param, bool on)
{
    if (auto* prm = apvts.getParameter (rc::paramDefs()[param].id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (on ? 1.0f : 0.0f);
        prm->endChangeGesture();
    }
}

void RinseCycleProcessor::setRollPad (int div, bool on)
{
    if (on)
        if (auto* d = apvts.getParameter ("roll_div"))
        {
            d->beginChangeGesture();
            d->setValueNotifyingHost (d->convertTo0to1 ((float) div));
            d->endChangeGesture();
        }
    setTrigger (rc::Roll, on);
}

AudioProcessorParameter* RinseCycleProcessor::getBypassParameter() const { return apvts.getParameter ("bypass"); }

// ---------------------------------------------------------------- presets
int RinseCycleProcessor::getNumPrograms() { return (int) rc::factoryPresets().size(); }

const String RinseCycleProcessor::getProgramName (int index)
{
    const auto& ps = rc::factoryPresets();
    return isPositiveAndBelow (index, (int) ps.size()) ? String (ps[(size_t) index].name) : String();
}

void RinseCycleProcessor::setCurrentProgram (int index) { loadFactoryPreset (index); }

void RinseCycleProcessor::applyValues (const std::array<float, rc::NumParams>& v)
{
    const auto* defs = rc::paramDefs();
    for (int i = 0; i < rc::NumParams; ++i)
        if (i == rc::Bypass || i <= rc::Roll) continue;   // a preset never bypasses the plugin or holds a trigger
        else if (auto* prm = apvts.getParameter (defs[i].id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (v[(size_t) i]));
}

void RinseCycleProcessor::loadFactoryPreset (int index)
{
    const auto& ps = rc::factoryPresets();
    if (! isPositiveAndBelow (index, (int) ps.size())) return;
    currentProgram = index;
    presetName = ps[(size_t) index].name;
    applyValues (rc::presetValues (ps[(size_t) index]));
}

File RinseCycleProcessor::userPresetFolder()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Rinse Cycle").getChildFile ("Presets");
}

Array<File> RinseCycleProcessor::userPresets() const
{
    auto files = userPresetFolder().findChildFiles (File::findFiles, false, "*.rcpreset");
    files.sort();
    return files;
}

bool RinseCycleProcessor::saveUserPreset (const String& name)
{
    const auto clean = File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    XmlElement xml ("RinseCyclePreset");
    xml.setAttribute ("name", name.trim());
    xml.setAttribute ("version", 1);
    const auto* defs = rc::paramDefs();
    for (int i = 0; i < rc::NumParams; ++i)
    {
        auto* e = xml.createNewChildElement ("param");
        e->setAttribute ("id", defs[i].id);
        e->setAttribute ("value", (double) raw[(size_t) i]->load());
    }
    userPresetFolder().createDirectory();
    if (! xml.writeTo (userPresetFolder().getChildFile (clean + ".rcpreset"))) return false;
    presetName = name.trim();
    currentProgram = -1;
    return true;
}

bool RinseCycleProcessor::loadUserPreset (const File& f)
{
    auto xml = XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("RinseCyclePreset")) return false;
    auto v = rc::presetValues (rc::Preset { "", "", {} });
    for (auto* e : xml->getChildWithTagNameIterator ("param"))
    {
        const int idx = rc::paramIndex (e->getStringAttribute ("id").toRawUTF8());
        if (idx >= 0) v[(size_t) idx] = (float) e->getDoubleAttribute ("value", v[(size_t) idx]);
    }
    applyValues (v);
    presetName = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
    currentProgram = -1;
    return true;
}

void RinseCycleProcessor::stepPreset (int delta)
{
    const int nf = getNumPrograms();
    const auto users = userPresets();
    const int total = nf + users.size();
    int cur = currentProgram;
    if (cur < 0)
    {
        cur = nf;
        for (int i = 0; i < users.size(); ++i)
            if (users[i].getFileNameWithoutExtension() == File::createLegalFileName (presetName)) cur = nf + i;
    }
    const int next = ((cur + delta) % total + total) % total;
    if (next < nf) loadFactoryPreset (next);
    else loadUserPreset (users[next - nf]);
}

// ---------------------------------------------------------------- state
void RinseCycleProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("theme", themeIndex, nullptr);
    state.setProperty ("uiScale", uiScale, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void RinseCycleProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", 0);
            presetName = tree.getProperty ("presetName", presetName).toString();
            themeIndex = tree.getProperty ("theme", 0);
            uiScale = (float) (double) tree.getProperty ("uiScale", 1.0);
            apvts.replaceState (tree);
            for (int t = rc::Reverse; t <= rc::Roll; ++t)   // a saved session never comes back mid-mangle
                if (auto* prm = apvts.getParameter (rc::paramDefs()[t].id)) prm->setValueNotifyingHost (0.0f);
        }
}

AudioProcessorEditor* RinseCycleProcessor::createEditor() { return new RinseCycleEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RinseCycleProcessor(); }
