// Movement group: Pitch (spectral), Breaker (tempo lanes) and Rebotes (bouncing pieces).

#include "Effects.h"
#include <signalsmith-stretch/signalsmith-stretch.h>

namespace md::fx
{

using namespace md::dsp;

namespace
{
    constexpr int pitchChunk = 256;

    /** Position in quarter notes for sample i of the block: the host's when it plays, ours otherwise. */
    inline double ppqAt (const BlockContext& ctx, double internalPpq, int i, double beatsPerSample) noexcept
    {
        return (ctx.hostPlaying ? ctx.ppqPosition : internalPpq) + (double) i * beatsPerSample;
    }

    inline double frac (double x) noexcept { return x - std::floor (x); }
}

//==============================================================================
// Pitch
//==============================================================================
struct Pitch::Voice
{
    signalsmith::stretch::SignalsmithStretch<float> stretch { 0x5EED };
    float semis = 1000.0f;
    bool formants = false, tonal = false;
};

Pitch::Pitch()
{
    for (auto& v : voices) v = std::make_unique<Voice>();
}

Pitch::~Pitch() = default;

void Pitch::bind (juce::AudioProcessorValueTreeState& s)
{
    semis = param (s, "pit_semis"); cents = param (s, "pit_cents"); mode = param (s, "pit_mode");
    formant = param (s, "pit_formant"); glide = param (s, "pit_glide"); tonal = param (s, "pit_tonal");
}

void Pitch::configureVoice (Voice& v, float st, bool formants, bool keepTimbre)
{
    if (std::abs (v.semis - st) < 0.001f && v.formants == formants && v.tonal == keepTimbre)
        return;
    v.stretch.setTransposeSemitones (st, keepTimbre ? (float) (8000.0 / sr) : 0.0f);
    v.stretch.setFormantFactor (1.0f, formants);
    v.stretch.setFormantBase (formants ? (float) (200.0 / sr) : 0.0f);
    v.semis = st; v.formants = formants; v.tonal = keepTimbre;
}

void Pitch::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    juce::ignoreUnused (maxBlockSize);
    for (auto& v : voices)
    {
        v->stretch.presetDefault (2, (float) sr);   // 120 ms blocks, 30 ms hops: best quality
        v->semis = 1000.0f;
    }
    latency = voices[0]->stretch.inputLatency() + voices[0]->stretch.outputLatency();
    for (auto& d : dryLine) d.setMaxDelay (latency + 8);
    in.setSize (2, pitchChunk);
    outA.setSize (2, pitchChunk);
    outB.setSize (2, pitchChunk);
    reset();
}

void Pitch::reset()
{
    for (auto& v : voices) { v->stretch.reset(); v->semis = 1000.0f; }
    for (auto& d : dryLine) d.reset();
    currentSemis = load (semis, 12.0f) + load (cents) * 0.01f;
}

void Pitch::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext&, float amount)
{
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    const float target = load (semis, 12.0f) + load (cents) * 0.01f;
    const int m = (int) load (mode);
    const bool formants = load (formant, 1.0f) > 0.5f, keepTimbre = load (tonal) > 0.5f;
    const float glideS = load (glide, 0.05f);

    for (int start = 0; start < n; start += pitchChunk)
    {
        const int len = juce::jmin (pitchChunk, n - start);
        const float k = glideS <= 0.001f ? 1.0f : 1.0f - std::exp (-(float) len / (glideS * (float) sr));
        currentSemis += (target - currentSemis) * k;

        float a = currentSemis, b = currentSemis;
        if (m == 1) { a = -12.0f; b = 12.0f; }                                  // octaver
        else if (m == 2) { a = currentSemis + 0.12f; b = currentSemis - 0.12f; } // double: +-12 cents
        configureVoice (*voices[0], a, formants, keepTimbre);
        if (m != 0) configureVoice (*voices[1], b, formants, keepTimbre);

        for (int i = 0; i < len; ++i)
        {
            in.setSample (0, i, L[start + i]);
            in.setSample (1, i, R != nullptr ? R[start + i] : L[start + i]);
        }
        voices[0]->stretch.process (in.getArrayOfReadPointers(), len, outA.getArrayOfWritePointers(), len);
        if (m != 0)
            voices[1]->stretch.process (in.getArrayOfReadPointers(), len, outB.getArrayOfWritePointers(), len);

        for (int i = 0; i < len; ++i)
        {
            const float inL = in.getSample (0, i), inR = in.getSample (1, i);
            dryLine[0].push (inL);
            dryLine[1].push (inR);
            const float dL = dryLine[0].readInt (latency + 1), dR = dryLine[1].readInt (latency + 1);

            float wl = outA.getSample (0, i), wr = outA.getSample (1, i);
            if (m == 1)        // sub + upper octave around the original
            {
                wl = dL * 0.7f + wl * 0.6f + outB.getSample (0, i) * 0.4f;
                wr = dR * 0.7f + wr * 0.6f + outB.getSample (1, i) * 0.4f;
            }
            else if (m == 2)   // doubled: one voice leans left, the other right
            {
                const float bl = outB.getSample (0, i), br = outB.getSample (1, i);
                wl = wl * 0.75f + bl * 0.35f;
                wr = wr * 0.35f + br * 0.75f;
            }

            L[start + i] = dL + (wl - dL) * amount;
            if (R != nullptr) R[start + i] = dR + (wr - dR) * amount;
        }
    }
}

//==============================================================================
// Breaker
//==============================================================================
namespace
{
    constexpr double breakerCycleBeats[] { 1.0, 2.0, 4.0, 8.0, 16.0 };
}

void Breaker::bind (juce::AudioProcessorValueTreeState& s)
{
    length = param (s, "brk_length"); vol = param (s, "brk_vol"); pan = param (s, "brk_pan"); time = param (s, "brk_time");
    where = param (s, "brk_where"); smooth = param (s, "brk_smooth"); swing = param (s, "brk_swing");
}

void Breaker::prepare (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& r : record) r.setMaxDelay ((int) (sr * 7.0));
    reset();
}

void Breaker::reset()
{
    for (auto& r : record) r.reset();
    gainState = 1.0f; panState = 0.0f; timeMix = 0.0f;
    internalPpq = 0.0; regionStart = -1.0; regionElapsed = 0.0;
}

float Breaker::volumeAt (int pattern, double phase, double steps16) noexcept
{
    const double beats = steps16 / 4.0;
    const double beatFrac = frac (phase * beats);
    const double step = phase * steps16;
    const double stepFrac = frac (step);
    switch (pattern)
    {
        case 1: return 1.0f - (float) std::pow (1.0 - beatFrac, 3.0);                  // pump (sidechain feel)
        case 2: return frac (phase * beats * 2.0) < 0.5 ? 1.0f : 0.0f;                   // eighths gate
        case 3: return beatFrac >= 0.5 ? 1.0f : 0.0f;                                     // offbeat only
        case 4:                                                                          // trance gate
        {
            static constexpr int pat[16] { 1,0,1,1, 0,1,1,0, 1,0,1,1, 0,1,1,0 };
            return pat[(int) std::floor (step) & 15] != 0 && stepFrac < 0.7 ? 1.0f : 0.0f;
        }
        case 5: return frac (beatFrac * 3.0) < 0.6 ? 1.0f : 0.0f;                         // triplets
        case 6: return phase < 0.75 ? 1.0f : (frac (step * 2.0) < 0.5 ? 1.0f : 0.0f);      // stutter at the end
        case 7: return stepFrac < 0.5 ? 1.0f : 0.0f;                                      // chop
        default: return 1.0f;
    }
}

float Breaker::panAt (int pattern, double phase, double steps16) noexcept
{
    const double beats = steps16 / 4.0;
    const double beatPos = phase * beats;
    switch (pattern)
    {
        case 1: return ((int) std::floor (beatPos) & 1) ? 0.8f : -0.8f;                   // quarters
        case 2: return ((int) std::floor (beatPos * 2.0) & 1) ? 0.8f : -0.8f;             // eighths
        case 3: return (float) std::sin (juce::MathConstants<double>::twoPi * beatPos * 0.5); // circle (2 beats)
        case 4: return (float) (-1.0 + 2.0 * phase);                                      // sweep across the cycle
        case 5:                                                                           // ping: hashed 16ths
        {
            auto s = (juce::uint32) std::floor (phase * steps16) * 2654435761u;
            s ^= s >> 13;
            return (s & 1u) ? 0.9f : -0.9f;
        }
        default: return 0.0f;
    }
}

void Breaker::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext& ctx, float amount)
{
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    const double cycle = breakerCycleBeats[juce::jlimit (0, 4, (int) load (length, 2.0f))];
    const double steps16 = cycle * 4.0;
    const int volPattern = (int) load (vol, 1.0f), panPattern = (int) load (pan), timePattern = (int) load (time);
    const int wherePattern = (int) load (where, 1.0f);
    const float sw = load (swing);
    const float smoothT = 0.0008f + load (smooth, 0.3f) * 0.025f;
    const float k = 1.0f - onePoleCoef (smoothT, sr);
    const float fadeK = 1.0f - onePoleCoef (0.003, sr);
    const double samplesPerBeat = 60.0 / juce::jmax (20.0, ctx.bpm) * sr;
    const double beatsPerSample = 1.0 / samplesPerBeat;
    const float timeDepth = clamp01 (amount * 2.0f);
    const double maxDelay = (double) record[0].capacity() - 8.0;
    float flow = 1.0f;

    for (int i = 0; i < n; ++i)
    {
        double ppq = ppqAt (ctx, internalPpq, i, beatsPerSample);

        // Swing: delays every second 16th inside each 8th.
        if (sw > 0.0f)
        {
            const double eighth = ppq * 2.0, base = std::floor (eighth), u = eighth - base;
            const double split = 0.5 + sw * 0.5;
            const double warped = u < split ? u * 0.5 / split : 0.5 + (u - split) * 0.5 / (1.0 - split);
            ppq = (base + warped) * 0.5;
        }

        const double phase = frac (ppq / cycle);
        const float g = volumeAt (volPattern, phase, steps16);
        const float p = panAt (panPattern, phase, steps16);
        gainState += (g - gainState) * k;
        panState += (p - panState) * k;

        const float inL = L[i], inR = R != nullptr ? R[i] : inL;
        record[0].push (inL);
        record[1].push (inR);
        float outL = inL, outR = inR;

        // Time lane: inside each active region the audio is replayed from the recorder.
        if (timePattern > 0)
        {
            const double beatInCycle = phase * cycle;
            const int beatIdx = (int) std::floor (beatInCycle);
            bool active = false;
            double region = std::floor (ppq), regionBeats = 1.0;
            switch (wherePattern)
            {
                case 0: active = true; break;
                case 1: active = beatIdx == (int) cycle - 1; break;
                case 2: active = (beatIdx & 1) == 1; break;
                default: active = frac (ppq) >= 0.5; region = std::floor (ppq * 2.0); regionBeats = 0.5; break;
            }

            if (active && ! juce::exactlyEqual (region, regionStart))
            {
                regionStart = region;
                regionElapsed = 0.0;
                regionLength = regionBeats * samplesPerBeat;
            }
            const float targetMix = active ? timeDepth : 0.0f;
            timeMix += (targetMix - timeMix) * fadeK;

            if (timeMix > 0.0001f && regionStart >= 0.0)
            {
                const double el = regionElapsed;
                double delay = 1.0, rate = 1.0;
                float fade = 1.0f;
                switch (timePattern)
                {
                    case 1: delay = 1.0 + el * 0.5; rate = 0.5; break;                                  // half-time
                    case 2: delay = 1.0 + el * 2.0; rate = -1.0; break;                                 // reverse
                    case 3:                                                                             // tape stop
                    {
                        const double t = juce::jmin (el, regionLength);
                        delay = 1.0 + t * t / (2.0 * regionLength) + (el - t);
                        rate = 1.0 - t / regionLength;
                        fade = (float) juce::jlimit (0.0, 1.0, (1.0 - t / regionLength) * 8.0);
                        break;
                    }
                    default:                                                                            // repeat 1/16
                    {
                        const double slice = samplesPerBeat * 0.25;
                        delay = 1.0 + el - std::fmod (el, slice);
                        const double pos = std::fmod (el, slice);
                        fade = (float) juce::jmin (1.0, juce::jmin (pos, slice - pos) / (0.002 * sr));
                        break;
                    }
                }
                delay = juce::jlimit (1.0, maxDelay, delay);
                const float tl = record[0].read ((float) delay) * fade, tr = record[1].read ((float) delay) * fade;
                outL = inL + (tl - inL) * timeMix;
                outR = inR + (tr - inR) * timeMix;
                flow = (float) rate;
            }
            if (regionStart >= 0.0) regionElapsed += 1.0;
        }

        // Volume and pan lanes, scaled by the depth.
        const float gain = 1.0f - amount * (1.0f - gainState);
        const float pn = juce::jlimit (-1.0f, 1.0f, panState * amount);
        const float pl = pn > 0.0f ? 1.0f - pn : 1.0f, pr = pn < 0.0f ? 1.0f + pn : 1.0f;
        if (R != nullptr)
        {
            // Equal-ish power balance: what leaves one side partly folds into the other.
            const float l = outL * pl + outR * (1.0f - pr) * 0.5f;
            const float r = outR * pr + outL * (1.0f - pl) * 0.5f;
            L[i] = l * gain;
            R[i] = r * gain;
        }
        else
            L[i] = outL * gain;
    }

    if (! ctx.hostPlaying) internalPpq += (double) n * beatsPerSample;
    if (analysis != nullptr)
    {
        analysis->breakerGain.store (1.0f - amount * (1.0f - gainState));
        analysis->breakerPan.store (panState * amount);
        analysis->breakerFlow.store (timeMix > 0.5f ? flow : 1.0f);
    }
}

//==============================================================================
// Rebotes
//==============================================================================
namespace
{
    constexpr double rebotesGridBeats[] { 1.0, 0.5, 0.25, 0.125 };
    constexpr double rebotesSizeBeats[] { 0.0625, 0.125, 0.25, 0.5, 1.0 };
}

void Rebotes::bind (juce::AudioProcessorValueTreeState& s)
{
    grid = param (s, "rbt_grid"); size = param (s, "rbt_size"); bounce = param (s, "rbt_bounce"); fall = param (s, "rbt_fall");
    variety = param (s, "rbt_variety"); duck = param (s, "rbt_duck"); seed = param (s, "rbt_seed"); lock = param (s, "rbt_lock");
    events = { param (s, "rbt_ev_bounce"), param (s, "rbt_ev_stutter"), param (s, "rbt_ev_loop"),
               param (s, "rbt_ev_burst"), param (s, "rbt_ev_drop") };
}

void Rebotes::prepare (double sampleRate, int)
{
    sr = sampleRate;
    captureSize = (int) (sr * 12.0);
    for (auto& c : capture) c.assign ((size_t) captureSize, 0.0f);
    rng.seed ((juce::uint32) juce::Random::getSystemRandom().nextInt() | 1u);   // never the same twice
    reset();
}

void Rebotes::reset()
{
    for (auto& c : capture) std::fill (c.begin(), c.end(), 0.0f);
    for (auto& v : voices) v.active = false;
    written = 0;
    numHits = nextHit = 0;
    eventStart = eventEnd = -1;
    history.fill (-1);
    historyPos = 0;
    internalPpq = 0.0;
    lastGridIndex = std::numeric_limits<juce::int64>::min();
    duckState = 0.0f;
}

float Rebotes::readCapture (int ch, double absolutePos) const noexcept
{
    absolutePos = juce::jlimit ((double) (written - captureSize + 4), (double) (written - 2), absolutePos);
    const auto i = (juce::int64) std::floor (absolutePos);
    const float f = (float) (absolutePos - (double) i);
    const auto& c = capture[(size_t) ch];
    const float a = c[(size_t) (i % captureSize)], b = c[(size_t) ((i + 1) % captureSize)];
    return a + (b - a) * f;
}

void Rebotes::buildEvent (Kind kind, int slice, double spb)
{
    const float bounceAmt = load (bounce, 0.5f), fallAmt = load (fall, 0.5f), varietyAmt = load (variety, 0.6f);
    numHits = 0;
    nextHit = 0;
    auto add = [this] (int start, int len, float rate, float rateEnd, float gain, float pn, float cutoff)
    {
        if (numHits >= maxHits || len < 16) return;
        hits[(size_t) numHits++] = { start, len, rate, rateEnd, gain, pn, cutoff };
    };

    switch (kind)
    {
        case Kind::bounce:   // like a ball: the gaps shrink, each hit falls in level, tone and pitch
        {
            const int count = 5 + (int) (bounceAmt * 9.0f) + rng.below (3);
            const float ratio = 0.86f - bounceAmt * 0.3f;
            double gap = juce::jmax ((double) slice, spb * 0.25);
            double t = 0.0;
            float gain = 1.0f, cutoff = 18000.0f, rate = 1.0f, pn = rng.bipolar() * 0.3f;
            for (int h = 0; h < count; ++h)
            {
                add ((int) t, juce::jmin (slice, (int) gap), rate, rate, gain, pn, cutoff);
                t += gap;
                gap = juce::jmax (spb * 0.02, gap * ratio);
                gain *= 0.93f - fallAmt * 0.18f;
                cutoff *= 0.95f - fallAmt * 0.25f;
                rate *= std::pow (2.0f, -fallAmt * 0.5f / 12.0f);
                pn = juce::jlimit (-1.0f, 1.0f, -pn + rng.bipolar() * 0.25f * varietyAmt);
            }
            break;
        }
        case Kind::stutter:  // rapid repeats of the first part of the piece
        {
            const int div = rng.uniform() < 0.5f ? 2 : 4;
            const int part = juce::jmax (64, slice / div);
            const int count = 4 + rng.below (4 + (int) (bounceAmt * 8.0f));
            float gain = 1.0f;
            for (int h = 0; h < count; ++h)
            {
                add (h * part, part, 1.0f, 1.0f, gain, 0.0f, 18000.0f);
                gain *= 1.0f - fallAmt * 0.06f;
            }
            break;
        }
        case Kind::loop:     // the whole piece loops a few times, opening slightly wider every time
        {
            const int count = 2 + rng.below (3);
            for (int h = 0; h < count; ++h)
                add (h * slice, slice, 1.0f, 1.0f, 1.0f - (float) h * fallAmt * 0.12f, (h & 1 ? 1.0f : -1.0f) * 0.25f * (float) h, 18000.0f);
            break;
        }
        case Kind::burst:    // a spray of tiny hits scattered in pitch and space
        {
            const int part = juce::jmax (64, (int) (spb * 0.0625));
            const int count = 8 + rng.below (9);
            static constexpr float steps[] { -12.0f, -5.0f, 0.0f, 7.0f, 12.0f };
            for (int h = 0; h < count; ++h)
            {
                const float st = rng.uniform() < varietyAmt ? steps[rng.below (5)] : 0.0f;
                const float rate = std::pow (2.0f, st / 12.0f);
                add (h * part, juce::jmin (part, (int) ((float) slice / rate)), rate, rate,
                     0.8f * (1.0f - (float) h / (float) count * fallAmt * 0.7f), rng.bipolar(), 18000.0f * (0.4f + 0.6f * rng.uniform()));
            }
            break;
        }
        case Kind::drop:     // tape stop or reverse of the piece
        {
            if (rng.uniform() < 0.5f)
                add (0, slice * 2, 1.0f, 0.0f, 1.0f, 0.0f, 16000.0f);
            else
                add (0, slice, -1.0f, -1.0f, 1.0f, rng.bipolar() * 0.4f, 16000.0f);
            break;
        }
    }

    eventEnd = eventStart;
    for (int h = 0; h < numHits; ++h)
        eventEnd = juce::jmax (eventEnd, eventStart + hits[(size_t) h].start + hits[(size_t) h].length);
}

void Rebotes::trigger (const BlockContext& ctx, float chance, juce::int64 gridIndex)
{
    const bool locked = load (lock) > 0.5f;
    if (locked)   // the same dice at the same musical position, every play and every export
        rng.seed ((juce::uint32) juce::roundToInt (load (seed, 7.0f)) * 7919u + (juce::uint32) (gridIndex * 104729) + 1u);

    if (rng.uniform() >= chance) return;

    // Weighted choice of event: bounces are the base, variety brings in the others.
    const float varietyAmt = load (variety, 0.6f);
    float weights[5] { 1.0f, varietyAmt * 0.7f, varietyAmt * 0.5f, varietyAmt * 0.5f, varietyAmt * 0.4f };
    float total = 0.0f;
    for (int k = 0; k < 5; ++k) { if (load (events[(size_t) k], 1.0f) < 0.5f) weights[k] = 0.0f; total += weights[k]; }
    if (total <= 0.0f) return;

    const double spb = 60.0 / juce::jmax (20.0, ctx.bpm) * sr;
    const int sizeIdx = juce::jlimit (0, 4, (int) load (size, 2.0f));
    int kind = 0, variant = 0;
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        float r = rng.uniform() * total;
        for (kind = 0; kind < 4; ++kind) { r -= weights[kind]; if (r < 0.0f) break; }
        variant = rng.uniform() < varietyAmt * 0.5f ? rng.below (3) - 1 : 0;   // half, same or double size
        const int combo = kind * 8 + variant + 1;
        bool recent = false;
        if (! locked)
            for (int h = 0; h < 3; ++h)
                recent |= history[(size_t) ((historyPos - 1 - h + 8) % 8)] == combo;
        if (! recent) break;
    }
    history[(size_t) historyPos] = kind * 8 + variant + 1;
    historyPos = (historyPos + 1) % 8;

    const double beats = rebotesSizeBeats[sizeIdx] * std::pow (2.0, variant);
    const int slice = (int) juce::jlimit (64.0, sr * 2.0, beats * spb);
    if (written < slice + 8) return;

    eventStart = written;
    eventSource = written - slice;
    buildEvent ((Kind) kind, slice, spb);
}

void Rebotes::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext& ctx, float amount)
{
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    const double step = rebotesGridBeats[juce::jlimit (0, 3, (int) load (grid, 1.0f))];
    const double beatsPerSample = juce::jmax (20.0, ctx.bpm) / 60.0 / sr;
    const float duckAmt = load (duck, 0.7f);
    const float duckK = 1.0f - onePoleCoef (0.01, sr);
    const int edge = juce::jmax (16, (int) (sr * 0.002));   // 2 ms windows: no clicks on any hit

    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R != nullptr ? R[i] : inL;
        capture[0][(size_t) (written % captureSize)] = inL;
        capture[1][(size_t) (written % captureSize)] = inR;
        ++written;

        // Roll the dice on every grid step while no event is playing.
        const auto gridIndex = (juce::int64) std::floor (ppqAt (ctx, internalPpq, i, beatsPerSample) / step);
        if (gridIndex != lastGridIndex)
        {
            lastGridIndex = gridIndex;
            if (written >= eventEnd)
                trigger (ctx, amount, gridIndex);
        }

        // Start the hits whose time has come.
        while (nextHit < numHits && written - eventStart >= hits[(size_t) nextHit].start)
        {
            const auto& h = hits[(size_t) nextHit++];
            for (auto& v : voices)
            {
                if (v.active) continue;
                v.active = true;
                v.age = 0;
                v.length = h.length;
                v.rate = h.rate;
                v.rateStep = (h.rateEnd - h.rate) / (float) juce::jmax (1, h.length);
                v.pos = h.rate < 0.0f ? (double) (eventSource + juce::jmin ((juce::int64) h.length, eventStart - eventSource)) - 2.0
                                      : (double) eventSource;
                v.gain = h.gain;
                v.pan = h.pan;
                v.lpL.setCutoff (h.cutoff, sr); v.lpR.setCutoff (h.cutoff, sr);
                v.lpL.reset(); v.lpR.reset();
                if (analysis != nullptr)
                {
                    analysis->rebotesHits.fetch_add (1);
                    analysis->rebotesLastGain.store (h.gain);
                }
                break;
            }
        }

        float wl = 0.0f, wr = 0.0f;
        bool anyActive = false;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            anyActive = true;
            const float win = juce::jmin (1.0f, (float) juce::jmin (v.age, v.length - v.age) / (float) edge);
            const float pl = v.pan > 0.0f ? 1.0f - v.pan : 1.0f, pr = v.pan < 0.0f ? 1.0f + v.pan : 1.0f;
            wl += v.lpL.lowpass (readCapture (0, v.pos)) * win * v.gain * pl;
            wr += v.lpR.lowpass (readCapture (1, v.pos)) * win * v.gain * pr;
            v.pos += v.rate;
            v.rate += v.rateStep;
            if (++v.age >= v.length) v.active = false;
        }

        duckState += ((anyActive ? 1.0f : 0.0f) - duckState) * duckK;
        const float dryGain = 1.0f - duckAmt * duckState;
        L[i] = inL * dryGain + wl;
        if (R != nullptr) R[i] = inR * dryGain + wr;
    }

    if (! ctx.hostPlaying) internalPpq += (double) n * beatsPerSample;
}

} // namespace md::fx
