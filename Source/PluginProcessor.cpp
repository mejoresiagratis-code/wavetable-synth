#include "PluginProcessor.h"

juce::AudioProcessorValueTreeState::ParameterLayout WavetableSynthProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    StringArray names;
    for (int i = 0; i < WavetableBank::numTables; ++i)
        names.add (WavetableBank::tableName (i));

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "table", 1 }, "Wavetable", names, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "position", 1 }, "Position",
                                                         NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tune", 1 }, "Tune (semitones)",
                                                         NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Volume (dB)",
                                                         NormalisableRange<float> (-48.0f, 6.0f, 0.1f), -9.0f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack",
                                                         NormalisableRange<float> (0.001f, 5.0f, 0.001f, 0.35f), 0.005f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 }, "Decay",
                                                         NormalisableRange<float> (0.001f, 5.0f, 0.001f, 0.35f), 0.3f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "sustain", 1 }, "Sustain",
                                                         NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.7f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release",
                                                         NormalisableRange<float> (0.001f, 8.0f, 0.001f, 0.35f), 0.25f));
    return { p.begin(), p.end() };
}

WavetableSynthProcessor::WavetableSynthProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

void WavetableSynthProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    for (auto& v : voices)
    {
        v.adsr.setSampleRate (sr);
        v.adsr.reset();
        v.active = false;
    }
    smoothPos.reset (sr, 0.02);
    smoothGain.reset (sr, 0.02);
    smoothPos.setCurrentAndTargetValue (*apvts.getRawParameterValue ("position"));
    smoothGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("gain")->load()));
}

bool WavetableSynthProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void WavetableSynthProcessor::noteOn (int note, float velocity)
{
    Voice* chosen = nullptr;
    for (auto& v : voices)
        if (! v.active) { chosen = &v; break; }
    if (chosen == nullptr) // robar la voz mas antigua
    {
        chosen = &voices[0];
        for (auto& v : voices)
            if (v.age < chosen->age) chosen = &v;
    }
    chosen->active = true;
    chosen->note = note;
    chosen->velocity = velocity;
    chosen->phase = 0.0;
    chosen->age = ++ageCounter;
    chosen->adsr.reset();
    chosen->adsr.noteOn();
}

void WavetableSynthProcessor::noteOff (int note)
{
    for (auto& v : voices)
        if (v.active && v.note == note && v.adsr.isActive())
            v.adsr.noteOff();
}

void WavetableSynthProcessor::allNotesOff()
{
    for (auto& v : voices)
        if (v.active) v.adsr.noteOff();
}

void WavetableSynthProcessor::updateVoiceFrequencies (int, float tuneSemis)
{
    for (auto& v : voices)
    {
        if (! v.active) continue;
        const double semis = (double) v.note - 69.0 + (double) pitchBendSemis + (double) tuneSemis;
        const double freq = 440.0 * std::pow (2.0, semis / 12.0);
        v.phaseInc = freq / sampleRate;
        v.level = WavetableBank::levelForFrequency (freq, sampleRate);
    }
}

void WavetableSynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    const int table = juce::jlimit (0, WavetableBank::numTables - 1,
                                    (int) apvts.getRawParameterValue ("table")->load());
    const float tune = apvts.getRawParameterValue ("tune")->load();
    smoothPos.setTargetValue (apvts.getRawParameterValue ("position")->load());
    smoothGain.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("gain")->load()));

    juce::ADSR::Parameters ap;
    ap.attack  = apvts.getRawParameterValue ("attack")->load();
    ap.decay   = apvts.getRawParameterValue ("decay")->load();
    ap.sustain = apvts.getRawParameterValue ("sustain")->load();
    ap.release = apvts.getRawParameterValue ("release")->load();
    for (auto& v : voices) v.adsr.setParameters (ap);

    auto render = [&] (int start, int end)
    {
        if (end <= start) return;
        updateVoiceFrequencies (table, tune);
        for (int s = start; s < end; ++s)
        {
            const float pos = smoothPos.getNextValue();
            const float g = smoothGain.getNextValue();
            float sum = 0.0f;
            for (auto& v : voices)
            {
                if (! v.active) continue;
                if (! v.adsr.isActive()) { v.active = false; continue; }
                const float env = v.adsr.getNextSample();
                sum += bank.read (table, v.level, pos, (float) v.phase) * env * v.velocity;
                v.phase += v.phaseInc;
                if (v.phase >= 1.0) v.phase -= 1.0;
            }
            sum *= g;
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.getWritePointer (ch)[s] = sum;
        }
    };

    int pos = 0;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int t = juce::jlimit (0, numSamples, meta.samplePosition);
        render (pos, t);
        pos = std::max (pos, t);

        if (msg.isNoteOn())                         noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff())                   noteOff (msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) allNotesOff();
        else if (msg.isPitchWheel())
            pitchBendSemis = ((float) msg.getPitchWheelValue() - 8192.0f) / 8192.0f * 2.0f;
    }
    render (pos, numSamples);
}

juce::AudioProcessorEditor* WavetableSynthProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

void WavetableSynthProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void WavetableSynthProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WavetableSynthProcessor();
}
