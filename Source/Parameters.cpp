#include "Parameters.h"
#include "dsp/Library.h"
#include "Text.h"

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
        return { "1/64", "1/32T", "1/32", "1/32D", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1 compás"_u };
    }

    void addModuleParameters (ModuleId id, Group& g)
    {
        const auto pctF = [] (float v) { return pct (v); };
        switch (id)
        {
            case ModuleId::saturation:
                ch (g, "sat_mode", "Saturation Modo", { "válvula"_u, "cinta", "diodo", "pliegue", "bits" }, 0);
                fl (g, "sat_tone", "Saturation Tono", -1.0f, 1.0f, 0.0f, [] (float v) { return v > 0.01f ? "brillante " + pct (v) : (v < -0.01f ? "oscuro " + pct (-v) : String ("neutro")); });
                fl (g, "sat_bias", "Saturation Bias", 0.0f, 1.0f, 0.25f, pctF);
                fl (g, "sat_lowcut", "Saturation Corte de graves", 20.0f, 600.0f, 20.0f, hz, 120.0f);
                bl (g, "sat_autogain", "Saturation Ganancia auto", true);
                break;

            case ModuleId::tape:
                fl (g, "tap_wow", "Tape+Noise Wow", 0.0f, 1.0f, 0.35f, pctF);
                fl (g, "tap_flutter", "Tape+Noise Flutter", 0.0f, 1.0f, 0.25f, pctF);
                fl (g, "tap_noise", "Tape+Noise Ruido", 0.0f, 1.0f, 0.25f, pctF);
                {
                    StringArray types { "siseo", "vinilo", "zumbido", "todos" };
                    for (auto& t : library::textures) types.add (juce::String::fromUTF8 (t.name));
                    ch (g, "tap_noisetype", "Tape+Noise Tipo de ruido", types, 1);
                }
                fl (g, "tap_duck", "Tape+Noise Esquivar ruido", 0.0f, 1.0f, 0.5f, pctF);
                ch (g, "tap_speed", "Tape+Noise Velocidad", { "7.5 ips", "15 ips", "30 ips" }, 1);
                bl (g, "tap_stop", "Tape+Noise Parada de cinta", false);
                break;

            case ModuleId::enhancer:
                fl (g, "enh_body", "Enhancer Cuerpo", 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "enh_clarity", "Enhancer Claridad", 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "enh_presence", "Enhancer Presencia", 0.0f, 1.0f, 0.4f, pctF);
                fl (g, "enh_air", "Enhancer Aire", 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "enh_bodyfreq", "Enhancer Frec. de cuerpo", 40.0f, 250.0f, 90.0f, hz, 100.0f);
                fl (g, "enh_airfreq", "Enhancer Frec. de aire", 5000.0f, 16000.0f, 10000.0f, hz, 9000.0f);
                fl (g, "enh_dynamic", "Enhancer Dinámica"_u, 0.0f, 1.0f, 0.5f, pctF);
                break;

            case ModuleId::wider:
                ch (g, "wid_mode", "Wider Modo", { "mid/side", "micro-desafinación"_u, "haas" }, 1);
                fl (g, "wid_monobass", "Wider Graves en mono", 20.0f, 400.0f, 120.0f, hz, 120.0f);
                fl (g, "wid_shift", "Wider Desafinación"_u, 1.0f, 30.0f, 9.0f, [] (float v) { return String (v, 1) + " ct"; });
                fl (g, "wid_haas", "Wider Haas", 1.0f, 30.0f, 12.0f, ms);
                break;

            case ModuleId::sparkless:
                fl (g, "spk_grain", "Sparkless Tamaño de grano"_u, 10.0f, 500.0f, 90.0f, ms, 100.0f);
                fl (g, "spk_density", "Sparkless Densidad", 1.0f, 120.0f, 18.0f, [] (float v) { return String (v, v < 10.0f ? 1 : 0) + " /s"; }, 20.0f);
                in (g, "spk_pitch", "Sparkless Tono", -24, 24, 12);
                fl (g, "spk_spray", "Sparkless Dispersión"_u, 0.0f, 1.0f, 0.4f, pctF);
                fl (g, "spk_position", "Sparkless Posición"_u, 0.0f, 2000.0f, 150.0f, ms, 300.0f);
                fl (g, "spk_pitchrand", "Sparkless Prob. de intervalos", 0.0f, 1.0f, 0.3f, pctF);
                fl (g, "spk_reverse", "Sparkless Reversa", 0.0f, 1.0f, 0.2f, pctF);
                fl (g, "spk_spread", "Sparkless Apertura", 0.0f, 1.0f, 0.8f, pctF);
                fl (g, "spk_feedback", "Sparkless Retroalimentación"_u, 0.0f, 0.85f, 0.2f, pctF);
                bl (g, "spk_freeze", "Sparkless Congelar", false);
                bl (g, "spk_sync", "Sparkless Sincronía"_u, false);
                break;

            case ModuleId::delay:
                ch (g, "dly_time", "Delay Tiempo", divisions(), 9);
                fl (g, "dly_feedback", "Delay Retroalimentación"_u, 0.0f, 0.95f, 0.4f, pctF);
                ch (g, "dly_mode", "Delay Modo", { "limpio", "cinta", "ping-pong", "lo-fi", "analógico (BBD)"_u, "difuso" }, 1);
                fl (g, "dly_hp", "Delay Corte de graves", 20.0f, 2000.0f, 150.0f, hz, 200.0f);
                fl (g, "dly_lp", "Delay Corte de agudos", 1000.0f, 20000.0f, 7000.0f, hz, 5000.0f);
                bl (g, "dly_sync", "Delay Sincronía"_u, true);
                fl (g, "dly_ms", "Delay Tiempo ms", 1.0f, 2000.0f, 350.0f, ms, 300.0f);
                fl (g, "dly_duck", "Delay Esquivar", 0.0f, 1.0f, 0.3f, pctF);
                fl (g, "dly_mod", "Delay Modulación"_u, 0.0f, 1.0f, 0.2f, pctF);
                fl (g, "dly_width", "Delay Anchura", 0.0f, 1.0f, 1.0f, pctF);
                bl (g, "dly_freeze", "Delay Congelar", false);
                break;

            case ModuleId::reverb:
                ch (g, "rev_mode", "Reverb Modo", { "cuarto", "placa", "sala", "nube" }, 2);
                fl (g, "rev_size", "Reverb Tamaño"_u, 0.0f, 1.0f, 0.6f, pctF);
                fl (g, "rev_decay", "Reverb Caída"_u, 0.2f, 20.0f, 2.5f, sec, 2.5f);
                fl (g, "rev_predelay", "Reverb Pre-retardo", 0.0f, 250.0f, 20.0f, ms, 40.0f);
                fl (g, "rev_damp", "Reverb Amortiguación"_u, 0.0f, 1.0f, 0.4f, pctF);
                fl (g, "rev_mod", "Reverb Modulación"_u, 0.0f, 1.0f, 0.3f, pctF);
                fl (g, "rev_lowcut", "Reverb Corte de graves", 20.0f, 1000.0f, 120.0f, hz, 150.0f);
                fl (g, "rev_width", "Reverb Anchura", 0.0f, 1.0f, 1.0f, pctF);
                fl (g, "rev_duck", "Reverb Esquivar", 0.0f, 1.0f, 0.0f, pctF);
                bl (g, "rev_freeze", "Reverb Congelar", false);
                ch (g, "rev_engine", "Reverb Motor", { "algorítmica"_u, "convolución"_u }, 0);
                {
                    StringArray spaces;
                    for (int i = 0; i < library::numImpulseResponses; ++i) spaces.add (library::impulseName (i));
                    ch (g, "rev_space", "Reverb Espacio", spaces, 2 * 16 + 1);   // Sala de conciertos, lejos
                }
                break;

            case ModuleId::pitch:
                in (g, "pit_semis", "Pitch Semitonos", -24, 24, 12);
                fl (g, "pit_cents", "Pitch Cents", -100.0f, 100.0f, 0.0f, [] (float v) { return String (roundToInt (v)) + " ct"; });
                ch (g, "pit_mode", "Pitch Modo", { "transponer", "octavador", "doble" }, 0);
                bl (g, "pit_formant", "Pitch Conservar formantes", true);
                fl (g, "pit_glide", "Pitch Deslizamiento", 0.0f, 2.0f, 0.05f, sec, 0.3f);
                bl (g, "pit_tonal", "Pitch Conservar timbre", false);
                break;

            case ModuleId::breaker:
                ch (g, "brk_length", "Breaker Duración"_u, { "1 tiempo", "2 tiempos", "1 compás"_u, "2 compases", "4 compases" }, 2);
                ch (g, "brk_vol", "Breaker Carril de volumen", { "apagado", "bombeo", "corcheas", "contratiempo", "trance", "tresillos", "stutter final", "picado" }, 1);
                ch (g, "brk_pan", "Breaker Carril de paneo", { "apagado", "negras", "corcheas", "círculo"_u, "barrido", "ping" }, 0);
                ch (g, "brk_time", "Breaker Carril de tiempo", { "apagado", "half-time", "reversa", "parada de cinta", "repetir" }, 0);
                ch (g, "brk_where", "Breaker Dónde actúa el tiempo"_u, { "siempre", "último tiempo"_u, "un tiempo sí y otro no"_u, "contratiempos" }, 1);
                fl (g, "brk_smooth", "Breaker Suavizado", 0.0f, 1.0f, 0.3f, pctF);
                fl (g, "brk_swing", "Breaker Swing", 0.0f, 0.5f, 0.0f, pctF);
                break;

            case ModuleId::rebotes:
            {
                const StringArray sizes { "1/64", "1/32", "1/16", "1/8", "1/4" };
                ch (g, "rbt_grid", "Bounces Rejilla", { "1/4", "1/8", "1/16", "1/32" }, 1);
                ch (g, "rbt_size", "Bounces Tamaño"_u, sizes, 2);
                fl (g, "rbt_bounce", "Bounces Rebote", 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "rbt_fall", "Bounces Caída"_u, 0.0f, 1.0f, 0.5f, pctF);
                fl (g, "rbt_variety", "Bounces Variedad", 0.0f, 1.0f, 0.6f, pctF);
                fl (g, "rbt_duck", "Bounces Esquivar", 0.0f, 1.0f, 0.7f, pctF);
                bl (g, "rbt_ev_bounce", "Bounces Eventos de rebote", true);
                bl (g, "rbt_ev_stutter", "Bounces Eventos de stutter", true);
                bl (g, "rbt_ev_loop", "Bounces Eventos de loop", true);
                bl (g, "rbt_ev_burst", "Bounces Eventos de ráfaga"_u, true);
                bl (g, "rbt_ev_drop", "Bounces Eventos de caída"_u, true);
                in (g, "rbt_seed", "Bounces Semilla", 1, 999, 7);
                bl (g, "rbt_lock", "Bounces Candado de semilla", false);
                break;
            }
        }
    }
}

const std::vector<ControlSpec>& controlsFor (ModuleId id)
{
    static const std::array<std::vector<ControlSpec>, numModules> table { {
        // bounces
        { { "rbt_grid", "rejilla", false, "cada cuánto se tiran los dados (cantidad = probabilidad)" },
          { "rbt_size", "tamaño", false, "duración de cada trozo atrapado" },
          { "rbt_bounce", "rebote", false, "qué tan rápido se aceleran los rebotes" },
          { "rbt_fall", "caída", false, "cuánto bajan volumen, tono y brillo en cada golpe" },
          { "rbt_variety", "variedad", false, "qué tan seguido aparecen stutters, loops, ráfagas y caídas además de rebotes" },
          { "rbt_duck", "esquivar", false, "baja el original mientras un trozo rebota" },
          { "rbt_ev_bounce", "rebote", true, "eventos de rebote" },
          { "rbt_ev_stutter", "stutter", true, "eventos de stutter" },
          { "rbt_ev_loop", "loop", true, "eventos de loop" },
          { "rbt_ev_burst", "ráfaga", true, "eventos de ráfaga" },
          { "rbt_ev_drop", "caída", true, "eventos de caída (parada de cinta o reversa)" },
          { "rbt_seed", "semilla", true, "el patrón que usa el candado de semilla" },
          { "rbt_lock", "candado", true, "candado de semilla: los mismos rebotes en el mismo lugar en cada reproducción y exportación" } },
        // breaker
        { { "brk_length", "duración", false, "duración del patrón" },
          { "brk_vol", "volumen", false, "patrón del carril de volumen" },
          { "brk_pan", "paneo", false, "patrón del carril de paneo" },
          { "brk_time", "tiempo", false, "carril de tiempo: half-time, reversa, parada de cinta o repetir" },
          { "brk_where", "dónde", false, "dónde actúa el carril de tiempo" },
          { "brk_smooth", "suavizado", true, "suaviza los bordes de los pasos de volumen y paneo" },
          { "brk_swing", "swing", true, "swing de los pasos de semicorchea" } },
        // pitch
        { { "pit_semis", "semitonos", false, "transposición (cantidad = mezcla con el original)" },
          { "pit_cents", "cents", false, "afinación fina" },
          { "pit_mode", "modo", false, "transponer, octavador (octava abajo + arriba) o doble (dos voces desafinadas)" },
          { "pit_formant", "formantes", false, "conserva el carácter de las voces al transponer" },
          { "pit_glide", "deslizar", true, "tiempo para deslizarse a un tono nuevo" },
          { "pit_tonal", "timbre", true, "conserva más del timbre original en los agudos" } },
        // saturation
        { { "sat_mode", "modo", false, "válvula, cinta, diodo, pliegue o bits (cantidad = drive)" },
          { "sat_tone", "tono", false, "más oscuro o más brillante después del drive" },
          { "sat_bias", "bias", false, "asimetría: más armónicos pares (en modo bits: reducción de muestreo)" },
          { "sat_lowcut", "corte graves", true, "quita graves antes del drive para que se queden limpios" },
          { "sat_autogain", "ganancia auto", true, "mantiene el nivel estable mientras subes el drive" } },
        // tape
        { { "tap_wow", "wow", false, "deriva lenta de afinación (cantidad = edad de la cinta)" },
          { "tap_flutter", "flutter", false, "temblor rápido de afinación" },
          { "tap_noise", "ruido", false, "nivel de ruido" },
          { "tap_noisetype", "tipo de ruido", false, "generadores en vivo (siseo, vinilo, zumbido, todos) o texturas de la biblioteca: cinta, casete, vinilo, shellac, zumbido y radio AM" },
          { "tap_duck", "esquivar", true, "el ruido se aparta cuando suena la señal" },
          { "tap_speed", "velocidad", true, "velocidad de la cinta: más lenta = más oscura y con más cuerpo en graves" },
          { "tap_stop", "parada", true, "parada de cinta: la máquina se frena hasta detenerse" } },
        // enhancer
        { { "enh_body", "cuerpo", false, "peso y armónicos en los graves" },
          { "enh_clarity", "claridad", false, "limpia de forma dinámica los medios turbios" },
          { "enh_presence", "presencia", false, "medios al frente e inteligibles" },
          { "enh_air", "aire", false, "excitador y brillo en los agudos" },
          { "enh_bodyfreq", "frec. cuerpo", true, "dónde se ubica el cuerpo" },
          { "enh_airfreq", "frec. aire", true, "dónde empieza el aire" },
          { "enh_dynamic", "dinámica", true, "cuánto reaccionan la claridad y la presencia a la señal" } },
        // sparkless
        { { "spk_grain", "grano", false, "tamaño de cada grano (cantidad = nivel de la nube)" },
          { "spk_density", "densidad", false, "granos por segundo" },
          { "spk_pitch", "tono", false, "transposición de los granos" },
          { "spk_spray", "dispersión", false, "posición aleatoria de los granos" },
          { "spk_position", "posición", false, "qué tan atrás en el tiempo leen los granos" },
          { "spk_pitchrand", "intervalos", true, "probabilidad de octavas y quintas en cada grano" },
          { "spk_reverse", "reversa", true, "probabilidad de que un grano suene al revés" },
          { "spk_spread", "apertura", true, "apertura estéreo de los granos" },
          { "spk_feedback", "retroalim.", true, "los granos vuelven al búfer: nubes que evolucionan" },
          { "spk_freeze", "congelar", true, "deja de grabar: la nube sostiene el sonido actual" },
          { "spk_sync", "sincronía", true, "los granos arrancan en la rejilla de 1/16" } },
        // delay
        { { "dly_time", "tiempo", false, "tiempo del eco a tempo (cantidad = nivel del eco)" },
          { "dly_feedback", "retroalim.", false, "cuántas repeticiones" },
          { "dly_mode", "modo", false, "limpio, cinta (histéresis), ping-pong, lo-fi, analógico BBD (oscurece con el tiempo) o difuso (cada repetición se vuelve nube)" },
          { "dly_hp", "corte graves", false, "quita graves a los ecos" },
          { "dly_lp", "corte agudos", false, "oscurece los ecos" },
          { "dly_sync", "sincronía", true, "a tempo / tiempo libre en ms" },
          { "dly_ms", "tiempo ms", true, "tiempo libre cuando la sincronía está apagada" },
          { "dly_duck", "esquivar", true, "los ecos bajan mientras cantas o tocas" },
          { "dly_mod", "modulación", true, "modulación de los ecos" },
          { "dly_width", "anchura", true, "anchura estéreo de los ecos" },
          { "dly_freeze", "congelar", true, "sostiene los ecos en un loop infinito" } },
        // reverb
        { { "rev_engine", "motor", false, "algorítmica (red de retardos) o convolución (biblioteca de 100 espacios modelados)" },
          { "rev_space", "espacio", false, "espacio de la biblioteca para el motor de convolución" },
          { "rev_mode", "modo", false, "cuarto, placa, sala o nube del motor algorítmico (cantidad = nivel de la reverb)" },
          { "rev_size", "tamaño", false, "tamaño del espacio (en convolución: acorta o alarga la cola)" },
          { "rev_decay", "caída", false, "tiempo de caída del motor algorítmico" },
          { "rev_predelay", "pre-retardo", false, "espacio antes de que empiece la reverb" },
          { "rev_damp", "amortiguar", false, "qué tan rápido se apagan los agudos" },
          { "rev_mod", "modulación", true, "movimiento en la cola" },
          { "rev_lowcut", "corte graves", true, "mantiene limpios los graves de la cola" },
          { "rev_width", "anchura", true, "anchura estéreo de la cola" },
          { "rev_duck", "esquivar", true, "la cola baja mientras suena la fuente" },
          { "rev_freeze", "congelar", true, "congela la cola" } },
        // wider
        { { "wid_mode", "modo", false, "mid/side, micro-desafinación o haas (cantidad = anchura)" },
          { "wid_monobass", "graves mono", false, "por debajo de esta frecuencia el sonido queda en mono" },
          { "wid_shift", "desafinación", true, "desafinación del modo micro-desafinación" },
          { "wid_haas", "haas", true, "retardo del modo haas" } },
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

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { inputGain, version }, "Entrada",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, decibels));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { outputGain, version }, "Salida",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, decibels));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { mix, version }, "Mezcla",
                                                       NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { limiter, version }, "Limitador de seguridad", true));
    {
        NormalisableRange<float> lc (20.0f, 500.0f); lc.setSkewForCentre (100.0f);
        NormalisableRange<float> hc (2000.0f, 20000.0f); hc.setSkewForCentre (8000.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lowCut, version }, "Corte de graves", lc, 20.0f,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v <= 20.5f ? String ("apagado") : hz (v); })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { highCut, version }, "Corte de agudos", hc, 20000.0f,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 19900.0f ? String ("apagado") : hz (v); })));
    }

    for (size_t m = 0; m < macros.size(); ++m)
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { macros[m], version },
                                                           "Macro " + String (macroDisplayNames[m]).toUpperCase(),
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent));

    for (auto& mod : moduleTable())
    {
        const auto name = String (mod.name).toUpperCase();
        auto group = std::make_unique<AudioProcessorParameterGroup> (mod.key, name, "|");
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { onId (mod.id), version }, name + " Encendido", false));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { amountId (mod.id), version }, name + " Cantidad",
                                                                NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { mixId (mod.id), version }, name + " Mezcla",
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
