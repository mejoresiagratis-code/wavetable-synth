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
                                          "Note", "Aftertouch", "Random" };
    const juce::StringArray destNames { "None", "A Position", "B Position", "Pitch (all)", "A Pitch", "B Pitch",
                                        "A Level", "B Level", "A Pan", "B Pan", "A Detune", "B Detune", "Sub Level",
                                        "Noise Level", "Filter Cutoff", "Filter Resonance", "LFO 1 Rate", "LFO 2 Rate" };

    int asInt (const std::atomic<float>* v) { return juce::roundToInt (v->load (std::memory_order_relaxed)); }
    float asFloat (const std::atomic<float>* v) { return v->load (std::memory_order_relaxed); }
}

juce::AudioProcessorValueTreeState::ParameterLayout WavetableSynthProcessor::createLayout()
{
    using namespace juce;
    jassert (sourceNames.size() == (int) synth::ModSource::count);
    jassert (destNames.size() == (int) synth::ModDest::count);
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
        d.table    = asInt (s.table);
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

    p.mode      = (synth::VoiceMode) asInt (voiceMode);
    p.glide     = asFloat (glide);
    p.bendRange = asFloat (bendRange);
    p.gain      = 1.0f;   // el volumen se aplica al final, después de los efectos
    p.bpm       = bpm;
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
    if (msg.isNoteOn())                 engine.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
    else if (msg.isNoteOff())           engine.noteOff (msg.getNoteNumber());
    else if (msg.isPitchWheel())        engine.setPitchBend ((float) (msg.getPitchWheelValue() - 8192) / 8192.0f);
    else if (msg.isChannelPressure())   engine.setAftertouch ((float) msg.getChannelPressureValue() / 127.0f);
    else if (msg.isAllSoundOff())       reset();
    else if (msg.isAllNotesOff())       engine.releaseAll();
    else if (msg.isController())
    {
        if (msg.getControllerNumber() == 1)       engine.setModWheel ((float) msg.getControllerValue() / 127.0f);
        else if (msg.getControllerNumber() == 64) engine.setSustainPedal (msg.getControllerValue() >= 64);
    }
}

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

    engine.setParams (readParameters());
    if (songPosition) engine.setSongPosition (*songPosition);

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
        if (end > done)
            engine.render (out.getWritePointer (0, done), out.getWritePointer (1, done), end - done);
        done = juce::jmax (done, end);
    };

    for (const auto meta : midi)
    {
        renderUntil (juce::jlimit (0, numSamples, meta.samplePosition));
        handleMidi (meta.getMessage());
    }
    renderUntil (numSamples);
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
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void WavetableSynthProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        restoreState (*xml);
}

bool WavetableSynthProcessor::restoreState (const juce::XmlElement& xml)
{
    if (! xml.hasTagName (apvts.state.getType()))
        return false;

    // Lo guardado con una versión anterior no trae los mandos nuevos: esos van a su valor inicial.
    setAllToDefault();
    apvts.replaceState (juce::ValueTree::fromXml (xml));
    return true;
}

void WavetableSynthProcessor::setAllToDefault()
{
    for (auto* p : getParameters())
        p->setValueNotifyingHost (p->getDefaultValue());
}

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
    auto state = apvts.copyState();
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
