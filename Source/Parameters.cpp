#include "Parameters.h"

namespace md::params
{

juce::String onId (ModuleId id)     { return juce::String (info (id).key) + "_on"; }
juce::String amountId (ModuleId id) { return juce::String (info (id).key) + "_amount"; }
juce::String mixId (ModuleId id)    { return juce::String (info (id).key) + "_mix"; }

namespace
{
    using namespace juce;
    constexpr int version = 1;

    String pct (float v) { return String (roundToInt (v * 100.0f)) + "%"; }
    String hz (float v)  { return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : String (roundToInt (v)) + " Hz"; }
    String ms (float v)  { return v >= 1000.0f ? String (v / 1000.0f, 2) + " s" : String (v, v < 10.0f ? 1 : 0) + " ms"; }
    String sec (float v) { return String (v, v < 10.0f ? 2 : 1) + " s"; }

    using Group = AudioProcessorParameterGroup;

    void fl (Group& g, const char* id, const String& name, float lo, float hi, float def, std::function<String (float)> fmt,
             float centre = -1.0f, float step = 0.0f)
    {
        NormalisableRange<float> range (lo, hi, step);
        if (centre > lo && centre < hi) range.setSkewForCentre (centre);
        g.addChild (std::make_unique<AudioParameterFloat> (ParameterID { id, version }, name, range, def,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([fmt] (float v, int) { return fmt (v); })));
    }
    void ch (Group& g, const char* id, const String& name, const StringArray& choices, int def)
    {
        g.addChild (std::make_unique<AudioParameterChoice> (ParameterID { id, version }, name, choices, def));
    }
    void bl (Group& g, const char* id, const String& name, bool def)
    {
        g.addChild (std::make_unique<AudioParameterBool> (ParameterID { id, version }, name, def));
    }
    void in (Group& g, const char* id, const String& name, int lo, int hi, int def)
    {
        g.addChild (std::make_unique<AudioParameterInt> (ParameterID { id, version }, name, lo, hi, def));
    }

    StringArray divisions()
    {
        return { "1/64", "1/32T", "1/32", "1/32D", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1 bar" };
    }

    void addModuleParameters (ModuleId id, Group& g)
    {
        const auto pctF = [] (float v) { return pct (v); };
        switch (id)
        {
            case ModuleId::saturation:
                ch (g, "sat_mode", "Saturation Mode", { "tube", "tape", "diode", "fold", "bit" }, 0);
                fl (g, "sat_tone", "Saturation Tone", -1.0f, 1.0f, 0.0f, [] (float v) { return v > 0.01f ? "bright " + pct (v) : (v < -0.01f ? "dark " + pct (-v) : String ("neutral")); });
                fl (g, "sat_bias", "Saturation Bias", 0.0f, 1.0f, 0.25f, pctF);
                fl (g, "sat_lowcut", "Saturation Low Cut", 20.0f, 600.0f, 20.0f, hz, 120.0f);
                bl (g, "sat_autogain", "Saturation Auto Gain", true);
                break;

            case ModuleId::tape:
                fl (g, "tap_wow", "Tape Wow", 0.0f, 1.0f, 0.35f, pctF);
                fl (g, "tap_flutter", "Tape Flutter", 0.0f, 1.0f, 0.25f, pctF);
                fl (g, "tap_noise", "Tape Noise", 0.0f, 1.0f, 0.25f, pctF);
                ch (g, "tap_noisetype", "Tape Noise Type", { "hiss", "vinyl", "hum", "all" }, 1);
                fl (g, "tap_duck", "Tape Noise Duck", 0.0f, 1.0f, 0.5f, pctF);
                ch (g, "tap_speed", "Tape Speed", { "7.5 ips", "15 ips", "30 ips" }, 1);
                bl (g, "tap_stop", "Tape Stop", false);
                break;

            case ModuleId::enhancer:
                fl (g, "enh_body", "Enhancer Body", 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "enh_clarity", "Enhancer Clarity", 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "enh_presence", "Enhancer Presence", 0.0f, 1.0f, 0.4f, pctF);
                fl (g, "enh_air", "Enhancer Air", 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "enh_bodyfreq", "Enhancer Body Freq", 40.0f, 250.0f, 90.0f, hz, 100.0f);
                fl (g, "enh_airfreq", "Enhancer Air Freq", 5000.0f, 16000.0f, 10000.0f, hz, 9000.0f);
                fl (g, "enh_dynamic", "Enhancer Dynamics", 0.0f, 1.0f, 0.5f, pctF);
                break;

            case ModuleId::wider:
                ch (g, "wid_mode", "Wider Mode", { "mid/side", "micro-shift", "haas" }, 1);
                fl (g, "wid_monobass", "Wider Mono Bass", 20.0f, 400.0f, 120.0f, hz, 120.0f);
                fl (g, "wid_shift", "Wider Shift", 1.0f, 30.0f, 9.0f, [] (float v) { return String (v, 1) + " ct"; });
                fl (g, "wid_haas", "Wider Haas", 1.0f, 30.0f, 12.0f, ms);
                break;

            case ModuleId::sparkless:
                fl (g, "spk_grain", "Sparkless Grain Size", 10.0f, 500.0f, 90.0f, ms, 100.0f);
                fl (g, "spk_density", "Sparkless Density", 1.0f, 120.0f, 18.0f, [] (float v) { return String (v, v < 10.0f ? 1 : 0) + " /s"; }, 20.0f);
                in (g, "spk_pitch", "Sparkless Pitch", -24, 24, 12);
                fl (g, "spk_spray", "Sparkless Spray", 0.0f, 1.0f, 0.4f, pctF);
                fl (g, "spk_position", "Sparkless Position", 0.0f, 2000.0f, 150.0f, ms, 300.0f);
                fl (g, "spk_pitchrand", "Sparkless Interval Chance", 0.0f, 1.0f, 0.3f, pctF);
                fl (g, "spk_reverse", "Sparkless Reverse", 0.0f, 1.0f, 0.2f, pctF);
                fl (g, "spk_spread", "Sparkless Spread", 0.0f, 1.0f, 0.8f, pctF);
                fl (g, "spk_feedback", "Sparkless Feedback", 0.0f, 0.85f, 0.2f, pctF);
                bl (g, "spk_freeze", "Sparkless Freeze", false);
                bl (g, "spk_sync", "Sparkless Sync", false);
                break;

            case ModuleId::delay:
                ch (g, "dly_time", "Delay Time", divisions(), 9);
                fl (g, "dly_feedback", "Delay Feedback", 0.0f, 0.95f, 0.4f, pctF);
                ch (g, "dly_mode", "Delay Mode", { "clean", "tape", "ping-pong", "lo-fi" }, 1);
                fl (g, "dly_hp", "Delay Low Cut", 20.0f, 2000.0f, 150.0f, hz, 200.0f);
                fl (g, "dly_lp", "Delay High Cut", 1000.0f, 20000.0f, 7000.0f, hz, 5000.0f);
                bl (g, "dly_sync", "Delay Sync", true);
                fl (g, "dly_ms", "Delay Time ms", 1.0f, 2000.0f, 350.0f, ms, 300.0f);
                fl (g, "dly_duck", "Delay Duck", 0.0f, 1.0f, 0.3f, pctF);
                fl (g, "dly_mod", "Delay Modulation", 0.0f, 1.0f, 0.2f, pctF);
                fl (g, "dly_width", "Delay Width", 0.0f, 1.0f, 1.0f, pctF);
                bl (g, "dly_freeze", "Delay Freeze", false);
                break;

            case ModuleId::reverb:
                ch (g, "rev_mode", "Reverb Mode", { "room", "plate", "hall", "cloud" }, 2);
                fl (g, "rev_size", "Reverb Size", 0.0f, 1.0f, 0.6f, pctF);
                fl (g, "rev_decay", "Reverb Decay", 0.2f, 20.0f, 2.5f, sec, 2.5f);
                fl (g, "rev_predelay", "Reverb Pre-delay", 0.0f, 250.0f, 20.0f, ms, 40.0f);
                fl (g, "rev_damp", "Reverb Damping", 0.0f, 1.0f, 0.4f, pctF);
                fl (g, "rev_mod", "Reverb Modulation", 0.0f, 1.0f, 0.3f, pctF);
                fl (g, "rev_lowcut", "Reverb Low Cut", 20.0f, 1000.0f, 120.0f, hz, 150.0f);
                fl (g, "rev_width", "Reverb Width", 0.0f, 1.0f, 1.0f, pctF);
                fl (g, "rev_duck", "Reverb Duck", 0.0f, 1.0f, 0.0f, pctF);
                bl (g, "rev_freeze", "Reverb Freeze", false);
                break;

            case ModuleId::pitch:
                in (g, "pit_semis", "Pitch Semitones", -24, 24, 12);
                fl (g, "pit_cents", "Pitch Cents", -100.0f, 100.0f, 0.0f, [] (float v) { return String (roundToInt (v)) + " ct"; });
                ch (g, "pit_mode", "Pitch Mode", { "shift", "octaver", "double" }, 0);
                bl (g, "pit_formant", "Pitch Keep Formants", true);
                fl (g, "pit_glide", "Pitch Glide", 0.0f, 2.0f, 0.05f, sec, 0.3f);
                bl (g, "pit_tonal", "Pitch Keep Timbre", false);
                break;

            case ModuleId::breaker:
                ch (g, "brk_length", "Breaker Length", { "1 beat", "2 beats", "1 bar", "2 bars", "4 bars" }, 2);
                ch (g, "brk_vol", "Breaker Volume Lane", { "off", "pump", "eighths", "offbeat", "trance", "triplets", "stutter end", "chop" }, 1);
                ch (g, "brk_pan", "Breaker Pan Lane", { "off", "quarters", "eighths", "circle", "sweep", "ping" }, 0);
                ch (g, "brk_time", "Breaker Time Lane", { "off", "half-time", "reverse", "tape stop", "repeat" }, 0);
                ch (g, "brk_where", "Breaker Time Where", { "always", "last beat", "every other beat", "offbeats" }, 1);
                fl (g, "brk_smooth", "Breaker Smooth", 0.0f, 1.0f, 0.3f, pctF);
                fl (g, "brk_swing", "Breaker Swing", 0.0f, 0.5f, 0.0f, pctF);
                break;

            case ModuleId::rebotes:
            {
                const StringArray sizes { "1/64", "1/32", "1/16", "1/8", "1/4" };
                ch (g, "rbt_grid", "Rebotes Grid", { "1/4", "1/8", "1/16", "1/32" }, 1);
                ch (g, "rbt_size", "Rebotes Size", sizes, 2);
                fl (g, "rbt_bounce", "Rebotes Bounce", 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "rbt_fall", "Rebotes Fall", 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "rbt_variety", "Rebotes Variety", 0.0f, 1.0f, 0.6f, pctF);
                fl (g, "rbt_duck", "Rebotes Duck", 0.0f, 1.0f, 0.7f, pctF);
                bl (g, "rbt_ev_bounce", "Rebotes Bounce Events", true);
                bl (g, "rbt_ev_stutter", "Rebotes Stutter Events", true);
                bl (g, "rbt_ev_loop", "Rebotes Loop Events", true);
                bl (g, "rbt_ev_burst", "Rebotes Burst Events", true);
                bl (g, "rbt_ev_drop", "Rebotes Drop Events", true);
                in (g, "rbt_seed", "Rebotes Seed", 1, 999, 7);
                bl (g, "rbt_lock", "Rebotes Seed Lock", false);
                break;
            }
        }
    }
}

const std::vector<ControlSpec>& controlsFor (ModuleId id)
{
    static const std::array<std::vector<ControlSpec>, numModules> table { {
        // rebotes
        { { "rbt_grid", "grid", false, "how often the dice are rolled (amount = chance)" },
          { "rbt_size", "size", false, "length of each caught piece" },
          { "rbt_bounce", "bounce", false, "how fast the bounces speed up" },
          { "rbt_fall", "fall", false, "how much volume, pitch and tone drop on every hit" },
          { "rbt_variety", "variety", false, "how often stutters, loops, bursts and drops appear besides bounces" },
          { "rbt_duck", "duck", false, "lowers the original while a piece bounces" },
          { "rbt_ev_bounce", "bounce", true, "bounce events" },
          { "rbt_ev_stutter", "stutter", true, "stutter events" },
          { "rbt_ev_loop", "loop", true, "loop events" },
          { "rbt_ev_burst", "burst", true, "burst events" },
          { "rbt_ev_drop", "drop", true, "drop events (tape stop or reverse)" },
          { "rbt_seed", "seed", true, "the pattern used by the seed lock" },
          { "rbt_lock", "lock", true, "seed lock: the same bounces at the same place on every play and export" } },
        // breaker
        { { "brk_length", "length", false, "length of the pattern" },
          { "brk_vol", "volume", false, "volume lane pattern" },
          { "brk_pan", "pan", false, "pan lane pattern" },
          { "brk_time", "time", false, "time lane: half-time, reverse, tape stop or repeat" },
          { "brk_where", "where", false, "where the time lane acts" },
          { "brk_smooth", "smooth", true, "softens the edges of the volume and pan steps" },
          { "brk_swing", "swing", true, "swing of the 16th steps" } },
        // pitch
        { { "pit_semis", "semitones", false, "transposition (amount = blend with the original)" },
          { "pit_cents", "cents", false, "fine tune" },
          { "pit_mode", "mode", false, "shift, octaver (sub + upper octave) or double (two detuned voices)" },
          { "pit_formant", "formants", false, "keeps the character of voices when shifting" },
          { "pit_glide", "glide", true, "time to slide to a new pitch" },
          { "pit_tonal", "timbre", true, "keeps more of the original timbre in the highs" } },
        // saturation
        { { "sat_mode", "mode", false, "tube, tape, diode, fold or bit (amount = drive)" },
          { "sat_tone", "tone", false, "darker or brighter after the drive" },
          { "sat_bias", "bias", false, "asymmetry: more even harmonics (in bit mode: rate reduction)" },
          { "sat_lowcut", "low cut", true, "removes lows before the drive so they stay clean" },
          { "sat_autogain", "auto gain", true, "keeps the level steady while you drive" } },
        // tape
        { { "tap_wow", "wow", false, "slow pitch drift (amount = age of the tape)" },
          { "tap_flutter", "flutter", false, "fast pitch wobble" },
          { "tap_noise", "noise", false, "noise level" },
          { "tap_noisetype", "noise type", false, "hiss, vinyl crackle, hum or all" },
          { "tap_duck", "duck", true, "noise moves out of the way when the signal plays" },
          { "tap_speed", "speed", true, "tape speed: slower = darker with more head bump" },
          { "tap_stop", "stop", true, "tape stop: the machine slows to a halt" } },
        // enhancer
        { { "enh_body", "body", false, "weight and harmonics in the lows" },
          { "enh_clarity", "clarity", false, "dynamically cleans the muddy mids" },
          { "enh_presence", "presence", false, "forward, intelligible mids" },
          { "enh_air", "air", false, "exciter and shine in the highs" },
          { "enh_bodyfreq", "body freq", true, "where the body sits" },
          { "enh_airfreq", "air freq", true, "where the air starts" },
          { "enh_dynamic", "dynamics", true, "how much the clarity and presence react to the signal" } },
        // sparkless
        { { "spk_grain", "grain", false, "size of each grain (amount = cloud level)" },
          { "spk_density", "density", false, "grains per second" },
          { "spk_pitch", "pitch", false, "transposition of the grains" },
          { "spk_spray", "spray", false, "random position of the grains" },
          { "spk_position", "position", false, "how far back in time the grains read" },
          { "spk_pitchrand", "intervals", true, "chance of octaves and fifths on each grain" },
          { "spk_reverse", "reverse", true, "chance of a grain playing backwards" },
          { "spk_spread", "spread", true, "stereo spread of the grains" },
          { "spk_feedback", "feedback", true, "grains feed back into the buffer: evolving clouds" },
          { "spk_freeze", "freeze", true, "stops recording: the cloud holds the current sound" },
          { "spk_sync", "sync", true, "grains start on the 1/16 grid" } },
        // delay
        { { "dly_time", "time", false, "echo time synced to the tempo (amount = echo level)" },
          { "dly_feedback", "feedback", false, "how many repeats" },
          { "dly_mode", "mode", false, "clean, tape, ping-pong or lo-fi" },
          { "dly_hp", "low cut", false, "removes lows from the echoes" },
          { "dly_lp", "high cut", false, "darkens the echoes" },
          { "dly_sync", "sync", true, "tempo sync on / free time in ms" },
          { "dly_ms", "time ms", true, "free time when sync is off" },
          { "dly_duck", "duck", true, "echoes duck while you sing or play" },
          { "dly_mod", "mod", true, "modulation of the echoes" },
          { "dly_width", "width", true, "stereo width of the echoes" },
          { "dly_freeze", "freeze", true, "holds the echoes in an endless loop" } },
        // reverb
        { { "rev_mode", "mode", false, "room, plate, hall or cloud (amount = reverb level)" },
          { "rev_size", "size", false, "size of the space" },
          { "rev_decay", "decay", false, "decay time" },
          { "rev_predelay", "pre-delay", false, "gap before the reverb starts" },
          { "rev_damp", "damping", false, "how fast the highs fade" },
          { "rev_mod", "mod", true, "movement in the tail" },
          { "rev_lowcut", "low cut", true, "keeps the lows of the tail clean" },
          { "rev_width", "width", true, "stereo width of the tail" },
          { "rev_duck", "duck", true, "the tail ducks while the source plays" },
          { "rev_freeze", "freeze", true, "freezes the tail" } },
        // wider
        { { "wid_mode", "mode", false, "mid/side, micro-shift or haas (amount = width)" },
          { "wid_monobass", "mono bass", false, "below this the sound stays mono" },
          { "wid_shift", "shift", true, "detune of the micro-shift mode" },
          { "wid_haas", "haas", true, "delay of the haas mode" } },
    } };
    return table[(size_t) id];
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto percent = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return pct (v); })
                                                  .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue() / 100.0f; });
    auto decibels = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                                                   {
                                                       const auto s = String (v, 1);
                                                       return (v > 0.04f ? "+" : "") + s + " dB";
                                                   })
                                                   .withLabel ("dB");

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { inputGain, version }, "Input",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, decibels));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { outputGain, version }, "Output",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, decibels));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { mix, version }, "Mix",
                                                       NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { limiter, version }, "Safety Limiter", true));
    {
        NormalisableRange<float> lc (20.0f, 500.0f); lc.setSkewForCentre (100.0f);
        NormalisableRange<float> hc (2000.0f, 20000.0f); hc.setSkewForCentre (8000.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lowCut, version }, "Low Cut", lc, 20.0f,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v <= 20.5f ? String ("off") : hz (v); })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { highCut, version }, "High Cut", hc, 20000.0f,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 19900.0f ? String ("off") : hz (v); })));
    }

    for (size_t m = 0; m < macros.size(); ++m)
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { macros[m], version },
                                                           "Macro " + String (macroNames[m]).toUpperCase(),
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent));

    for (auto& mod : moduleTable())
    {
        const auto name = String (mod.name).toUpperCase();
        auto group = std::make_unique<AudioProcessorParameterGroup> (mod.key, name, "|");
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { onId (mod.id), version }, name + " On", false));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { amountId (mod.id), version }, name + " Amount",
                                                                NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { mixId (mod.id), version }, name + " Mix",
                                                                NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent));
        addModuleParameters (mod.id, *group);
        layout.add (std::move (group));
    }
    return layout;
}

} // namespace md::params

namespace md
{

void MacroMap::load (const juce::String& json)
{
    for (auto& row : depths) row.fill (0.0f);

    juce::var root;
    if (juce::JSON::parse (json, root).failed()) return;
    auto* list = root.getProperty ("macros", {}).getArray();
    if (list == nullptr) return;

    for (auto& macro : *list)
    {
        const auto id = macro.getProperty ("id", "").toString();
        int index = -1;
        for (size_t m = 0; m < params::macros.size(); ++m)
            if (id == params::macros[m]) index = (int) m;
        if (index < 0) continue;

        if (auto* targets = macro.getProperty ("targets", {}).getArray())
            for (auto& t : *targets)
            {
                const auto key = t.getProperty ("module", "").toString();
                for (auto& mod : moduleTable())
                    if (key == mod.key)
                        depths[(size_t) index][(size_t) mod.id] = juce::jlimit (-1.0f, 1.0f, (float) (double) t.getProperty ("depth", 0.0));
            }
    }
}

float MacroMap::apply (ModuleId id, float amount, const std::array<float, params::numMacros>& macroValues) const
{
    for (size_t m = 0; m < macroValues.size(); ++m)
        amount += macroValues[m] * depths[m][(size_t) id];
    return juce::jlimit (0.0f, 1.0f, amount);
}

} // namespace md
