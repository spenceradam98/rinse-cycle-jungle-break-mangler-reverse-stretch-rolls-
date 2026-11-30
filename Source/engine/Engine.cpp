#include "Engine.h"
#include <cstring>

namespace rc
{
namespace
{
constexpr int kNoteMap[Engine::kNumNotes] = { 36, 38, 40, 41, 43, 45, 47, 48 };

bool crossed (double before, double after, double step)
{
    if (step <= 0) return false;
    return std::floor (after / step) != std::floor (before / step);
}

// Source region a head reads, as [begin, end] in capture samples (for the UI).
void headRegion (const Engine&, double start, double seg, double outLen, double speed, Action t, double& b, double& e)
{
    switch (t)
    {
        case Action::Reverse: b = start - seg; e = start; break;
        case Action::Half:    b = start; e = start + 0.5 * outLen; break;
        case Action::Double:  b = start - seg; e = start; break;
        case Action::Stretch: b = start; e = start + outLen * speed; break;
        case Action::Roll:    b = start; e = start + seg; break;
        case Action::None:
        default:              b = e = start; break;
    }
}
} // namespace

int paramIndex (const char* id)
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i)
        if (std::strcmp (d[i].id, id) == 0) return i;
    return -1;
}

Engine::Engine()
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) values[(size_t) i] = d[i].def;
    for (auto& h : history) h.store (0.0f);
    ring.allocate ((int64_t) (kCaptureSeconds * fs));
}

void Engine::prepare (double sampleRate, int)
{
    fs = sampleRate > 1000 ? sampleRate : 48000.0;
    ring.allocate ((int64_t) (kCaptureSeconds * fs));
    histBin = std::max (1, (int) std::lround (fs * 0.01));
    xfadeStep = 1.0 / std::max (1.0, kXfadeMs * 0.001 * fs);
    bypassS.setTime (0.005, fs);
    outS.setTime (0.02, fs);
    filterOnS.setTime (0.005, fs);
    freqS.setTime (0.03, fs);
    mixS.setTime (0.02, fs);
    reset();
}

void Engine::reset()
{
    ring.clear();
    cur = Head {};
    prev = Head {};
    xfade = 1;
    pending = false;
    paramStamp.fill (0);
    paramWas.fill (false);
    noteStamp.fill (0);
    stampCounter = 0;
    autoReq = Request {};
    autoStepsLeft = 0;
    rng.seed (0x5eed1234u);
    ppq = 0;
    bypassS.snap (values[Bypass] > 0.5f ? 1.0 : 0.0);
    outS.snap (dbToGain (values[OutGain]));
    filterOnS.snap (values[FilterOn] > 0.5f ? 1.0 : 0.0);
    freqS.snap (std::log (values[FilterFreq]));
    mixS.snap (values[Mix]);
    bpL.reset(); bpR.reset(); crL.reset(); crR.reset();
    bpL.set (values[FilterFreq], values[FilterQ], fs);
    bpR = bpL;
    filterCount = 0;
    histCount = 0; histPeak = 0; meterIn = meterOut = 0;
    for (auto& h : history) h.store (0.0f);
    historyHead.store (0);
}

void Engine::setTransport (double b, bool playing, double hostPpq)
{
    if (b > 1 && b < 1000) bpm = std::clamp (b, 40.0, 300.0);
    if (playing && hostPpq >= 0) ppq = hostPpq;
}

void Engine::noteOn (int note)
{
    for (int i = 0; i < kNumNotes; ++i)
        if (kNoteMap[i] == note) noteStamp[(size_t) i] = ++stampCounter;
}

void Engine::noteOff (int note)
{
    for (int i = 0; i < kNumNotes; ++i)
        if (kNoteMap[i] == note) noteStamp[(size_t) i] = 0;
}

void Engine::allNotesOff() { noteStamp.fill (0); }

Engine::Request Engine::desiredRequest() const
{
    Request r;
    uint64_t best = 0;
    static const Action paramActions[5] = { Action::Reverse, Action::Half, Action::Double, Action::Stretch, Action::Roll };
    for (int i = 0; i < 5; ++i)
        if (paramStamp[(size_t) i] > best)
        {
            best = paramStamp[(size_t) i];
            r.type = paramActions[i];
            r.rollDiv = (int) std::lround (values[RollDiv]);
        }
    for (int i = 0; i < kNumNotes; ++i)
        if (noteStamp[(size_t) i] > best)
        {
            best = noteStamp[(size_t) i];
            int div = 1;
            noteToAction (kNoteMap[i], r.type, div);
            r.rollDiv = div >= 0 ? div : (int) std::lround (values[RollDiv]);
        }
    return r;
}

void Engine::engage (const Request& req)
{
    if (req.type == Action::None && cur.type == Action::None) return;
    prev = cur;
    xfade = 0;

    Head h;
    h.type = req.type;
    h.rollDiv = req.rollDiv;
    h.fromAuto = req.fromAuto;
    h.start = ring.newest();
    const double spb = 60.0 / bpm * fs;
    const double maxSeg = 0.4 * (double) ring.capacity();
    h.seg = std::min (maxSeg, segmentBeats ((int) std::lround (values[SegLen])) * spb);
    switch (req.type)
    {
        case Action::Reverse: h.outLen = h.seg; break;
        case Action::Half:    h.outLen = 2.0 * h.seg; break;
        case Action::Double:  h.outLen = 0.5 * h.seg; break;
        case Action::Stretch:
            h.outLen = 2.0 * h.seg;
            h.speed = std::clamp ((double) values[StretchSpeed], 0.05, 1.0);
            h.grain = std::max (32.0, values[StretchGrain] * 0.001 * fs);
            break;
        case Action::Roll:
            h.seg = std::min (maxSeg, rollBeats (req.rollDiv) * spb);
            h.outLen = h.seg;
            h.gate = std::clamp ((double) values[RollGate], 0.05, 1.0);
            break;
        case Action::None:
        default:
            h.outLen = 1; break;
    }
    h.outLen = std::max (1.0, h.outLen);
    h.lastSrc = (double) h.start;
    cur = h;
}

void Engine::renderHead (Head& h, float& l, float& r)
{
    const double now = (double) ring.newest();
    const double fadeN = std::max (1.0, kLoopFadeMs * 0.001 * fs);
    double src = now, g = 1.0;
    float a = 0, b = 0;

    switch (h.type)
    {
        case Action::None:
            ring.read (now, l, r);
            h.lastSrc = now;
            return;
        case Action::Reverse: src = (double) h.start - h.phase; break;
        case Action::Half:    src = (double) h.start + 0.5 * h.phase; break;
        case Action::Double:  src = (double) h.start - h.seg + 2.0 * h.phase; break;
        case Action::Roll:
            if (h.phase >= h.gate * h.outLen) { l = r = 0; return; }
            src = (double) h.start + h.phase * h.rate;
            g = h.gain;
            break;
        case Action::Stretch:
        {
            // two Hann grains half a grain apart (sin^2 windows sum to one), each playing the source
            // at normal speed from a start point that crawls forward at Stretch Speed: pitch holds,
            // time slows, and short grains buzz.
            const double hop = 0.5 * h.grain;
            const auto k = (int64_t) std::floor (h.phase / hop);
            double sl = 0, sr = 0;
            for (int64_t gi = k - 1; gi <= k; ++gi)
            {
                const double gp = h.phase - (double) gi * hop;
                const double w = std::sin (kPi * gp / h.grain);
                double s = (double) h.start + (double) gi * hop * h.speed + gp;
                if (gi < 0 && h.pass == 0) s = (double) h.start + h.phase;   // fade out of the live input
                s = std::min (s, now);
                ring.read (s, a, b);
                sl += w * w * a;
                sr += w * w * b;
            }
            src = (double) h.start + h.phase * h.speed;
            a = (float) sl; b = (float) sr;
            break;
        }
    }

    if (h.type != Action::Stretch)
    {
        src = std::min (src, now);
        ring.read (src, a, b);
    }
    h.lastSrc = std::min (src, now);

    // loop declick: fade out at the end of every pass, fade in at the start of every repeat
    const double end = h.type == Action::Roll ? h.gate * h.outLen : h.outLen;
    double w = std::clamp ((end - h.phase) / fadeN, 0.0, 1.0);
    if (h.pass > 0) w = std::min (w, std::clamp (h.phase / fadeN, 0.0, 1.0));
    l = (float) (a * w * g);
    r = (float) (b * w * g);
}

void Engine::advanceHead (Head& h)
{
    if (h.type == Action::None) return;
    h.phase += 1.0;
    if (h.phase >= h.outLen)
    {
        h.phase -= h.outLen;
        ++h.pass;
        if (h.type == Action::Roll)
        {
            const double bars = std::min (1.0, h.pass * rollBeats (h.rollDiv) / 4.0);
            h.rate = std::clamp (std::pow (2.0, values[RollPitch] / 12.0 * bars), 0.5, 2.0);
            h.gain = std::pow (1.0 - 0.4 * values[RollDecay], (double) h.pass);
            h.gate = std::clamp ((double) values[RollGate], 0.05, 1.0);
        }
    }
}

void Engine::stepAuto()
{
    const double chance = values[Auto];
    if (autoStepsLeft > 0 && --autoStepsLeft == 0) autoReq = Request {};
    if (autoReq.type != Action::None || chance <= 0) return;
    if (rng.uniform() >= chance) return;
    const double u = rng.uniform();
    Request r;
    r.fromAuto = true;
    if (u < 0.4) { r.type = Action::Roll; static const int divs[4] = { 1, 2, 2, 3 }; r.rollDiv = divs[rng.next() % 4]; }
    else if (u < 0.6) r.type = Action::Reverse;
    else if (u < 0.75) r.type = Action::Half;
    else if (u < 0.9) r.type = Action::Double;
    else r.type = Action::Stretch;
    static const int steps[4] = { 1, 2, 2, 4 };
    autoStepsLeft = steps[rng.next() % 4];
    autoReq = r;
}

void Engine::process (const float* inL, const float* inR, float* outL, float* outR, int n)
{
    // trigger parameters: a rising edge stamps the trigger so the newest held one wins
    for (int i = 0; i < 5; ++i)
    {
        const bool on = values[(size_t) (Reverse + i)] > 0.5f;
        if (on && ! paramWas[(size_t) i]) paramStamp[(size_t) i] = ++stampCounter;
        if (! on) paramStamp[(size_t) i] = 0;
        paramWas[(size_t) i] = on;
    }

    const Request user = desiredRequest();
    const bool bypassed = values[Bypass] > 0.5f;
    const double qBeats = quantizeBeats ((int) std::lround (values[Quantize]));
    const double beatsPerSample = bpm / 60.0 / fs;
    const double bits = values[CrushBits], rate = values[CrushRate], crushMix = values[CrushMix];
    const double levels = bits >= 15.999 ? 1e9 : std::pow (2.0, bits - 1.0);
    const bool crushOn = (levels < 32768.0 || rate > 1.0001) && crushMix > 0;
    const double q = values[FilterQ];
    bypassS.target = bypassed ? 1.0 : 0.0;
    outS.target = dbToGain (values[OutGain]);
    filterOnS.target = values[FilterOn] > 0.5f ? 1.0 : 0.0;
    freqS.target = std::log (std::max (20.0f, values[FilterFreq]));
    mixS.target = values[Mix];
    if (values[Auto] <= 0) { autoReq = Request {}; autoStepsLeft = 0; }

    for (int i = 0; i < n; ++i)
    {
        const float xl = inL[i], xr = inR[i];
        ring.push (xl, xr);
        // ppq is the beat position of this sample; a grid line lies between it and the previous one
        const double before = ppq - beatsPerSample;

        // auto mangler: decides on every 1/8 note while no manual trigger is held
        if (user.type == Action::None && crossed (before, ppq, 0.5)) stepAuto();

        Request want = user.type != Action::None ? user : autoReq;
        if (bypassed) want = Request {};
        const Request target = pending ? pendingReq : Request { cur.type, cur.rollDiv, cur.fromAuto };
        if (! (want == target))
        {
            if (want.type == Action::None || qBeats <= 0 || want.fromAuto) { pending = false; engage (want); }
            else { pending = true; pendingReq = want; }
        }
        if (pending && crossed (before, ppq, qBeats)) { pending = false; engage (pendingReq); }

        // heads
        float cl = 0, cr = 0, pl = 0, pr = 0;
        renderHead (cur, cl, cr);
        double x = 1;
        if (xfade < 1)
        {
            renderHead (prev, pl, pr);
            xfade = std::min (1.0, xfade + xfadeStep);
            x = xfade;
            advanceHead (prev);
        }
        advanceHead (cur);

        double wetL = 0, wetR = 0, wetAmt = 0;
        if (cur.type != Action::None) { wetL += x * cl; wetR += x * cr; wetAmt += x; }
        if (x < 1 && prev.type != Action::None) { wetL += (1 - x) * pl; wetR += (1 - x) * pr; wetAmt += 1 - x; }

        // the repeats (never the dry) go through the crusher and the band filter
        if (crushOn)
        {
            wetL += crushMix * (crL.process (wetL, rate, levels) - wetL);
            wetR += crushMix * (crR.process (wetR, rate, levels) - wetR);
        }
        const double fOn = filterOnS.next();
        const double logF = freqS.next();
        if (--filterCount <= 0)
        {
            filterCount = 16;
            bpL.set (std::exp (logF), q, fs);
            bpR.g = bpL.g; bpR.k = bpL.k; bpR.a1 = bpL.a1; bpR.a2 = bpL.a2; bpR.a3 = bpL.a3;
        }
        const double fl = bpL.process (wetL), fr = bpR.process (wetR);
        if (fOn > 1e-4) { wetL += fOn * (fl - wetL); wetR += fOn * (fr - wetR); }

        const double m = mixS.next();
        const double dryGain = (1.0 - wetAmt) + wetAmt * (1.0 - m);
        const double og = outS.next(), bp = bypassS.next();
        double yl = (dryGain * xl + m * wetL) * og;
        double yr = (dryGain * xr + m * wetR) * og;
        yl = bp * xl + (1 - bp) * yl;
        yr = bp * xr + (1 - bp) * yr;
        outL[i] = (float) yl;
        outR[i] = (float) yr;
        ppq += beatsPerSample;

        const float pin = std::max (std::fabs (xl), std::fabs (xr));
        const float pout = (float) std::max (std::fabs (yl), std::fabs (yr));
        meterIn = std::max (pin, meterIn * 0.9997f);
        meterOut = std::max (pout, meterOut * 0.9997f);
        histPeak = std::max (histPeak, pin);
        if (++histCount >= histBin)
        {
            const int hh = historyHead.load (std::memory_order_relaxed);
            history[(size_t) (hh % kHistoryBins)].store (histPeak, std::memory_order_relaxed);
            historyHead.store ((hh + 1) % kHistoryBins, std::memory_order_release);
            histCount = 0; histPeak = 0;
        }
    }
    publishUi();
}

void Engine::publishUi()
{
    uiAction.store ((int) cur.type);
    uiRollDiv.store (cur.rollDiv);
    uiPass.store (cur.pass);
    uiPending.store (pending);
    uiAuto.store (cur.fromAuto && cur.type != Action::None);
    double rate = 1;
    switch (cur.type)
    {
        case Action::Reverse: rate = -1; break;
        case Action::Half:    rate = 0.5; break;
        case Action::Double:  rate = 2; break;
        case Action::Stretch: rate = cur.speed; break;
        case Action::Roll:    rate = cur.rate; break;
        case Action::None:
        default: break;
    }
    uiRate.store ((float) rate);
    uiLoop.store ((float) (cur.type == Action::None ? 0.0 : cur.phase / cur.outLen));
    uiBeat.store ((float) std::fmod (std::max (0.0, ppq), 4.0));
    uiTempo.store ((float) bpm);
    uiInLevel.store (meterIn);
    uiOutLevel.store (meterOut);
    const double now = (double) ring.newest();
    double b = now, e = now;
    headRegion (*this, (double) cur.start, cur.seg, cur.outLen, cur.speed, cur.type, b, e);
    uiLoopStartAge.store ((float) ((now - b) / fs));
    uiLoopLen.store ((float) ((e - b) / fs));
    uiReadAge.store ((float) ((now - cur.lastSrc) / fs));
}
} // namespace rc
