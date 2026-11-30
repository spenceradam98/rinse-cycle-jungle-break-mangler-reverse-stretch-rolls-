// Factory presets. Each preset lists only what differs from the parameter defaults.
// Presets never set the five trigger parameters or Bypass.
//
// Choice indices, for reference:
//   roll_div: 0 1/4, 1 1/8, 2 1/16, 3 1/32
//   seg_len:  0 1/4, 1 1/2, 2 1 Bar, 3 2 Bars
//   quantize: 0 Off, 1 1/32, 2 1/16, 3 1/8, 4 1/4
#include "Engine.h"

namespace rc
{
namespace
{
const char* const kClean = "Clean Cycle";
const char* const kDirty = "Dirty Laundry";
const char* const kAuto = "Auto Wash";

std::vector<Preset> build()
{
    return {
        // ------------------------------------------------------------ Clean
        { "Fresh Load", kClean, {} },
        { "Amen Rinse", kClean, { {"roll_div",2}, {"seg_len",1}, {"quantize",2}, {"roll_decay",0.15f} } },
        { "Half-Time Drop", kClean, { {"seg_len",2}, {"quantize",4}, {"str_speed",0.5f}, {"str_grain",60} } },
        { "Spin Back", kClean, { {"seg_len",0}, {"quantize",3} } },
        { "Snare Roll Riser", kClean, { {"roll_div",3}, {"quantize",2}, {"roll_pitch",7}, {"roll_gate",0.8f} } },
        { "Tape Brake Loop", kClean, { {"seg_len",1}, {"quantize",3}, {"str_speed",0.25f}, {"str_grain",90} } },

        // ------------------------------------------------------------ Dirty
        { "Bleach Crush", kDirty, { {"roll_div",2}, {"crush_bits",6}, {"crush_rate",4}, {"crush_mix",0.8f} } },
        { "Pirate Radio Phone", kDirty, { {"filter_on",1}, {"filter_freq",1400}, {"filter_q",2.5f}, {"crush_bits",8}, {"crush_rate",2} } },
        { "Dub Plate Wash", kDirty, { {"seg_len",2}, {"filter_on",1}, {"filter_freq",600}, {"filter_q",1.2f}, {"roll_decay",0.4f} } },
        { "Glitch Stretch", kDirty, { {"str_speed",0.18f}, {"str_grain",8}, {"crush_bits",10}, {"crush_rate",3}, {"crush_mix",0.6f} } },
        { "Hoover Gate", kDirty, { {"roll_div",3}, {"roll_gate",0.35f}, {"filter_on",1}, {"filter_freq",3000}, {"filter_q",4} } },
        { "12-Bit Sampler", kDirty, { {"crush_bits",12}, {"crush_rate",1.8f}, {"crush_mix",1}, {"filter_on",1}, {"filter_freq",2500}, {"filter_q",0.6f} } },

        // ------------------------------------------------------------ Auto
        { "Auto Rinse", kAuto, { {"auto",0.25f}, {"quantize",2} } },
        { "Spin Cycle", kAuto, { {"auto",0.5f}, {"roll_decay",0.2f}, {"crush_bits",10}, {"crush_mix",0.5f} } },
        { "Full Wash", kAuto, { {"auto",0.85f}, {"seg_len",0}, {"str_grain",20}, {"roll_pitch",-5}, {"filter_on",1}, {"filter_freq",2000}, {"filter_q",1} } },
        { "Subtle Tumble", kAuto, { {"auto",0.12f}, {"mix",0.75f} } },
    };
}
} // namespace

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> presets = build();
    return presets;
}

const std::vector<std::string>& presetBanks()
{
    static const std::vector<std::string> banks { kClean, kDirty, kAuto };
    return banks;
}

std::array<float, NumParams> presetValues (const Preset& p)
{
    std::array<float, NumParams> v {};
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) v[(size_t) i] = d[i].def;
    for (const auto& kv : p.values)
    {
        const int idx = paramIndex (kv.first.c_str());
        if (idx >= 0) v[(size_t) idx] = std::clamp (kv.second, d[idx].min, d[idx].max);
    }
    return v;
}
} // namespace rc
