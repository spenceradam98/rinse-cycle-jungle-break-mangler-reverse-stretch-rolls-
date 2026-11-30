// Rinse Cycle engine: a tempo-synced break mangler. The input is captured continuously into a
// ring buffer; a trigger (parameter, MIDI note or the auto mangler) starts a playback head that
// reverses, half-speeds, double-speeds, time-stretches or rolls the captured audio in time with
// the host. The mangled signal (never the dry) runs through a bit crusher and a band filter.
// Plain C++17, no JUCE, so it can be unit tested.
#pragma once

#include "Dsp.h"
#include "Params.h"
#include <array>
#include <atomic>
#include <string>
#include <utility>
#include <vector>

namespace rc
{
class Engine
{
public:
    static constexpr double kCaptureSeconds = 32.0;   // 4 bars of output at 40 BPM, with room to spare
    static constexpr int kHistoryBins = 512;         // UI overview, 10 ms per bin
    static constexpr double kXfadeMs = 3.0, kLoopFadeMs = 2.0;
    static constexpr int kNumNotes = 8;

    Engine();

    void prepare (double sampleRate, int maxBlock);
    void reset();

    void setParam (int index, float value) { if (index >= 0 && index < NumParams) values[(size_t) index] = value; }
    float getParam (int index) const { return values[(size_t) index]; }

    // Host transport, once per block before process(). ppq < 0 means unknown: the engine then
    // keeps its own beat clock running at the given tempo.
    void setTransport (double bpm, bool playing, double ppq);

    // MIDI triggers (see noteToAction in Params.h). Unmapped notes are ignored.
    void noteOn (int note);
    void noteOff (int note);
    void allNotesOff();

    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples);

    void seedAuto (uint32_t s) { rng.seed (s); }
    double tempo() const { return bpm; }
    double beatPosition() const { return ppq; }
    Action activeAction() const { return cur.type; }
    int activeRollDiv() const { return cur.rollDiv; }
    bool isPending() const { return pending; }
    int64_t samplesProcessed() const { return ring.newest() + 1; }

    // ---- read by the UI (written on the audio thread)
    std::atomic<int> uiAction { 0 }, uiRollDiv { 1 }, uiPass { 0 };
    std::atomic<bool> uiPending { false }, uiAuto { false };
    std::atomic<float> uiRate { 1 }, uiLoop { 0 }, uiBeat { 0 }, uiTempo { 120 }, uiInLevel { 0 }, uiOutLevel { 0 };
    std::atomic<float> uiLoopStartAge { 0 }, uiLoopLen { 0 }, uiReadAge { 0 };   // seconds before now
    std::array<std::atomic<float>, kHistoryBins> history {};
    std::atomic<int> historyHead { 0 };

private:
    struct Request { Action type = Action::None; int rollDiv = 1; bool fromAuto = false; bool operator== (const Request& o) const { return type == o.type && (type != Action::Roll || rollDiv == o.rollDiv); } };

    struct Head
    {
        Action type = Action::None;
        int rollDiv = 1;
        int64_t start = 0;      // absolute capture index the head is anchored to
        double seg = 0;         // segment length in samples (roll: slice length)
        double outLen = 0;      // output samples per pass
        double phase = 0;       // output samples into the current pass
        int pass = 0;
        double rate = 1;        // roll pitch for this pass
        double speed = 1, grain = 1;   // stretch
        double gain = 1;        // roll decay for this pass
        double gate = 1;        // roll gate
        double lastSrc = 0;     // capture position read last (for the UI)
        bool fromAuto = false;
    };

    Request desiredRequest() const;
    void engage (const Request&);
    void renderHead (Head&, float& l, float& r);
    void advanceHead (Head&);
    void stepAuto();
    void publishUi();

    double fs = 48000, bpm = 120, ppq = 0;
    std::array<float, NumParams> values {};
    CaptureRing ring;

    // trigger sources: the five trigger parameters and the eight MIDI notes, with activation stamps
    std::array<uint64_t, 5> paramStamp {};
    std::array<bool, 5> paramWas {};
    std::array<uint64_t, kNumNotes> noteStamp {};
    uint64_t stampCounter = 0;

    // auto mangler
    Rng rng;
    Request autoReq;
    int autoStepsLeft = 0;

    Head cur, prev;
    double xfade = 1, xfadeStep = 1;
    bool pending = false;
    Request pendingReq;

    Smoothed bypassS, outS, filterOnS, freqS, mixS;
    BandPass bpL, bpR;
    Crusher crL, crR;
    int filterCount = 0;

    int histBin = 480, histCount = 0;
    float histPeak = 0, meterIn = 0, meterOut = 0;
};

// ---------------------------------------------------------------- Presets
struct Preset
{
    std::string name;
    std::string bank;
    std::vector<std::pair<std::string, float>> values;   // overrides on top of the parameter defaults
};

const std::vector<Preset>& factoryPresets();
const std::vector<std::string>& presetBanks();

// Full parameter vector for a preset (defaults + overrides).
std::array<float, NumParams> presetValues (const Preset&);
} // namespace rc
