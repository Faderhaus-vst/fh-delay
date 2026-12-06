#include "PbPlugin.h"
#include "DelayDsp.h"

using namespace juce;

namespace
{
    /** Anzeige (Schema 7a): Zeitachse 0-2 s, Echos als senkrechte Balken 4 px in pc, Höhe = Pegel, Lage =
        Panorama (L oben, R unten von der Mittellinie). Trockenes Signal bei 0 als Referenz, Status oben rechts. */
    class EchoDisplay : public pb::Display, private Timer
    {
    public:
        EchoDisplay (pb::Processor& p, std::atomic<double>& bpmRef) : processor (p), bpm (bpmRef) { startTimerHz (20); }

        void paintBackground (Graphics& g, Rectangle<float> area, const ds::AluTheme& t, Colour) override
        {
            const auto plot = plotArea (area);
            g.setFont (ds::alu::scaleFont());
            g.setColour (t.scale);
            g.drawText ("L", Rectangle<float> (area.getX() + 14.0f, plot.getY(), 20.0f, 14.0f), Justification::centredLeft);
            g.drawText ("R", Rectangle<float> (area.getX() + 14.0f, plot.getBottom() - 14.0f, 20.0f, 14.0f), Justification::centredLeft);

            g.setColour (t.gridStrong);
            g.fillRect (Rectangle<float> (plot.getX(), std::round (plot.getCentreY()), plot.getWidth(), 1.0f));
        }

        void paintContent (Graphics& g, Rectangle<float> area, const ds::AluTheme& t, Colour pc) override
        {
            const auto s = currentSettings();
            const float timeMs = DelayDsp::effectiveTimeMs (s);
            const auto plot = plotArea (area);

            // Zeitachse: 2 s, bei längeren Echos so weit, dass das erste Echo sichtbar bleibt
            const float spanMs = timeMs > 1800.0f ? std::ceil (timeMs * 1.25f / 1000.0f) * 1000.0f : 2000.0f;
            const float gridMs = spanMs > 2000.0f ? 500.0f : 250.0f, labelMs = spanMs > 2000.0f ? 1000.0f : 500.0f;
            auto xFor = [&] (float ms) { return plot.getX() + plot.getWidth() * ms / spanMs; };

            g.setFont (ds::alu::scaleFont());
            g.setColour (t.grid);
            for (float ms = gridMs; ms < spanMs - 1.0f; ms += gridMs)
                g.fillRect (Rectangle<float> (std::round (xFor (ms)), plot.getY(), 1.0f, plot.getHeight()));
            g.setColour (t.scale);
            for (float ms = 0.0f; ms < spanMs - 1.0f; ms += labelMs)
                g.drawText (secondsText (ms), Rectangle<float> (xFor (ms) + 4.0f, plot.getBottom() + 6.0f, 60.0f, 14.0f),
                            Justification::centredLeft);

            // Status oben rechts in pc: Zeit · Feedback
            const String timeText = timeMs >= 1000.0f ? String (timeMs / 1000.0f, 2) + " s" : String (roundToInt (timeMs)) + " ms";
            g.setFont (ds::alu::font (11.0f, ds::Weight::semiBold, true));
            g.setColour (pc);
            g.drawText (timeText + String::fromUTF8 (" \xc2\xb7 ") + String (roundToInt (s.feedback * 100.0f)) + " %",
                        area.reduced (12.0f, 8.0f).removeFromTop (14.0f), Justification::centredRight);

            const float centreY = plot.getCentreY(), half = plot.getHeight() * 0.5f;

            // trockenes Signal bei 0 als Referenz (weiß wie Referenzlinien)
            g.setColour (t.reference.withMultipliedAlpha (3.0f));
            g.fillRoundedRectangle (Rectangle<float> (plot.getX() - 1.5f, plot.getY(), 3.0f, plot.getHeight()), 1.5f);

            const float gL = jmin (1.0f, 1.0f - s.pan), gR = jmin (1.0f, 1.0f + s.pan);
            for (int k = 1; k <= maxEchoes; ++k)
            {
                const float ms = timeMs * (float) k;
                const float level = std::pow (s.feedback, (float) (k - 1));
                if (ms > spanMs || level < 0.02f)
                    break;
                const bool left = ! s.pingPong || (k % 2 == 1), right = ! s.pingPong || (k % 2 == 0);
                const float up = left ? level * gL * half : 0.0f, down = right ? level * gR * half : 0.0f;
                if (up + down < 0.5f)
                    continue;
                const float h = jmax (4.0f, up + down), top = centreY - up - (h - (up + down)) * 0.5f;
                Path bar;
                bar.addRoundedRectangle (Rectangle<float> (xFor (ms) - 2.0f, top, 4.0f, h), 2.0f);
                ds::alu::fillGlow (g, bar, pc, 2.2f);
            }
        }

    private:
        static constexpr int maxEchoes = 128;

        /** Zeichenfläche in der Mulde: links Platz für L/R, unten für die Zeitskala, oben für den Status. */
        static Rectangle<float> plotArea (Rectangle<float> area)
        {
            return { area.getX() + 40.0f, area.getY() + 14.0f, area.getWidth() - 52.0f, area.getHeight() - 14.0f - 26.0f };
        }

        static String secondsText (float ms)
        {
            if (ms <= 0.0f)
                return "0";
            const bool whole = std::fmod (ms, 1000.0f) == 0.0f;
            return String (ms / 1000.0f, whole ? 0 : 1) + " s";
        }

        DelayDsp::Settings currentSettings() const
        {
            DelayDsp::Settings s;
            s.timeMs = processor.param ("time");
            s.division = (int) processor.param ("division");
            s.bpm = bpm.load();
            s.feedback = processor.param ("feedback") / 100.0f;
            s.pingPong = processor.param ("pingpong") > 0.5f;
            s.mix = processor.param ("mix");
            s.pan = processor.param ("pan") / 100.0f;
            return s;
        }

        void timerCallback() override
        {
            const auto s = currentSettings();
            const String key = String (DelayDsp::effectiveTimeMs (s)) + "|" + String (s.division) + "|" + String (s.feedback)
                             + "|" + String ((int) s.pingPong) + "|" + String (s.mix) + "|" + String (s.bpm) + "|" + String (s.pan);
            if (key != lastKey)
            {
                lastKey = key;
                repaint();
            }
        }

        pb::Processor& processor;
        std::atomic<double>& bpm;
        String lastKey;
    };
}

/** FH Delay: Echo mit Zeit (frei oder im Songtempo), Feedback, Ping-Pong, Duck und Mix. */
class DelayProcessor : public pb::Processor
{
public:
    DelayProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::msParam ("time", "param.time", 1.0f, 2000.0f, 375.0f));
        layout.add (pb::choiceParam ("division", "param.division", DelayDsp::divisionNames(), 0));
        layout.add (pb::floatParam ("feedback", "param.feedback", 0.0f, 95.0f, 40.0f, "%", 0.0f, 0));
        layout.add (pb::boolParam ("pingpong", "param.pingpong", false));
        layout.add (pb::percentParam ("duck", "param.duck", 0.0f));
        layout.add (pb::percentParam ("mix", "param.mix", 0.15f));
        // ab 1.1.0 hinten angehängt, damit gespeicherte Projekte weiter laden
        layout.add (pb::panParam ("pan", "param.pan"));
        layout.add (pb::floatParam ("tone", "param.tone", -100.0f, 100.0f, 0.0f, {}, 0.0f, 0));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "time", "division", "feedback", "pingpong", "duck", "pan", "tone", "mix" }; }
    Point<int> getEditorSize() const override { return { 860, 360 }; }

    /** Takt zeigt bei Sync aus 1/8 punktiert (Soll-Bild). */
    pb::ControlStyle getControlStyle (const String& id) const override
    {
        pb::ControlStyle s;
        if (id == "division")
            s.beatShownWhenFree = DelayDsp::divisionNames().indexOf ("1/8.");
        return s;
    }

    // Takt: 0 Frei, 3 1/16, 5 1/8T, 6 1/8, 7 1/8., 9 1/4, 10 1/4.
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Gesang", "Slapback",               { { "time", 110 }, { "feedback", 8 },  { "tone", -20 }, { "mix", 18 } } },
            { "Gesang", "Gesang Achtel",          { { "division", 6 }, { "feedback", 30 }, { "duck", 50 }, { "tone", -30 }, { "mix", 20 } } },
            { "Gesang", "Ping-Pong punktiert", { { "division", 7 }, { "feedback", 40 }, { "pingpong", 1 }, { "duck", 60 }, { "tone", -20 }, { "mix", 25 } } },

            { "Gitarre", "Gitarre Slap",          { { "time", 85 },  { "feedback", 0 },  { "mix", 25 } } },
            { "Gitarre", "Gitarre Viertel",       { { "division", 9 }, { "feedback", 35 }, { "tone", -40 }, { "mix", 22 } } },

            { "Drums", "Snare-Flam",              { { "time", 30 },  { "feedback", 0 },  { "mix", 30 } } },
            { "Drums", "Drums Achtel dunkel",     { { "division", 6 }, { "feedback", 25 }, { "tone", -60 }, { "duck", 30 }, { "mix", 15 } } },

            { "Synth", "Synth Sechzehntel",       { { "division", 3 }, { "feedback", 45 }, { "pingpong", 1 }, { "mix", 25 } } },
            { "Synth", "Synth Triolen",           { { "division", 5 }, { "feedback", 50 }, { "pingpong", 1 }, { "tone", 20 }, { "mix", 25 } } },
            { "Synth", "Lead weit",               { { "division", 10 }, { "feedback", 55 }, { "pingpong", 1 }, { "duck", 40 }, { "mix", 30 } } },

            { "Kreativ", "Dub-Echo",              { { "division", 7 }, { "feedback", 80 }, { "tone", -60 }, { "mix", 35 } } },
            { "Kreativ", "Kammfilter",            { { "time", 6 },   { "feedback", 60 }, { "mix", 35 } } },
            { "Kreativ", "Endlosschleife",        { { "division", 9 }, { "feedback", 95 }, { "tone", -20 }, { "mix", 40 } } },
        };
    }
    Colour getPluginColour() const override { return Colour (0xFF3FA9FF); }
    std::unique_ptr<Component> createDisplay() override { return std::make_unique<EchoDisplay> (*this, bpm); }

    double getTailLengthSeconds() const override
    {
        const double fb = jlimit (0.0, 0.95, (double) param ("feedback") / 100.0);
        const double time = DelayDsp::maxDelayMs / 1000.0;
        return fb <= 0.001 ? time : jmin (60.0, time * (1.0 + std::log (0.001) / std::log (fb)));
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override
    {
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm())
                    bpm.store (*b);

        DelayDsp::Settings s;
        s.timeMs = param ("time");
        s.division = (int) param ("division");
        s.bpm = bpm.load();
        s.feedback = param ("feedback") / 100.0f;
        s.pingPong = param ("pingpong") > 0.5f;
        s.duck = param ("duck");
        s.mix = param ("mix");
        s.pan = param ("pan") / 100.0f;
        s.tone = param ("tone") / 100.0f;
        dsp.process (buffer, s);
    }

private:
    DelayDsp dsp;
    std::atomic<double> bpm { 120.0 };
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DelayProcessor(); }
