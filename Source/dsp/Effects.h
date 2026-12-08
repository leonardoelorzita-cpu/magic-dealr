#pragma once

#include "FxModule.h"
#include "DspUtil.h"
#include "Library.h"
#include "Nonlinear.h"
#include <juce_dsp/juce_dsp.h>
#include <memory>

/** The ten effects. Each one renders 100% wet; the chain handles on/off fades and the per-effect mix.
    `amount` (card knob + macros) is the main intensity of each effect, documented on each class. */
namespace md::fx
{

//==============================================================================
/** Saturation. amount = drive (0 to +36 dB). 8x linear-phase oversampling (FIR half-band, equiripple) plus
    first-order antiderivative anti-aliasing on every curve. Tube is a triode stage: grid conduction clips
    the positive side harder, and the operating point shifts with the signal's envelope (cathode bias), so
    the distortion follows the dynamics. Tape, diode and fold curves, asymmetric bias for even harmonics,
    pre-emphasis (the highs reach the curve a little earlier, like real circuits), tilt tone, pre low-cut
    and RMS-matched auto gain. Bit crushes at the base rate. */
class Saturation final : public FxModule
{
public:
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;
    int getLatencySamples() const override;
private:
    std::atomic<float> *mode = nullptr, *tone = nullptr, *bias = nullptr, *lowCut = nullptr, *autoGain = nullptr;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    std::array<dsp::Biquad, 2> preHp, lowShelf, highShelf, emphasis, deemphasis;
    std::array<dsp::DcBlocker, 2> dc;
    std::array<dsp::Adaa1, 2> adaa;
    std::array<float, 2> holdValue {}, holdCounter {}, cathode {};
    dsp::TriodeCurve triode;
    dsp::AlgebraicCurve algebraic;
    dsp::DiodeCurve diode;
    dsp::FoldCurve fold;
    dsp::Envelope inEnv, outEnv;
    juce::SmoothedValue<float> drive, makeup;
    double sr = 48000.0;
    float cathodeAtt = 0.0f, cathodeRel = 0.0f;
    int lastMode = -1;
    float lastTone = 99.0f, lastCut = -1.0f;
};

//==============================================================================
/** Tape+Noise. amount = age of the tape (scales wow, flutter, drive, head bump, roll-off and noise).
    Transport: modulated cubic delay for wow/flutter with analogue drift, and a tape stop. Magnetisation:
    Jiles-Atherton hysteresis at 4x oversampling (RK4), with record pre-emphasis and playback de-emphasis.
    Playback: head bump and speed-dependent roll-off. Noise: live hiss / vinyl / hum generators, or the
    library's textures (tape, cassette, vinyl, shellac, mains hum, AM radio), ducking under the signal. */
class Tape final : public FxModule
{
public:
    Tape();
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;
    int getLatencySamples() const override;
    /** True while a library texture is playing (tests). */
    bool isPlayingTexture() const noexcept { return textureReady; }
private:
    std::atomic<float> *wow = nullptr, *flutter = nullptr, *noise = nullptr, *noiseType = nullptr,
                       *duck = nullptr, *speed = nullptr, *stop = nullptr;
    std::array<dsp::DelayLine, 2> line;
    std::array<dsp::Biquad, 2> bump, rolloff, emphasis, deemphasis;
    std::array<dsp::OnePole, 2> hissHp, crackleTone, rumble;
    std::array<dsp::PinkNoise, 2> pink;
    std::array<dsp::Hysteresis, 2> hysteresis;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    std::array<float, 2> crackle {};
    dsp::DriftNoise drift;
    dsp::Envelope env;
    dsp::Rng rng;
    juce::AudioBuffer<float> texture, noiseScratch;
    library::AssetLoader textureLoader;
    double textureRate = 48000.0, texturePos = 0.0;
    bool textureReady = false;
    int textureKey = -1;
    double sr = 48000.0;
    int baseDelay = 288, maxBlock = 512;
    float wowPhase = 0.0f, flutterPhase = 0.0f, flutterPhase2 = 0.0f, humPhase = 0.0f;
    float stopDelay = 0.0f, stopSpeed = 1.0f, stopFade = 1.0f;
    int lastSpeed = -1;
    float lastAge = -1.0f;
};

//==============================================================================
/** Enhancer. amount scales the four bands. Body = low shelf + harmonics of the lows; clarity = dynamic
    cut of the mud band (250-500 Hz) driven by how much it sticks out; presence = dynamic bell at 3.5 kHz;
    air = harmonic exciter above the air frequency plus a high shelf. Both harmonic generators are
    anti-aliased (ADAA), so the exciter adds air without grit. */
class Enhancer final : public FxModule
{
public:
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;

private:
    std::atomic<float> *body = nullptr, *clarity = nullptr, *presence = nullptr, *air = nullptr,
                       *bodyFreq = nullptr, *airFreq = nullptr, *dynamic = nullptr;
    std::array<dsp::Biquad, 2> bodyShelf, bodyLp, mud, mudDetect, pres, presDetect, airHp, airShelf;
    std::array<dsp::Adaa1, 2> bodyAdaa, airAdaa;
    dsp::TanhCurve bodyCurve { 3.0 }, airCurve { 4.0 };
    dsp::Envelope mudEnv, presEnv, fullEnv;
    double sr = 48000.0;
};

//==============================================================================
/** Wider. amount = width (100% to 250%). Linkwitz-Riley crossover keeps everything below "mono bass"
    in mono; above it, mid/side scaling plus a micro-shift (two opposite detuned delays) or a Haas delay,
    always added to the side only so the mono sum never changes. */
class Wider final : public FxModule
{
public:
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;

private:
    std::atomic<float> *mode = nullptr, *monoBass = nullptr, *shift = nullptr, *haas = nullptr;
    juce::dsp::LinkwitzRileyFilter<float> crossover;
    dsp::DelayLine midLine;
    double sr = 48000.0;
    float lfo = 0.0f, lastCross = -1.0f;
    juce::SmoothedValue<float> width;
};

//==============================================================================
/** Delay. amount = echo level. Tempo-synced or free, cubic-interpolated stereo lines with glide, filters in
    the loop, modulation, ducking, width and freeze. Modes:
    clean; tape (magnetic hysteresis + wow in the loop); ping-pong; lo-fi (crush + band-pass);
    analogue BBD (bucket brigade: 2:1 compander, clock-rate sample and hold whose aliasing grows with the
    delay time, anti-alias and reconstruction filters that follow the clock, soft clipping, clock whine);
    diffuse (allpass diffusers in the loop: every repeat melts further into a cloud). */
class Delay final : public FxModule
{
public:
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;
    double getTailSeconds() const override { return 8.0; }

private:
    std::atomic<float> *time = nullptr, *feedback = nullptr, *mode = nullptr, *hp = nullptr, *lp = nullptr, *sync = nullptr,
                       *msTime = nullptr, *duck = nullptr, *mod = nullptr, *width = nullptr, *freeze = nullptr;
    std::array<dsp::DelayLine, 2> line;
    std::array<dsp::Biquad, 2> loopHp, loopLp, lofiBand, bbdAa1, bbdAa2, bbdRec1, bbdRec2;
    std::array<float, 2> fb {}, hold {}, holdCount {};
    std::array<dsp::Hysteresis, 2> tapeLoop;
    std::array<float, 2> bbdHold {}, bbdPhase {}, bbdEnvIn {}, bbdEnvOut {};
    struct Diffuser { dsp::DelayLine d; float delay = 100.0f; };
    std::array<std::array<Diffuser, 4>, 2> diffusers;
    float lastBbdCut = -1.0f;
    dsp::Envelope env;
    dsp::DriftNoise drift;
    dsp::Rng rng;
    double sr = 48000.0;
    float delaySamples = 0.0f, lfo = 0.0f, lastHp = -1.0f, lastLp = -1.0f;
};

//==============================================================================
/** Reverb. amount = reverb level. Two engines:
    - algorithmic: 16-line feedback delay network (Householder matrix), modulated cubic-interpolated lines,
      RT60-correct decay per line, damping, early reflections per mode, 4-stage input diffusion;
    - convolution: the Magic Dealr library (100 physically modelled spaces: rooms, halls, churches, plates,
      springs, clouds), zero-latency non-uniform partitioned convolution, decay reshaping (size),
      damping and freeze (the tail is captured into the FDN and held).
    Shared: pre-delay, low cut, ducking, width. The convolution engine falls back to the algorithmic one
    when the library is not installed. */
class Reverb final : public FxModule
{
public:
    Reverb();
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;
    double getTailSeconds() const override { return 20.0; }

    /** True while the convolution engine is really running (tests). */
    bool isConvolving() const noexcept { return convActive; }

private:
    static constexpr int lines = 16, diffusers = 4, earlyTaps = 6;
    struct Allpass { dsp::DelayLine d; float delay = 100.0f; };
    void fdnTick (float inL, float inR, bool frozen, float& outL, float& outR) noexcept;

    std::atomic<float> *mode = nullptr, *size = nullptr, *decay = nullptr, *predelay = nullptr, *damp = nullptr,
                       *mod = nullptr, *lowCut = nullptr, *width = nullptr, *duck = nullptr, *freeze = nullptr,
                       *engine = nullptr, *space = nullptr;
    std::array<dsp::DelayLine, lines> fdn;
    std::array<dsp::OnePole, lines> damping;
    std::array<float, lines> lengths {}, gains {}, lfoPhase {}, lfoRate {};
    std::array<std::array<Allpass, diffusers>, 2> diffusion;
    std::array<dsp::DelayLine, 2> pre;
    std::array<dsp::OnePole, 2> inputHp, outputHp, convDamp;
    dsp::Envelope env;
    juce::SmoothedValue<float> sizeSmooth;
    double sr = 48000.0;
    float modDepthNow = 0.0f, diffusionG = 0.6f;
    int modeNow = 2;
    std::array<std::array<float, earlyTaps>, 2> earlyTime {}, earlyGain {};

    // Convolution engine
    juce::dsp::Convolution convolution { juce::dsp::Convolution::NonUniform { 256 } };
    library::AssetLoader irLoader;
    juce::AudioBuffer<float> preBuffer, earlyBuffer, convBuffer, pendingIr;
    bool convActive = false, convHasIr = false;
    float engineMix = 0.0f, freezeMix = 0.0f;
    int maxBlock = 512;
};

//==============================================================================
/** Sparkless: a real granular engine. amount = cloud level. Records into a 4 s stereo buffer
    (with feedback and freeze), schedules up to 64 Hann-windowed grains (free or on the 1/16 grid)
    with position, spray, pitch, random octaves/fifths, reverse and stereo spread. Band-limited reads
    (mipmapped buffer) keep transposed-up grains free of aliasing. */
class Sparkless final : public FxModule
{
public:
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;
    double getTailSeconds() const override { return 1.0; }

private:
    static constexpr int maxGrains = 64;
    struct Grain { bool active = false; double pos = 0.0; float rate = 1.0f; int age = 0, length = 1, level = 0; float gainL = 0.0f, gainR = 0.0f; };

    void spawn (const BlockContext&, float sizeMs, float spray, float positionMs, int semis, float pitchRand, float reverseChance, float spread);
    float readBuffer (int ch, double pos, int level = 0) const noexcept;

    std::atomic<float> *grainSize = nullptr, *density = nullptr, *pitch = nullptr, *spray = nullptr, *position = nullptr,
                       *pitchRand = nullptr, *reverse = nullptr, *spread = nullptr, *feedback = nullptr, *freeze = nullptr, *sync = nullptr;
    // The recording, plus two pre-filtered copies (half and quarter bandwidth): grains transposed up read
    // the copy whose highs cannot fold back above Nyquist (mipmapping), so octave-up clouds stay clean.
    std::array<std::array<std::vector<float>, 2>, 3> levels;
    std::array<std::array<dsp::Biquad, 2>, 4> mipFilters;
    std::vector<float> window;
    std::array<Grain, maxGrains> grains;
    std::array<dsp::DcBlocker, 2> dc;
    int bufferSize = 1, writePos = 0;
    double sr = 48000.0, untilNext = 0.0, lastGridIndex = -1.0;
    float lastOutL = 0.0f, lastOutR = 0.0f;
    dsp::Rng rng;
};

//==============================================================================
/** Pitch. amount = blend with the original. Spectral pitch shifting (Signalsmith Stretch, MIT) with
    formant preservation, cents, glide, timbre (tonality limit) and three modes: shift, octaver
    (sub + upper octave) and double (two detuned voices). Its latency is reported to the host. */
class Pitch final : public FxModule
{
public:
    Pitch();
    ~Pitch() override;
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;
    int getLatencySamples() const override { return latency; }

private:
    struct Voice;
    void configureVoice (Voice&, float semis, bool formants, bool tonal);

    std::atomic<float> *semis = nullptr, *cents = nullptr, *mode = nullptr, *formant = nullptr, *glide = nullptr, *tonal = nullptr;
    std::array<std::unique_ptr<Voice>, 2> voices;
    std::array<dsp::DelayLine, 2> dryLine;
    juce::AudioBuffer<float> in, outA, outB;
    float currentSemis = 0.0f;
    double sr = 48000.0;
    int latency = 0;
};

//==============================================================================
/** Breaker. amount = depth of the three lanes. Tempo-synced volume, pan and time lanes
    (half-time, reverse, tape stop, repeat) on a 1 beat to 4 bar cycle, with swing and smoothing. */
class Breaker final : public FxModule
{
public:
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;

private:
    static float volumeAt (int pattern, double phase, double steps16) noexcept;
    static float panAt (int pattern, double phase, double steps16) noexcept;

    std::atomic<float> *length = nullptr, *vol = nullptr, *pan = nullptr, *time = nullptr, *where = nullptr,
                       *smooth = nullptr, *swing = nullptr;
    std::array<dsp::DelayLine, 2> record;
    float gainState = 1.0f, panState = 0.0f, timeMix = 0.0f;
    double internalPpq = 0.0, regionStart = -1.0, regionElapsed = 0.0, regionLength = 1.0;
    double sr = 48000.0;
};

//==============================================================================
/** Rebotes. amount = chance. Records continuously; on each grid step it may catch the piece that just
    played and turn it into an event: bounce (repeats that speed up and fall), stutter, loop, burst or drop
    (tape stop / reverse). Weighted randomness that avoids recent combinations; the seed lock makes the
    pattern repeat at the same musical position on every play and export. */
class Rebotes final : public FxModule
{
public:
    void bind (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlockSize) override;
    void reset() override;
    void process (juce::AudioBuffer<float>&, int numSamples, const BlockContext&, float amount) override;
    double getTailSeconds() const override { return 2.0; }

private:
    static constexpr int maxHits = 48, maxVoices = 24;
    enum class Kind { bounce, stutter, loop, burst, drop };
    struct Hit { int start = 0, length = 0; float rate = 1.0f, rateEnd = 1.0f, gain = 1.0f, pan = 0.0f, cutoff = 18000.0f; };
    struct Voice { bool active = false; double pos = 0.0; int age = 0, length = 0; float rate = 1.0f, rateStep = 0.0f, gain = 1.0f, pan = 0.0f; dsp::OnePole lpL, lpR; };

    void trigger (const BlockContext&, float chance, juce::int64 gridIndex);
    void buildEvent (Kind kind, int sliceLength, double samplesPerBeat);
    float readCapture (int ch, double absolutePos) const noexcept;

    std::atomic<float> *grid = nullptr, *size = nullptr, *bounce = nullptr, *fall = nullptr, *variety = nullptr, *duck = nullptr,
                       *seed = nullptr, *lock = nullptr;
    std::array<std::atomic<float>*, 5> events {};
    std::array<std::vector<float>, 2> capture;
    juce::int64 written = 0;               // absolute samples written
    int captureSize = 1;
    std::array<Hit, maxHits> hits;
    int numHits = 0, nextHit = 0;
    juce::int64 eventStart = -1, eventEnd = -1, eventSource = 0;
    std::array<Voice, maxVoices> voices;
    std::array<int, 8> history {};
    int historyPos = 0;
    double sr = 48000.0, internalPpq = 0.0;
    juce::int64 lastGridIndex = std::numeric_limits<juce::int64>::min();
    float duckState = 0.0f;
    dsp::Rng rng;
};

} // namespace md::fx
