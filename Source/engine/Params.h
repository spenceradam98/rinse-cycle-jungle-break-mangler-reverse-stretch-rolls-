// The parameter table: the single source of truth for the engine, the plugin's
// AudioProcessorValueTreeState, the presets and the editor.
#pragma once

namespace rc
{
enum class Kind { Float, Choice, Bool };

struct ParamDef
{
    const char* id;
    const char* name;
    Kind kind;
    float min, max, def;
    float centre;          // value shown at 12 o'clock for skewed ranges (0 = linear)
    const char* unit;
    const char* choices;   // '|' separated, for Choice
};

// X(enumName, id, display name, kind, min, max, default, centre, unit, choices)
#define RC_PARAMS(X) \
    X (Reverse,      "reverse",      "Reverse",        Bool,   0, 1, 0, 0, "", "") \
    X (Half,         "half",         "Half Speed",     Bool,   0, 1, 0, 0, "", "") \
    X (Double,       "double",       "Double Speed",   Bool,   0, 1, 0, 0, "", "") \
    X (Stretch,      "stretch",      "Stretch Glitch", Bool,   0, 1, 0, 0, "", "") \
    X (Roll,         "roll",         "Roll",           Bool,   0, 1, 0, 0, "", "") \
    X (RollDiv,      "roll_div",     "Roll Length",    Choice, 0, 3, 1, 0, "", "1/4|1/8|1/16|1/32") \
    X (SegLen,       "seg_len",      "Segment",        Choice, 0, 3, 1, 0, "", "1/4|1/2|1 Bar|2 Bars") \
    X (Quantize,     "quantize",     "Quantize",       Choice, 0, 4, 2, 0, "", "Off|1/32|1/16|1/8|1/4") \
    X (StretchSpeed, "str_speed",    "Stretch Speed",  Float,  0.125f, 1, 0.5f, 0.5f, "x", "") \
    X (StretchGrain, "str_grain",    "Grain",          Float,  5, 150, 40, 35, "ms", "") \
    X (RollDecay,    "roll_decay",   "Roll Decay",     Float,  0, 1, 0, 0, "", "") \
    X (RollGate,     "roll_gate",    "Roll Gate",      Float,  0.1f, 1, 1, 0, "", "") \
    X (RollPitch,    "roll_pitch",   "Roll Pitch",     Float, -12, 12, 0, 0, "st", "") \
    X (Auto,         "auto",         "Auto Mangle",    Float,  0, 1, 0, 0, "", "") \
    X (CrushBits,    "crush_bits",   "Bits",           Float,  2, 16, 16, 0, "bits", "") \
    X (CrushRate,    "crush_rate",   "Downsample",     Float,  1, 32, 1, 6, "x", "") \
    X (CrushMix,     "crush_mix",    "Crush Mix",      Float,  0, 1, 1, 0, "", "") \
    X (FilterOn,     "filter_on",    "Band Filter",    Bool,   0, 1, 0, 0, "", "") \
    X (FilterFreq,   "filter_freq",  "Filter Freq",    Float,  80, 12000, 1200, 1000, "Hz", "") \
    X (FilterQ,      "filter_q",     "Filter Q",       Float,  0.5f, 12, 1.5f, 3, "", "") \
    X (Mix,          "mix",          "Mix",            Float,  0, 1, 1, 0, "", "") \
    X (OutGain,      "out_gain",     "Output",         Float, -24, 12, 0, 0, "dB", "") \
    X (Bypass,       "bypass",       "Bypass",         Bool,   0, 1, 0, 0, "", "")

enum P : int
{
#define RC_ENUM(e, ...) e,
    RC_PARAMS (RC_ENUM)
#undef RC_ENUM
    NumParams
};

inline const ParamDef* paramDefs()
{
#define RC_DEF(e, id, name, kind, mn, mx, df, ct, unit, ch) ParamDef { id, name, Kind::kind, (float) (mn), (float) (mx), (float) (df), (float) (ct), unit, ch },
    static const ParamDef defs[NumParams] = { RC_PARAMS (RC_DEF) };
#undef RC_DEF
    return defs;
}

// Index for an id string, or -1.
int paramIndex (const char* id);

// Musical lengths in beats (quarter notes, 4/4 assumed).
inline double rollBeats (int div) { static const double b[] = { 1.0, 0.5, 0.25, 0.125 }; return b[div < 0 ? 0 : (div > 3 ? 3 : div)]; }
inline double segmentBeats (int seg) { static const double b[] = { 1.0, 2.0, 4.0, 8.0 }; return b[seg < 0 ? 0 : (seg > 3 ? 3 : seg)]; }
inline double quantizeBeats (int q) { static const double b[] = { 0.0, 0.125, 0.25, 0.5, 1.0 }; return b[q < 0 ? 0 : (q > 4 ? 4 : q)]; }

// What the mangler is doing.
enum class Action : int { None = 0, Reverse, Half, Double, Stretch, Roll };
inline const char* actionName (Action a)
{
    switch (a)
    {
        case Action::Reverse: return "REVERSE";
        case Action::Half:    return "HALF";
        case Action::Double:  return "DOUBLE";
        case Action::Stretch: return "STRETCH";
        case Action::Roll:    return "ROLL";
        case Action::None:
        default:              return "DRY";
    }
}

// MIDI note triggers (white keys from C1).
//   C1 36 Reverse, D1 38 Half, E1 40 Double, F1 41 Stretch,
//   G1 43 Roll 1/4, A1 45 Roll 1/8, B1 47 Roll 1/16, C2 48 Roll 1/32
inline bool noteToAction (int note, Action& a, int& rollDiv)
{
    rollDiv = -1;
    switch (note)
    {
        case 36: a = Action::Reverse; return true;
        case 38: a = Action::Half; return true;
        case 40: a = Action::Double; return true;
        case 41: a = Action::Stretch; return true;
        case 43: a = Action::Roll; rollDiv = 0; return true;
        case 45: a = Action::Roll; rollDiv = 1; return true;
        case 47: a = Action::Roll; rollDiv = 2; return true;
        case 48: a = Action::Roll; rollDiv = 3; return true;
        default: return false;
    }
}
} // namespace rc
