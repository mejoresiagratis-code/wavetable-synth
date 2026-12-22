#include "PluginProcessor.h"
#include "FactoryPresets.h"
#include "PluginEditor.h"

namespace
{
    // Duración de un ciclo de LFO en beats (negras), en el mismo orden que los nombres.
    const juce::StringArray divisionNames { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32",
                                            "1/2 dotted", "1/4 dotted", "1/8 dotted", "1/2 triplet", "1/4 triplet",
                                            "1/8 triplet", "1/16 triplet" };
    constexpr float divisionBeats[] { 32, 16, 8, 4, 2, 1, 0.5f, 0.25f, 0.125f,
                                      3, 1.5f, 0.75f, 4.0f / 3.0f, 2.0f / 3.0f, 1.0f / 3.0f, 1.0f / 6.0f };

    // El delay usa las mismas divisiones, pero desde 1/2: los compases enteros no caben en su memoria.
    constexpr int firstDelayDivision = 4;

    // Mismo orden que synth::ModSource y synth::ModDest.
    const juce::StringArray sourceNames { "None", "Env 1", "Env 2", "LFO 1", "LFO 2", "Velocity", "Mod Wheel",
                                          "Note", "Aftertouch", "Random", "Macro 1", "Macro 2", "Macro 3", "Macro 4" };
    const juce::StringArray destNames { "None", "A Position", "B Position", "Pitch (all)", "A Pitch", "B Pitch",
                                        "A Level", "B Level", "A Pan", "B Pan", "A Detune", "B Detune", "Sub Level",
                                        "Noise Level", "Filter Cutoff", "Filter Resonance", "LFO 1 Rate", "LFO 2 Rate" };

    const juce::StringArray rateNames { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4 dotted", "1/8 dotted", "1/16 dotted",
                                        "1/4 triplet", "1/8 triplet", "1/16 triplet" };
    constexpr double rateBeats[] { 4, 2, 1, 0.5, 0.25, 0.125, 1.5, 0.75, 0.375, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0 };

    int asInt (const std::atomic<float>* v) { return juce::roundToInt (v->load (std::memory_order_relaxed)); }
    float asFloat (const std::atomic<float>* v) { return v->load (std::memory_order_relaxed); }
}

juce::AudioProcessorValueTreeState::ParameterLayout WavetableSynthProcessor::createLayout()
{
    using namespace juce;
    jassert (sourceNames.size() == (int) synth::ModSource::count);
    jassert (destNames.size() == (int) synth::ModDest::count);
    jassert (rateNames.size() == (int) std::size (rateBeats));
    jassert (divisionNames.size() == (int) std::size (divisionBeats));

    AudioProcessorValueTreeState::ParameterLayout layout;
    using Group = AudioProcessorParameterGroup;

    auto addFloat = [] (Group& g, const String& id, const String& name, NormalisableRange<float> range, float def,
                        const String& unit = {})
    {
        g.addChild (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def,
                                                            AudioParameterFloatAttributes().withLabel (unit)));
    };
    auto addChoice = [] (Group& g, const String& id, const String& name, const StringArray& options, int def)
    {
        g.addChild (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, options, def));
    };
    auto addInt = [] (Group& g, const String& id, const String& name, int lo, int hi, int def)
    {
        g.addChild (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def));
    };
    auto addBool = [] (Group& g, const String& id, const String& name, bool def)
    {
        g.addChild (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto group = [] (const String& id, const String& name) { return std::make_unique<Group> (id, name, " | "); };

    const NormalisableRange<float> unit { 0.0f, 1.0f, 0.001f }, bipolar { -1.0f, 1.0f, 0.001f };
    const NormalisableRange<float> timeRange { 0.001f, 5.0f, 0.001f, 0.35f }, releaseRange { 0.001f, 8.0f, 0.001f, 0.35f };

    StringArray tables;
    for (int i = 0; i < WavetableBank::numTables; ++i) tables.add (WavetableBank::tableName (i));
    tables.add ("User");

    // Los identificadores de la versión 0.1 (table, position, tune, gain, attack...) no se
    // cambian: así los proyectos guardados con ella siguen sonando.
    for (int i = 0; i < 2; ++i)
    {
        const String L = i == 0 ? "A" : "B";
        const String pre = i == 0 ? "a_" : "b_";
        auto g = group ("osc" + L, "Oscillator " + L);
        addFloat  (*g, pre + "level", L + " Level", unit, i == 0 ? 1.0f : 0.0f);
        addChoice (*g, i == 0 ? "table" : "b_table", L + " Wavetable", tables, 0);
        addFloat  (*g, i == 0 ? "position" : "b_position", L + " Position", unit, 0.0f);
        addFloat  (*g, i == 0 ? "tune" : "b_tune", L + " Tune", { -24.0f, 24.0f, 0.01f }, 0.0f, "st");
        addFloat  (*g, pre + "fine", L + " Fine", { -100.0f, 100.0f, 0.1f }, 0.0f, "cents");
        addFloat  (*g, pre + "pan", L + " Pan", bipolar, 0.0f);
        addInt    (*g, pre + "unison", L + " Unison", 1, synth::maxUnison, 1);
        addFloat  (*g, pre + "detune", L + " Detune", unit, 0.2f);
        addFloat  (*g, pre + "width", L + " Width", unit, 0.8f);
        layout.add (std::move (g));
    }

    {
        auto g = group ("subnoise", "Sub & Noise");
        addFloat  (*g, "sub_level", "Sub Level", unit, 0.0f);
        addChoice (*g, "sub_shape", "Sub Shape", { "Sine", "Triangle", "Saw", "Square" }, 0);
        addInt    (*g, "sub_octave", "Sub Octave", -3, 0, -1);
        addFloat  (*g, "noise_level", "Noise Level", unit, 0.0f);
        addFloat  (*g, "noise_color", "Noise Color", unit, 1.0f);
        layout.add (std::move (g));
    }
    {
        auto g = group ("filter", "Filter");
        addBool   (*g, "f_on", "Filter On", false);
        addChoice (*g, "f_type", "Filter Type", { "Low Pass 12", "Low Pass 24", "High Pass 12", "High Pass 24",
                                                  "Band Pass 12", "Notch" }, 1);
        addFloat  (*g, "f_cutoff", "Cutoff",
                   { 20.0f, 20000.0f,
                     [] (float lo, float hi, float x) { return lo * std::pow (hi / lo, x); },
                     [] (float lo, float hi, float v) { return std::log (v / lo) / std::log (hi / lo); } },
                   20000.0f, "Hz");
        addFloat  (*g, "f_reso", "Resonance", unit, 0.0f);
        addFloat  (*g, "f_drive", "Drive", unit, 0.0f);
        addFloat  (*g, "f_env", "Env 2 Amount", bipolar, 0.0f);
        addFloat  (*g, "f_key", "Key Track", unit, 0.0f);
        layout.add (std::move (g));
    }
    {
        auto g = group ("env1", "Env 1 (volume)");
        addFloat (*g, "attack",  "Attack",  timeRange, 0.005f, "s");
        addFloat (*g, "decay",   "Decay",   timeRange, 0.3f, "s");
        addFloat (*g, "sustain", "Sustain", unit, 0.7f);
        addFloat (*g, "release", "Release", releaseRange, 0.25f, "s");
        layout.add (std::move (g));
    }
    {
        auto g = group ("env2", "Env 2 (modulation)");
        addFloat (*g, "e2_attack",  "Env 2 Attack",  timeRange, 0.005f, "s");
        addFloat (*g, "e2_decay",   "Env 2 Decay",   timeRange, 0.4f, "s");
        addFloat (*g, "e2_sustain", "Env 2 Sustain", unit, 0.0f);
        addFloat (*g, "e2_release", "Env 2 Release", releaseRange, 0.25f, "s");
        layout.add (std::move (g));
    }

    for (int i = 1; i <= synth::numLfos; ++i)
    {
        const String id = "l" + String (i) + "_", name = "LFO " + String (i);
        auto g = group ("lfo" + String (i), name);
        addChoice (*g, id + "shape", name + " Shape", { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random Steps" }, 0);
        addFloat  (*g, id + "rate", name + " Rate", { 0.01f, 30.0f, 0.001f, 0.3f }, 2.0f, "Hz");
        addBool   (*g, id + "sync", name + " Tempo Sync", false);
        addChoice (*g, id + "div", name + " Division", divisionNames, 5);
        addBool   (*g, id + "trig", name + " Restart on Note", true);
        layout.add (std::move (g));
    }

    {
        auto g = group ("matrix", "Modulation Matrix");
        for (int i = 1; i <= synth::numSlots; ++i)
        {
            const String id = "m" + String (i) + "_", name = "Mod " + String (i);
            addChoice (*g, id + "src", name + " Source", sourceNames, 0);
            addChoice (*g, id + "dst", name + " Destination", destNames, 0);
            addFloat  (*g, id + "amt", name + " Amount", bipolar, 0.0f);
        }
        layout.add (std::move (g));
    }
    {
        auto g = group ("macros", "Macros");
        for (int i = 1; i <= synth::numMacros; ++i)
            addFloat (*g, "mc" + String (i), "Macro " + String (i), unit, 0.0f);
        layout.add (std::move (g));
    }
    {
        auto g = group ("pattern", "Pattern");
        addBool   (*g, "pt_on", "Pattern On", false);
        addChoice (*g, "pt_mode", "Pattern Mode", { "Arp", "Pattern" }, 1);
        addInt    (*g, "pt_slot", "Pattern Slot", 1, pattern::numSlots, 1);
        addChoice (*g, "pt_rate", "Pattern Rate", rateNames, 4);
        addChoice (*g, "pt_dir", "Arp Direction", { "Up", "Down", "Up-Down", "As Played", "Random", "Chord" }, 0);
        addInt    (*g, "pt_oct", "Arp Octaves", 1, 4, 2);
        addFloat  (*g, "pt_swing", "Pattern Swing", { 0.0f, 0.75f, 0.001f }, 0.0f);
        addFloat  (*g, "pt_gate", "Pattern Gate", { 0.05f, 1.0f, 0.001f }, 0.8f);
        addBool   (*g, "pt_hold", "Pattern Hold", false);
        addBool   (*g, "pt_trig", "Pattern Restart on Note", true);
        layout.add (std::move (g));
    }
    {
        auto g = group ("dist", "FX Distortion");
        addBool   (*g, "ds_on", "Distortion On", false);
        addChoice (*g, "ds_mode", "Distortion Type", { "Soft", "Hard", "Fold", "Crush" }, 0);
        addFloat  (*g, "ds_drive", "Distortion Drive", unit, 0.3f);
        addFloat  (*g, "ds_tone", "Distortion Tone", unit, 1.0f);
        addFloat  (*g, "ds_mix", "Distortion Mix", unit, 1.0f);
        layout.add (std::move (g));
    }
    {
        auto g = group ("eq", "FX EQ");
        const NormalisableRange<float> db { -15.0f, 15.0f, 0.1f };
        addBool   (*g, "eq_on", "EQ On", false);
        addFloat  (*g, "eq_low", "EQ Low", db, 0.0f, "dB");
        addFloat  (*g, "eq_midf", "EQ Mid Freq", { 150.0f, 8000.0f, 1.0f, 0.35f }, 1000.0f, "Hz");
        addFloat  (*g, "eq_mid", "EQ Mid", db, 0.0f, "dB");
        addFloat  (*g, "eq_high", "EQ High", db, 0.0f, "dB");
        layout.add (std::move (g));
    }
    {
        auto g = group ("comp", "FX Compressor");
        addBool   (*g, "cp_on", "Compressor On", false);
        addFloat  (*g, "cp_thr", "Comp Threshold", { -48.0f, 0.0f, 0.1f }, -18.0f, "dB");
        addFloat  (*g, "cp_ratio", "Comp Ratio", { 1.0f, 20.0f, 0.1f, 0.4f }, 4.0f, ": 1");
        addFloat  (*g, "cp_att", "Comp Attack", { 0.1f, 200.0f, 0.1f, 0.35f }, 10.0f, "ms");
        addFloat  (*g, "cp_rel", "Comp Release", { 5.0f, 1000.0f, 1.0f, 0.4f }, 120.0f, "ms");
        addFloat  (*g, "cp_gain", "Comp Makeup", { 0.0f, 24.0f, 0.1f }, 0.0f, "dB");
        layout.add (std::move (g));
    }
    {
        auto g = group ("chorus", "FX Chorus");
        addBool   (*g, "ch_on", "Chorus On", false);
        addFloat  (*g, "ch_rate", "Chorus Rate", { 0.02f, 8.0f, 0.01f, 0.4f }, 0.6f, "Hz");
        addFloat  (*g, "ch_depth", "Chorus Depth", unit, 0.4f);
        addFloat  (*g, "ch_mix", "Chorus Mix", unit, 0.5f);
        layout.add (std::move (g));
    }
    {
        auto g = group ("delay", "FX Delay");
        StringArray divisions (divisionNames);
        divisions.removeRange (0, firstDelayDivision);
        addBool   (*g, "dl_on", "Delay On", false);
        addBool   (*g, "dl_sync", "Delay Tempo Sync", true);
        addChoice (*g, "dl_div", "Delay Division", divisions, 2);
        addFloat  (*g, "dl_time", "Delay Time (no sync)", { 1.0f, 2000.0f, 0.1f, 0.4f }, 375.0f, "ms");
        addFloat  (*g, "dl_fb", "Delay Feedback", { 0.0f, 0.95f, 0.001f }, 0.35f);
        addFloat  (*g, "dl_tone", "Delay Tone", unit, 0.7f);
        addBool   (*g, "dl_pp", "Delay Ping-Pong", true);
        addFloat  (*g, "dl_mix", "Delay Mix", unit, 0.25f);
        layout.add (std::move (g));
    }
    {
        auto g = group ("reverb", "FX Reverb");
        addBool   (*g, "rv_on", "Reverb On", false);
        addFloat  (*g, "rv_size", "Reverb Size", unit, 0.6f);
        addFloat  (*g, "rv_decay", "Reverb Decay", { 0.2f, 20.0f, 0.01f, 0.35f }, 2.5f, "s");
        addFloat  (*g, "rv_damp", "Reverb Damping", unit, 0.4f);
        addFloat  (*g, "rv_pre", "Reverb Pre-Delay", { 0.0f, 200.0f, 0.1f, 0.5f }, 10.0f, "ms");
        addFloat  (*g, "rv_mix", "Reverb Mix", unit, 0.25f);
        layout.add (std::move (g));
    }
    {
        auto g = group ("global", "Global");
        addFloat  (*g, "gain", "Volume", { -48.0f, 6.0f, 0.1f }, -9.0f, "dB");
        addChoice (*g, "mode", "Voice Mode", { "Poly", "Mono", "Legato" }, 0);
        addFloat  (*g, "glide", "Glide", { 0.0f, 2.0f, 0.001f, 0.4f }, 0.0f, "s");
        addInt    (*g, "bend", "Pitch Bend Range", 0, 24, 2);
        layout.add (std::move (g));
    }

    return layout;
}

WavetableSynthProcessor::WavetableSynthProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    connectParameters();
}

void WavetableSynthProcessor::connectParameters()
{
    auto get = [this] (const juce::String& id)
    {
        auto* v = apvts.getRawParameterValue (id);
        jassert (v != nullptr);
        return v;
    };

    osc[0] = { get ("table"), get ("position"), get ("tune"), get ("a_fine"), get ("a_level"),
               get ("a_pan"), get ("a_unison"), get ("a_detune"), get ("a_width") };
    osc[1] = { get ("b_table"), get ("b_position"), get ("b_tune"), get ("b_fine"), get ("b_level"),
               get ("b_pan"), get ("b_unison"), get ("b_detune"), get ("b_width") };
    env[0] = { get ("attack"), get ("decay"), get ("sustain"), get ("release") };
    env[1] = { get ("e2_attack"), get ("e2_decay"), get ("e2_sustain"), get ("e2_release") };

    for (size_t i = 0; i < lfo.size(); ++i)
    {
        const auto id = "l" + juce::String (i + 1) + "_";
        lfo[i] = { get (id + "shape"), get (id + "rate"), get (id + "sync"), get (id + "div"), get (id + "trig") };
    }
    for (size_t i = 0; i < mod.size(); ++i)
    {
        const auto id = "m" + juce::String (i + 1) + "_";
        mod[i] = { get (id + "src"), get (id + "dst"), get (id + "amt") };
    }

    subShape = get ("sub_shape");   subOctave = get ("sub_octave");  subLevel = get ("sub_level");
    noiseLevel = get ("noise_level"); noiseColor = get ("noise_color");
    filterOn = get ("f_on");        filterType = get ("f_type");     cutoff = get ("f_cutoff");
    resonance = get ("f_reso");     drive = get ("f_drive");         keytrack = get ("f_key");
    filterEnv = get ("f_env");
    for (size_t i = 0; i < macros.size(); ++i) macros[i] = get ("mc" + juce::String (i + 1));
    pat = { get ("pt_on"), get ("pt_mode"), get ("pt_slot"), get ("pt_rate"), get ("pt_dir"), get ("pt_oct"),
            get ("pt_swing"), get ("pt_gate"), get ("pt_hold"), get ("pt_trig") };
    voiceMode = get ("mode");       glide = get ("glide");           bendRange = get ("bend");
    gain = get ("gain");

    dist   = { get ("ds_on"), get ("ds_mode"), get ("ds_drive"), get ("ds_tone"), get ("ds_mix") };
    eq     = { get ("eq_on"), get ("eq_low"), get ("eq_midf"), get ("eq_mid"), get ("eq_high") };
    comp   = { get ("cp_on"), get ("cp_thr"), get ("cp_ratio"), get ("cp_att"), get ("cp_rel"), get ("cp_gain") };
    chorus = { get ("ch_on"), get ("ch_rate"), get ("ch_depth"), get ("ch_mix") };
    delay  = { get ("dl_on"), get ("dl_sync"), get ("dl_div"), get ("dl_time"), get ("dl_fb"), get ("dl_tone"),
               get ("dl_pp"), get ("dl_mix") };
    reverb = { get ("rv_on"), get ("rv_size"), get ("rv_decay"), get ("rv_damp"), get ("rv_pre"), get ("rv_mix") };
}

synth::Params WavetableSynthProcessor::readParameters() const
{
    synth::Params p;
    for (size_t i = 0; i < 2; ++i)
    {
        const auto& s = osc[i];
        auto& d = p.osc[i];
        // Si falta la tabla propia (por ejemplo, un preset a medio cargar), suena la primera de fábrica.
        const int table = asInt (s.table);
        d.table    = table < WavetableBank::numTables ? table : 0;
        d.user     = table == userTableIndex && liveTables[i] != nullptr ? &liveTables[i]->wave : nullptr;
        d.position = asFloat (s.position);
        d.tune     = asFloat (s.tune);
        d.fine     = asFloat (s.fine);
        d.level    = asFloat (s.level);
        d.pan      = asFloat (s.pan);
        d.unison   = asInt (s.unison);
        d.detune   = asFloat (s.detune);
        d.width    = asFloat (s.width);
        p.env[i] = { asFloat (env[i].attack), asFloat (env[i].decay), asFloat (env[i].sustain), asFloat (env[i].release) };
    }

    p.subShape   = asInt (subShape);
    p.subOctave  = asInt (subOctave);
    p.subLevel   = asFloat (subLevel);
    p.noiseLevel = asFloat (noiseLevel);
    p.noiseColor = asFloat (noiseColor);

    p.filterOn   = asInt (filterOn) != 0;
    p.filterType = (synth::FilterType) asInt (filterType);
    p.cutoffHz   = asFloat (cutoff);
    p.resonance  = asFloat (resonance);
    p.drive      = asFloat (drive);
    p.keytrack   = asFloat (keytrack);
    p.filterEnv  = asFloat (filterEnv);

    for (size_t i = 0; i < lfo.size(); ++i)
    {
        p.lfo[i].shape     = (synth::LfoShape) asInt (lfo[i].shape);
        p.lfo[i].rateHz    = asFloat (lfo[i].rate);
        p.lfo[i].retrigger = asInt (lfo[i].trigger) != 0;
        p.lfo[i].beats     = asInt (lfo[i].sync) != 0 ? divisionBeats[asInt (lfo[i].division)] : 0.0f;
    }
    for (size_t i = 0; i < mod.size(); ++i)
        p.mod[i] = { (synth::ModSource) asInt (mod[i].source), (synth::ModDest) asInt (mod[i].dest), asFloat (mod[i].amount) };

    for (size_t i = 0; i < macros.size(); ++i) p.macro[i] = asFloat (macros[i]);

    p.mode      = (synth::VoiceMode) asInt (voiceMode);
    p.glide     = asFloat (glide);
    p.bendRange = asFloat (bendRange);
    p.gain      = 1.0f;   // el volumen se aplica al final, después de los efectos
    p.bpm       = bpm;
    return p;
}

pattern::Params WavetableSynthProcessor::readPattern() const
{
    pattern::Params p;
    p.on        = asInt (pat.on) != 0;
    p.mode      = (pattern::Mode) asInt (pat.mode);
    p.direction = (pattern::Direction) asInt (pat.direction);
    p.octaves   = asInt (pat.octaves);
    p.stepBeats = rateBeats[asInt (pat.rate)];
    p.swing     = asFloat (pat.swing);
    p.gate      = asFloat (pat.gate);
    p.hold      = asInt (pat.hold) != 0;
    p.restart   = asInt (pat.restart) != 0;
    return p;
}

fx::Params WavetableSynthProcessor::readEffects() const
{
    auto on = [] (Value v) { return asInt (v) != 0; };
    fx::Params p;
    p.dist   = { on (dist.on), (fx::DistMode) asInt (dist.mode), asFloat (dist.drive), asFloat (dist.tone), asFloat (dist.mix) };
    p.eq     = { on (eq.on), asFloat (eq.low), asFloat (eq.midHz), asFloat (eq.mid), asFloat (eq.high) };
    p.comp   = { on (comp.on), asFloat (comp.threshold), asFloat (comp.ratio), asFloat (comp.attack),
                 asFloat (comp.release), asFloat (comp.makeup) };
    p.chorus = { on (chorus.on), asFloat (chorus.rate), asFloat (chorus.depth), asFloat (chorus.mix) };
    const float seconds = on (delay.sync) ? divisionBeats[asInt (delay.division) + firstDelayDivision] * 60.0f / (float) bpm
                                          : asFloat (delay.time) * 0.001f;
    p.delay  = { on (delay.on), seconds, asFloat (delay.feedback), asFloat (delay.tone), asFloat (delay.mix), on (delay.pingPong) };
    p.reverb = { on (reverb.on), asFloat (reverb.size), asFloat (reverb.decay), asFloat (reverb.damping),
                 asFloat (reverb.preDelay), asFloat (reverb.mix) };
    p.gain   = juce::Decibels::decibelsToGain (asFloat (gain));
    return p;
}

void WavetableSynthProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    scratch.setSize (2, juce::jmax (1, samplesPerBlock));
    takeEdits();
    player.prepare (sr);
    keyboard.reset();
    engine.setParams (readParameters());
    engine.prepare (sr);
    effects.prepare (sr);
    setLatencySamples (fx::Chain::latency);
    engine.setParams (readParameters());
}

bool WavetableSynthProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

double WavetableSynthProcessor::getTailLengthSeconds() const
{
    const auto p = readEffects();
    double tail = asFloat (env[0].release);
    if (p.delay.on)  tail += p.delay.seconds * (1.0 + (p.delay.feedback > 0.01f ? std::log (0.001) / std::log (p.delay.feedback) : 0.0));
    if (p.reverb.on) tail += p.reverb.decay + p.reverb.preDelayMs * 0.001;
    return tail;
}

void WavetableSynthProcessor::handleMidi (const juce::MidiMessage& msg)
{
    const bool patternOn = asInt (pat.on) != 0;
    if (msg.isNoteOn())
    {
        if (patternOn) player.noteOn (msg.getNoteNumber(), msg.getFloatVelocity(), engine);
        else           engine.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
    }
    else if (msg.isNoteOff())
    {
        if (patternOn) player.noteOff (msg.getNoteNumber(), engine);
        else           engine.noteOff (msg.getNoteNumber());
    }
    else if (msg.isPitchWheel())
    {
        pitchWheel = juce::jlimit (-1.0f, 1.0f, (float) (msg.getPitchWheelValue() - 8192) / 8191.0f);
        engine.setPitchBend (pitchWheel);
    }
    else if (msg.isChannelPressure())   engine.setAftertouch ((float) msg.getChannelPressureValue() / 127.0f);
    else if (msg.isAllSoundOff())       reset();
    else if (msg.isAllNotesOff())       releaseKeys();
    else if (msg.isController())
    {
        if (msg.getControllerNumber() == 1)
        {
            modWheel = (float) msg.getControllerValue() / 127.0f;
            engine.setModWheel (modWheel);
        }
        else if (msg.getControllerNumber() == 64)
        {
            const bool down = msg.getControllerValue() >= 64;
            player.setPedal (down, engine);
            if (! patternOn) engine.setSustainPedal (down);
        }
    }
}

void WavetableSynthProcessor::releaseKeys()
{
    player.releaseAll (engine);
    engine.releaseAll();
}

void WavetableSynthProcessor::takeEdits()
{
    const juce::SpinLock::ScopedTryLockType lock (editLock);
    if (! lock.isLocked()) return;
    if (patternsChanged) { livePatterns = patterns; patternsChanged = false; }
    for (size_t i = 0; i < 2; ++i)
        if (tableChanged[i])
        {
            // La tabla vieja se queda en pendingTables, y la libera la ventana la próxima vez.
            std::swap (liveTables[i], pendingTables[i]);
            tableChanged[i] = false;
        }
}

void WavetableSynthProcessor::moveWheel (bool pitch, float value)
{
    (pitch ? pitchWheel : modWheel) = value;
    (pitch ? pitchMoved : modMoved) = true;
}

void WavetableSynthProcessor::publishMonitor()
{
    const auto m = engine.monitor();
    constexpr auto order = std::memory_order_relaxed;
    shown.active.store (m.active, order);
    for (size_t i = 0; i < m.mod.size(); ++i) shown.mod[i].store (m.mod[i], order);
    for (size_t i = 0; i < m.lfoPhase.size(); ++i)
    {
        shown.lfoPhase[i].store (m.lfoPhase[i], order);
        shown.lfoValue[i].store (m.lfoValue[i], order);
    }
    shown.cutoffHz.store (m.cutoffHz, order);
    shown.resonance.store (m.resonance, order);
}

synth::Monitor WavetableSynthProcessor::getMonitor() const
{
    synth::Monitor m;
    constexpr auto order = std::memory_order_relaxed;
    m.active = shown.active.load (order);
    for (size_t i = 0; i < m.mod.size(); ++i) m.mod[i] = shown.mod[i].load (order);
    for (size_t i = 0; i < m.lfoPhase.size(); ++i)
    {
        m.lfoPhase[i] = shown.lfoPhase[i].load (order);
        m.lfoValue[i] = shown.lfoValue[i].load (order);
    }
    m.cutoffHz = shown.cutoffHz.load (order);
    m.resonance = shown.resonance.load (order);
    return m;
}

float WavetableSynthProcessor::divisionLength (int division) { return divisionBeats[juce::jlimit (0, (int) std::size (divisionBeats) - 1, division)]; }

void WavetableSynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples == 0 || numChannels == 0)
        return;

    juce::Optional<double> songPosition;
    if (auto* head = getPlayHead())
        if (const auto info = head->getPosition())
        {
            if (const auto tempo = info->getBpm(); tempo && *tempo > 0.0) bpm = *tempo;
            if (info->getIsPlaying()) songPosition = info->getPpqPosition();
        }

    takeEdits();
    engine.setParams (readParameters());
    if (songPosition) engine.setSongPosition (*songPosition);
    player.setParams (readPattern(), livePatterns[(size_t) (asInt (pat.slot) - 1)], bpm, engine);
    player.setSongPosition (songPosition.hasValue(), songPosition.orFallback (0.0), engine);

    keyboard.processNextMidiBuffer (midi, 0, numSamples, true);
    if (pitchMoved.exchange (false)) engine.setPitchBend (pitchWheel);
    if (modMoved.exchange (false))   engine.setModWheel (modWheel);

    // Siempre se genera en estéreo; si la salida es mono, se mezclan los dos canales.
    const bool mono = numChannels == 1;
    if (mono)
    {
        scratch.setSize (2, numSamples, false, false, true);
        scratch.clear();
    }
    auto& out = mono ? scratch : buffer;

    int done = 0;
    auto renderUntil = [&] (int end)
    {
        while (done < end)
        {
            const int n = player.advance (end - done, engine);
            engine.render (out.getWritePointer (0, done), out.getWritePointer (1, done), n);
            done += n;
        }
    };

    for (const auto meta : midi)
    {
        renderUntil (juce::jlimit (0, numSamples, meta.samplePosition));
        handleMidi (meta.getMessage());
    }
    renderUntil (numSamples);
    playingStep.store (player.playingStep(), std::memory_order_relaxed);
    publishMonitor();
    effects.process (out.getWritePointer (0), out.getWritePointer (1), numSamples, readEffects());

    if (mono)
        for (int ch = 0; ch < 2; ++ch)
            buffer.addFrom (0, 0, scratch, ch, 0, numSamples, 0.5f);
}

juce::AudioProcessorEditor* WavetableSynthProcessor::createEditor()
{
    return new WavetableSynthEditor (*this);
}

//==============================================================================
void WavetableSynthProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = createState().createXml())
    {
        if (windowWidth > 0) xml->setAttribute ("windowWidth", windowWidth);
        copyXmlToBinary (*xml, destData);
    }
}

void WavetableSynthProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (restoreState (*xml))
            windowWidth = xml->getIntAttribute ("windowWidth", windowWidth);
}

// Los mandos, más los patrones y las tablas propias que se usan.
juce::ValueTree WavetableSynthProcessor::createState()
{
    auto state = apvts.copyState();
    state.appendChild (patternsToTree (getPatterns()), nullptr);
    for (int i = 0; i < 2; ++i)
        if (const auto table = getUserTable (i); table != nullptr && asInt (osc[(size_t) i].table) == userTableIndex)
        {
            auto tree = tableToTree (*table);
            tree.setProperty ("osc", i, nullptr);
            state.appendChild (tree, nullptr);
        }
    return state;
}

bool WavetableSynthProcessor::restoreState (const juce::XmlElement& xml)
{
    if (! xml.hasTagName (apvts.state.getType()))
        return false;

    // Lo guardado con una versión anterior no trae los mandos nuevos: esos van a su valor inicial.
    setAllToDefault();
    auto state = juce::ValueTree::fromXml (xml);
    state.removeProperty ("windowWidth", nullptr);
    std::array<UserTable::Ptr, 2> tables;
    auto bank8 = pattern::defaultBank();
    for (int i = state.getNumChildren(); --i >= 0;)
    {
        const auto child = state.getChild (i);
        if (child.hasType (patternsType)) bank8 = patternsFromTree (child);
        else if (child.hasType (tableType)) tables[(size_t) juce::jlimit (0, 1, (int) child["osc"])] = tableFromTree (child);
        else continue;
        state.removeChild (i, nullptr);
    }
    for (int i = 0; i < 2; ++i) setUserTable (i, tables[(size_t) i]);
    setPatterns (bank8);
    apvts.replaceState (state);
    return true;
}

void WavetableSynthProcessor::setAllToDefault()
{
    for (auto* p : getParameters())
        p->setValueNotifyingHost (p->getDefaultValue());
}

//==============================================================================
pattern::Bank WavetableSynthProcessor::getPatterns() const
{
    const juce::SpinLock::ScopedLockType lock (editLock);
    return patterns;
}

void WavetableSynthProcessor::setPattern (int slot, const pattern::Pattern& p)
{
    {
        const juce::SpinLock::ScopedLockType lock (editLock);
        auto& old = patterns[(size_t) slot];
        if (old == p) return;
        old = p;
        patternsChanged = true;
    }
    markEdited();
}

void WavetableSynthProcessor::setPatterns (const pattern::Bank& all)
{
    const juce::SpinLock::ScopedLockType lock (editLock);
    patterns = all;
    patternsChanged = true;
}

UserTable::Ptr WavetableSynthProcessor::getUserTable (int oscillator) const
{
    const juce::SpinLock::ScopedLockType lock (editLock);
    return userTables[(size_t) oscillator];
}

void WavetableSynthProcessor::setUserTable (int oscillator, UserTable::Ptr table)
{
    const auto i = (size_t) oscillator;
    UserTable::Ptr old = table, oldPending = table;     // se liberan aquí, fuera del cerrojo
    {
        const juce::SpinLock::ScopedLockType lock (editLock);
        std::swap (old, userTables[i]);
        std::swap (oldPending, pendingTables[i]);
        tableChanged[i] = true;
    }
    if (table != nullptr) markEdited();
}

// Avisa a FL Studio de que el proyecto tiene cambios sin guardar.
void WavetableSynthProcessor::markEdited()
{
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

juce::StringArray WavetableSynthProcessor::modSourceNames() { return sourceNames; }
juce::StringArray WavetableSynthProcessor::modDestNames()   { return destNames; }

//==============================================================================
juce::String WavetableSynthProcessor::getPresetName() const { return apvts.state.getProperty (Preset::nameProperty, "Init"); }
juce::String WavetableSynthProcessor::getPresetCategory() const { return apvts.state.getProperty (Preset::categoryProperty, {}); }

bool WavetableSynthProcessor::isCurrentPreset (const Preset& p) const
{
    // Los proyectos de la 0.3.0 solo guardaban el nombre.
    if (! apvts.state.hasProperty (Preset::categoryProperty))
        return p.name == getPresetName();
    return p.name == getPresetName() && p.category == getPresetCategory()
           && p.isFactory() == (bool) apvts.state.getProperty (Preset::factoryProperty);
}

void WavetableSynthProcessor::setCurrentPreset (const Preset& p)
{
    apvts.state.setProperty (Preset::nameProperty, p.name, nullptr);
    apvts.state.setProperty (Preset::categoryProperty, p.category, nullptr);
    apvts.state.setProperty (Preset::factoryProperty, p.isFactory(), nullptr);
}

void WavetableSynthProcessor::loadFactoryValues (int index)
{
    setAllToDefault();
    setPatterns (pattern::defaultBank());
    for (int i = 0; i < 2; ++i) setUserTable (i, nullptr);
    for (const auto& [id, value] : factoryPresets()[(size_t) index].values)
    {
        auto* p = apvts.getParameter (id);
        jassert (p != nullptr);
        if (p != nullptr) p->setValueNotifyingHost (p->convertTo0to1 (value));
    }
}

bool WavetableSynthProcessor::loadPreset (const Preset& preset)
{
    if (preset.isFactory())
    {
        loadFactoryValues (preset.factoryIndex);
    }
    else
    {
        const auto xml = juce::parseXML (preset.file);
        if (xml == nullptr || ! restoreState (*xml))
            return false;
    }
    setCurrentPreset (preset);
    return true;
}

bool WavetableSynthProcessor::savePreset (const juce::File& file, const PresetLibrary& library)
{
    const auto preset = library.describe (file);
    auto state = createState();
    state.setProperty (Preset::nameProperty, preset.name, nullptr);
    state.setProperty (Preset::categoryProperty, preset.category, nullptr);
    state.setProperty (Preset::factoryProperty, false, nullptr);

    const auto xml = state.createXml();
    if (xml == nullptr || ! file.getParentDirectory().createDirectory().wasOk() || ! xml->writeTo (file))
        return false;
    setCurrentPreset (preset);
    return true;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WavetableSynthProcessor();
}
