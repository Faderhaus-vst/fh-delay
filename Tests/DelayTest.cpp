// Messprogramm für FH Delay - läuft im Release-CI, Release nur wenn alles grün ist.
#include "DelayDsp.h"
#include "PbTest.h"

using namespace pbtest;

namespace
{
    constexpr double sr = 48000.0;

    /** Verarbeitet einen Abschnitt des Puffers (wie ein Host in Blöcken). */
    void processRange (DelayDsp& dsp, Buffer& b, int start, int length, const DelayDsp::Settings& s)
    {
        for (int pos = start; pos < start + length; pos += 512)
        {
            Buffer view (b.getArrayOfWritePointers(), b.getNumChannels(), pos, juce::jmin (512, start + length - pos));
            dsp.process (view, s);
        }
    }

    void processAll (DelayDsp& dsp, Buffer& b, const DelayDsp::Settings& s) { processRange (dsp, b, 0, b.getNumSamples(), s); }
}

int main()
{
    Report r ("FH Delay");

    // freie Zeit 250 ms, Feedback 50 %, nur Echo: Echos bei 12000 und 24000 Samples, zweites halb so laut
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 2);
        DelayDsp::Settings s;
        s.timeMs = 250.0f;
        s.feedback = 0.5f;
        s.mix = 1.0f;
        auto x = impulse (40000, 100);
        processAll (dsp, x, s);
        const float first = x.getSample (0, 12100), second = x.getSample (0, 24100);
        r.check (near (first, 1.0f, 1.0e-5f), "250 ms: erstes Echo genau nach 12000 Samples, Pegel " + fmt (first, 4));
        r.check (near (second, 0.5f, 1.0e-5f), "Feedback 50 %: zweites Echo nach 24000 Samples, Pegel " + fmt (second, 4));
        r.check (std::abs (x.getSample (0, 100)) < 1.0e-6f, "Mix 100 %: kein trockenes Signal");
    }

    // Songtempo: 1/4 bei 90 BPM = 666,67 ms = 32000 Samples; 1/8. bei 120 BPM = 375 ms = 18000 Samples
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 2);
        DelayDsp::Settings s;
        s.division = DelayDsp::divisionNames().indexOf ("1/4");
        s.bpm = 90.0;
        s.feedback = 0.0f;
        s.mix = 1.0f;
        auto x = impulse (40000, 0);
        processAll (dsp, x, s);
        const int at = indexOfPeak (x);
        r.check (at == 32000, "Tempo 1/4 bei 90 BPM: Echo bei Sample " + juce::String (at) + " (soll 32000)");

        DelayDsp dsp2;
        dsp2.prepare (sr, 512, 2);
        s.division = DelayDsp::divisionNames().indexOf ("1/8.");
        s.bpm = 120.0;
        auto y = impulse (40000, 0);
        processAll (dsp2, y, s);
        r.check (indexOfPeak (y) == 18000, "Tempo 1/8 punktiert bei 120 BPM: Echo bei Sample " + juce::String (indexOfPeak (y)) + " (soll 18000)");
    }

    // Mix 0: trockenes Signal unverändert, Latenz 0
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 2);
        DelayDsp::Settings s;
        s.mix = 0.0f;
        auto x = impulse (30000, 100);
        processAll (dsp, x, s);
        r.check (indexOfPeak (x) == 100 && near (x.getSample (0, 100), 1.0f, 1.0e-6f) && peak (x, 101) < 1.0e-6f,
                 "Mix 0 %: unverändert, Latenz 0 Samples");
    }

    // Mix 50 %: trocken und Echo beide voll
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 2);
        DelayDsp::Settings s;
        s.timeMs = 100.0f;
        s.feedback = 0.0f;
        s.mix = 0.5f;
        auto x = impulse (10000, 0);
        processAll (dsp, x, s);
        r.check (near (x.getSample (0, 0), 1.0f, 1.0e-5f) && near (x.getSample (0, 4800), 1.0f, 1.0e-5f),
                 "Mix 50 %: trocken und Echo je 0 dB");
    }

    // Ping-Pong: erstes Echo nur links, zweites nur rechts
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 2);
        DelayDsp::Settings s;
        s.timeMs = 100.0f;
        s.feedback = 0.5f;
        s.pingPong = true;
        s.mix = 1.0f;
        auto x = impulse (20000, 0);
        processAll (dsp, x, s);
        const bool ok = near (x.getSample (0, 4800), 1.0f, 1.0e-4f) && std::abs (x.getSample (1, 4800)) < 1.0e-5f
                     && near (x.getSample (1, 9600), 0.5f, 1.0e-4f) && std::abs (x.getSample (0, 9600)) < 1.0e-5f;
        r.check (ok, "Ping-Pong: 1. Echo links (" + fmt (x.getSample (0, 4800), 3) + "), 2. Echo rechts ("
                         + fmt (x.getSample (1, 9600), 3) + ")");
    }

    // Duck: solange der Eingang spielt, ist das Echo deutlich leiser; danach kommt es zurück
    {
        auto run = [] (float duck)
        {
            DelayDsp dsp;
            dsp.prepare (sr, 512, 2);
            DelayDsp::Settings s;
            s.timeMs = 250.0f;
            s.feedback = 0.5f;
            s.duck = duck;
            s.mix = 1.0f;
            auto x = sine (440.0, 1.6, sr, 0.5f);
            x.clear (24000, x.getNumSamples() - 24000);   // 0,5 s Ton, dann Stille
            processAll (dsp, x, s);
            return x;
        };
        const auto plain = run (0.0f), ducked = run (1.0f);
        const float during = rmsDb (ducked, 15000, 8000) - rmsDb (plain, 15000, 8000);
        const float after = rmsDb (ducked, 48000, 12000) - rmsDb (plain, 48000, 12000);
        r.check (during < -15.0f, "Duck 100 %: Echo während des Spielens " + fmt (during, 1) + " dB");
        r.check (after > -3.0f, "Duck 100 %: Echo nach dem Spielen wieder da (" + fmt (after, 1) + " dB)");
    }

    // Zeitänderung während des Spielens: gleitet, kein Sprung
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 2);
        DelayDsp::Settings s;
        s.timeMs = 250.0f;
        s.feedback = 0.3f;
        s.mix = 1.0f;
        auto x = sine (200.0, 2.0, sr, 0.5f);
        processRange (dsp, x, 0, 48000, s);
        s.timeMs = 330.0f;
        processRange (dsp, x, 48000, 48000, s);
        const float step = maxStep (x);
        r.check (step < 0.05f, "Zeit 250 -> 330 ms beim Spielen: kein Knackser (größter Schritt " + fmt (step, 4) + ")");
    }

    // Feedback 95 % auf lautes Rauschen: stabil, klingt ab, keine ungültigen Werte
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 2);
        DelayDsp::Settings s;
        s.timeMs = 50.0f;
        s.feedback = 0.95f;
        s.pingPong = true;
        s.mix = 1.0f;
        auto x = noise (6.0, sr, 1.0f);
        x.clear (24000, x.getNumSamples() - 24000);
        processAll (dsp, x, s);
        const float late = peak (x, x.getNumSamples() - 24000);
        r.check (allFinite (x) && peak (x) < 4.0f && late < 0.2f,
                 "Feedback 95 %: stabil, klingt ab (Spitze am Ende " + fmt (late, 3) + ")");
    }

    // Mono und Stille
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 1);
        DelayDsp::Settings s;
        s.timeMs = 10.0f;
        s.mix = 1.0f;
        s.pingPong = true;
        auto x = impulse (2000, 0, 1);
        processAll (dsp, x, s);
        r.check (indexOfPeak (x) == 480, "Mono: Echo nach 10 ms (Sample " + juce::String (indexOfPeak (x)) + ")");

        DelayDsp quietDsp;
        quietDsp.prepare (sr, 512, 2);
        auto quiet = silence (1.0, sr);
        processAll (quietDsp, quiet, {});
        r.check (peak (quiet) < 1.0e-6f, "Stille bleibt still");
    }

    // Pegel mit Standardwerten wie FH Inspect: 1 s Stille, dann 1 kHz in 6-dB-Stufen je 0,5 s bis -18 dBFS,
    // gemessen im letzten Viertel der -18-dB-Stufe. Referenz Delay: +2,1 dB; PB 1.0.0 lag bei +4,7 dB.
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 2);
        const int seg = (int) (sr * 0.5);
        Buffer x (2, (int) sr + 8 * seg);
        x.clear();
        for (int k = 0; k < 8; ++k)
            for (int i = 0; i < seg; ++i)
            {
                const float v = juce::Decibels::decibelsToGain (-60.0f + 6.0f * (float) k)
                              * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / sr);
                x.setSample (0, (int) sr + k * seg + i, v);
                x.setSample (1, (int) sr + k * seg + i, v);
            }
        processAll (dsp, x, {});
        const float gainDb = rmsDb (x, x.getNumSamples() - seg / 2, seg / 2) - (-18.0f - 3.0103f);
        r.check (gainDb > 1.0f && gainDb < 3.0f, "Standardwerte: Pegel " + fmt (gainDb, 1) + " dB (Ziel wie die Referenz ~+2 dB)");
        r.check (near (rmsDb (x, x.getNumSamples() - seg / 2, seg / 2, 0), rmsDb (x, x.getNumSamples() - seg / 2, seg / 2, 1), 0.05f),
                 "Standardwerte: links und rechts gleich laut");
    }

    // Pan: ganz rechts -> Echo links stumm, rechts voll
    {
        DelayDsp dsp;
        dsp.prepare (sr, 512, 2);
        DelayDsp::Settings s;
        s.timeMs = 10.0f;
        s.feedback = 0.0f;
        s.mix = 1.0f;
        s.pan = 1.0f;
        auto x = impulse (2000, 0);
        processAll (dsp, x, s);
        r.check (std::abs (x.getSample (0, 480)) < 1.0e-6f && near (x.getSample (1, 480), 1.0f, 1.0e-4f),
                 "Pan rechts: Echo nur rechts (R " + fmt (x.getSample (1, 480), 3) + ")");
    }

    // Tone: dunkel dämpft 8 kHz im Echo, hell dämpft 100 Hz
    {
        auto echoLevel = [] (float tone, double hz)
        {
            DelayDsp dsp;
            dsp.prepare (sr, 512, 2);
            DelayDsp::Settings s;
            s.timeMs = 50.0f;
            s.feedback = 0.0f;
            s.mix = 1.0f;
            s.tone = tone;
            auto x = sine (hz, 1.0, sr);
            processAll (dsp, x, s);
            return rmsDb (x, 24000, 24000);
        };
        const float darkHigh = echoLevel (-1.0f, 8000.0) - echoLevel (0.0f, 8000.0);
        const float brightLow = echoLevel (1.0f, 100.0) - echoLevel (0.0f, 100.0);
        r.check (darkHigh < -12.0f, "Tone dunkel: 8 kHz im Echo " + fmt (darkHigh, 1) + " dB");
        r.check (brightLow < -12.0f, "Tone hell: 100 Hz im Echo " + fmt (brightLow, 1) + " dB");
        r.check (std::abs (echoLevel (0.0f, 1000.0) - rmsDb (sine (1000.0, 1.0, sr))) < 0.1f,
                 "Tone neutral: 1 kHz unverändert");
    }

    return r.finish();
}
