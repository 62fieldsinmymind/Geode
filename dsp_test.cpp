// Offline checks for the Geode engine: tuning, level safety, stability, bypass.
#define _USE_MATH_DEFINES // M_PI on MSVC
// Build: c++ -O2 -std=c++17 -I../Source dsp_test.cpp -o dsp_test && ./dsp_test

#include "Chords.h"
#include "GeodeEngine.h"

#include <cmath>
#include <cstdio>
#include <random>

using namespace geode;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("  FAIL: " __VA_ARGS__); std::printf ("\n"); } } while (0)

static double goertzelPower (const std::vector<float>& x, size_t start, double freq, double sr)
{
    const double w = 2.0 * M_PI * freq / sr, c = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    const size_t n = x.size() - start;
    for (size_t i = start; i < x.size(); ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (2.0 * M_PI * (double) (i - start) / (double) n);
        const double s0 = x[i] * win + c * s1 - s2;
        s2 = s1; s1 = s0;
    }
    return s1 * s1 + s2 * s2 - c * s1 * s2;
}

struct Result { std::vector<float> L, R; float peak = 0; bool finite = true; };

template <typename Gen>
static Result render (GeodeEngine& e, double sr, double seconds, Gen gen, int block = 256)
{
    Result r;
    const int total = (int) (seconds * sr);
    r.L.resize ((size_t) total); r.R.resize ((size_t) total);
    for (int i = 0; i < total; ++i) { r.L[(size_t) i] = gen (i, 0); r.R[(size_t) i] = gen (i, 1); }
    for (int p = 0; p < total; p += block)
    {
        const int n = std::min (block, total - p);
        e.process (r.L.data() + p, r.R.data() + p, n);
    }
    for (int i = 0; i < total; ++i)
    {
        const float a = r.L[(size_t) i], b = r.R[(size_t) i];
        if (! std::isfinite (a) || ! std::isfinite (b)) r.finite = false;
        r.peak = std::max (r.peak, std::max (std::fabs (a), std::fabs (b)));
    }
    return r;
}

int main()
{
    const double sr = 48000.0;
    std::mt19937 rng (1234);
    std::uniform_real_distribution<float> uni (-1.0f, 1.0f);

    // 1. Tuning: white noise through C major (octave 3) should ring at C/E/G.
    {
        std::printf ("Test 1: noise -> C major resonance\n");
        GeodeEngine e; e.prepare (sr, 512);
        EngineParams p; p.depth = 1.0f; p.motionAmount = 0.0f; p.width = 0.0f; p.decaySeconds = 3.0f;
        e.setParams (p);
        auto notes = buildChordNotes (0, 0, 3, 1); // C3 E3 G3
        e.setNotes (notes, 3);
        auto r = render (e, sr, 3.0, [&] (int, int) { return 0.25f * uni (rng); });
        auto mtof = [] (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); };
        double on = 0, off = 0;
        for (int n : { 48, 52, 55 }) on += goertzelPower (r.L, r.L.size() / 2, mtof (n), sr);
        for (int n : { 49, 50, 54 }) off += goertzelPower (r.L, r.L.size() / 2, mtof (n), sr);
        const double ratioDb = 10.0 * std::log10 (on / off);
        std::printf ("  chord-tone vs off-tone energy: %.1f dB, peak %.3f\n", ratioDb, r.peak);
        CHECK (ratioDb > 15.0, "chord tones not dominant (%.1f dB)", ratioDb);
        CHECK (r.finite, "non-finite output");
        CHECK (r.peak > 0.05f, "output too quiet (%.3f)", r.peak);
    }

    // 2. Worst case: full-scale sine exactly on a resonance, longest decay, brightest.
    {
        std::printf ("Test 2: 0 dBFS sine on resonance, 10 s decay\n");
        GeodeEngine e; e.prepare (sr, 512);
        EngineParams p; p.depth = 1.0f; p.decaySeconds = 10.0f; p.brightness = 1.0f; p.motionAmount = 0.0f;
        e.setParams (p);
        e.setNotes ({ 52 }, 1);
        const double f = 440.0 * std::pow (2.0, (52 - 69) / 12.0);
        auto r = render (e, sr, 4.0, [&] (int i, int) { return (float) std::sin (2.0 * M_PI * f * i / sr); });
        std::printf ("  peak %.4f\n", r.peak);
        CHECK (r.finite, "non-finite output");
        CHECK (r.peak <= 1.0f, "peak above 0 dBFS (%.4f)", r.peak);
    }

    // 3. Stress: random chords, MIDI-like note changes, random params every block.
    {
        std::printf ("Test 3: randomised parameter/chord stress (60 s of audio)\n");
        GeodeEngine e; e.prepare (sr, 512);
        std::uniform_int_distribution<int> chordD (0, (int) chordTable().size() - 1), rootD (0, 11),
                                           octD (1, 6), layD (1, 3), shapeD (0, 3);
        float worst = 0; bool finite = true;
        std::vector<float> L (256), R (256);
        for (int blk = 0; blk < (int) (60 * sr / 256); ++blk)
        {
            if (blk % 40 == 0)
            {
                EngineParams p;
                p.decaySeconds = 0.1f + 9.9f * (0.5f + 0.5f * uni (rng));
                p.brightness = 0.5f + 0.5f * uni (rng);
                p.width = 0.5f + 0.5f * uni (rng);
                p.motionRateHz = 0.02f + 10.0f * (0.5f + 0.5f * uni (rng));
                p.motionAmount = 0.5f + 0.5f * uni (rng);
                p.motionShape = shapeD (rng);
                p.shimmer = 0.5f + 0.5f * uni (rng);
                p.lowCutHz = 20.0f + 500.0f * (0.5f + 0.5f * uni (rng));
                p.highCutHz = 1000.0f + 19000.0f * (0.5f + 0.5f * uni (rng));
                p.depth = 1.0f;
                p.formantMix = 0.5f + 0.5f * uni (rng);
                p.formantVowel = 2.0f + 2.0f * uni (rng);
                p.formantShift = 12.0f * uni (rng);
                e.setParams (p);
                const int layers = layD (rng);
                const int chord = chordD (rng);
                e.setNotes (buildChordNotes (rootD (rng), chord, octD (rng), layers),
                            (int) chordTable()[(size_t) chord].intervals.size());
            }
            for (int i = 0; i < 256; ++i)
            {
                // alternate between noise bursts, loud sines and silence
                const int mode = (blk / 97) % 3;
                const float t = (float) (blk * 256 + i) / (float) sr;
                const float x = mode == 0 ? 0.7f * uni (rng) : mode == 1 ? std::sin (2.0f * 3.14159265f * 220.0f * t) : 0.0f;
                L[(size_t) i] = x; R[(size_t) i] = x;
            }
            e.process (L.data(), R.data(), 256);
            for (int i = 0; i < 256; ++i)
            {
                if (! std::isfinite (L[(size_t) i]) || ! std::isfinite (R[(size_t) i])) finite = false;
                worst = std::max (worst, std::max (std::fabs (L[(size_t) i]), std::fabs (R[(size_t) i])));
            }
        }
        std::printf ("  worst peak %.4f\n", worst);
        CHECK (finite, "non-finite output");
        CHECK (worst <= 1.0f, "peak above 0 dBFS (%.4f)", worst);
    }

    // 4. Depth 0 should pass audio through unchanged.
    {
        std::printf ("Test 4: depth 0 is transparent\n");
        GeodeEngine e; e.prepare (sr, 512);
        EngineParams p; p.depth = 0.0f; e.setParams (p); e.reset();
        e.setNotes (buildChordNotes (9, 1, 3, 2), 3);
        std::vector<float> src (48000);
        for (auto& s : src) s = 0.5f * uni (rng);
        std::vector<float> L = src, R = src;
        e.process (L.data(), R.data(), (int) L.size());
        double err = 0;
        for (size_t i = 0; i < src.size(); ++i) err = std::max (err, (double) std::fabs (L[i] - src[i]));
        std::printf ("  max deviation %.2e\n", err);
        CHECK (err < 1.0e-5, "depth 0 altered the signal (%.2e)", err);
    }

    // 5. Mono path works.
    {
        std::printf ("Test 5: mono processing\n");
        GeodeEngine e; e.prepare (44100.0, 512);
        EngineParams p; p.depth = 1.0f; e.setParams (p);
        e.setNotes (buildChordNotes (2, 4, 2, 3), 4);
        std::vector<float> m (44100);
        for (auto& s : m) s = 0.3f * uni (rng);
        e.process (m.data(), nullptr, (int) m.size());
        float pk = 0; bool fin = true;
        for (float s : m) { pk = std::max (pk, std::fabs (s)); fin = fin && std::isfinite (s); }
        std::printf ("  peak %.3f\n", pk);
        CHECK (fin && pk <= 1.0f && pk > 0.01f, "mono output bad (peak %.3f)", pk);
    }

    // 6. Formant shift moves the spectral envelope up/down while keeping level steady.
    {
        std::printf ("Test 6: formant shift\n");
        auto measure = [&] (float mix, float vowel, float shift, double& centroid, double& rms)
        {
            GeodeEngine e; e.prepare (sr, 512);
            EngineParams p; p.depth = 1.0f; p.motionAmount = 0.0f; p.decaySeconds = 1.5f; p.brightness = 1.0f;
            p.formantMix = mix; p.formantVowel = vowel; p.formantShift = shift;
            e.setParams (p); e.reset();
            e.setNotes (buildChordNotes (0, 16 /* major scale */, 2, 3), 7);
            std::mt19937 local (99);
            std::uniform_real_distribution<float> u (-1.0f, 1.0f);
            auto r = render (e, sr, 3.0, [&] (int, int) { return 0.3f * u (local); });
            const size_t start = r.L.size() / 3;
            double num = 0, den = 0, sq = 0;
            for (double f = 100; f < 8000; f *= 1.03)
            {
                const double pw = goertzelPower (r.L, start, f, sr);
                num += f * pw; den += pw;
            }
            for (size_t i = start; i < r.L.size(); ++i) sq += (double) r.L[i] * r.L[i];
            centroid = num / den;
            rms = std::sqrt (sq / (double) (r.L.size() - start));
            CHECK (r.finite && r.peak <= 1.0f, "formant output unsafe (peak %.3f)", r.peak);
        };
        double cOff, rOff, cDown, rDown, cUp, rUp, cA, rA, cI, rI;
        measure (0.0f, 0.0f, 0.0f, cOff, rOff);
        measure (1.0f, 0.0f, -12.0f, cDown, rDown);
        measure (1.0f, 0.0f, +12.0f, cUp, rUp);
        measure (1.0f, 0.0f, 0.0f, cA, rA);
        measure (1.0f, 2.0f, 0.0f, cI, rI);
        std::printf ("  centroid: off %.0f Hz | vowel A shifted -12: %.0f Hz, 0: %.0f Hz, +12: %.0f Hz | vowel I: %.0f Hz\n",
                     cOff, cDown, cA, cUp, cI);
        auto db = [] (double a, double b) { return 20.0 * std::log10 (a / b); };
        std::printf ("  level vs off: -12 %.1f dB, 0 %.1f dB, +12 %.1f dB\n", db (rDown, rOff), db (rA, rOff), db (rUp, rOff));
        CHECK (cUp > cA * 1.4 && cA > cDown * 1.2, "shift did not move the envelope enough");
        CHECK (std::fabs (cI - cA) > 150.0, "vowel morph had no effect");
        CHECK (std::fabs (db (rDown, rOff)) < 6.0 && std::fabs (db (rUp, rOff)) < 6.0, "level not held steady");
    }

    std::printf (failures == 0 ? "\nALL TESTS PASSED\n" : "\n%d FAILURE(S)\n", failures);
    return failures == 0 ? 0 : 1;
}
