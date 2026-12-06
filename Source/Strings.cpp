// FH Delay: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter
        { "param.time",     "Time",      "Zeit" },
        { "param.division", "Division",  "Takt" },
        { "param.feedback", "Feedback",  "Feedback" },
        { "param.pingpong", "Ping-Pong", "Ping-Pong" },
        { "param.duck",     "Duck",      "Duck" },
        { "param.mix",      "Mix",       "Mix" },
        { "param.pan",      "Pan",       "Pan" },
        { "param.tone",     "Tone",      "Tone" },

        // Auswahl (Notenwerte sind in beiden Sprachen gleich)
        { "choice.division.free", "Free", "Frei" },

        // Werks-Presets (Kategorien Gesang, Gitarre, Kreativ kommen aus dem Kit)
        { "Slapback",            "Slapback",            "Slapback" },
        { "Gesang Achtel",       "Vocal Eighths",       "Gesang Achtel" },
        { "Ping-Pong punktiert", "Ping-Pong Dotted",    "Ping-Pong punktiert" },
        { "Gitarre Slap",        "Guitar Slap",         "Gitarre Slap" },
        { "Gitarre Viertel",     "Guitar Quarters",     "Gitarre Viertel" },
        { "Snare-Flam",          "Snare Flam",          "Snare-Flam" },
        { "Drums Achtel dunkel", "Drums Eighths Dark",  "Drums Achtel dunkel" },
        { "Synth Sechzehntel",   "Synth Sixteenths",    "Synth Sechzehntel" },
        { "Synth Triolen",       "Synth Triplets",      "Synth Triolen" },
        { "Lead weit",           "Lead Wide",           "Lead weit" },
        { "Dub-Echo",            "Dub Echo",            "Dub-Echo" },
        { "Kammfilter",          "Comb Filter",         "Kammfilter" },
        { "Endlosschleife",      "Endless Loop",        "Endlosschleife" },
    };
    return table;
}
