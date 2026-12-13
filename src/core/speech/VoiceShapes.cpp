#include "core/speech/LipSync.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <map>
#include <tuple>

namespace cf::speech {

namespace {

constexpr double kPi = 3.141592653589793;
constexpr int kRate = 12000;            // the voice is studied at 12 kHz
constexpr int kStep = kRate / 100;      // 10 ms
constexpr int kWindow = kRate * 3 / 100; // 30 ms
constexpr int kOrder = 12;              // linear prediction order (about 1 + rate/1000)

/// Mono at 48 kHz.
std::vector<float> mono(const audio::AudioBuffer& sound)
{
    const qint64 n = sound.frameCount();
    std::vector<float> out(size_t(std::max<qint64>(0, n)));
    for (qint64 i = 0; i < n; ++i)
        out[size_t(i)] = 0.5f * (sound.samples[size_t(i) * 2] + sound.samples[size_t(i) * 2 + 1]);
    return out;
}

/// 48 kHz to 12 kHz behind a low-pass filter (windowed sinc, 5 kHz).
std::vector<float> downsample(const std::vector<float>& x)
{
    constexpr int taps = 47, half = taps / 2;
    constexpr double fc = 5000.0 / audio::kSampleRate;
    std::array<double, taps> h{};
    double sum = 0;
    for (int i = 0; i < taps; ++i) {
        const int k = i - half;
        const double sinc = k == 0 ? 2 * fc : std::sin(2 * kPi * fc * k) / (kPi * k);
        const double hamming = 0.54 - 0.46 * std::cos(2 * kPi * i / (taps - 1));
        h[size_t(i)] = sinc * hamming;
        sum += h[size_t(i)];
    }
    for (double& v : h)
        v /= sum;
    const int factor = audio::kSampleRate / kRate;
    std::vector<float> out(x.size() / size_t(factor));
    for (size_t o = 0; o < out.size(); ++o) {
        const long long c = (long long)(o) * factor;
        double acc = 0;
        for (int i = 0; i < taps; ++i) {
            const long long at = c + i - half;
            if (at >= 0 && at < (long long)(x.size()))
                acc += h[size_t(i)] * x[size_t(at)];
        }
        out[o] = float(acc);
    }
    return out;
}

/// Linear prediction coefficients a[0..order] (a[0] = 1) by Levinson–Durbin.
std::array<double, kOrder + 1> predict(const std::vector<double>& frame)
{
    std::array<double, kOrder + 1> r{}, a{};
    for (int k = 0; k <= kOrder; ++k) {
        double s = 0;
        for (size_t n = size_t(k); n < frame.size(); ++n)
            s += frame[n] * frame[n - size_t(k)];
        r[size_t(k)] = s;
    }
    a[0] = 1;
    if (r[0] <= 1e-12)
        return a;
    r[0] *= 1.0001; // a little noise floor keeps it stable
    double err = r[0];
    std::array<double, kOrder + 1> tmp{};
    for (int i = 1; i <= kOrder; ++i) {
        double acc = r[size_t(i)];
        for (int j = 1; j < i; ++j)
            acc += a[size_t(j)] * r[size_t(i - j)];
        const double k = -acc / err;
        tmp = a;
        for (int j = 1; j < i; ++j)
            a[size_t(j)] = tmp[size_t(j)] + k * tmp[size_t(i - j)];
        a[size_t(i)] = k;
        err *= (1 - k * k);
        if (err <= 1e-12)
            break;
    }
    return a;
}

std::pair<double, double> spectrumPeaks(const std::array<double, kOrder + 1>& a);

/// The first two formants (Hz) from the roots of the prediction filter
/// (exact even when two formants lie close together); {0, 0} when there
/// are none.
std::pair<double, double> formants(const std::array<double, kOrder + 1>& a)
{
    // Roots of z^n + a1 z^(n-1) + … + an by Durand–Kerner.
    using C = std::complex<double>;
    std::array<C, kOrder> z{};
    for (int i = 0; i < kOrder; ++i)
        z[size_t(i)] = std::pow(C(0.4, 0.9), i);
    auto poly = [&](const C& x) {
        C s = 1;
        for (int k = 1; k <= kOrder; ++k)
            s = s * x + a[size_t(k)];
        return s;
    };
    for (int iter = 0; iter < 200; ++iter) {
        double change = 0;
        for (int i = 0; i < kOrder; ++i) {
            C denom = 1;
            for (int j = 0; j < kOrder; ++j)
                if (j != i)
                    denom *= z[size_t(i)] - z[size_t(j)];
            if (std::abs(denom) < 1e-14)
                denom = 1e-14;
            const C step = poly(z[size_t(i)]) / denom;
            z[size_t(i)] -= step;
            change = std::max(change, std::abs(step));
        }
        if (change < 1e-10)
            break;
    }
    std::vector<double> found;
    for (const C& r : z) {
        if (r.imag() <= 0)
            continue;
        const double freq = std::arg(r) * kRate / (2 * kPi);
        const double bandwidth = -std::log(std::max(std::abs(r), 1e-9)) * kRate / kPi;
        if (freq >= 150 && freq <= 4500 && bandwidth < 500)
            found.push_back(freq);
    }
    std::sort(found.begin(), found.end());
    double f1 = 0, f2 = 0;
    for (double f : found) {
        if (f1 == 0 && f >= 200 && f <= 1100)
            f1 = f;
        else if (f1 > 0 && f >= f1 + 120 && f <= 3200) {
            f2 = f;
            break;
        }
    }
    if (f1 > 0 && f2 > 0)
        return {f1, f2};
    return spectrumPeaks(a);
}

/// Formants from the peaks of the prediction filter's spectrum (when the
/// roots give none).
std::pair<double, double> spectrumPeaks(const std::array<double, kOrder + 1>& a)
{
    constexpr double stepHz = 20;
    constexpr int points = int(5000 / stepHz);
    std::array<double, points> env{};
    for (int p = 0; p < points; ++p) {
        const double w = 2 * kPi * (p * stepHz) / kRate;
        std::complex<double> s = 0;
        for (int k = 0; k <= kOrder; ++k)
            s += a[size_t(k)] * std::polar(1.0, -w * k);
        env[size_t(p)] = -20 * std::log10(std::max(std::abs(s), 1e-9));
    }
    std::vector<double> peaks;
    for (int p = 1; p + 1 < points; ++p) {
        if (env[size_t(p)] > env[size_t(p - 1)] && env[size_t(p)] >= env[size_t(p + 1)])
            peaks.push_back(p * stepHz);
    }
    double f1 = 0, f2 = 0;
    for (double f : peaks) {
        if (f1 == 0 && f >= 200 && f <= 1100)
            f1 = f;
        else if (f1 > 0 && f >= f1 + 250 && f <= 3200) {
            f2 = f;
            break;
        }
    }
    return {f1, f2};
}

/// How periodic a frame is (0 noise … 1 a clear pitch between 70 and 400
/// Hz), and that pitch (Hz).
std::pair<double, double> voicing(const std::vector<double>& frame)
{
    double e0 = 0;
    for (double v : frame)
        e0 += v * v;
    if (e0 <= 1e-12)
        return {0, 0};
    std::vector<double> corr;
    const int first = kRate / 400;
    for (int lag = first; lag <= kRate / 70 && lag < int(frame.size()) / 2; ++lag) {
        double s = 0, e1 = 0, e2 = 0;
        for (size_t n = size_t(lag); n < frame.size(); ++n) {
            s += frame[n] * frame[n - size_t(lag)];
            e1 += frame[n] * frame[n];
            e2 += frame[n - size_t(lag)] * frame[n - size_t(lag)];
        }
        corr.push_back(e1 > 0 && e2 > 0 ? s / std::sqrt(e1 * e2) : 0.0);
    }
    if (corr.empty())
        return {0, 0};
    const double best = *std::max_element(corr.begin(), corr.end());
    // The shortest period that repeats nearly as well (twice the period
    // repeats too: that would be an octave too low).
    for (size_t i = 1; i + 1 < corr.size(); ++i) {
        if (corr[i] >= 0.9 * best && corr[i] >= corr[i - 1] && corr[i] >= corr[i + 1])
            return {best, double(kRate) / double(first + int(i))};
    }
    const size_t at = size_t(std::max_element(corr.begin(), corr.end()) - corr.begin());
    return {best, double(kRate) / double(first + int(at))};
}

struct Bin {
    double level = 0;  ///< RMS at 48 kHz
    double hiss = 0;   ///< Share of the energy above about 3 kHz
    double voiced = 0; ///< voicing()
    double pitch = 0;  ///< Hz
    double f1 = 0, f2 = 0;
};

} // namespace

char vowelShape(double f1, double f2)
{
    // Reference: adult vowel formants (i 270/2290, ɪ 390/1990, e 530/1840,
    // æ 660/1720, ɑ 730/1090, ʌ 640/1190, ɔ 570/840, ʊ 440/1020, u 300/870).
    if (f1 <= 0 || f2 <= 0)
        return 'a';
    if (f1 >= 620)
        return 'a'; // open jaw: ah, a in "cat", u in "cup"
    if (f2 >= 1600)
        return 'e'; // spread lips: ee, i, eh
    if (f2 < 1100)
        return f1 < 460 ? 'u' : 'o'; // round lips: oo, w / oh, aw
    if (f1 < 400)
        return 'u'; // close, a little round
    // Central vowels (the a in "about", Sinhala short a): half open.
    return f2 < 1450 ? 'a' : 'e';
}

std::vector<char> voiceShapes(const audio::AudioBuffer& sound)
{
    const std::vector<float> full = mono(sound);
    const std::vector<float> x = downsample(full);
    const size_t bins = full.size() / size_t(audio::kSampleRate / 100) + 1;
    std::vector<Bin> info(bins);
    std::vector<double> frame(kWindow);
    const int bigStep = audio::kSampleRate / 100;
    for (size_t b = 0; b < bins; ++b) {
        Bin& bin = info[b];
        // Loudness and hiss at the full rate, over this 10 ms.
        const size_t from = b * size_t(bigStep), to = std::min(full.size(), from + size_t(bigStep));
        double e = 0, d = 0;
        for (size_t i = from; i < to; ++i) {
            e += double(full[i]) * full[i];
            if (i > 0) {
                // A rough high-pass: what changes over ~4 samples (≥ 3 kHz).
                const double diff = full[i] - full[i >= 4 ? i - 4 : 0];
                d += diff * diff;
            }
        }
        if (to > from)
            bin.level = std::sqrt(e / double(to - from));
        bin.hiss = e > 1e-12 ? std::min(1.0, d / (2 * e)) : 0;
        // Pitch and formants at 12 kHz over 30 ms around this 10 ms.
        const long long centre = (long long)(b) * kStep + kStep / 2;
        const long long start = centre - kWindow / 2;
        double energy = 0;
        for (int i = 0; i < kWindow; ++i) {
            const long long at = start + i;
            frame[size_t(i)] = (at >= 0 && at < (long long)(x.size())) ? x[size_t(at)] : 0.0;
            energy += frame[size_t(i)] * frame[size_t(i)];
        }
        if (energy <= 1e-10)
            continue;
        std::tie(bin.voiced, bin.pitch) = voicing(frame);
        // Pre-emphasis and a Hamming window before prediction.
        std::vector<double> w(kWindow);
        for (int i = kWindow - 1; i >= 0; --i) {
            const double pre = frame[size_t(i)] - (i > 0 ? 0.95 * frame[size_t(i - 1)] : 0.0);
            w[size_t(i)] = pre * (0.54 - 0.46 * std::cos(2 * kPi * i / (kWindow - 1)));
        }
        std::tie(bin.f1, bin.f2) = formants(predict(w));
    }

    // Relative to this voice: the loud parts of the line, and how high it
    // is — women and children speak higher and their formants sit higher
    // too (a man about 110 Hz: as measured; a woman about 160 Hz: 1.2×).
    std::vector<double> levels;
    std::vector<double> pitches;
    for (const Bin& b : info) {
        levels.push_back(b.level);
        if (b.voiced > 0.6 && b.pitch > 0)
            pitches.push_back(b.pitch);
    }
    std::sort(levels.begin(), levels.end());
    const double reference = std::max(levels.empty() ? 0.0 : levels[size_t(double(levels.size() - 1) * 0.9)], 1e-4);
    double scale = 1.0;
    if (pitches.size() >= 5) {
        std::nth_element(pitches.begin(), pitches.begin() + long(pitches.size() / 2), pitches.end());
        scale = std::clamp(1.0 + (pitches[pitches.size() / 2] - 110.0) / 100.0 * 0.4, 1.0, 1.3);
    }

    std::vector<char> out(bins, 0);
    for (size_t b = 0; b < bins; ++b) {
        const Bin& bin = info[b];
        const double rel = bin.level / reference;
        if (bin.level < 0.003 || rel < 0.12)
            continue; // quiet: the mouth is closed anyway
        if (bin.voiced < 0.45) {
            // Noise: s, sh, z show the teeth; f, th, h are softer.
            out[b] = bin.hiss > 0.35 ? (rel > 0.25 ? 'e' : 'f') : 0;
            continue;
        }
        if (rel < 0.3 && bin.f1 > 0 && bin.f1 / scale < 330)
            out[b] = 'm'; // a quiet hum: m, n, closed lips
        else
            out[b] = vowelShape(bin.f1 / scale, bin.f2 / scale);
    }
    // Quiet or unsure bits inside a sound take the shape around them, and
    // a shape that lasts only 10–20 ms is a wobble.
    std::vector<char> smooth = out;
    for (size_t b = 0; b < bins; ++b) {
        std::map<char, int> count;
        for (size_t k = b >= 2 ? b - 2 : 0; k <= std::min(bins - 1, b + 2); ++k)
            if (out[k] != 0)
                ++count[out[k]];
        if (out[b] == 0 || count.empty())
            continue;
        const auto best = std::max_element(count.begin(), count.end(),
                                           [](const auto& l, const auto& r) { return l.second < r.second; });
        if (best->second >= 3)
            smooth[b] = best->first;
    }
    return smooth;
}

QStringList frameMouthShapes(const std::vector<double>& openness, const std::vector<char>& voice, qint64 inMs,
                             double fps)
{
    if (voice.empty() || fps <= 0)
        return {};
    QStringList out;
    bool any = false;
    for (size_t f = 0; f < openness.size(); ++f) {
        if (openness[f] <= kMouthClosed) {
            out << QString();
            continue;
        }
        const double from = double(inMs) + double(f) * 1000.0 / fps;
        const qint64 a = qint64(from / 10.0), b = std::max(a + 1, qint64((from + 1000.0 / fps) / 10.0));
        std::map<char, int> count;
        for (qint64 i = a; i < b; ++i) {
            if (i >= 0 && i < qint64(voice.size()) && voice[size_t(i)] != 0)
                ++count[voice[size_t(i)]];
        }
        if (count.empty()) {
            out << (out.isEmpty() ? QString() : out.last());
            continue;
        }
        const auto best = std::max_element(count.begin(), count.end(),
                                           [](const auto& l, const auto& r) { return l.second < r.second; });
        out << QString(QLatin1Char(best->first));
        any = true;
    }
    if (!any)
        return {};
    return out;
}

} // namespace cf::speech
