#include "DelayDsp.h"

namespace
{
    // Notenwerte in Viertelnoten; T = Triole, . = punktiert
    struct Division { const char* name; double beats; };
    constexpr Division divisions[] = {
        { "choice.division.free", 0.0 }, { "1/32", 0.125 },      { "1/16T", 1.0 / 6.0 }, { "1/16", 0.25 },
        { "1/16.", 0.375 },     { "1/8T", 1.0 / 3.0 },  { "1/8", 0.5 },         { "1/8.", 0.75 },
        { "1/4T", 2.0 / 3.0 },  { "1/4", 1.0 },         { "1/4.", 1.5 },        { "1/2", 2.0 },
        { "1/2.", 3.0 },        { "1/1", 4.0 } };

    /** Kubische Hermite-Interpolation; bei ganzzahliger Position exakt das Sample. */
    inline float readHermite (const std::vector<float>& b, int mask, double pos)
    {
        const int i = (int) std::floor (pos);
        const float f = (float) (pos - i);
        const float xm1 = b[(size_t) ((i - 1) & mask)], x0 = b[(size_t) (i & mask)];
        const float x1 = b[(size_t) ((i + 1) & mask)], x2 = b[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
}

juce::StringArray DelayDsp::divisionNames()
{
    juce::StringArray names;
    for (auto& d : divisions)
        names.add (d.name);
    return names;
}

double DelayDsp::divisionBeats (int index)
{
    return index > 0 && index < (int) std::size (divisions) ? divisions[index].beats : 0.0;
}

float DelayDsp::effectiveTimeMs (const Settings& s)
{
    const double beats = divisionBeats (s.division);
    const double ms = beats > 0.0 ? beats * 60000.0 / juce::jlimit (20.0, 999.0, s.bpm) : (double) s.timeMs;
    return (float) juce::jlimit (1.0, (double) maxDelayMs, ms);
}

std::pair<float, float> DelayDsp::toneCutoffs (float t)
{
    t = juce::jlimit (-1.0f, 1.0f, t);
    // dunkler: Tiefpass 20 kHz -> 1 kHz; heller: Hochpass 20 Hz -> 1 kHz
    const float lowpassHz = 20000.0f * std::pow (1000.0f / 20000.0f, juce::jmax (0.0f, -t));
    const float highpassHz = 20.0f * std::pow (1000.0f / 20.0f, juce::jmax (0.0f, t));
    return { lowpassHz, highpassHz };
}

void DelayDsp::updateTone (float t)
{
    const auto [lowHz, highHz] = toneCutoffs (t);
    const float nyquistSafe = (float) sampleRate * 0.49f;
    const float gl = std::tan (juce::MathConstants<float>::pi * juce::jmin (lowHz, nyquistSafe) / (float) sampleRate);
    const float gh = std::tan (juce::MathConstants<float>::pi * juce::jmin (highHz, nyquistSafe) / (float) sampleRate);
    // um 0 herum blendet der Tiefpass auf "ganz offen" (G = 1 lässt das Signal exakt durch), damit
    // Tone 0 die Echos nicht verschmiert; der Hochpass ist bei t <= 0 ohnehin aus (G = 0)
    const float openness = juce::jmin (1.0f, juce::jmax (0.0f, -t) * 4.0f);
    lpG = 1.0f + (gl / (1.0f + gl) - 1.0f) * openness;
    hpG = t > 0.0f ? gh / (1.0f + gh) : 0.0f;
}

void DelayDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    const int needed = (int) std::ceil (sr * maxDelayMs / 1000.0) + 8;
    const int size = juce::nextPowerOfTwo (needed);
    mask = size - 1;
    for (auto& l : line)
        l.assign ((size_t) size, 0.0f);

    delayCoef = 1.0 - std::exp (-1.0 / (0.08 * sr));    // Zeitänderung gleitet mit ~80 ms
    envAttack = 1.0f - std::exp (-1.0f / (0.005f * (float) sr));
    envRelease = 1.0f - std::exp (-1.0f / (0.25f * (float) sr));

    for (auto* v : { &feedback, &pingPong, &duck, &dryGain, &wetGain, &panL, &panR, &tone })
        v->reset (sr, 0.02);

    reset();
}

void DelayDsp::reset()
{
    for (auto& l : line)
        std::fill (l.begin(), l.end(), 0.0f);
    writePos = 0;
    envelope = 0.0f;
    for (auto* f : { &lp[0], &lp[1], &hpState[0], &hpState[1] })
        f->s = 0.0f;
    firstBlock = true;
}

void DelayDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const double targetDelay = juce::jmax (3.0, effectiveTimeMs (s) * sampleRate / 1000.0);
    const float m = juce::jlimit (0.0f, 1.0f, s.mix);

    feedback.setTargetValue (juce::jlimit (0.0f, maxFeedback, s.feedback));
    pingPong.setTargetValue (s.pingPong ? 1.0f : 0.0f);
    duck.setTargetValue (juce::jlimit (0.0f, 1.0f, s.duck));
    dryGain.setTargetValue (juce::jmin (1.0f, 2.0f * (1.0f - m)));
    wetGain.setTargetValue (juce::jmin (1.0f, 2.0f * m));
    const float pan = juce::jlimit (-1.0f, 1.0f, s.pan);
    panL.setTargetValue (juce::jmin (1.0f, 1.0f - pan));     // Balance: in der Mitte beide Seiten voll
    panR.setTargetValue (juce::jmin (1.0f, 1.0f + pan));
    tone.setTargetValue (juce::jlimit (-1.0f, 1.0f, s.tone));

    if (firstBlock)
    {
        delaySamples = targetDelay;
        for (auto* v : { &feedback, &pingPong, &duck, &dryGain, &wetGain, &panL, &panR, &tone })
            v->setCurrentAndTargetValue (v->getTargetValue());
        updateTone (tone.getTargetValue());
        firstBlock = false;
    }

    const int n = buffer.getNumSamples();
    const bool stereo = buffer.getNumChannels() > 1;
    auto* l = buffer.getWritePointer (0);
    auto* r = stereo ? buffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < n; ++i)
    {
        if (tone.isSmoothing() && (i & 15) == 0)
            updateTone (tone.getCurrentValue());
        tone.skip (1);

        delaySamples += (targetDelay - delaySamples) * delayCoef;
        const double readPos = (double) writePos - delaySamples;

        const float inL = l[i], inR = stereo ? r[i] : inL;
        const float fb = feedback.getNextValue(), pp = pingPong.getNextValue();
        const float dk = duck.getNextValue(), dg = dryGain.getNextValue(), wg = wetGain.getNextValue();
        const float gL = panL.getNextValue(), gR = panR.getNextValue();

        // Ducking: Hüllkurve des Eingangs drückt das Echo
        const float level = juce::jmax (std::abs (inL), std::abs (inR));
        envelope += (level - envelope) * (level > envelope ? envAttack : envRelease);
        const float duckGain = 1.0f - dk * juce::jmin (1.0f, envelope * 2.0f);

        // Echo lesen und durch die Tone-Filter: jede Wiederholung wird ein Stück dunkler/heller
        auto readTone = [&] (int side)
        {
            const float low = lp[side].lowpass (readHermite (line[side], mask, readPos), lpG);
            return low - hpState[side].lowpass (low, hpG);
        };
        const float wetL = readTone (0);

        if (stereo)
        {
            const float wetR = readTone (1);

            // Ping-Pong: Eingang (mono) startet links, Echos wechseln die Seite
            const float mono = 0.5f * (inL + inR);
            const float writeL = (1.0f - pp) * (inL + fb * wetL) + pp * (mono + fb * wetR);
            const float writeR = (1.0f - pp) * (inR + fb * wetR) + pp * (fb * wetL);
            line[0][(size_t) writePos] = writeL;
            line[1][(size_t) writePos] = writeR;

            l[i] = dg * inL + wg * duckGain * gL * wetL;
            r[i] = dg * inR + wg * duckGain * gR * wetR;
        }
        else
        {
            line[0][(size_t) writePos] = inL + fb * wetL;
            l[i] = dg * inL + wg * duckGain * wetL;
        }

        writePos = (writePos + 1) & mask;
    }

    if (! juce::approximatelyEqual (tone.getCurrentValue(), tone.getTargetValue()))
        updateTone (tone.getCurrentValue());
}
