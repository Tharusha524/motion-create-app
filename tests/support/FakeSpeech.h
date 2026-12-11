#pragma once

#include "core/speech/Recognizer.h"
#include "core/speech/Speech.h"

#include <cmath>

namespace cf::test {

/// A speech engine for tests: a tone whose length grows with the text,
/// with silence before and after (which SpeechRegistry trims).
class FakeSpeechEngine final : public speech::SpeechEngine {
public:
    static constexpr int kRate = 16000;
    static constexpr double kSecondsPerChar = 0.05;

    QString id() const override { return QStringLiteral("fake"); }
    QString name() const override { return QStringLiteral("Test voices"); }
    QList<speech::Voice> voices() const override
    {
        return {voice(QStringLiteral("a"), QStringLiteral("Alice"), QStringLiteral("en-US"), QStringLiteral("Female")),
                voice(QStringLiteral("b"), QStringLiteral("Bob"), QStringLiteral("en-GB"), QStringLiteral("Male")),
                voice(QStringLiteral("c"), QStringLiteral("Chandra"), QStringLiteral("si"), QStringLiteral("Male")),
                voice(QStringLiteral("d"), QStringLiteral("Dee"), QStringLiteral("en-US"), QStringLiteral("Female"))};
    }

    Result<speech::Speech> speak(const speech::Voice& v, const QString& text, const speech::SpeechOptions& options,
                                 const std::atomic_bool* cancel) override
    {
        ++calls;
        lastText = text;
        lastSpeed = options.speed;
        if (cancel && cancel->load())
            return Result<speech::Speech>::failure(QStringLiteral("Cancelled."));
        if (text.contains(QStringLiteral("FAIL")))
            return Result<speech::Speech>::failure(QStringLiteral("The test voice refuses."));
        speech::Speech s;
        s.sampleRate = kRate;
        const auto silence = size_t(kRate / 10);
        const auto voiced = size_t(text.size() * kSecondsPerChar / options.speed * kRate);
        const double freq = v.id.endsWith(QLatin1Char('a')) ? 220.0 : 330.0;
        s.samples.assign(silence, 0.0f);
        for (size_t i = 0; i < voiced; ++i)
            s.samples.push_back(float(0.5 * std::sin(2 * 3.14159265358979 * freq * double(i) / kRate)));
        s.samples.insert(s.samples.end(), silence, 0.0f);
        return s;
    }

    int calls = 0;
    QString lastText;
    double lastSpeed = 0;

private:
    speech::Voice voice(const QString& key, const QString& name, const QString& language, const QString& gender) const
    {
        speech::Voice v;
        v.id = QStringLiteral("fake:") + key;
        v.name = name;
        v.language = language;
        v.gender = gender;
        v.engine = id();
        v.engineName = this->name();
        v.licence = QStringLiteral("Test");
        return v;
    }
};

/// A registry with only the test voices.
inline std::unique_ptr<speech::SpeechRegistry> makeFakeSpeech(FakeSpeechEngine** engine = nullptr)
{
    auto r = std::make_unique<speech::SpeechRegistry>();
    auto e = std::make_unique<FakeSpeechEngine>();
    if (engine)
        *engine = e.get();
    r->addEngine(std::move(e));
    return r;
}

/// A recognizer for tests: "hears" `text` (or how long the sound is).
class FakeRecognizer final : public speech::SpeechRecognizer {
public:
    QString name() const override { return QStringLiteral("Test recognizer"); }
    QString unavailableReason() const override
    {
        return noModels ? QStringLiteral("No speech recognition models are installed.") : QString();
    }
    QList<speech::RecognitionModel> models() const override
    {
        if (noModels)
            return {};
        speech::RecognitionModel m;
        m.id = QStringLiteral("fake:small");
        m.name = QStringLiteral("Fake small");
        m.language = QStringLiteral("en");
        m.licence = QStringLiteral("Test");
        m.sizeBytes = 1000;
        m.memoryBytes = 2000;
        return {m};
    }
    Result<speech::Transcript> transcribe(const QString& modelId, const std::vector<float>& mono16k,
                                          const QString& language, const std::atomic_bool*) override
    {
        ++calls;
        lastModel = modelId;
        lastLanguage = language;
        lastSamples = mono16k.size();
        if (fail)
            return Result<speech::Transcript>::failure(QStringLiteral("The test recognizer refuses."));
        speech::Transcript t;
        t.language = QStringLiteral("en");
        const QString said = text.isNull() ? QStringLiteral("heard %1 ms").arg(qint64(mono16k.size() / 16)) : text;
        if (!said.isEmpty())
            t.segments << speech::TranscriptSegment{0, qint64(mono16k.size() / 16), said};
        return t;
    }

    QString text; ///< Null = say how long the sound is
    bool fail = false;
    bool noModels = false;
    int calls = 0;
    QString lastModel;
    QString lastLanguage;
    size_t lastSamples = 0;
};

} // namespace cf::test
