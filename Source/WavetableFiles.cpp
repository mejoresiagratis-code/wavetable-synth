#include "WavetableFiles.h"

const juce::Identifier patternsType { "PATTERNS" }, tableType { "WAVETABLE" };

juce::ValueTree patternsToTree (const pattern::Bank& bank)
{
    juce::ValueTree tree (patternsType);
    for (const auto& p : bank)
    {
        juce::StringArray steps;
        for (const auto& s : p.step)
            steps.add (juce::String ((int) s.on) + "," + juce::String (s.pitch) + "," + juce::String (s.velocity, 3)
                       + "," + juce::String (s.length, 3) + "," + juce::String ((int) s.tie));
        juce::ValueTree child ("PATTERN");
        child.setProperty ("steps", p.steps, nullptr);
        child.setProperty ("data", steps.joinIntoString (";"), nullptr);
        tree.appendChild (child, nullptr);
    }
    return tree;
}

pattern::Bank patternsFromTree (const juce::ValueTree& tree)
{
    auto bank = pattern::defaultBank();
    for (int i = 0; i < juce::jmin (tree.getNumChildren(), pattern::numSlots); ++i)
    {
        const auto child = tree.getChild (i);
        auto& p = bank[(size_t) i];
        p = {};
        p.steps = juce::jlimit (1, pattern::maxSteps, (int) child.getProperty ("steps", 16));
        const auto steps = juce::StringArray::fromTokens (child["data"].toString(), ";", {});
        for (int s = 0; s < juce::jmin (steps.size(), pattern::maxSteps); ++s)
        {
            const auto v = juce::StringArray::fromTokens (steps[s], ",", {});
            if (v.size() != 5) continue;
            p.step[(size_t) s] = { v[0].getIntValue() != 0, juce::jlimit (-24, 24, v[1].getIntValue()),
                                   juce::jlimit (0.0f, 1.0f, v[2].getFloatValue()),
                                   juce::jlimit (0.05f, 1.0f, v[3].getFloatValue()), v[4].getIntValue() != 0 };
        }
    }
    return bank;
}

juce::ValueTree tableToTree (const UserTable& table)
{
    // 16 bits y comprimido: ocupa unas diez veces menos que en coma flotante.
    juce::MemoryOutputStream packed;
    {
        juce::GZIPCompressorOutputStream zip (packed, 6);
        for (int f = 0; f < UserWavetable::frames; ++f)
        {
            int last = 0;
            for (const float x : table.wave.shape (f))
            {
                const int now = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, x) * 32767.0f);
                zip.writeShort ((short) (now - last));    // diferencias: se comprimen mejor
                last = now;
            }
        }
    }
    juce::ValueTree tree (tableType);
    tree.setProperty ("name", table.name, nullptr);
    tree.setProperty ("data", packed.getMemoryBlock().toBase64Encoding(), nullptr);
    return tree;
}

UserTable::Ptr tableFromTree (const juce::ValueTree& tree)
{
    juce::MemoryBlock packed;
    if (! packed.fromBase64Encoding (tree["data"].toString())) return nullptr;
    juce::MemoryInputStream source (packed, false);
    juce::GZIPDecompressorInputStream zip (source);

    auto table = std::make_shared<UserTable>();
    table->name = tree["name"].toString();
    for (int f = 0; f < UserWavetable::frames; ++f)
    {
        std::array<juce::int16, (size_t) UserWavetable::size> raw;
        if (zip.read (raw.data(), (int) sizeof (raw)) != (int) sizeof (raw)) return nullptr;
        UserWavetable::Shape shape;
        juce::int16 value = 0;
        for (size_t i = 0; i < raw.size(); ++i)
        {
            value = (juce::int16) (value + (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) raw[i]));
            shape[i] = (float) value / 32767.0f;
        }
        table->wave.setShape (f, shape);
    }
    return table;
}

//==============================================================================
juce::File WavetableFiles::folder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Wavetable Synth").getChildFile ("Wavetables");
}

juce::Array<juce::File> WavetableFiles::list()
{
    auto files = folder().findChildFiles (juce::File::findFiles, true, "*.wav");
    files.sort();
    return files;
}

UserTable::Ptr WavetableFiles::load (const juce::File& file)
{
    constexpr int size = UserWavetable::size, frames = UserWavetable::frames;
    auto stream = file.createInputStream();
    if (stream == nullptr) return nullptr;
    const std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (stream.release(), true));
    if (reader == nullptr || reader->lengthInSamples < 16) return nullptr;

    const int length = (int) juce::jmin (reader->lengthInSamples, (juce::int64) size * 256);
    juce::AudioBuffer<float> audio ((int) reader->numChannels, length);
    if (! reader->read (&audio, 0, length, 0, true, true)) return nullptr;
    for (int ch = 1; ch < audio.getNumChannels(); ++ch) audio.addFrom (0, 0, audio, ch, 0, length);
    const float* in = audio.getReadPointer (0);

    // Un archivo corto es un solo ciclo; si no, cada 2048 muestras son una forma de onda.
    const int cycle = juce::jmin (length, size), count = length / cycle;
    auto table = std::make_shared<UserTable>();
    table->name = file.getFileNameWithoutExtension();

    std::vector<UserWavetable::Shape> shapes ((size_t) frames);
    float peak = 0.0f;
    for (int f = 0; f < frames; ++f)
    {
        // Con más o menos de 32 formas, se reparten a lo largo de la tabla.
        const float at = (float) f * (float) (count - 1) / (float) (frames - 1);
        const int a = (int) at, b = juce::jmin (a + 1, count - 1);
        for (int i = 0; i < size; ++i)
        {
            const float x = (float) i * (float) cycle / (float) size;
            const int k = (int) x, k1 = (k + 1) % cycle;
            auto read = [&] (int which) { const float* c = in + which * cycle; return c[k] + (c[k1] - c[k]) * (x - (float) k); };
            const float v = read (a) + (read (b) - read (a)) * (at - (float) a);
            shapes[(size_t) f][(size_t) i] = std::isfinite (v) ? v : 0.0f;
            peak = juce::jmax (peak, std::abs (shapes[(size_t) f][(size_t) i]));
        }
    }
    for (int f = 0; f < frames; ++f)
    {
        if (peak > 1.0e-5f)
            for (auto& x : shapes[(size_t) f]) x *= 0.9f / peak;
        table->wave.setShape (f, shapes[(size_t) f]);
    }
    return table;
}

bool WavetableFiles::save (const UserTable& table, const juce::File& file)
{
    if (! file.getParentDirectory().createDirectory().wasOk()) return false;
    juce::AudioBuffer<float> audio (1, UserWavetable::size * UserWavetable::frames);
    for (int f = 0; f < UserWavetable::frames; ++f)
        audio.copyFrom (0, f * UserWavetable::size, table.wave.shape (f).data(), UserWavetable::size);

    juce::TemporaryFile temp (file);     // si algo falla, no estropea un archivo que ya existía
    {
        auto stream = temp.getFile().createOutputStream();
        if (stream == nullptr) return false;
        std::unique_ptr<juce::AudioFormatWriter> writer (juce::WavAudioFormat().createWriterFor (stream.get(), 48000.0, 1, 24, {}, 0));
        if (writer == nullptr) return false;
        stream.release();
        if (! writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples())) return false;
    }
    return temp.overwriteTargetFileWithTemporary();
}

UserTable::Ptr WavetableFiles::fromFactory (const WavetableBank& bank, int index)
{
    auto table = std::make_shared<UserTable>();
    table->name = WavetableBank::tableName (index);
    for (int f = 0; f < UserWavetable::frames; ++f)
    {
        UserWavetable::Shape shape;
        std::copy_n (bank.frame (index, 0, f), shape.size(), shape.begin());
        table->wave.setShape (f, shape);
    }
    return table;
}
