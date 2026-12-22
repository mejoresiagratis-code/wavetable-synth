#include "FactoryPresets.h"

// Sonidos originales hechos para este plugin. El volumen (gain) de cada uno sale de
// "PluginTests --calibrate", que los iguala a la misma sonoridad percibida.
namespace
{
    enum Table    { morph, vowels, digital, glass };
    enum SubShape { sine, triangle, saw, square };
    enum Filter   { lp12, lp24, hp12, hp24, bp12, notch };
    enum Lfo      { lfoSine, lfoTriangle, lfoSawUp, lfoSawDown, lfoSquare, lfoRandom };
    enum Division { bars8, bars4, bars2, bar1, d2, d4, d8, d16, d32, d2dot, d4dot, d8dot, d2tri, d4tri, d8tri, d16tri };
    enum Echo     { e2, e4, e8, e16, e32, e2dot, e4dot, e8dot, e2tri, e4tri, e8tri, e16tri };
    enum Source   { sNone, sEnv1, sEnv2, sLfo1, sLfo2, sVelocity, sWheel, sNote, sTouch, sRandom, sMacro1 };
    enum Dest     { dNone, dPosA, dPosB, dPitch, dPitchA, dPitchB, dLevelA, dLevelB, dPanA, dPanB, dDetuneA, dDetuneB,
                    dSub, dNoise, dCutoff, dReso, dRate1, dRate2 };
    enum Mode     { poly, mono, legato };
    enum Rate     { r1, r2, r4, r8, r16, r32, r4dot, r8dot, r16dot, r4tri, r8tri, r16tri };
    enum Arp      { up, down, upDown, asPlayed, atRandom, chord };
    enum Dist     { soft, hard, fold, crush };

    // Posiciones de "Basic Morph".
    constexpr float tri = 0.3333f, sawtooth = 0.6667f, pulse = 1.0f;
}

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets
    {
        { "Basic", "Init", {} },

        //======================================================================
        { "Bass", "Sub Pure", {
            {"gain", -9.5f}, {"a_level", 0}, {"sub_level", 1}, {"sub_shape", sine}, {"ds_on", 1}, {"ds_drive", 0.15f}, {"ds_mix", 0.5f},
            {"attack", 0.004f}, {"sustain", 1}, {"release", 0.12f}, {"mode", mono}, {"glide", 0.03f} } },
        { "Bass", "Night Reese", {
            {"gain", -10.3f}, {"position", sawtooth}, {"a_unison", 2}, {"a_detune", 0.45f}, {"a_width", 0.5f}, {"a_level", 0.8f},
            {"b_level", 0.8f}, {"b_position", sawtooth}, {"b_fine", -14}, {"b_unison", 2}, {"b_detune", 0.35f},
            {"sub_level", 0.6f}, {"f_on", 1}, {"f_type", lp24}, {"f_cutoff", 650}, {"f_reso", 0.15f}, {"f_drive", 0.4f},
            {"l1_rate", 0.18f}, {"l1_trig", 0}, {"m1_src", sLfo1}, {"m1_dst", dCutoff}, {"m1_amt", 0.12f},
            {"m2_src", sWheel}, {"m2_dst", dCutoff}, {"m2_amt", 0.5f},
            {"sustain", 1}, {"release", 0.15f}, {"mode", legato}, {"glide", 0.06f} } },
        { "Bass", "Wobble Machine", {
            {"gain", -11.3f}, {"table", digital}, {"position", 0.4f}, {"b_level", 0.6f}, {"b_position", pulse}, {"b_tune", -12},
            {"sub_level", 0.5f}, {"f_on", 1}, {"f_type", lp24}, {"f_cutoff", 420}, {"f_reso", 0.45f}, {"f_drive", 0.5f},
            {"l1_sync", 1}, {"l1_div", d8}, {"m1_src", sLfo1}, {"m1_dst", dCutoff}, {"m1_amt", 0.38f},
            {"m2_src", sLfo1}, {"m2_dst", dPosA}, {"m2_amt", 0.2f}, {"m3_src", sWheel}, {"m3_dst", dRate1}, {"m3_amt", 0.5f},
            {"ds_on", 1}, {"ds_drive", 0.35f}, {"ds_tone", 0.75f}, {"sustain", 1}, {"release", 0.1f}, {"mode", mono} } },
        { "Bass", "Acid Line", {
            {"gain", -12.8f}, {"position", sawtooth}, {"f_on", 1}, {"f_type", lp24}, {"f_cutoff", 180}, {"f_reso", 0.82f}, {"f_env", 0.5f},
            {"f_key", 0.3f}, {"e2_attack", 0.002f}, {"e2_decay", 0.28f}, {"m1_src", sVelocity}, {"m1_dst", dCutoff}, {"m1_amt", 0.15f},
            {"ds_on", 1}, {"ds_drive", 0.4f}, {"ds_tone", 0.8f}, {"attack", 0.002f}, {"decay", 0.6f}, {"sustain", 0.6f},
            {"release", 0.08f}, {"mode", legato}, {"glide", 0.06f}, {"dl_on", 1}, {"dl_div", e8dot}, {"dl_mix", 0.12f} } },
        { "Bass", "Rubber Pluck", {
            {"gain", -8.6f}, {"position", 0.5f}, {"b_level", 0.5f}, {"b_position", pulse}, {"b_tune", 12}, {"sub_level", 0.5f},
            {"f_on", 1}, {"f_cutoff", 160}, {"f_reso", 0.25f}, {"f_env", 0.55f}, {"e2_attack", 0.001f}, {"e2_decay", 0.22f},
            {"attack", 0.002f}, {"decay", 0.5f}, {"sustain", 0.25f}, {"release", 0.12f}, {"mode", mono},
            {"cp_on", 1}, {"cp_thr", -16}, {"cp_gain", 4} } },
        { "Bass", "Long Boom", {
            {"gain", -9.5f}, {"a_level", 0}, {"sub_level", 1}, {"sub_octave", -1}, {"e2_attack", 0.001f}, {"e2_decay", 0.09f},
            {"m1_src", sEnv2}, {"m1_dst", dPitch}, {"m1_amt", 0.9f}, {"attack", 0.001f}, {"decay", 2.2f}, {"sustain", 0},
            {"release", 0.5f}, {"ds_on", 1}, {"ds_drive", 0.35f}, {"ds_tone", 0.55f}, {"mode", mono}, {"glide", 0.05f} } },
        { "Bass", "Talking Growl", {
            {"gain", -6.0f}, {"table", vowels}, {"position", 0.3f}, {"b_level", 0.5f}, {"b_table", digital}, {"b_position", 0.25f}, {"b_tune", -12},
            {"sub_level", 0.5f}, {"l1_sync", 1}, {"l1_div", d4}, {"l1_shape", lfoTriangle}, {"m1_src", sLfo1}, {"m1_dst", dPosA}, {"m1_amt", 0.35f},
            {"m2_src", sLfo1}, {"m2_dst", dPosB}, {"m2_amt", 0.2f}, {"ds_on", 1}, {"ds_mode", fold}, {"ds_drive", 0.25f},
            {"ds_tone", 0.7f}, {"ds_mix", 0.7f}, {"cp_on", 1}, {"cp_thr", -20}, {"cp_ratio", 6}, {"cp_gain", 5},
            {"sustain", 1}, {"release", 0.1f}, {"mode", mono}, {"glide", 0.04f} } },
        { "Bass", "Night Runner", {
            {"gain", -13.5f}, {"pt_on", 1}, {"pt_slot", 1}, {"pt_rate", r16}, {"position", sawtooth}, {"b_level", 0.5f}, {"b_position", pulse}, {"b_fine", 8}, {"sub_level", 0.5f},
            {"f_on", 1}, {"f_cutoff", 320}, {"f_reso", 0.35f}, {"f_env", 0.4f}, {"e2_attack", 0.001f}, {"e2_decay", 0.16f}, {"m1_src", sMacro1}, {"m1_dst", dCutoff}, {"m1_amt", 0.5f},
            {"attack", 0.002f}, {"sustain", 0.8f}, {"release", 0.08f}, {"mode", mono}, {"ds_on", 1}, {"ds_drive", 0.25f}, {"ds_tone", 0.8f}, {"dl_on", 1}, {"dl_div", e8dot}, {"dl_mix", 0.1f} } },
        { "Bass", "Rail Slider", {
            {"gain", -15.7f}, {"pt_on", 1}, {"pt_slot", 8}, {"pt_rate", r8}, {"pt_gate", 1}, {"position", pulse}, {"sub_level", 0.6f}, {"f_on", 1}, {"f_cutoff", 500}, {"f_reso", 0.5f},
            {"l1_sync", 1}, {"l1_div", d8dot}, {"m1_src", sLfo1}, {"m1_dst", dCutoff}, {"m1_amt", 0.2f}, {"m2_src", sMacro1}, {"m2_dst", dCutoff}, {"m2_amt", 0.4f},
            {"sustain", 1}, {"release", 0.1f}, {"mode", legato}, {"glide", 0.09f}, {"ds_on", 1}, {"ds_drive", 0.3f}, {"ds_tone", 0.7f} } },

        //======================================================================
        { "Lead", "Super Wide Saw", {
            {"gain", -14.4f}, {"position", sawtooth}, {"a_unison", 7}, {"a_detune", 0.42f}, {"a_width", 1}, {"b_level", 0.5f},
            {"b_position", sawtooth}, {"b_tune", 12}, {"b_unison", 5}, {"b_detune", 0.35f}, {"b_width", 0.8f},
            {"eq_on", 1}, {"eq_low", -4}, {"eq_high", 2}, {"dl_on", 1}, {"dl_div", e8dot}, {"dl_mix", 0.18f},
            {"rv_on", 1}, {"rv_mix", 0.22f}, {"rv_decay", 2.2f}, {"sustain", 0.9f}, {"release", 0.3f} } },
        { "Lead", "Mono Glider", {
            {"gain", -15.5f}, {"position", sawtooth}, {"a_unison", 3}, {"a_detune", 0.25f}, {"b_level", 0.6f}, {"b_position", pulse}, {"b_tune", -12},
            {"f_on", 1}, {"f_cutoff", 2400}, {"f_reso", 0.3f}, {"f_env", 0.25f}, {"f_key", 0.5f}, {"e2_decay", 0.5f},
            {"l1_rate", 5.2f}, {"m1_src", sLfo1}, {"m1_dst", dPitch}, {"m1_amt", 0.08f}, {"m2_src", sWheel}, {"m2_dst", dCutoff}, {"m2_amt", 0.4f},
            {"dl_on", 1}, {"dl_div", e4}, {"dl_mix", 0.2f}, {"rv_on", 1}, {"rv_mix", 0.15f},
            {"sustain", 0.85f}, {"mode", legato}, {"glide", 0.09f} } },
        { "Lead", "Pocket Console", {
            {"gain", -14.4f}, {"position", pulse}, {"l1_rate", 6}, {"m1_src", sLfo1}, {"m1_dst", dPitch}, {"m1_amt", 0.07f},
            {"ds_on", 1}, {"ds_mode", crush}, {"ds_drive", 0.45f}, {"ds_mix", 0.6f}, {"attack", 0.001f}, {"decay", 0.2f},
            {"sustain", 0.6f}, {"release", 0.06f}, {"dl_on", 1}, {"dl_div", e16}, {"dl_fb", 0.25f}, {"dl_mix", 0.15f} } },
        { "Lead", "Singing Robot", {
            {"gain", -10.3f}, {"table", vowels}, {"a_unison", 3}, {"a_detune", 0.2f}, {"e2_attack", 0.25f}, {"e2_decay", 1.2f}, {"e2_sustain", 0.4f},
            {"m1_src", sEnv2}, {"m1_dst", dPosA}, {"m1_amt", 0.6f}, {"l1_rate", 5}, {"m2_src", sLfo1}, {"m2_dst", dPitch}, {"m2_amt", 0.09f},
            {"ch_on", 1}, {"ch_mix", 0.4f}, {"rv_on", 1}, {"rv_mix", 0.25f}, {"attack", 0.02f}, {"sustain", 0.9f},
            {"mode", legato}, {"glide", 0.07f} } },
        { "Lead", "Hot Wire", {
            {"gain", -16.2f}, {"table", digital}, {"position", 0.2f}, {"b_level", 0.7f}, {"b_position", sawtooth}, {"b_tune", 7}, {"a_unison", 2},
            {"ds_on", 1}, {"ds_mode", hard}, {"ds_drive", 0.45f}, {"ds_tone", 0.7f}, {"f_on", 1}, {"f_type", lp12}, {"f_cutoff", 5000},
            {"m1_src", sWheel}, {"m1_dst", dPosA}, {"m1_amt", 0.5f}, {"dl_on", 1}, {"dl_div", e8dot}, {"dl_mix", 0.2f},
            {"rv_on", 1}, {"rv_mix", 0.15f}, {"sustain", 0.9f}, {"mode", mono}, {"glide", 0.05f} } },
        { "Lead", "Soft Flute", {
            {"gain", -11.7f}, {"position", 0.22f}, {"noise_level", 0.06f}, {"noise_color", 0.7f}, {"l1_rate", 4.8f}, {"m1_src", sLfo1}, {"m1_dst", dPitch}, {"m1_amt", 0.07f},
            {"m2_src", sLfo1}, {"m2_dst", dLevelA}, {"m2_amt", 0.08f}, {"a_level", 0.85f}, {"attack", 0.06f}, {"sustain", 0.85f},
            {"release", 0.2f}, {"rv_on", 1}, {"rv_mix", 0.3f}, {"rv_decay", 2.8f}, {"dl_on", 1}, {"dl_div", e4}, {"dl_mix", 0.12f} } },

        //======================================================================
        { "Pad", "Warm Blanket", {
            {"gain", -19.3f}, {"position", sawtooth}, {"a_unison", 6}, {"a_detune", 0.35f}, {"a_width", 1}, {"a_level", 0.8f}, {"b_level", 0.7f}, {"b_position", tri},
            {"b_tune", -12}, {"b_unison", 3}, {"b_detune", 0.25f}, {"f_on", 1}, {"f_type", lp24}, {"f_cutoff", 900}, {"f_env", 0.18f},
            {"e2_attack", 1.8f}, {"e2_decay", 3}, {"e2_sustain", 0.6f}, {"l1_rate", 0.12f}, {"l1_trig", 0},
            {"m1_src", sLfo1}, {"m1_dst", dCutoff}, {"m1_amt", 0.06f}, {"attack", 0.9f}, {"decay", 2}, {"sustain", 0.85f}, {"release", 2.2f},
            {"ch_on", 1}, {"ch_mix", 0.45f}, {"rv_on", 1}, {"rv_size", 0.8f}, {"rv_decay", 4.5f}, {"rv_mix", 0.35f} } },
        { "Pad", "Frozen Lake", {
            {"gain", -22.1f}, {"table", glass}, {"position", 0.3f}, {"a_unison", 4}, {"a_detune", 0.22f}, {"a_width", 1}, {"b_level", 0.4f}, {"b_table", glass},
            {"b_position", 0.8f}, {"b_tune", 12}, {"b_unison", 4}, {"b_detune", 0.3f}, {"b_width", 1},
            {"f_on", 1}, {"f_type", lp12}, {"f_cutoff", 3500}, {"l1_rate", 0.1f}, {"l1_trig", 0}, {"m1_src", sLfo1}, {"m1_dst", dPosA}, {"m1_amt", 0.3f},
            {"l2_rate", 0.17f}, {"l2_trig", 0}, {"m2_src", sLfo2}, {"m2_dst", dPosB}, {"m2_amt", 0.2f},
            {"attack", 1.2f}, {"sustain", 0.9f}, {"release", 3}, {"rv_on", 1}, {"rv_size", 1}, {"rv_decay", 7}, {"rv_damp", 0.2f}, {"rv_mix", 0.45f} } },
        { "Pad", "Cloud Choir", {
            {"gain", -18.6f}, {"table", vowels}, {"position", 0.1f}, {"a_unison", 6}, {"a_detune", 0.35f}, {"a_width", 1}, {"b_level", 0.5f}, {"b_table", vowels},
            {"b_position", 0.7f}, {"b_unison", 4}, {"b_detune", 0.4f}, {"b_width", 1}, {"noise_level", 0.03f},
            {"l1_rate", 0.09f}, {"l1_trig", 0}, {"m1_src", sLfo1}, {"m1_dst", dPosA}, {"m1_amt", 0.12f}, {"l2_rate", 4.6f},
            {"m2_src", sLfo2}, {"m2_dst", dPitch}, {"m2_amt", 0.05f}, {"attack", 0.7f}, {"sustain", 0.9f}, {"release", 1.8f},
            {"ch_on", 1}, {"ch_mix", 0.5f}, {"rv_on", 1}, {"rv_size", 0.9f}, {"rv_decay", 5}, {"rv_mix", 0.4f} } },
        { "Pad", "Data Drift", {
            {"gain", -18.2f}, {"table", digital}, {"position", 0.1f}, {"a_unison", 3}, {"a_width", 1}, {"b_level", 0.6f}, {"b_position", sawtooth}, {"b_tune", -12},
            {"b_unison", 3}, {"f_on", 1}, {"f_type", lp12}, {"f_cutoff", 2200}, {"l1_sync", 1}, {"l1_div", bars4}, {"l1_shape", lfoTriangle}, {"l1_trig", 0},
            {"m1_src", sLfo1}, {"m1_dst", dPosA}, {"m1_amt", 0.35f}, {"l2_sync", 1}, {"l2_div", bar1}, {"l2_trig", 0},
            {"m2_src", sLfo2}, {"m2_dst", dCutoff}, {"m2_amt", 0.12f}, {"attack", 0.6f}, {"sustain", 0.9f}, {"release", 1.6f},
            {"dl_on", 1}, {"dl_div", e4dot}, {"dl_fb", 0.45f}, {"dl_mix", 0.25f}, {"rv_on", 1}, {"rv_decay", 4}, {"rv_mix", 0.3f} } },
        { "Pad", "Deep Drone", {
            {"gain", -22.4f}, {"position", sawtooth}, {"a_unison", 5}, {"a_detune", 0.5f}, {"a_width", 1}, {"b_level", 0.7f}, {"b_table", glass}, {"b_position", 0.6f}, {"b_tune", -12},
            {"sub_level", 0.5f}, {"noise_level", 0.05f}, {"noise_color", 0.2f}, {"f_on", 1}, {"f_cutoff", 350}, {"f_reso", 0.3f},
            {"l1_rate", 0.05f}, {"l1_trig", 0}, {"m1_src", sLfo1}, {"m1_dst", dCutoff}, {"m1_amt", 0.2f}, {"m2_src", sLfo2}, {"m2_dst", dPosB}, {"m2_amt", 0.3f},
            {"l2_rate", 0.07f}, {"attack", 2}, {"sustain", 1}, {"release", 4}, {"ds_on", 1}, {"ds_drive", 0.2f}, {"ds_mix", 0.5f},
            {"rv_on", 1}, {"rv_size", 1}, {"rv_decay", 9}, {"rv_mix", 0.4f} } },

        //======================================================================
        { "Pluck", "Morning Pluck", {
            {"gain", -9.4f}, {"position", sawtooth}, {"a_unison", 4}, {"a_detune", 0.25f}, {"a_width", 1}, {"f_on", 1}, {"f_type", lp24}, {"f_cutoff", 260}, {"f_env", 0.6f},
            {"f_key", 0.5f}, {"e2_attack", 0.001f}, {"e2_decay", 0.3f}, {"m1_src", sVelocity}, {"m1_dst", dCutoff}, {"m1_amt", 0.12f},
            {"attack", 0.001f}, {"decay", 0.7f}, {"sustain", 0}, {"release", 0.4f}, {"dl_on", 1}, {"dl_div", e8dot}, {"dl_fb", 0.4f}, {"dl_mix", 0.25f},
            {"rv_on", 1}, {"rv_mix", 0.25f} } },
        { "Pluck", "Crystal Bell", {
            {"gain", -19.5f}, {"table", glass}, {"b_level", 0.5f}, {"b_position", 0}, {"b_tune", 19}, {"e2_attack", 0.001f}, {"e2_decay", 0.8f},
            {"m1_src", sEnv2}, {"m1_dst", dLevelB}, {"m1_amt", 0.4f}, {"m2_src", sEnv2}, {"m2_dst", dPosA}, {"m2_amt", 0.5f}, {"position", 0.2f},
            {"attack", 0.001f}, {"decay", 2.4f}, {"sustain", 0}, {"release", 1.8f}, {"ch_on", 1}, {"ch_mix", 0.3f},
            {"rv_on", 1}, {"rv_decay", 4}, {"rv_damp", 0.2f}, {"rv_mix", 0.35f} } },
        { "Pluck", "Byte Drop", {
            {"gain", -7.3f}, {"table", digital}, {"position", 0}, {"e2_attack", 0.001f}, {"e2_decay", 0.15f}, {"m1_src", sEnv2}, {"m1_dst", dPosA}, {"m1_amt", 0.7f},
            {"m2_src", sRandom}, {"m2_dst", dPanA}, {"m2_amt", 0.5f}, {"attack", 0.001f}, {"decay", 0.35f}, {"sustain", 0}, {"release", 0.2f},
            {"dl_on", 1}, {"dl_div", e16tri}, {"dl_fb", 0.5f}, {"dl_mix", 0.3f}, {"rv_on", 1}, {"rv_mix", 0.18f} } },
        { "Pluck", "House Stab", {
            {"gain", -9.2f}, {"position", sawtooth}, {"a_unison", 3}, {"b_level", 0.8f}, {"b_position", pulse}, {"b_tune", 0}, {"b_fine", 8}, {"f_on", 1}, {"f_type", lp12},
            {"f_cutoff", 700}, {"f_reso", 0.35f}, {"f_env", 0.35f}, {"e2_attack", 0.001f}, {"e2_decay", 0.25f}, {"attack", 0.001f}, {"decay", 0.35f},
            {"sustain", 0.1f}, {"release", 0.15f}, {"cp_on", 1}, {"cp_thr", -14}, {"cp_gain", 3}, {"rv_on", 1}, {"rv_size", 0.4f}, {"rv_decay", 1.2f}, {"rv_mix", 0.22f} } },
        { "Pluck", "Lantern Arp", {
            {"gain", -12.2f}, {"pt_on", 1}, {"pt_mode", 0}, {"pt_dir", upDown}, {"pt_oct", 2}, {"pt_rate", r16}, {"pt_gate", 0.6f}, {"table", glass}, {"position", 0.4f}, {"b_level", 0.4f}, {"b_position", tri}, {"b_tune", 12},
            {"f_on", 1}, {"f_type", lp12}, {"f_cutoff", 900}, {"f_env", 0.4f}, {"e2_attack", 0.001f}, {"e2_decay", 0.2f}, {"m1_src", sMacro1}, {"m1_dst", dCutoff}, {"m1_amt", 0.5f},
            {"attack", 0.001f}, {"decay", 0.35f}, {"sustain", 0.2f}, {"release", 0.25f}, {"dl_on", 1}, {"dl_div", e8dot}, {"dl_fb", 0.45f}, {"dl_mix", 0.28f}, {"rv_on", 1}, {"rv_mix", 0.28f}, {"rv_decay", 3} } },

        //======================================================================
        { "Keys", "Velvet Piano", {
            {"gain", -15.6f}, {"position", 0}, {"b_level", 0.12f}, {"b_position", 0}, {"b_tune", 24}, {"b_fine", 3}, {"m1_src", sEnv2}, {"m1_dst", dLevelB}, {"m1_amt", 0.25f},
            {"e2_attack", 0.001f}, {"e2_decay", 0.25f}, {"m2_src", sVelocity}, {"m2_dst", dPosA}, {"m2_amt", 0.3f},
            {"attack", 0.002f}, {"decay", 1.8f}, {"sustain", 0.2f}, {"release", 0.35f}, {"ds_on", 1}, {"ds_drive", 0.15f}, {"ds_mix", 0.5f},
            {"ch_on", 1}, {"ch_rate", 1.1f}, {"ch_mix", 0.4f}, {"rv_on", 1}, {"rv_mix", 0.18f} } },
        { "Keys", "Drawbar Organ", {
            {"gain", -17.2f}, {"table", glass}, {"position", 0.35f}, {"b_level", 0.5f}, {"b_position", 0}, {"b_tune", 19}, {"sub_level", 0.5f}, {"sub_octave", -1},
            {"f_on", 1}, {"f_type", lp12}, {"f_cutoff", 3200}, {"attack", 0.004f}, {"sustain", 1}, {"release", 0.05f},
            {"ch_on", 1}, {"ch_rate", 5.5f}, {"ch_depth", 0.12f}, {"ch_mix", 0.6f}, {"ds_on", 1}, {"ds_drive", 0.2f}, {"ds_tone", 0.7f}, {"rv_on", 1}, {"rv_mix", 0.15f} } },
        { "Keys", "Music Box", {
            {"gain", -16.3f}, {"position", 0.05f}, {"b_level", 0.35f}, {"b_position", 0}, {"b_tune", 24}, {"tune", 12}, {"attack", 0.001f}, {"decay", 0.9f}, {"sustain", 0}, {"release", 0.8f},
            {"m1_src", sEnv2}, {"m1_dst", dLevelB}, {"m1_amt", 0.4f}, {"e2_attack", 0.001f}, {"e2_decay", 0.12f},
            {"rv_on", 1}, {"rv_decay", 3}, {"rv_mix", 0.3f}, {"dl_on", 1}, {"dl_div", e4}, {"dl_mix", 0.12f} } },

        //======================================================================
        { "Rhythm & FX", "Trance Gate", {
            {"gain", -20.3f}, {"position", sawtooth}, {"a_unison", 7}, {"a_detune", 0.4f}, {"a_width", 1}, {"a_level", 0.5f}, {"b_level", 0.5f}, {"b_position", sawtooth}, {"b_tune", -12}, {"b_unison", 3},
            {"l1_sync", 1}, {"l1_div", d8}, {"l1_shape", lfoSquare}, {"m1_src", sLfo1}, {"m1_dst", dLevelA}, {"m1_amt", 0.5f},
            {"m2_src", sLfo1}, {"m2_dst", dLevelB}, {"m2_amt", 0.5f}, {"f_on", 1}, {"f_type", lp12}, {"f_cutoff", 4500}, {"sustain", 1}, {"release", 0.3f},
            {"dl_on", 1}, {"dl_div", e8dot}, {"dl_mix", 0.25f}, {"rv_on", 1}, {"rv_mix", 0.3f}, {"rv_decay", 3} } },
        { "Rhythm & FX", "Random Circuit", {
            {"gain", -14.7f}, {"table", digital}, {"position", 0.3f}, {"l1_sync", 1}, {"l1_div", d16}, {"l1_shape", lfoRandom}, {"m1_src", sLfo1}, {"m1_dst", dCutoff}, {"m1_amt", 0.4f},
            {"m2_src", sLfo1}, {"m2_dst", dPosA}, {"m2_amt", 0.3f}, {"f_on", 1}, {"f_type", bp12}, {"f_cutoff", 1200}, {"f_reso", 0.5f}, {"sustain", 1}, {"release", 0.2f},
            {"dl_on", 1}, {"dl_div", e8dot}, {"dl_fb", 0.45f}, {"dl_mix", 0.3f}, {"rv_on", 1}, {"rv_mix", 0.2f} } },
        { "Rhythm & FX", "Broken Clock", {
            {"gain", -17.1f}, {"pt_on", 1}, {"pt_slot", 7}, {"pt_rate", r16}, {"pt_swing", 0.2f}, {"position", 0.5f}, {"a_unison", 3}, {"a_detune", 0.25f}, {"b_level", 0.4f}, {"b_table", digital}, {"b_position", 0.2f},
            {"f_on", 1}, {"f_cutoff", 1500}, {"f_reso", 0.3f}, {"f_env", 0.3f}, {"e2_attack", 0.001f}, {"e2_decay", 0.15f}, {"m1_src", sMacro1}, {"m1_dst", dCutoff}, {"m1_amt", 0.5f},
            {"attack", 0.002f}, {"decay", 0.3f}, {"sustain", 0.4f}, {"release", 0.15f}, {"dl_on", 1}, {"dl_div", e8}, {"dl_fb", 0.4f}, {"dl_mix", 0.25f}, {"rv_on", 1}, {"rv_mix", 0.2f} } },
        { "Rhythm & FX", "Slow Riser", {
            {"gain", -20.7f}, {"position", sawtooth}, {"a_unison", 8}, {"a_detune", 0.6f}, {"a_width", 1}, {"noise_level", 0.4f}, {"f_on", 1}, {"f_type", lp24}, {"f_cutoff", 200}, {"f_reso", 0.35f}, {"f_env", 0.9f},
            {"e2_attack", 5}, {"e2_sustain", 1}, {"m1_src", sEnv2}, {"m1_dst", dPitch}, {"m1_amt", 0.7071f}, {"attack", 3}, {"sustain", 1}, {"release", 0.8f},
            {"rv_on", 1}, {"rv_size", 0.9f}, {"rv_decay", 5}, {"rv_mix", 0.35f} } },
        { "Rhythm & FX", "Laser Zap", {
            {"gain", -16.3f}, {"position", pulse}, {"tune", 0}, {"e2_attack", 0.001f}, {"e2_decay", 0.3f}, {"m1_src", sEnv2}, {"m1_dst", dPitch}, {"m1_amt", 1}, {"m2_src", sEnv2}, {"m2_dst", dPitch}, {"m2_amt", 0.7f},
            {"attack", 0.001f}, {"decay", 0.5f}, {"sustain", 0}, {"release", 0.3f}, {"dl_on", 1}, {"dl_div", e8}, {"dl_fb", 0.5f}, {"dl_mix", 0.3f}, {"rv_on", 1}, {"rv_mix", 0.2f} } },
        { "Rhythm & FX", "Winter Wind", {
            {"gain", -4.5f}, {"a_level", 0}, {"noise_level", 1}, {"f_on", 1}, {"f_type", bp12}, {"f_cutoff", 700}, {"f_reso", 0.85f}, {"f_key", 1},
            {"l1_rate", 0.13f}, {"l1_trig", 0}, {"m1_src", sLfo1}, {"m1_dst", dCutoff}, {"m1_amt", 0.15f}, {"l2_rate", 0.31f}, {"l2_trig", 0}, {"m2_src", sLfo2}, {"m2_dst", dCutoff}, {"m2_amt", 0.08f},
            {"attack", 1}, {"sustain", 1}, {"release", 2}, {"rv_on", 1}, {"rv_size", 1}, {"rv_decay", 6}, {"rv_mix", 0.5f} } },
    };
    return presets;
}
