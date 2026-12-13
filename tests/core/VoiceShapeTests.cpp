// Mouth shapes from the voice itself (TD-041): vowels from their formants,
// hiss and hum, for any language or voice.

#include "core/animation/Animation.h"
#include "core/character/Character.h"
#include "core/scene/Scene.h"
#include "core/speech/LipSync.h"
#include "core/speech/Speech.h"
#include "core/speech/VitsVoices.h"

#include <QRandomGenerator>

#include <gtest/gtest.h>

#include <cmath>
#include <iostream>
#include <map>
#include <tuple>

using namespace cf;
using namespace cf::speech;

namespace {

constexpr double kPi = 3.141592653589793;

/// A two-pole resonance (a formant) as in a simple speech synthesiser.
struct Resonator {
    double a = 0, b = 0, c = 0, y1 = 0, y2 = 0;
    Resonator(double freq, double bandwidth)
    {
        const double t = 1.0 / audio::kSampleRate;
        c = -std::exp(-2 * kPi * bandwidth * t);
        b = 2 * std::exp(-kPi * bandwidth * t) * std::cos(2 * kPi * freq * t);
        a = 1 - b - c;
    }
    double operator()(double x)
    {
        const double y = a * x + b * y1 + c * y2;
        y2 = y1;
        y1 = y;
        return y;
    }
};

void addSilence(audio::AudioBuffer& out, int ms)
{
    out.samples.insert(out.samples.end(), size_t(audio::kSampleRate) * ms / 1000 * 2, 0.0f);
}

/// A vowel: a pitch pulse train through three formants.
void addVowel(audio::AudioBuffer& out, double f1, double f2, double f3, double pitch, int ms, double amplitude)
{
    Resonator r1(f1, 80), r2(f2, 100), r3(f3, 140);
    const int n = audio::kSampleRate * ms / 1000;
    std::vector<double> y(static_cast<size_t>(n), 0.0);
    double peak = 1e-9, phase = 0;
    for (int i = 0; i < n; ++i) {
        phase += pitch / audio::kSampleRate;
        double pulse = 0;
        if (phase >= 1) {
            phase -= 1;
            pulse = 1;
        }
        y[size_t(i)] = r3(r2(r1(pulse)));
        peak = std::max(peak, std::abs(y[size_t(i)]));
    }
    for (int i = 0; i < n; ++i) {
        const double fade = std::min({1.0, i / 480.0, (n - i) / 480.0});
        const float v = float(y[size_t(i)] / peak * amplitude * fade);
        out.samples.push_back(v);
        out.samples.push_back(v);
    }
}

/// Hiss like "s": high noise.
void addHiss(audio::AudioBuffer& out, int ms, double amplitude)
{
    QRandomGenerator rng(7);
    const int n = audio::kSampleRate * ms / 1000;
    double p1 = 0, p2 = 0;
    for (int i = 0; i < n; ++i) {
        const double w = rng.generateDouble() * 2 - 1;
        const double hp = w - 2 * p1 + p2; // second difference: high frequencies
        p2 = p1;
        p1 = w;
        const float v = float(hp / 4 * amplitude);
        out.samples.push_back(v);
        out.samples.push_back(v);
    }
}

/// The most common shape between two times.
char shapeAt(const std::vector<char>& shapes, int fromMs, int toMs)
{
    std::map<char, int> count;
    for (int i = fromMs / 10; i < toMs / 10 && i < int(shapes.size()); ++i)
        ++count[shapes[size_t(i)]];
    char best = 0;
    int most = -1;
    for (const auto& [c, n] : count) {
        if (n > most) {
            best = c;
            most = n;
        }
    }
    return best;
}

struct Vowel {
    double f1, f2, f3;
    char expected;
};

/// Vowels of a man's voice (scaled for others), each 300 ms with pauses.
const Vowel kVowels[] = {
    {730, 1090, 2440, 'a'}, // "ah"
    {270, 2290, 3010, 'e'}, // "ee"
    {300, 870, 2240, 'u'},  // "oo"
    {570, 840, 2410, 'o'},  // "aw"
    {530, 1840, 2480, 'e'}, // "eh"
    {660, 1720, 2410, 'a'}, // "a" in "cat"
};

} // namespace

TEST(VoiceShapes, VowelsFromFormants)
{
    EXPECT_EQ(vowelShape(730, 1090), 'a');
    EXPECT_EQ(vowelShape(640, 1190), 'a'); // "cup"
    EXPECT_EQ(vowelShape(270, 2290), 'e');
    EXPECT_EQ(vowelShape(390, 1990), 'e'); // "bit"
    EXPECT_EQ(vowelShape(300, 870), 'u');
    EXPECT_EQ(vowelShape(440, 1020), 'u'); // "book": small and round
    EXPECT_EQ(vowelShape(545, 1050), 'o'); // "oh"
    EXPECT_EQ(vowelShape(570, 840), 'o');
    EXPECT_EQ(vowelShape(490, 1240), 'a'); // "about", Sinhala short a
    EXPECT_EQ(vowelShape(0, 0), 'a');
}

TEST(VoiceShapes, ReadFromTheSound)
{
    for (const auto& [scale, pitch] : {std::pair{1.0, 120.0}, std::pair{1.2, 220.0}}) {
        audio::AudioBuffer sound;
        addSilence(sound, 200);
        for (const Vowel& v : kVowels) {
            addVowel(sound, v.f1 * scale, v.f2 * scale, v.f3 * scale, pitch, 300, 0.5);
            addSilence(sound, 150);
        }
        addHiss(sound, 250, 0.4);
        addSilence(sound, 150);
        addVowel(sound, 250 * scale, 2000 * scale, 2700 * scale, pitch, 300, 0.08); // a quiet hum
        addSilence(sound, 200);

        const std::vector<char> shapes = voiceShapes(sound);
        ASSERT_GE(int(shapes.size()), int(sound.durationMs() / 10) - 1);
        EXPECT_EQ(shapeAt(shapes, 0, 180), 0) << "silence";
        int at = 200;
        for (const Vowel& v : kVowels) {
            EXPECT_EQ(shapeAt(shapes, at + 60, at + 240), v.expected)
                << "vowel " << v.f1 << "/" << v.f2 << " at scale " << scale;
            EXPECT_EQ(shapeAt(shapes, at + 330, at + 420), 0) << "pause after " << v.f1;
            at += 450;
        }
        EXPECT_EQ(shapeAt(shapes, at + 40, at + 210), 'e') << "hiss";
        at += 400;
        EXPECT_EQ(shapeAt(shapes, at + 60, at + 240), 'm') << "hum";
    }
}

TEST(VoiceShapes, FramesTakeTheCommonShape)
{
    // 10 ms values: 100 ms "a", 100 ms "o", 100 ms quiet.
    std::vector<char> voice(30, 0);
    for (int i = 0; i < 10; ++i)
        voice[size_t(i)] = 'a';
    for (int i = 10; i < 20; ++i)
        voice[size_t(i)] = 'o';
    voice[3] = 'e'; // a wobble inside a frame is outvoted
    const std::vector<double> open{1, 1, 1, 0.65, 0.65, 0.65, 0.35, 0, 0};
    const QStringList frames = frameMouthShapes(open, voice, 0, 30.0);
    ASSERT_EQ(frames.size(), 9);
    EXPECT_EQ(frames[0], QStringLiteral("a"));
    EXPECT_EQ(frames[2], QStringLiteral("a"));
    EXPECT_EQ(frames[3], QStringLiteral("o"));
    EXPECT_EQ(frames[5], QStringLiteral("o"));
    EXPECT_EQ(frames[6], QStringLiteral("o")); // open but quiet: keeps the shape before
    EXPECT_EQ(frames[7], QString());
    // Starting later in the sound (a trimmed clip).
    const QStringList later = frameMouthShapes({1, 1}, voice, 100, 30.0);
    EXPECT_EQ(later[0], QStringLiteral("o"));
    // No voice shapes: nothing (the words are used instead).
    EXPECT_TRUE(frameMouthShapes(open, std::vector<char>(30, 0), 0, 30.0).isEmpty());
    EXPECT_TRUE(frameMouthShapes(open, std::vector<char>{}, 0, 30.0).isEmpty());
}

// Prints the mouth shapes of a real recording when CF_TEST_VOICE_WAV names
// one (a WAV file): one letter per 10 ms, "." for quiet.
TEST(VoiceShapes, RealVoice)
{
    auto print = [](const audio::AudioBuffer& sound) {
        std::string line;
        for (char c : voiceShapes(sound))
            line += c ? c : '.';
        std::cout << line << "\n";
    };
    // Or speak a line with each voice in CF_TEST_VOICE_MODELS (e.g. Sinhala).
    if (const QString models = qEnvironmentVariable("CF_TEST_VOICE_MODELS"); !models.isEmpty()) {
        SpeechRegistry r;
        r.addEngine(std::make_unique<VitsVoices>(models, QString()));
        for (const Voice& v : r.voices()) {
            auto spoken = r.speak(v.id, qEnvironmentVariable("CF_TEST_VOICE_SAY", QStringLiteral("ආයුබෝවන්. මම හොඳින් ඉන්නවා.")));
            ASSERT_TRUE(spoken.ok()) << spoken.error().toStdString();
            std::cout << v.name.toStdString() << ":\n";
            print(toAudioBuffer(spoken.value()));
            if (const QString keep = qEnvironmentVariable("CF_TEST_VOICE_KEEP"); !keep.isEmpty())
                audio::writeWavFile(QStringLiteral("%1/%2.wav").arg(keep, v.name), toAudioBuffer(spoken.value()));
        }
        return;
    }
    const QString file = qEnvironmentVariable("CF_TEST_VOICE_WAV");
    if (file.isEmpty())
        GTEST_SKIP() << "set CF_TEST_VOICE_WAV to a WAV file, or CF_TEST_VOICE_MODELS to voice models";
    auto sound = audio::decodeAudioFile(file);
    ASSERT_TRUE(sound.ok()) << sound.error().toStdString();
    print(sound.value());
}

// Lip sync follows the voice, not the spelling, and works for any language.
TEST(VoiceShapes, LipSyncFollowsTheVoice)
{
    const character::Character mia = character::makeCharacter(QStringLiteral("Mia"));
    scene::Scene sc = scene::makeScene(QStringLiteral("Test"), QSizeF(1280, 720));
    scene::SceneObject o = scene::makeCharacterObject(mia, QPointF(400, 650), 720);
    o.name = QStringLiteral("Mia");
    sc.objects << o;
    sc.animation.durationFrames = 240;
    audio::AudioClip clip;
    clip.id = QStringLiteral("c1");
    clip.speaker = QStringLiteral("Mia");
    clip.startFrame = 24;
    clip.lengthMs = 1000;
    sc.audio.tracks << audio::makeTrack(QStringLiteral("Dialogue"));
    sc.audio.tracks[0].clips << clip;

    auto shapeIn = [&](const scene::Scene& s, int frame) {
        const anim::Track* t = s.animation.track(o.id, anim::Property::MouthShape);
        return t ? t->textAt(frame) : QStringLiteral("(none)");
    };
    for (const auto& [words, vowel, expected] :
         {std::tuple{QStringLiteral("Mama"), Vowel{270, 2290, 3010, 'e'}, QStringLiteral("e")},
          std::tuple{QStringLiteral("ඌරා"), Vowel{300, 870, 2240, 'u'}, QStringLiteral("u")}}) {
        audio::AudioBuffer sound;
        addSilence(sound, 100);
        addVowel(sound, vowel.f1, vowel.f2, vowel.f3, 120, 700, 0.5);
        addSilence(sound, 200);
        sc.audio.tracks[0].clips[0].line = words;
        bool ok = false;
        const scene::Scene out = lipSyncClip(sc, QStringLiteral("c1"), sound, 24.0, {}, &ok);
        ASSERT_TRUE(ok);
        // The middle of the vowel (0.1 s + 0.35 s after the clip starts).
        EXPECT_EQ(shapeIn(out, 24 + 11), expected) << words.toStdString();
    }
}
