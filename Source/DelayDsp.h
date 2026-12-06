#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

/** DSP von FH Delay: ein Echo mit Zeit (frei oder im Songtempo), Feedback, Ping-Pong, Ducking und Mix.
    Ohne Latenz, alle Änderungen geglättet; Zeitänderungen gleiten wie ein Band (kein Knacksen). */
class DelayDsp
{
public:
    struct Settings
    {
        float timeMs = 375.0f;    // freie Zeit, gilt bei division == 0
        int division = 0;         // 0 = frei, sonst Notenwert aus divisionNames()
        double bpm = 120.0;       // Songtempo (Host)
        float feedback = 0.4f;    // 0 .. 0,95
        bool pingPong = false;
        float duck = 0.0f;        // 0..1: Echo wird leiser, solange Eingang spielt
        float mix = 0.15f;        // 0..1, bei 50 % trocken und Echo voll
        float pan = 0.0f;         // -1 links .. 0 Mitte .. +1 rechts (Balance der Echos)
        float tone = 0.0f;        // -1 dunkel .. 0 neutral .. +1 hell (pro Wiederholung)
    };

    /** Eckfrequenzen der Tone-Filter (Tiefpass, Hochpass) für einen Tone-Wert. */
    static std::pair<float, float> toneCutoffs (float tone);

    static constexpr float maxDelayMs = 4000.0f;
    static constexpr float maxFeedback = 0.95f;

    /** Schlüssel "choice.division.free" (frei), dann "1/32" ... "1/1" */
    static juce::StringArray divisionNames();

    /** Länge eines Notenwerts in Viertelnoten (0 bei Index 0, frei). */
    static double divisionBeats (int index);

    /** Wirksame Echozeit in ms (frei oder aus Tempo), begrenzt auf 1 .. maxDelayMs. */
    static float effectiveTimeMs (const Settings&);

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle (1 oder 2 Kanäle). */
    void process (juce::AudioBuffer<float>&, const Settings&);

private:
    struct OnePole
    {
        float s = 0.0f;
        float lowpass (float x, float G) { const float v = (x - s) * G, y = v + s; s = y + v; return y; }
    };

    void updateTone (float tone);

    double sampleRate = 44100.0;
    OnePole lp[2], hpState[2];
    float lpG = 1.0f, hpG = 0.0f;
    juce::SmoothedValue<float> panL { 1.0f }, panR { 1.0f }, tone { 0.0f };
    std::vector<float> line[2];
    int mask = 0, writePos = 0;
    double delaySamples = 0.0, delayCoef = 0.0;
    bool firstBlock = true;
    float envelope = 0.0f, envAttack = 0.0f, envRelease = 0.0f;
    juce::SmoothedValue<float> feedback { 0.0f }, pingPong { 0.0f }, duck { 0.0f }, dryGain { 1.0f }, wetGain { 0.0f };
};
