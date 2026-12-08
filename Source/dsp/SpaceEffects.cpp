// Space group: Delay, Reverb (FDN) and Sparkless (granular engine).

#include "Effects.h"

namespace md::fx
{

using namespace md::dsp;

namespace
{
    /** Soft limit used inside feedback loops: transparent below ~1, never lets a loop run away. */
    inline float loopGuard (float x) noexcept
    {
        const float a = std::abs (x);
        return a < 1.0f ? x : std::copysign (1.0f + std::tanh (a - 1.0f) * 0.5f, x);
    }

    inline void stereoPointers (juce::AudioBuffer<float>& b, float*& l, float*& r) noexcept
    {
        l = b.getWritePointer (0);
        r = b.getNumChannels() > 1 ? b.getWritePointer (1) : nullptr;
    }
}

//==============================================================================
// Delay
//==============================================================================
void Delay::bind (juce::AudioProcessorValueTreeState& s)
{
    time = param (s, "dly_time"); feedback = param (s, "dly_feedback"); mode = param (s, "dly_mode");
    hp = param (s, "dly_hp"); lp = param (s, "dly_lp"); sync = param (s, "dly_sync"); msTime = param (s, "dly_ms");
    duck = param (s, "dly_duck"); mod = param (s, "dly_mod"); width = param (s, "dly_width"); freeze = param (s, "dly_freeze");
}

void Delay::prepare (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& l : line) l.setMaxDelay ((int) (sr * 6.5));
    constexpr float diffuserMsTable[2][4] { { 3.1f, 4.7f, 7.3f, 11.3f }, { 3.7f, 5.3f, 8.1f, 12.7f } };
    for (int ch = 0; ch < 2; ++ch)
        for (int k = 0; k < 4; ++k)
        {
            diffusers[(size_t) ch][(size_t) k].d.setMaxDelay ((int) (sr * 0.02) + 8);
            diffusers[(size_t) ch][(size_t) k].delay = diffuserMsTable[ch][k] * 0.001f * (float) sr;
        }
    for (auto& h : tapeLoop) h.set (0.35, 0.5, 0.6, sr);
    env.prepare (sr, 0.005, 0.25);
    drift.prepare (sr, 0.35f);
    rng.seed (0x51A7u);
    reset();
}

void Delay::reset()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        line[(size_t) ch].reset(); loopHp[(size_t) ch].reset(); loopLp[(size_t) ch].reset(); lofiBand[(size_t) ch].reset();
        fb[(size_t) ch] = hold[(size_t) ch] = holdCount[(size_t) ch] = 0.0f;
        for (auto* f : { &bbdAa1, &bbdAa2, &bbdRec1, &bbdRec2 }) (*f)[(size_t) ch].reset();
        tapeLoop[(size_t) ch].reset();
        bbdHold[(size_t) ch] = bbdPhase[(size_t) ch] = bbdEnvIn[(size_t) ch] = bbdEnvOut[(size_t) ch] = 0.0f;
        for (auto& d : diffusers[(size_t) ch]) d.d.reset();
    }
    lastBbdCut = -1.0f;
    env.reset();
    delaySamples = 0.0f;
    lastHp = lastLp = -1.0f;
}

void Delay::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext& ctx, float amount)
{
    float *L, *R;
    stereoPointers (buffer, L, R);

    const bool synced = load (sync, 1.0f) > 0.5f;
    const double seconds = synced ? divisionBeats ((int) load (time, 9.0f)) * 60.0 / juce::jmax (20.0, ctx.bpm)
                                  : load (msTime, 350.0f) * 0.001;
    const float maxDelay = (float) line[0].capacity() - 8.0f;
    const float target = juce::jlimit (16.0f, maxDelay, (float) (seconds * sr));
    if (delaySamples <= 0.0f) delaySamples = target;

    const int m = (int) load (mode, 1.0f);
    const bool frozen = load (freeze) > 0.5f;
    const float fbGain = frozen ? 1.0f : load (feedback, 0.4f);
    const float inGain = frozen ? 0.0f : 1.0f;
    const float duckAmt = load (duck, 0.3f);
    const float modAmt = load (mod, 0.2f);
    const float w = load (width, 1.0f);

    const float hpHz = load (hp, 150.0f), lpHz = m == 3 ? juce::jmin (load (lp, 7000.0f), 3200.0f) : load (lp, 7000.0f);
    if (! juce::exactlyEqual (hpHz, lastHp) || ! juce::exactlyEqual (lpHz, lastLp))
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            loopHp[(size_t) ch].set (Biquad::Type::highpass, sr, hpHz, 0.707);
            loopLp[(size_t) ch].set (Biquad::Type::lowpass, sr, lpHz, 0.707);
            lofiBand[(size_t) ch].set (Biquad::Type::bandpass, sr, 950.0, 0.55);
        }
        lastHp = hpHz; lastLp = lpHz;
    }

    // BBD: a 4096-stage chip clocked so its delay is the echo time. The clock sets the bandwidth (the chip
    // samples at f_clk / 2) and the anti-alias / reconstruction filters follow it: long echoes get darker.
    constexpr float bbdStages = 4096.0f;
    const float bbdRate = bbdStages / (2.0f * juce::jmax (0.002f, delaySamples / (float) sr));     // samples per second
    const float bbdCut = juce::jlimit (900.0f, 14000.0f, 0.42f * bbdRate * 0.5f);
    if (m == 4 && std::abs (bbdCut - lastBbdCut) > 20.0f)
    {
        lastBbdCut = bbdCut;
        for (int ch = 0; ch < 2; ++ch)
        {
            bbdAa1[(size_t) ch].set (Biquad::Type::lowpass, sr, bbdCut, 0.54);
            bbdAa2[(size_t) ch].set (Biquad::Type::lowpass, sr, bbdCut, 1.31);
            bbdRec1[(size_t) ch].set (Biquad::Type::lowpass, sr, bbdCut, 0.54);
            bbdRec2[(size_t) ch].set (Biquad::Type::lowpass, sr, bbdCut, 1.31);
        }
    }
    const float bbdStep = juce::jmin (1.0f, bbdRate / (float) sr);
    const float envCoef = onePoleCoef (0.012, sr);

    // Tape mode glides the time like a real tape delay (pitch bends); the others glide faster.
    const float glide = 1.0f - onePoleCoef (m == 1 ? 0.25 : 0.06, sr);
    const float lfoInc = twoPi * (m == 1 ? 0.55f : 0.4f) / (float) sr;
    const float modDepth = modAmt * (float) sr * (m == 1 ? 0.0025f : 0.0012f);
    const int holdLen = 1 + (int) (sr / 11025.0);   // lo-fi: ~11 kHz sample-and-hold
    float energy = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R != nullptr ? R[i] : inL;
        env.process (juce::jmax (std::abs (inL), std::abs (inR)));
        delaySamples += (target - delaySamples) * glide;

        lfo += lfoInc;
        if (lfo > twoPi) lfo -= twoPi;
        const float wob = std::sin (lfo) * 0.7f + drift.next (rng) * 0.3f;
        const float dl = juce::jlimit (2.0f, maxDelay, delaySamples + wob * modDepth);
        const float dr = juce::jlimit (2.0f, maxDelay, delaySamples - wob * modDepth * 0.8f);

        float echoL = line[0].read (dl), echoR = line[1].read (dr);

        if (m == 4)
        {
            // BBD read side: the chip's sample and hold, reconstruction filter, then the expander (1:2).
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto c = (size_t) ch;
                float& e = ch == 0 ? echoL : echoR;
                bbdPhase[c] += bbdStep;
                if (bbdPhase[c] >= 1.0f) { bbdPhase[c] -= 1.0f; bbdHold[c] = e; }
                float y = bbdRec2[c].process (bbdRec1[c].process (bbdHold[c]));
                const float level = std::abs (y);
                bbdEnvOut[c] = level + (bbdEnvOut[c] - level) * envCoef;
                y *= juce::jlimit (0.05f, 32.0f, bbdEnvOut[c] * 16.0f);     // 0.25 sqrt(L) in -> L out: unity overall
                y += 0.0006f * std::sin (twoPi * bbdPhase[c]) + rng.bipolar() * 0.0004f;      // clock whine and compander hiss
                e = y;
            }
        }

        // The feedback path colours each repeat.
        float xL = echoL, xR = echoR;
        if (! frozen)
        {
            xL = loopLp[0].process (loopHp[0].process (xL));
            xR = loopLp[1].process (loopHp[1].process (xR));
            if (m == 1)
            {
                // Tape echo: each pass goes through the tape's magnetisation again.
                xL = tapeLoop[0].process ((double) xL * 1.4) * 0.78f;
                xR = tapeLoop[1].process ((double) xR * 1.4) * 0.78f;
            }
            else if (m == 5)
            {
                // Diffuse: every repeat passes four allpass diffusers and melts further into a cloud.
                for (int ch = 0; ch < 2; ++ch)
                {
                    float& x = ch == 0 ? xL : xR;
                    for (auto& d : diffusers[(size_t) ch])
                    {
                        const float delayed = d.d.read (d.delay + wob * 3.0f);
                        const float v = x - 0.62f * delayed;
                        d.d.push (v);
                        x = delayed + 0.62f * v;
                    }
                }
            }
            else if (m == 3)
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    float& x = ch == 0 ? xL : xR;
                    if (holdCount[(size_t) ch] <= 0.0f) { hold[(size_t) ch] = std::round (x * 48.0f) / 48.0f; holdCount[(size_t) ch] = (float) holdLen; }
                    holdCount[(size_t) ch] -= 1.0f;
                    x = lofiBand[(size_t) ch].process (hold[(size_t) ch]) * 1.6f;
                }
            }
        }
        fb[0] = xL; fb[1] = xR;

        float writeL, writeR;
        if (m == 2)   // ping-pong: the input enters on the left, every repeat crosses sides
        {
            writeL = (inL + inR) * 0.5f * inGain + fbGain * xR;
            writeR = fbGain * xL;
        }
        else
        {
            writeL = inL * inGain + fbGain * xL;
            writeR = inR * inGain + fbGain * xR;
        }
        if (m == 4)
        {
            // BBD write side: anti-alias filter, compressor (2:1), then the chip clips softly.
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto c = (size_t) ch;
                float& v = ch == 0 ? writeL : writeR;
                v = bbdAa2[c].process (bbdAa1[c].process (v));
                const float level = std::abs (v);
                bbdEnvIn[c] = level + (bbdEnvIn[c] - level) * envCoef;
                v *= 1.0f / std::sqrt (juce::jmax (0.0039f, bbdEnvIn[c] * 4.0f)) * 0.5f;
                v = std::tanh (v * 1.2f) / 1.2f;
            }
        }
        line[0].push (loopGuard (writeL));
        line[1].push (loopGuard (writeR));

        // Width on the echoes only, then ducking under the dry signal.
        const float mid = (echoL + echoR) * 0.5f, side = (echoL - echoR) * 0.5f * w;
        const float duckGain = 1.0f - duckAmt * clamp01 (env.value * 4.0f);
        echoL = (mid + side) * duckGain;
        echoR = (mid - side) * duckGain;
        energy += echoL * echoL + echoR * echoR;

        L[i] = inL + echoL * amount;
        if (R != nullptr) R[i] = inR + echoR * amount;
    }

    if (analysis != nullptr && n > 0)
        analysis->delayEcho.store (std::sqrt (energy / (float) (2 * n)) * amount);
}

//==============================================================================
// Reverb
//==============================================================================
namespace
{
    constexpr float fdnBaseMs[16] { 23.3f, 27.1f, 31.7f, 34.9f, 37.1f, 41.9f, 44.3f, 47.3f,
                                    51.1f, 53.9f, 58.3f, 61.3f, 64.7f, 67.9f, 71.3f, 73.7f };
    constexpr float diffuserMs[2][4] { { 4.71f, 3.59f, 2.53f, 1.69f }, { 4.37f, 3.83f, 2.29f, 1.87f } };
    constexpr float modeScale[4] { 0.6f, 0.85f, 1.4f, 2.0f };      // room, plate, hall, cloud
    constexpr float modeDiffusion[4] { 0.55f, 0.72f, 0.62f, 0.7f };
    constexpr float modeMod[4] { 0.4f, 0.6f, 1.0f, 2.2f };
    constexpr float modeEarly[4] { 0.9f, 0.25f, 0.6f, 0.15f };      // how much early reflections each mode has

    /** Decay scale for the convolution engine: size 0.6 (default) keeps the space as rendered. */
    inline float convScale (float size) noexcept { return 0.4f + juce::jlimit (0.0f, 1.0f, size); }
    inline int convKey (int spaceIndex, float scale) noexcept { return spaceIndex * 64 + juce::jlimit (0, 63, juce::roundToInt ((scale - 0.4f) * 40.0f)); }
    constexpr float convGain = 0.8f;      // matches the algorithmic engine's level on broadband material
}

Reverb::Reverb()
    : irLoader ("Magic Dealr IR loader", [] (int key, juce::AudioBuffer<float>& out, double& rate)
      {
          const int index = key / 64;
          const float scale = 0.4f + (float) (key % 64) / 40.0f;
          if (! library::readStereo (library::impulseFile (index), out, rate)) return false;

          // Decay reshaping: multiply by exp(-6.91 t (1/(T s) - 1/T)); energy kept so the level stays.
          const double t60 = library::impulseDecay (index);
          const double k = 6.907755 * (1.0 / (t60 * scale) - 1.0 / t60);
          if (std::abs (k) > 1.0e-4)
          {
              double before = 0.0, after = 0.0;
              int lastAudible = 0;
              for (int ch = 0; ch < out.getNumChannels(); ++ch)
              {
                  float* x = out.getWritePointer (ch);
                  for (int i = 0; i < out.getNumSamples(); ++i)
                  {
                      before += (double) x[i] * x[i];
                      const double g = juce::jmin (16.0, std::exp (-k * i / rate));
                      x[i] = (float) (x[i] * g);
                      after += (double) x[i] * x[i];
                      if (std::abs (x[i]) > 3.0e-5f) lastAudible = juce::jmax (lastAudible, i);
                  }
              }
              if (after > 0.0) out.applyGain ((float) std::sqrt (before / after));
              const int keep = juce::jmin (out.getNumSamples(), lastAudible + (int) (0.05 * rate));
              if (keep > 64 && keep < out.getNumSamples()) out.setSize (2, keep, true, true, false);
          }
          return true;
      })
{
}

void Reverb::bind (juce::AudioProcessorValueTreeState& s)
{
    mode = param (s, "rev_mode"); size = param (s, "rev_size"); decay = param (s, "rev_decay"); predelay = param (s, "rev_predelay");
    damp = param (s, "rev_damp"); mod = param (s, "rev_mod"); lowCut = param (s, "rev_lowcut"); width = param (s, "rev_width");
    duck = param (s, "rev_duck"); freeze = param (s, "rev_freeze"); engine = param (s, "rev_engine"); space = param (s, "rev_space");
}

void Reverb::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);
    const float maxScale = 2.0f * 1.6f;
    for (auto& l : fdn) l.setMaxDelay ((int) (sr * (73.7 * maxScale + 8.0) * 0.001) + 64);
    for (auto& ch : diffusion)
        for (auto& a : ch) a.d.setMaxDelay ((int) (sr * 0.03) + 8);
    for (auto& p : pre) p.setMaxDelay ((int) (sr * 0.40) + 8);
    env.prepare (sr, 0.005, 0.3);
    sizeSmooth.reset (sr / 64.0, 0.25);   // advanced once per 64-sample sub-block

    dsp::Rng r;
    r.seed (0xFD17u);
    for (int i = 0; i < lines; ++i)
    {
        lfoPhase[(size_t) i] = r.uniform() * twoPi;
        lfoRate[(size_t) i] = 0.11f + 0.8f * r.uniform();
    }
    for (int ch = 0; ch < 2; ++ch)
        for (int k = 0; k < earlyTaps; ++k)
        {
            earlyTime[(size_t) ch][(size_t) k] = 0.004f + 0.006f * (float) k + 0.004f * r.uniform();
            earlyGain[(size_t) ch][(size_t) k] = (0.55f - 0.07f * (float) k) * (r.uniform() > 0.5f ? 1.0f : -1.0f);
        }

    preBuffer.setSize (2, maxBlock);
    earlyBuffer.setSize (2, maxBlock);
    convBuffer.setSize (2, maxBlock);
    convolution.prepare ({ sr, (juce::uint32) maxBlock, 2 });
    if (library::available()) irLoader.start();
    reset();
}

void Reverb::reset()
{
    for (auto& l : fdn) l.reset();
    for (auto& d : damping) d.reset();
    for (auto& ch : diffusion) for (auto& a : ch) a.d.reset();
    for (auto& p : pre) p.reset();
    for (auto& f : inputHp) f.reset();
    for (auto& f : outputHp) f.reset();
    for (auto& f : convDamp) f.reset();
    env.reset();
    convolution.reset();
    sizeSmooth.setCurrentAndTargetValue (-1.0f);
    freezeMix = 0.0f;
}

void Reverb::fdnTick (float inL, float inR, bool frozen, float& outL, float& outR) noexcept
{
    // Modulated reads, damping, RT60 gain, Householder feedback.
    float y[lines];
    float sum = 0.0f;
    for (int i = 0; i < lines; ++i)
    {
        lfoPhase[(size_t) i] += twoPi * lfoRate[(size_t) i] / (float) sr;
        if (lfoPhase[(size_t) i] > twoPi) lfoPhase[(size_t) i] -= twoPi;
        float v = fdn[(size_t) i].read (lengths[(size_t) i] + modDepthNow * (1.0f + std::sin (lfoPhase[(size_t) i])));
        if (! frozen) v = damping[(size_t) i].lowpass (v);
        y[i] = v * (frozen ? 1.0f : gains[(size_t) i]);
        sum += y[i];
    }
    sum *= 2.0f / (float) lines;
    for (int i = 0; i < lines; ++i)
        fdn[(size_t) i].push (loopGuard (y[i] - sum + ((i & 1) ? inR : inL)));

    float l = 0.0f, r = 0.0f;
    for (int i = 0; i < lines; i += 4)
    {
        l += y[i] - y[i + 2];
        r += y[i + 1] - y[i + 3];
    }
    outL = l * 0.42f;
    outR = r * 0.42f;
}

void Reverb::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext&, float amount)
{
    float *L, *R;
    stereoPointers (buffer, L, R);
    n = juce::jmin (n, maxBlock);

    modeNow = juce::jlimit (0, 3, (int) load (mode, 2.0f));
    const int m = modeNow;
    const bool frozen = load (freeze) > 0.5f;
    const float rt60 = load (decay, 2.5f) * (m == 3 ? 1.5f : 1.0f);
    const float sizeParam = load (size, 0.6f);
    const float sizeTarget = modeScale[m] * (0.4f + 1.2f * sizeParam);
    if (sizeSmooth.getCurrentValue() < 0.0f) sizeSmooth.setCurrentAndTargetValue (sizeTarget);
    sizeSmooth.setTargetValue (sizeTarget);

    // Convolution engine: ask for the space (and its decay scale); swap it in when it is ready.
    const bool wantConv = load (engine) > 0.5f && library::available();
    if (wantConv)
    {
        const int spaceIndex = juce::jlimit (0, library::numImpulseResponses - 1, (int) load (space));
        irLoader.request (convKey (spaceIndex, convScale (sizeParam)));
        int key = -1;
        double rate = 48000.0;
        if (irLoader.collect (pendingIr, key, rate))
        {
            convolution.loadImpulseResponse (std::move (pendingIr), rate, juce::dsp::Convolution::Stereo::yes,
                                             juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
            convHasIr = true;
        }
    }
    convActive = wantConv && convHasIr;
    const float engineTarget = convActive ? 1.0f : 0.0f;
    const float engineStep = 1.0f / (0.05f * (float) sr);
    const float freezeStep = 1.0f / (0.08f * (float) sr);

    const float dampAmt = std::pow (load (damp, 0.4f), 0.7f);
    const float dampHz = lerp (m == 1 ? 19000.0f : 16000.0f, 1400.0f, dampAmt);
    for (auto& d : damping) d.setCutoff (dampHz, sr);
    for (auto& d : convDamp) d.setCutoff (lerp (20000.0f, 1800.0f, dampAmt), sr);
    const float cut = load (lowCut, 120.0f);
    for (int ch = 0; ch < 2; ++ch) { inputHp[(size_t) ch].setCutoff (cut, sr); outputHp[(size_t) ch].setCutoff (cut * 0.7f, sr); }

    diffusionG = modeDiffusion[m];
    for (int ch = 0; ch < 2; ++ch)
        for (int k = 0; k < diffusers; ++k)
            diffusion[(size_t) ch][(size_t) k].delay = diffuserMs[ch][k] * (m == 3 ? 2.2f : 1.0f) * (float) sr * 0.001f;

    const float preSamples = juce::jmax (1.0f, load (predelay, 20.0f) * 0.001f * (float) sr);
    modDepthNow = load (mod, 0.3f) * modeMod[m] * 8.0f * (float) (sr / 48000.0);
    const float duckAmt = load (duck);
    const float w = load (width, 1.0f);
    const float earlyAmt = modeEarly[m] * 0.5f;
    float energy = 0.0f;

    // Pass 1: low cut and pre-delay; the convolution runs on the whole block at once.
    for (int s = 0; s < n; ++s)
    {
        const float inL = L[s], inR = R != nullptr ? R[s] : inL;
        env.process (juce::jmax (std::abs (inL), std::abs (inR)));
        const float x[2] { inputHp[0].highpass (inL), inputHp[1].highpass (inR) };
        const float scaleNow = juce::jmax (0.1f, sizeSmooth.getCurrentValue());
        for (int ch = 0; ch < 2; ++ch)
        {
            auto& line = pre[(size_t) ch];
            line.push (x[ch]);
            preBuffer.setSample (ch, s, line.read (preSamples));
            float early = 0.0f;
            for (int k = 0; k < earlyTaps; ++k)
                early += line.read (preSamples + earlyTime[(size_t) ch][(size_t) k] * scaleNow * (float) sr) * earlyGain[(size_t) ch][(size_t) k];
            earlyBuffer.setSample (ch, s, early);
        }
    }
    const bool runConv = convActive || engineMix > 0.0f;
    if (runConv)
    {
        for (int ch = 0; ch < 2; ++ch) convBuffer.copyFrom (ch, 0, preBuffer, ch, 0, n);
        juce::dsp::AudioBlock<float> block (convBuffer.getArrayOfWritePointers(), 2, 0, (size_t) n);
        convolution.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    // Pass 2: the algorithmic engine (or, under convolution, the FDN that captures the tail for freeze).
    for (int start = 0; start < n; start += 64)
    {
        const int end = juce::jmin (n, start + 64);
        const float scale = sizeSmooth.getNextValue();
        for (int i = 0; i < lines; ++i)
        {
            const float len = fdnBaseMs[i] * scale * (float) sr * 0.001f;
            lengths[(size_t) i] = len;
            gains[(size_t) i] = std::pow (10.0f, -3.0f * len / (rt60 * (float) sr));
        }

        for (int s = start; s < end; ++s)
        {
            engineMix += juce::jlimit (-engineStep, engineStep, engineTarget - engineMix);
            freezeMix += juce::jlimit (-freezeStep, freezeStep, (frozen && convActive ? 1.0f : 0.0f) - freezeMix);
            const float pl = preBuffer.getSample (0, s), pr = preBuffer.getSample (1, s);

            // Algorithmic: early reflections, four allpass diffusers per side, FDN.
            float algL = 0.0f, algR = 0.0f, convL = 0.0f, convR = 0.0f;
            if (engineMix < 1.0f)
            {
                float x[2] { pl, pr };
                const float early[2] { earlyBuffer.getSample (0, s), earlyBuffer.getSample (1, s) };
                for (int ch = 0; ch < 2; ++ch)
                {
                    float v = x[ch];
                    for (auto& a : diffusion[(size_t) ch])
                    {
                        const float delayed = a.d.readInt ((int) a.delay);
                        const float wv = v - diffusionG * delayed;
                        a.d.push (wv);
                        v = delayed + diffusionG * wv;
                    }
                    x[ch] = v * (frozen ? 0.0f : 0.3f);
                }
                fdnTick (x[0], x[1], frozen, algL, algR);
                algL += early[0] * earlyAmt;
                algR += early[1] * earlyAmt;
            }
            if (engineMix > 0.0f)
            {
                convL = convDamp[0].lowpass (convBuffer.getSample (0, s) * convGain);
                convR = convDamp[1].lowpass (convBuffer.getSample (1, s) * convGain);
                if (engineMix >= 1.0f)
                {
                    // Freeze under convolution: the FDN keeps a copy of the tail and holds it when frozen.
                    float fl, fr;
                    const bool hold = freezeMix > 0.0f && frozen;
                    fdnTick (hold ? 0.0f : convL * 0.25f, hold ? 0.0f : convR * 0.25f, hold, fl, fr);
                    convL = lerp (convL, fl * 2.2f, freezeMix);
                    convR = lerp (convR, fr * 2.2f, freezeMix);
                }
            }

            float wl = outputHp[0].highpass (lerp (algL, convL, engineMix));
            float wr = outputHp[1].highpass (lerp (algR, convR, engineMix));
            const float mid = (wl + wr) * 0.5f, side = (wl - wr) * 0.5f * w;
            const float duckGain = 1.0f - duckAmt * clamp01 (env.value * 4.0f);
            wl = (mid + side) * duckGain;
            wr = (mid - side) * duckGain;
            energy += wl * wl + wr * wr;

            const float inL = L[s], inR = R != nullptr ? R[s] : inL;
            L[s] = inL + wl * amount;
            if (R != nullptr) R[s] = inR + wr * amount;
        }
    }

    if (analysis != nullptr && n > 0)
        analysis->reverbLevel.store (std::sqrt (energy / (float) (2 * n)) * amount);
}

//==============================================================================
// Sparkless (granular)
//==============================================================================
void Sparkless::bind (juce::AudioProcessorValueTreeState& s)
{
    grainSize = param (s, "spk_grain"); density = param (s, "spk_density"); pitch = param (s, "spk_pitch");
    spray = param (s, "spk_spray"); position = param (s, "spk_position"); pitchRand = param (s, "spk_pitchrand");
    reverse = param (s, "spk_reverse"); spread = param (s, "spk_spread"); feedback = param (s, "spk_feedback");
    freeze = param (s, "spk_freeze"); sync = param (s, "spk_sync");
}

void Sparkless::prepare (double sampleRate, int)
{
    sr = sampleRate;
    bufferSize = (int) (sr * 4.0);
    for (auto& lv : levels) for (auto& b : lv) b.assign ((size_t) bufferSize, 0.0f);
    for (int ch = 0; ch < 2; ++ch)
    {
        // 4th-order low-passes (two biquads each) at 0.45 and 0.225 of Nyquist.
        mipFilters[0][(size_t) ch].set (Biquad::Type::lowpass, sr, sr * 0.225, 0.54);
        mipFilters[1][(size_t) ch].set (Biquad::Type::lowpass, sr, sr * 0.225, 1.31);
        mipFilters[2][(size_t) ch].set (Biquad::Type::lowpass, sr, sr * 0.1125, 0.54);
        mipFilters[3][(size_t) ch].set (Biquad::Type::lowpass, sr, sr * 0.1125, 1.31);
    }
    window.resize (2049);
    for (size_t i = 0; i < window.size(); ++i)
        window[i] = 0.5f - 0.5f * std::cos (twoPi * (float) i / 2048.0f);
    for (auto& d : dc) d.prepare (sr);
    rng.seed (0x5A4Bu);
    reset();
}

void Sparkless::reset()
{
    for (auto& lv : levels) for (auto& b : lv) std::fill (b.begin(), b.end(), 0.0f);
    for (auto& fs : mipFilters) for (auto& f : fs) f.reset();
    for (auto& g : grains) g.active = false;
    for (auto& d : dc) d.reset();
    writePos = 0;
    untilNext = 0.0;
    lastGridIndex = -1.0;
    lastOutL = lastOutR = 0.0f;
}

float Sparkless::readBuffer (int ch, double pos, int level) const noexcept
{
    const auto& b = levels[(size_t) level][(size_t) ch];
    const int i = (int) std::floor (pos);
    const float f = (float) (pos - (double) i);
    auto at = [&] (int k) { k %= bufferSize; if (k < 0) k += bufferSize; return b[(size_t) k]; };
    const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

void Sparkless::spawn (const BlockContext&, float sizeMs, float sprayAmt, float positionMs, int semis,
                       float randChance, float reverseChance, float spreadAmt)
{
    Grain* g = nullptr;
    for (auto& candidate : grains)
        if (! candidate.active) { g = &candidate; break; }
    if (g == nullptr) return;

    static constexpr int intervals[] { -12, 0, 7, 12, 19, 24 };
    float st = (float) semis;
    if (rng.uniform() < randChance) st += (float) intervals[rng.below ((int) std::size (intervals))];
    st += rng.bipolar() * sprayAmt * 0.12f;                    // a few cents of shimmer
    const bool rev = rng.uniform() < reverseChance;
    const float rate = std::pow (2.0f, juce::jlimit (-36.0f, 36.0f, st) / 12.0f) * (rev ? -1.0f : 1.0f);

    const int length = juce::jmax (32, (int) (sizeMs * 0.001f * (float) sr * (1.0f + rng.bipolar() * sprayAmt * 0.3f)));
    // Where the grain starts reading: behind the write head by "position" plus spray, and never so close
    // that a faster-than-real-time grain overtakes the write head.
    const double guard = (double) length * juce::jmax (0.0f, std::abs (rate) - (rev ? 0.0f : 1.0f)) + 64.0;
    double back = positionMs * 0.001 * sr + (double) rng.uniform() * sprayAmt * sr * 0.5;
    if (! rev) back = juce::jmax (back, guard);
    back = juce::jmin (back, (double) bufferSize - (double) length * std::abs (rate) - 128.0);
    back = juce::jmax (back, rev ? 64.0 : guard);

    double startPos = (double) writePos - back;
    while (startPos < 0.0) startPos += bufferSize;

    const float pan = juce::jlimit (-1.0f, 1.0f, rng.bipolar() * spreadAmt);
    const float angle = (pan + 1.0f) * pi * 0.25f;

    g->active = true;
    g->pos = startPos;
    g->rate = rate;
    g->age = 0;
    g->length = length;
    const float speed = std::abs (rate);
    g->level = speed > 2.05f ? 2 : (speed > 1.03f ? 1 : 0);
    g->gainL = std::cos (angle) * juce::MathConstants<float>::sqrt2;
    g->gainR = std::sin (angle) * juce::MathConstants<float>::sqrt2;
}

void Sparkless::process (juce::AudioBuffer<float>& buffer_, int n, const BlockContext& ctx, float amount)
{
    float *L, *R;
    stereoPointers (buffer_, L, R);

    const float sizeMs = load (grainSize, 90.0f), dens = juce::jmax (0.5f, load (density, 18.0f));
    const int semis = (int) load (pitch, 12.0f);
    const float sprayAmt = load (spray, 0.4f), posMs = load (position, 150.0f), randChance = load (pitchRand, 0.3f);
    const float revChance = load (reverse, 0.2f), spreadAmt = load (spread, 0.8f);
    const bool frozen = load (freeze) > 0.5f;
    const float fbAmt = frozen ? 0.0f : load (feedback, 0.2f);
    const bool synced = load (sync) > 0.5f;

    // Tempo grid: the step (1/16, 1/32 or 1/64) closest to the requested density.
    const double beatSeconds = 60.0 / juce::jmax (20.0, ctx.bpm);
    double stepBeats = 0.25;
    while (stepBeats > 0.0625 && (stepBeats * 0.5) * beatSeconds >= 1.0 / dens) stepBeats *= 0.5;
    const double beatsPerSample = 1.0 / (beatSeconds * sr);
    const bool gridFromHost = synced && ctx.hostPlaying;

    const float overlap = dens * sizeMs * 0.001f;
    const float norm = 1.0f / std::sqrt (juce::jmax (1.0f, overlap));
    const float winScale = 2048.0f;

    int active = 0;
    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R != nullptr ? R[i] : inL;

        if (! frozen)
        {
            const float w[2] { inL + std::tanh (lastOutL * fbAmt), inR + std::tanh (lastOutR * fbAmt) };
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto c = (size_t) ch;
                levels[0][c][(size_t) writePos] = w[ch];
                levels[1][c][(size_t) writePos] = mipFilters[1][c].process (mipFilters[0][c].process (w[ch]));
                levels[2][c][(size_t) writePos] = mipFilters[3][c].process (mipFilters[2][c].process (levels[1][c][(size_t) writePos]));
            }
            writePos = (writePos + 1) % bufferSize;
        }

        // Scheduler
        if (gridFromHost)
        {
            const double idx = std::floor ((ctx.ppqPosition + (double) i * beatsPerSample) / stepBeats);
            if (! juce::exactlyEqual (idx, lastGridIndex))
            {
                lastGridIndex = idx;
                spawn (ctx, sizeMs, sprayAmt, posMs, semis, randChance, revChance, spreadAmt);
            }
        }
        else if ((untilNext -= 1.0) <= 0.0)
        {
            spawn (ctx, sizeMs, sprayAmt, posMs, semis, randChance, revChance, spreadAmt);
            if (synced)
                untilNext = stepBeats * beatSeconds * sr;
            else
                untilNext = sr / dens * (1.0 + (double) rng.bipolar() * sprayAmt * 0.6);
            untilNext = juce::jmax (8.0, untilNext);
        }

        float outL = 0.0f, outR = 0.0f;
        for (auto& g : grains)
        {
            if (! g.active) continue;
            const float w = window[(size_t) juce::jlimit (0, 2048, (int) ((float) g.age * winScale / (float) g.length))];
            outL += readBuffer (0, g.pos, g.level) * w * g.gainL;
            outR += readBuffer (1, g.pos, g.level) * w * g.gainR;
            g.pos += g.rate;
            if (g.pos >= bufferSize) g.pos -= bufferSize;
            else if (g.pos < 0.0) g.pos += bufferSize;
            if (++g.age >= g.length) g.active = false;
        }

        outL = dc[0].process (outL * norm);
        outR = dc[1].process (outR * norm);
        lastOutL = outL; lastOutR = outR;

        L[i] = inL + outL * amount * 1.4f;
        if (R != nullptr) R[i] = inR + outR * amount * 1.4f;
    }

    for (auto& g : grains) active += g.active ? 1 : 0;
    if (analysis != nullptr) analysis->activeGrains.store (active);
}

} // namespace md::fx
