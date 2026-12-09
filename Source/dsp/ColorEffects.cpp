// Color group (+ Wider): Saturation, Tape+Noise, Enhancer, Wider.

#include "Effects.h"

namespace md::fx
{

using namespace md::dsp;

//==============================================================================
// Saturation
//==============================================================================
void Saturation::bind (juce::AudioProcessorValueTreeState& s)
{
    mode = param (s, "sat_mode"); tone = param (s, "sat_tone"); bias = param (s, "sat_bias");
    lowCut = param (s, "sat_lowcut"); autoGain = param (s, "sat_autogain");
}

void Saturation::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    // 8x, linear-phase FIR half-band filters (maximum quality), integer latency so the dry stays aligned.
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 3, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    oversampler->initProcessing ((size_t) maxBlockSize);
    for (auto& d : dc) d.prepare (sr);
    for (int ch = 0; ch < 2; ++ch)
    {
        emphasis[(size_t) ch].set (Biquad::Type::highShelf, sr, 2500.0, 0.6, 4.0);
        deemphasis[(size_t) ch].set (Biquad::Type::highShelf, sr, 2500.0, 0.6, -4.0);
    }
    const double osRate = sr * 8.0;
    cathodeAtt = onePoleCoef (0.004, osRate);    // the cathode capacitor charges fast...
    cathodeRel = onePoleCoef (0.090, osRate);    // ...and lets go slowly
    inEnv.prepare (sr, 0.03, 0.35);
    outEnv.prepare (sr, 0.03, 0.35);
    drive.reset (sr, 0.05);
    makeup.reset (sr, 0.15);
    reset();
}

void Saturation::reset()
{
    if (oversampler != nullptr) oversampler->reset();
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto c = (size_t) ch;
        preHp[c].reset(); lowShelf[c].reset(); highShelf[c].reset(); emphasis[c].reset(); deemphasis[c].reset(); dc[c].reset();
        adaa[c].reset();
        holdValue[c] = 0.0f; holdCounter[c] = 0.0f; cathode[c] = 0.0f;
    }
    inEnv.reset(); outEnv.reset();
    makeup.setCurrentAndTargetValue (1.0f);
    lastTone = 99.0f; lastCut = -1.0f;
}

int Saturation::getLatencySamples() const
{
    return oversampler != nullptr ? juce::roundToInt (oversampler->getLatencyInSamples()) : 0;
}

void Saturation::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext&, float amount)
{
    const int m = juce::jlimit (0, 4, juce::roundToInt (load (mode)));
    const float b = load (bias, 0.25f);
    const float t = load (tone);
    const float cut = load (lowCut, 20.0f);
    const int channels = juce::jmin (2, buffer.getNumChannels());

    if (m != lastMode)
    {
        lastMode = m;
        for (auto& a : adaa) a.reset();
    }
    if (std::abs (t - lastTone) > 0.001f)
    {
        lastTone = t;
        for (int ch = 0; ch < 2; ++ch)
        {
            lowShelf[(size_t) ch].set (Biquad::Type::lowShelf, sr, 250.0, 0.7, -6.0 * t);
            highShelf[(size_t) ch].set (Biquad::Type::highShelf, sr, 3500.0, 0.7, 6.0 * t);
        }
    }
    if (std::abs (cut - lastCut) > 0.5f)
    {
        lastCut = cut;
        for (auto& f : preHp) f.set (Biquad::Type::highpass, sr, cut, 0.707);
    }

    // Pre: low cut, input level for the auto gain, pre-emphasis.
    const bool emphasise = m != 4;
    for (int ch = 0; ch < channels; ++ch)
    {
        float* x = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            if (cut > 21.0f) x[i] = preHp[(size_t) ch].process (x[i]);
            if (ch == 0) inEnv.process (x[i]);
            if (emphasise) x[i] = emphasis[(size_t) ch].process (x[i]);
        }
    }

    drive.setTargetValue (dbToGain (amount * 36.0f));
    const float driveStart = drive.getCurrentValue();
    drive.skip (n);
    const float driveEnd = drive.getCurrentValue();

    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) channels, 0, (size_t) n);
    auto up = oversampler->processSamplesUp (block);
    if (m != 4)
    {
        const dsp::Curve& curve = m == 0 ? static_cast<const dsp::Curve&> (triode)
                                : m == 1 ? static_cast<const dsp::Curve&> (algebraic)
                                : m == 2 ? static_cast<const dsp::Curve&> (diode)
                                         : static_cast<const dsp::Curve&> (fold);
        const int upN = (int) up.getNumSamples();
        for (int ch = 0; ch < channels; ++ch)
        {
            float* x = up.getChannelPointer ((size_t) ch);
            float& cat = cathode[(size_t) ch];
            auto& state = adaa[(size_t) ch];
            for (int i = 0; i < upN; ++i)
            {
                const float g = lerp (driveStart, driveEnd, (float) i / (float) upN);
                double u = (double) x[i] * g;
                double offset = 0.0;
                switch (m)
                {
                    case 0:
                    {
                        // Triode: the bias adds even harmonics; loud passages charge the cathode and pull the
                        // operating point down, so the stage "breathes" with the music.
                        const float level = (float) std::abs (u);
                        cat = level + (cat - level) * (level > cat ? cathodeAtt : cathodeRel);
                        offset = b * 0.7 - 0.12 * cat;
                        break;
                    }
                    case 1: u = u + b * 0.25 * u * u / (1.0 + std::abs (u) * 0.1); break;
                    case 2: offset = b * 0.5; break;
                    default: offset = b * 0.5; break;
                }
                x[i] = state.process (curve, u + offset) - (float) curve.f (offset);
            }
        }
    }
    oversampler->processSamplesDown (block);

    if (m == 4)
    {
        // Bit: crushed at the base rate (the oversampler still runs, so the latency never changes).
        const float bits = 16.0f - amount * 13.0f;
        const float step = std::pow (2.0f, 1.0f - bits);
        const float holdLen = 1.0f + b * 30.0f;
        for (int ch = 0; ch < channels; ++ch)
        {
            float* x = buffer.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                if ((holdCounter[(size_t) ch] += 1.0f) >= holdLen)
                {
                    holdCounter[(size_t) ch] -= holdLen;
                    holdValue[(size_t) ch] = std::round (x[i] / step) * step;
                }
                x[i] = holdValue[(size_t) ch];
            }
        }
    }

    // Post: de-emphasis, DC, tilt tone, auto gain.
    const bool useMakeup = load (autoGain, 1.0f) > 0.5f;
    for (int i = 0; i < n; ++i)
    {
        float level = 0.0f;
        for (int ch = 0; ch < channels; ++ch)
        {
            float y = buffer.getSample (ch, i);
            if (emphasise) y = deemphasis[(size_t) ch].process (y);
            y = dc[(size_t) ch].process (y);
            y = highShelf[(size_t) ch].process (lowShelf[(size_t) ch].process (y));
            buffer.setSample (ch, i, y);
            if (ch == 0) level = y;
        }
        outEnv.process (level);
        if ((i & 31) == 0)
        {
            const float target = inEnv.value > 1.0e-4f && outEnv.value > 1.0e-6f
                                     ? juce::jlimit (0.2f, 2.0f, inEnv.value / outEnv.value) : makeup.getTargetValue();
            makeup.setTargetValue (useMakeup ? target : 1.0f);
        }
        const float mk = makeup.getNextValue();
        for (int ch = 0; ch < channels; ++ch) buffer.setSample (ch, i, buffer.getSample (ch, i) * mk);
    }
}

//==============================================================================
// Tape+Noise
//==============================================================================
Tape::Tape()
    : textureLoader ("Magic Dealr texture loader", [] (int key, juce::AudioBuffer<float>& out, double& rate)
      {
          return library::readStereo (library::textureFile (key), out, rate);
      })
{
}

void Tape::bind (juce::AudioProcessorValueTreeState& s)
{
    wow = param (s, "tap_wow"); flutter = param (s, "tap_flutter"); noise = param (s, "tap_noise");
    noiseType = param (s, "tap_noisetype"); duck = param (s, "tap_duck"); speed = param (s, "tap_speed"); stop = param (s, "tap_stop");
}

void Tape::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    maxBlock = juce::jmax (1, maxBlockSize);
    baseDelay = juce::roundToInt (0.006 * sr);
    for (auto& l : line) l.setMaxDelay ((int) (sr * 4.0));
    drift.prepare (sr, 0.7f);
    env.prepare (sr, 0.005, 0.25);
    // 4x linear-phase oversampling around the hysteresis (it is a strong nonlinearity with memory).
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    oversampler->initProcessing ((size_t) maxBlock);
    noiseScratch.setSize (2, maxBlock);
    for (int ch = 0; ch < 2; ++ch)
    {
        hissHp[(size_t) ch].setCutoff (400.0f, sr);
        crackleTone[(size_t) ch].setCutoff (3500.0f, sr);
        rumble[(size_t) ch].setCutoff (35.0f, sr);
        // Record pre-emphasis / playback de-emphasis (NAB-like): the highs hit the tape harder.
        emphasis[(size_t) ch].set (Biquad::Type::highShelf, sr, 3000.0, 0.6, 6.0);
        deemphasis[(size_t) ch].set (Biquad::Type::highShelf, sr, 3000.0, 0.6, -6.0);
    }
    rng.seed (0x5EED1234u);
    if (library::available()) textureLoader.start();
    reset();
}

void Tape::reset()
{
    for (auto& l : line) l.reset();
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto c = (size_t) ch;
        bump[c].reset(); rolloff[c].reset(); emphasis[c].reset(); deemphasis[c].reset(); crackle[c] = 0.0f;
        hysteresis[c].reset();
    }
    if (oversampler != nullptr) oversampler->reset();
    env.reset();
    stopDelay = 0.0f; stopSpeed = 1.0f; stopFade = 1.0f;
    lastSpeed = -1; lastAge = -1.0f;
}

int Tape::getLatencySamples() const
{
    return baseDelay + (oversampler != nullptr ? juce::roundToInt (oversampler->getLatencyInSamples()) : 0);
}

void Tape::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext&, float age)
{
    const int channels = juce::jmin (2, buffer.getNumChannels());
    n = juce::jmin (n, maxBlock);
    const int sp = juce::roundToInt (load (speed, 1.0f));
    if (sp != lastSpeed || std::abs (age - lastAge) > 0.005f)
    {
        lastSpeed = sp; lastAge = age;
        static constexpr float bumpHz[] { 60.0f, 90.0f, 120.0f }, rollHz[] { 6500.0f, 10500.0f, 15500.0f };
        const float roll = lerp (20000.0f, rollHz[juce::jlimit (0, 2, sp)], age);
        for (int ch = 0; ch < 2; ++ch)
        {
            bump[(size_t) ch].set (Biquad::Type::peak, sr, bumpHz[juce::jlimit (0, 2, sp)], 0.9, 3.5 * age);
            rolloff[(size_t) ch].set (Biquad::Type::lowpass, sr, roll, 0.6);
        }
        // Older, harder-driven tape: more drive into the magnetisation curve, earlier saturation.
        for (auto& h : hysteresis) h.set (0.12 + 0.55 * age, 0.35 + 0.4 * age, 0.55, sr * 4.0);
    }

    const float wowDepth = load (wow) * age * 0.0035f * (float) sr;
    const float flutterDepth = load (flutter) * age * 0.00035f * (float) sr;
    const float noiseLevel = load (noise) * std::sqrt (age);
    const int type = juce::roundToInt (load (noiseType, 1.0f));
    const float duckAmount = load (duck, 0.5f);
    const bool stopping = load (stop) > 0.5f;
    const float wowInc = twoPi * 0.55f / (float) sr, flInc = twoPi * 7.3f / (float) sr, fl2Inc = twoPi * 13.1f / (float) sr;
    const float humInc = twoPi * 60.0f / (float) sr;
    const float crackleChance = (5.0f + 25.0f * age) / (float) sr;

    // Library textures (types 4 and up): loaded off the audio thread; the live generators fill in meanwhile.
    const int textureIndex = type - 4;
    if (textureIndex >= 0 && library::available())
    {
        textureLoader.request (textureIndex);
        int key = -1;
        double rate = 48000.0;
        if (textureLoader.collect (texture, key, rate))
        {
            textureKey = key;
            textureRate = rate;
            texturePos = (double) rng.uniform() * texture.getNumSamples();
        }
    }
    textureReady = textureIndex >= 0 && textureKey == textureIndex && texture.getNumSamples() > 0;
    const double textureStep = textureRate / sr;

    // 1. Transport: wow + drift, flutter and tape stop, through the delay line; noise generated alongside.
    for (int i = 0; i < n; ++i)
    {
        wowPhase += wowInc; if (wowPhase > twoPi) wowPhase -= twoPi;
        flutterPhase += flInc; if (flutterPhase > twoPi) flutterPhase -= twoPi;
        flutterPhase2 += fl2Inc; if (flutterPhase2 > twoPi) flutterPhase2 -= twoPi;
        const float d = drift.next (rng);
        const float mod = wowDepth * (0.65f * std::sin (wowPhase) + 0.6f * d)
                        + flutterDepth * (0.7f * std::sin (flutterPhase) + 0.3f * std::sin (flutterPhase2));

        if (stopping)
        {
            stopSpeed = juce::jmax (0.0f, stopSpeed - 1.0f / (0.8f * (float) sr));
            stopDelay = juce::jmin (stopDelay + (1.0f - stopSpeed), (float) (line[0].capacity() - baseDelay - 400));
            stopFade = std::sqrt (stopSpeed);
        }
        else if (stopDelay > 0.0f)
        {
            stopFade = juce::jmax (0.0f, stopFade - 1.0f / (0.012f * (float) sr));
            if (stopFade <= 0.0f) { stopDelay = 0.0f; stopSpeed = 1.0f; }
        }
        else if (stopFade < 1.0f)
        {
            stopFade = juce::jmin (1.0f, stopFade + 1.0f / (0.02f * (float) sr));
        }

        float mono = 0.0f;
        for (int ch = 0; ch < channels; ++ch) mono += buffer.getSample (ch, i);
        const float e = env.process (mono * 0.5f);
        const float noiseGain = noiseLevel * (1.0f - duckAmount * clamp01 (e * 6.0f));

        humPhase += humInc; if (humPhase > twoPi) humPhase -= twoPi;
        const float hum = (std::sin (humPhase) + 0.5f * std::sin (2.0f * humPhase) + 0.3f * std::sin (3.0f * humPhase)) * 0.012f;

        // Texture sample (linear interpolation, looped).
        float tex[2] { 0.0f, 0.0f };
        if (textureReady && noiseGain > 0.0f)
        {
            const int len = texture.getNumSamples();
            const int i0 = (int) texturePos, i1 = (i0 + 1) % len;
            const float f = (float) (texturePos - i0);
            for (int ch = 0; ch < 2; ++ch)
                tex[ch] = lerp (texture.getSample (ch, i0), texture.getSample (ch, i1), f);
        }
        if (textureReady) { texturePos += textureStep; if (texturePos >= texture.getNumSamples()) texturePos -= texture.getNumSamples(); }

        for (int ch = 0; ch < channels; ++ch)
        {
            const auto c = (size_t) ch;
            line[c].push (buffer.getSample (ch, i));
            float y = line[c].read ((float) baseDelay + mod + stopDelay);
            buffer.setSample (ch, i, emphasis[c].process (y) * stopFade);

            float nz = 0.0f;
            if (noiseGain > 0.0f)
            {
                if (textureReady) nz = tex[ch] * 2.5f;
                else
                {
                    const int live = textureIndex >= 0 ? (textureIndex <= 1 ? 0 : (textureIndex <= 5 ? 1 : 2)) : type;
                    if (live == 0 || live == 3) nz += hissHp[c].highpass (pink[c].next (rng)) * 0.06f;
                    if (live == 1 || live == 3)
                    {
                        if (rng.uniform() < crackleChance) crackle[c] = rng.bipolar() * (0.25f + 0.75f * rng.uniform());
                        crackle[c] *= 0.96f;
                        nz += crackleTone[c].lowpass (crackle[c]) * 0.5f + rumble[c].lowpass (rng.bipolar()) * 0.06f;
                    }
                    if (live == 2 || live == 3) nz += hum;
                }
            }
            noiseScratch.setSample (ch, i, nz * noiseGain);
        }
    }

    // 2. Magnetisation: hysteresis at 4x.
    {
        juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) channels, 0, (size_t) n);
        auto up = oversampler->processSamplesUp (block);
        for (int ch = 0; ch < channels; ++ch)
        {
            float* x = up.getChannelPointer ((size_t) ch);
            auto& h = hysteresis[(size_t) ch];
            for (size_t i = 0; i < up.getNumSamples(); ++i) x[i] = h.process ((double) x[i]);
        }
        oversampler->processSamplesDown (block);
    }

    // 3. Playback: de-emphasis, head bump, roll-off, then the noise floor.
    for (int ch = 0; ch < channels; ++ch)
    {
        const auto c = (size_t) ch;
        float* x = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            x[i] = rolloff[c].process (bump[c].process (deemphasis[c].process (x[i]))) + noiseScratch.getSample (ch, i);
    }
}

//==============================================================================
// Enhancer
//==============================================================================
void Enhancer::bind (juce::AudioProcessorValueTreeState& s)
{
    body = param (s, "enh_body"); clarity = param (s, "enh_clarity"); presence = param (s, "enh_presence"); air = param (s, "enh_air");
    bodyFreq = param (s, "enh_bodyfreq"); airFreq = param (s, "enh_airfreq"); dynamic = param (s, "enh_dynamic");
}

void Enhancer::prepare (double sampleRate, int)
{
    sr = sampleRate;
    mudEnv.prepare (sr, 0.01, 0.15);
    presEnv.prepare (sr, 0.005, 0.12);
    fullEnv.prepare (sr, 0.01, 0.15);
    for (int ch = 0; ch < 2; ++ch)
    {
        mudDetect[(size_t) ch].set (Biquad::Type::bandpass, sr, 350.0, 1.0);
        presDetect[(size_t) ch].set (Biquad::Type::bandpass, sr, 3500.0, 1.0);
    }
    reset();
}

void Enhancer::reset()
{
    for (auto* arr : { &bodyShelf, &bodyLp, &mud, &mudDetect, &pres, &presDetect, &airHp, &airShelf })
        for (auto& f : *arr) f.reset();
    for (auto& a : bodyAdaa) a.reset();
    for (auto& a : airAdaa) a.reset();
    mudEnv.reset(); presEnv.reset(); fullEnv.reset();
}

void Enhancer::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext&, float amount)
{
    const int channels = juce::jmin (2, buffer.getNumChannels());
    const float bodyAmt = load (body) * amount, clarityAmt = load (clarity) * amount;
    const float presAmt = load (presence) * amount, airAmt = load (air) * amount;
    const float bf = load (bodyFreq, 90.0f), af = load (airFreq, 10000.0f), dyn = load (dynamic, 0.5f);

    // Sub-blocks of 32 samples: the dynamic bands follow the signal.
    for (int start = 0; start < n; start += 32)
    {
        const int len = juce::jmin (32, n - start);

        // Detection (mono)
        for (int i = start; i < start + len; ++i)
        {
            float mono = 0.0f;
            for (int ch = 0; ch < channels; ++ch) mono += buffer.getSample (ch, i);
            mono *= 0.5f;
            fullEnv.process (mono);
            mudEnv.process (mudDetect[0].process (mono));
            presEnv.process (presDetect[0].process (mono));
        }
        const float full = fullEnv.value + 1.0e-6f;
        const float mudExcess = clamp01 ((mudEnv.value / full - 0.2f) * 4.0f);
        const float presExcess = clamp01 ((presEnv.value / full - 0.15f) * 4.0f);
        const float mudDb = -clarityAmt * 8.0f * lerp (1.0f, mudExcess, dyn);
        const float presDb = presAmt * 6.0f * lerp (1.0f, 1.0f - presExcess, dyn);

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto c = (size_t) ch;
            bodyShelf[c].set (Biquad::Type::lowShelf, sr, bf, 0.7, bodyAmt * 6.0);
            bodyLp[c].set (Biquad::Type::lowpass, sr, bf * 1.8, 0.7);
            mud[c].set (Biquad::Type::peak, sr, 350.0, 1.1, mudDb);
            pres[c].set (Biquad::Type::peak, sr, 3500.0, 0.9, presDb);
            airHp[c].set (Biquad::Type::highpass, sr, af, 0.7);
            airShelf[c].set (Biquad::Type::highShelf, sr, juce::jmin (af * 1.2, sr * 0.45), 0.7, airAmt * 4.5);
        }

        for (int ch = 0; ch < channels; ++ch)
        {
            const auto c = (size_t) ch;
            float* x = buffer.getWritePointer (ch);
            for (int i = start; i < start + len; ++i)
            {
                const float in = x[i];
                float y = bodyShelf[c].process (in);
                const float low = bodyLp[c].process (in);
                y += (bodyAdaa[c].process (bodyCurve, (double) low) - low * 0.6f) * bodyAmt * 0.8f;   // low harmonics: heard on small speakers
                y = pres[c].process (mud[c].process (y));
                const float h = airHp[c].process (in);
                y += airAdaa[c].process (airCurve, (double) h) * airAmt * 1.4f;                     // exciter
                x[i] = airShelf[c].process (y);
            }
        }
    }
}

//==============================================================================
// Wider
//==============================================================================
void Wider::bind (juce::AudioProcessorValueTreeState& s)
{
    mode = param (s, "wid_mode"); monoBass = param (s, "wid_monobass"); shift = param (s, "wid_shift"); haas = param (s, "wid_haas");
}

void Wider::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate;
    crossover.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    crossover.prepare ({ sr, (juce::uint32) maxBlockSize, 2 });
    midLine.setMaxDelay ((int) (sr * 0.08));
    width.reset (sr, 0.05);
    reset();
}

void Wider::reset()
{
    crossover.reset();
    midLine.reset();
    lastCross = -1.0f;
    width.setCurrentAndTargetValue (1.0f);
}

void Wider::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext&, float amount)
{
    if (buffer.getNumChannels() < 2) return;
    const float cross = load (monoBass, 120.0f);
    if (std::abs (cross - lastCross) > 0.5f) { lastCross = cross; crossover.setCutoffFrequency (cross); }

    const int m = juce::roundToInt (load (mode, 1.0f));
    width.setTargetValue (1.0f + amount * 1.5f);
    const float base = 0.015f * (float) sr;
    const float rate = 0.25f;
    const float depth = load (shift, 9.0f) * 0.000578f * (float) sr / (twoPi * rate);
    const float haasSamples = load (haas, 12.0f) * 0.001f * (float) sr;
    const float lfoInc = twoPi * rate / (float) sr;

    float* l = buffer.getWritePointer (0);
    float* r = buffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        float lowL, highL, lowR, highR;
        crossover.processSample (0, l[i], lowL, highL);
        crossover.processSample (1, r[i], lowR, highR);
        const float lowMono = 0.5f * (lowL + lowR);
        const float mid = 0.5f * (highL + highR);
        float side = 0.5f * (highL - highR);
        const float w = width.getNextValue();

        midLine.push (mid);
        if (m == 0)
        {
            side *= w;
        }
        else if (m == 1)
        {
            lfo += lfoInc; if (lfo > twoPi) lfo -= twoPi;
            const float a = midLine.read (base + depth * std::sin (lfo));
            const float b = midLine.read (base + depth * std::sin (lfo + pi));
            side = side * (1.0f + (w - 1.0f) * 0.5f) + (a - b) * 0.5f * (w - 1.0f) * 1.1f;
        }
        else
        {
            side = side * (1.0f + (w - 1.0f) * 0.4f) + (midLine.read (haasSamples) - mid) * 0.35f * (w - 1.0f);
        }

        l[i] = lowMono + mid + side;
        r[i] = lowMono + mid - side;
    }
}

} // namespace md::fx
