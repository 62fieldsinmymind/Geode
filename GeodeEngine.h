#pragma once
// Geode DSP engine: a chord-tuned bank of damped feedback-comb resonators.
// Pure C++ with no JUCE dependency, so it can be tested on its own (see tests/).
//
// Signal flow per channel:
//   input -> low cut (HP) -> high cut (LP) -> N comb resonators (one per chord note)
//         -> per-voice motion (amplitude LFO) -> pan/sum -> safety limiter
//         -> equal-power depth mix with dry -> output gain

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace geode
{
constexpr int kMaxVoices = 24;
constexpr float kPi = 3.14159265358979323846f;

struct EngineParams
{
    float decaySeconds = 2.5f; // T60 of each resonator
    float brightness   = 0.6f; // 0 = dark/woody, 1 = glassy
    float width        = 0.5f; // stereo detune + voice spread
    float motionRateHz = 0.5f;
    float motionAmount = 0.3f; // 0..1 depth of amplitude modulation
    int   motionShape  = 0;    // 0 sine, 1 triangle, 2 square, 3 random
    float shimmer      = 0.5f; // per-voice LFO phase offset
    float lowCutHz     = 80.0f;
    float highCutHz    = 12000.0f;
    float depth        = 0.6f; // dry/wet, equal power
    float outputGain   = 1.0f; // linear
    float formantShift = 0.0f; // semitones, -12..+12 (moves the vowel, not the pitch)
    float formantVowel = 0.0f; // 0..4 continuous morph: A E I O U
    float formantMix   = 0.0f; // 0 = off, 1 = fully formant-shaped
};

//==============================================================================
/** Topology-preserving-transform state variable filter (one channel). */
class SVF
{
public:
    void reset() { ic1 = ic2 = 0.0f; }

    void setCutoff (float cutoffHz, float sampleRate, float q = 0.7071f)
    {
        cutoffHz = std::clamp (cutoffHz, 10.0f, 0.49f * sampleRate);
        const float g = std::tan (kPi * cutoffHz / sampleRate);
        k  = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    /** Unity-peak bandpass output. */
    inline float processBandpass (float v0)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return k * v1;
    }

    // returns {lowpass, highpass}
    inline void process (float v0, float& lp, float& hp)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2;
        hp = v0 - k * v1 - v2;
    }

private:
    float k = 1.414f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
};

//==============================================================================
/** Formant shifter: a bank of four band-pass filters shaped like sung vowels.
    The vowel morphs continuously A-E-I-O-U, and the whole envelope can be slid
    up or down independently of the resonators' pitch, which is what a formant
    shift is: the "size"/"gender" of the voice changes while the chord stays put.
    An RMS follower matches output level to input so sweeping it doesn't jump. */
class FormantShifter
{
public:
    static constexpr int kBands = 4;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        envCoef  = 1.0f - std::exp (-1.0f / (0.200f * sr));
        gainCoef = 1.0f - std::exp (-1.0f / (0.050f * sr));
        reset();
    }

    void reset()
    {
        for (auto& ch : filters) for (auto& f : ch) f.reset();
        envIn = envOut = 1.0e-9f;
        gainSm = 1.0f;
    }

    /** vowel: 0..4 (A E I O U), shiftSemitones: -24..+24. Call once per block. */
    void setShape (float vowel, float shiftSemitones)
    {
        // Tenor vowel formants: frequency (Hz), level (dB), bandwidth (Hz).
        static const float F[5][kBands]  { { 650, 1080, 2650, 2900 }, { 400, 1700, 2600, 3200 },
                                           { 290, 1870, 2800, 3250 }, { 400,  800, 2600, 2800 },
                                           { 350,  600, 2700, 2900 } };
        static const float DB[5][kBands] { { 0,  -6,  -7,  -8 }, { 0, -14, -12, -14 },
                                           { 0, -15, -18, -20 }, { 0, -10, -12, -12 },
                                           { 0, -20, -17, -14 } };
        static const float BW[5][kBands] { { 80, 90, 120, 130 }, { 70, 80, 100, 120 },
                                           { 40, 90, 100, 120 }, { 70, 80, 100, 130 },
                                           { 40, 60, 100, 120 } };

        vowel = std::clamp (vowel, 0.0f, 4.0f);
        const int i0 = std::min ((int) vowel, 3);
        const float t = vowel - (float) i0;
        const float ratio = std::pow (2.0f, std::clamp (shiftSemitones, -24.0f, 24.0f) / 12.0f);

        for (int b = 0; b < kBands; ++b)
        {
            // Interpolate frequency in the log domain so morphs sound even.
            const float f = std::exp ((1.0f - t) * std::log (F[i0][b]) + t * std::log (F[i0 + 1][b])) * ratio;
            const float bw = ((1.0f - t) * BW[i0][b] + t * BW[i0 + 1][b]) * ratio;
            const float db = (1.0f - t) * DB[i0][b] + t * DB[i0 + 1][b];
            const float fc = std::clamp (f, 60.0f, 0.45f * sr);
            // Slightly wider than a real voice so more of the resonators' partials get through.
            const float q = std::clamp (fc / (bw * 1.6f), 0.7f, 12.0f);
            for (auto& ch : filters) ch[b].setCutoff (fc, sr, q);
            bandGain[b] = std::pow (10.0f, db / 20.0f);
        }
    }

    inline void process (float& l, float& r, float mix)
    {
        float yl = 0.0f, yr = 0.0f;
        for (int b = 0; b < kBands; ++b)
        {
            yl += bandGain[b] * filters[0][b].processBandpass (l);
            yr += bandGain[b] * filters[1][b].processBandpass (r);
        }

        envIn  += envCoef * (l * l + r * r - envIn);
        envOut += envCoef * (yl * yl + yr * yr - envOut);
        const float target = std::clamp (std::sqrt ((envIn + 1.0e-9f) / (envOut + 1.0e-9f)), 0.25f, 8.0f);
        gainSm += gainCoef * (target - gainSm);

        l += mix * (yl * gainSm - l);
        r += mix * (yr * gainSm - r);
    }

private:
    float sr = 44100.0f, envCoef = 0, gainCoef = 0, envIn = 0, envOut = 0, gainSm = 1;
    SVF filters[2][kBands];
    float bandGain[kBands] { 1, 1, 1, 1 };
};

//==============================================================================
/** Feedback comb with a one-pole lowpass in the loop (damping) and
    linearly-interpolated fractional delay, so it can glide between pitches. */
class DampedComb
{
public:
    void prepare (int maxDelaySamples)
    {
        buffer.assign ((size_t) maxDelaySamples + 4, 0.0f);
        size = (int) buffer.size();
        reset();
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        write = 0;
        lp = 0.0f;
    }

    inline float process (float x, float delay, float feedback, float damp)
    {
        float readPos = (float) write - delay;
        if (readPos < 0.0f)
            readPos += (float) size;

        int i0 = (int) readPos;
        if (i0 >= size) i0 -= size;
        const float frac = readPos - (float) i0;
        int i1 = i0 + 1;
        if (i1 >= size) i1 = 0;

        const float y = buffer[(size_t) i0] + frac * (buffer[(size_t) i1] - buffer[(size_t) i0]);
        lp += damp * (y - lp);
        buffer[(size_t) write] = x + feedback * lp;
        if (++write >= size) write = 0;
        return y;
    }

private:
    std::vector<float> buffer;
    int size = 0, write = 0;
    float lp = 0.0f;
};

//==============================================================================
class GeodeEngine
{
public:
    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        sr = (float) sampleRate;
        // Lowest resonator ~ 16 Hz, plus room for damping compensation and detune.
        const int maxDelay = (int) std::ceil (sr / 15.0f) + 64;
        for (auto& v : voices)
        {
            v.combL.prepare (maxDelay);
            v.combR.prepare (maxDelay);
        }
        maxDelaySamples = (float) maxDelay - 4.0f;

        glideCoef    = coefForTime (0.025f);
        attackCoef   = coefForTime (0.010f);
        releaseCoef  = coefForTime (0.350f);
        squareCoef   = coefForTime (0.004f);
        paramCoef    = coefForTime (0.030f);
        limiterRelease = std::exp (-1.0f / (0.150f * sr));
        meterDecay = std::exp (-1.0f / (0.120f * sr));
        formant.prepare (sr);
        reset();
    }

    void reset()
    {
        for (auto& f : hpL) f.reset();
        for (auto& f : lpL) f.reset();
        for (auto& v : voices)
        {
            v.combL.reset();
            v.combR.reset();
            v.levelIn = v.levelOut = 0.0f;
            v.meter = 0.0f;
            v.lfoSmoothed = 1.0f;
            v.prevPhase = 0.0f;
        }
        currentNotes.reserve (512);
        formant.reset();
        formantShiftSm = params.formantShift;
        formantVowelSm = params.formantVowel;
        formantMixSm = params.formantMix;
        lfoPhase = 0.0f;
        limiterEnv = 0.0f;
        limiterGain = 1.0f;
        depthSm = params.depth;
        outSm = params.outputGain;
        normSm = 1.0f;
        currentNotes.clear();
    }

    void setParams (const EngineParams& p) { params = p; }

    /** midiNotes: notes to tune to (already layered). notesPerLayer is used to
        make upper octave layers slightly quieter. */
    void setNotes (const std::vector<int>& midiNotes, int notesPerLayer)
    {
        if (midiNotes == currentNotes && notesPerLayer == currentNotesPerLayer)
            return;

        currentNotes.assign (midiNotes.begin(), midiNotes.end());
        currentNotesPerLayer = std::max (1, notesPerLayer);

        const int n = std::min ((int) midiNotes.size(), kMaxVoices);
        for (int i = 0; i < kMaxVoices; ++i)
        {
            auto& v = voices[(size_t) i];
            if (i < n)
            {
                // A voice that has faded out jumps straight to its new pitch (and
                // starts clean); one that is still sounding glides to it.
                if (v.levelOut < 1.0e-3f)
                {
                    v.snap = true;
                    v.combL.reset();
                    v.combR.reset();
                }
                v.gate = true;
                v.freq = 440.0f * std::pow (2.0f, ((float) midiNotes[(size_t) i] - 69.0f) / 12.0f);
                v.layerGain = std::pow (0.72f, (float) (i / currentNotesPerLayer));
            }
            else
            {
                v.gate = false;
            }
        }
        activeCount = n;
    }

    int getActiveVoiceCount() const { return activeCount; }

    // --- Metering for the visualiser (read after process()).
    /** Peak-hold level of a resonator's contribution to the wet output (0..~1). */
    float getVoiceMeter (int i) const { return voices[(size_t) i].meter; }
    /** Resonator's tuned frequency in Hz. */
    float getVoiceFrequency (int i) const { return voices[(size_t) i].freq; }
    /** True while the voice is assigned to a note or still ringing out. */
    bool isVoiceSounding (int i) const { const auto& v = voices[(size_t) i]; return v.gate || v.levelOut > 1.0e-3f; }

    /** In-place stereo processing. Pass right == nullptr for mono. */
    void process (float* left, float* right, int numSamples)
    {
        updateBlockCoefficients();

        const float targetNorm = 1.4f / std::sqrt ((float) std::max (1, activeCount));
        const float lfoInc = std::clamp (params.motionRateHz, 0.0f, 50.0f) / sr;
        const float randomCoef = coefForTime (std::clamp (0.3f / std::max (params.motionRateHz, 0.01f), 0.003f, 2.0f));
        const float phaseOffset = params.shimmer * 0.6180339887f;
        const float motion = std::clamp (params.motionAmount, 0.0f, 1.0f);

        // Formant shape is smoothed per block (~30 ms) to avoid zipper noise.
        const float blockSmooth = 1.0f - std::exp (-(float) numSamples / (0.030f * sr));
        formantShiftSm += blockSmooth * (params.formantShift - formantShiftSm);
        formantVowelSm += blockSmooth * (params.formantVowel - formantVowelSm);
        formant.setShape (formantVowelSm, formantShiftSm);
        const float formantMixTarget = std::clamp (params.formantMix, 0.0f, 1.0f);

        for (int s = 0; s < numSamples; ++s)
        {
            const float inL = left[s];
            const float inR = right != nullptr ? right[s] : inL;

            // Band-limit what the resonators "hear".
            float a, b, fL, fR;
            hpL[0].process (inL, a, b);  lpL[0].process (b, fL, a);
            hpL[1].process (inR, a, b);  lpL[1].process (b, fR, a);

            normSm += paramCoef * (targetNorm - normSm);
            depthSm += paramCoef * (params.depth - depthSm);
            outSm += paramCoef * (params.outputGain - outSm);

            lfoPhase += lfoInc;
            if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;

            float wetL = 0.0f, wetR = 0.0f;

            for (int i = 0; i < kMaxVoices; ++i)
            {
                auto& v = voices[(size_t) i];

                // Envelopes: input gate is fast; output releases slowly so tails ring out.
                const float gateTarget = v.gate ? 1.0f : 0.0f;
                v.levelIn += attackCoef * (gateTarget - v.levelIn);
                v.levelOut += (v.gate ? attackCoef : releaseCoef) * (gateTarget - v.levelOut);

                if (! v.gate && v.levelOut < 1.0e-5f)
                {
                    v.meter *= meterDecay;
                    continue;
                }

                if (v.snap)
                {
                    v.delayL = v.targetDelayL;
                    v.delayR = v.targetDelayR;
                    v.snap = false;
                }
                else
                {
                    v.delayL += glideCoef * (v.targetDelayL - v.delayL);
                    v.delayR += glideCoef * (v.targetDelayR - v.delayR);
                }

                const float yl = v.combL.process (fL * v.inScale * v.levelIn, v.delayL, v.feedback, dampCoef);
                const float yr = v.combR.process (fR * v.inScale * v.levelIn, v.delayR, v.feedback, dampCoef);

                // Motion: per-voice amplitude LFO with phase offsets for a shimmering spread.
                float ph = lfoPhase + phaseOffset * (float) i;
                ph -= std::floor (ph);
                float lfo01;
                switch (params.motionShape)
                {
                    case 1:  lfo01 = ph < 0.5f ? 2.0f * ph : 2.0f - 2.0f * ph; break;
                    case 2:  v.lfoSmoothed += squareCoef * ((ph < 0.5f ? 1.0f : 0.0f) - v.lfoSmoothed);
                             lfo01 = v.lfoSmoothed; break;
                    case 3:  if (ph < v.prevPhase) v.randomTarget = nextRandom01();
                             v.lfoSmoothed += randomCoef * (v.randomTarget - v.lfoSmoothed);
                             lfo01 = v.lfoSmoothed; break;
                    default: lfo01 = 0.5f + 0.5f * std::sin (2.0f * kPi * ph); break;
                }
                v.prevPhase = ph;
                const float motionGain = 1.0f - motion * (1.0f - lfo01);

                const float g = v.levelOut * v.layerGain * motionGain;
                // Pan each voice; keep a little of the opposite channel so
                // hard-panned voices don't sound one-sided.
                wetL += g * (yl * v.panL + yr * (1.0f - v.panL) * 0.35f);
                wetR += g * (yr * v.panR + yl * (1.0f - v.panR) * 0.35f);

                const float m = 0.5f * (std::fabs (yl) + std::fabs (yr)) * g * normSm * wetGainForMeter;
                v.meter = m > v.meter ? m : v.meter * meterDecay;
            }

            wetL *= normSm;
            wetR *= normSm;

            formantMixSm += paramCoef * (formantMixTarget - formantMixSm);
            if (formantMixSm > 1.0e-4f)
                formant.process (wetL, wetR, formantMixSm);

            // Safety limiter on the wet signal (peak follower, instant attack).
            const float peak = std::max (std::fabs (wetL), std::fabs (wetR));
            limiterEnv = peak > limiterEnv ? peak : limiterEnv * limiterRelease;
            const float threshold = 0.89f;
            const float target = limiterEnv > threshold ? threshold / limiterEnv : 1.0f;
            limiterGain = target < limiterGain ? target : limiterGain + 0.0005f * (target - limiterGain);
            wetL = softClip (wetL * limiterGain);
            wetR = softClip (wetR * limiterGain);

            wetGainForMeter = limiterGain;
            const float dryG = std::cos (depthSm * 0.5f * kPi);
            const float wetG = std::sin (depthSm * 0.5f * kPi);

            const float outL = (inL * dryG + wetL * wetG) * outSm;
            const float outR = (inR * dryG + wetR * wetG) * outSm;

            left[s] = right != nullptr ? outL : 0.5f * (outL + outR);
            if (right != nullptr)
                right[s] = outR;
        }
    }

private:
    struct Voice
    {
        DampedComb combL, combR;
        bool gate = false, snap = true;
        float freq = 220.0f;
        float delayL = 100.0f, delayR = 100.0f, targetDelayL = 100.0f, targetDelayR = 100.0f;
        float feedback = 0.0f, inScale = 0.0f;
        float levelIn = 0.0f, levelOut = 0.0f, layerGain = 1.0f;
        float panL = 1.0f, panR = 1.0f;
        float lfoSmoothed = 1.0f, randomTarget = 1.0f, prevPhase = 0.0f;
        float meter = 0.0f;
    };

    float coefForTime (float seconds) const { return 1.0f - std::exp (-1.0f / (seconds * sr)); }

    static inline float softClip (float x)
    {
        // Transparent below ~0.9, smoothly saturating above (never exceeds 1).
        const float ax = std::fabs (x);
        if (ax <= 0.9f) return x;
        const float over = (ax - 0.9f) / 0.1f;
        const float y = 0.9f + 0.1f * (over / (1.0f + over));
        return x < 0.0f ? -y : y;
    }

    float nextRandom01()
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (float) (rng & 0xFFFFFF) / 16777215.0f;
    }

    void updateBlockCoefficients()
    {
        for (int c = 0; c < 2; ++c)
        {
            hpL[c].setCutoff (params.lowCutHz, sr);
            lpL[c].setCutoff (std::max (params.highCutHz, params.lowCutHz + 10.0f), sr);
        }

        // Brightness -> loop lowpass coefficient. The lowpass adds phase delay
        // (~(1-a)/a samples at low frequencies), which we subtract to stay in tune.
        dampCoef = 0.15f + 0.85f * std::pow (std::clamp (params.brightness, 0.0f, 1.0f), 0.7f);
        const float dampDelay = (1.0f - dampCoef) / dampCoef;

        const float t60 = std::clamp (params.decaySeconds, 0.05f, 30.0f);
        const float width = std::clamp (params.width, 0.0f, 1.0f);
        const float detune = std::pow (2.0f, (width * 8.0f) / 1200.0f); // up to +/- 8 cents

        for (int i = 0; i < kMaxVoices; ++i)
        {
            auto& v = voices[(size_t) i];
            const float f = std::clamp (v.freq, 16.0f, 0.45f * sr);

            v.targetDelayL = std::clamp (sr / (f / detune) - dampDelay, 2.0f, maxDelaySamples);
            v.targetDelayR = std::clamp (sr / (f * detune) - dampDelay, 2.0f, maxDelaySamples);

            const float loopDelay = 0.5f * (v.targetDelayL + v.targetDelayR) + dampDelay;
            v.feedback = std::min (std::pow (10.0f, -3.0f * loopDelay / (sr * t60)), 0.9995f);
            // Normalise so broadband input produces roughly unity power per resonator.
            v.inScale = std::sqrt (1.0f - v.feedback * v.feedback);

            // Alternate voices left/right, spreading wider with the width control.
            const float side = (i % 2 == 0 ? -1.0f : 1.0f) * width * (0.4f + 0.6f * (float) ((i / 2) % 3) / 2.0f);
            const float angle = (side + 1.0f) * 0.25f * kPi;
            v.panL = std::cos (angle) * 1.41421356f;
            v.panR = std::sin (angle) * 1.41421356f;
            v.panL = std::min (v.panL, 1.0f);
            v.panR = std::min (v.panR, 1.0f);
        }
    }

    EngineParams params;
    float sr = 44100.0f, maxDelaySamples = 2000.0f;
    float glideCoef = 0, attackCoef = 0, releaseCoef = 0, squareCoef = 0, paramCoef = 0;
    float meterDecay = 0.999f, wetGainForMeter = 1.0f;
    FormantShifter formant;
    float formantShiftSm = 0, formantVowelSm = 0, formantMixSm = 0;
    float dampCoef = 0.8f, limiterRelease = 0.999f, limiterEnv = 0, limiterGain = 1;
    float lfoPhase = 0, depthSm = 0, outSm = 1, normSm = 1;
    SVF hpL[2], lpL[2];
    Voice voices[kMaxVoices];
    std::vector<int> currentNotes;
    int currentNotesPerLayer = 1, activeCount = 0;
    uint32_t rng = 0x9E3779B9u;
};
} // namespace geode
