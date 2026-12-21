#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "DrumPatternData.h"
#include <cmath>
#include <array>

namespace DrumForge
{

//==============================================================================
// Built-in 12-Voice Analog / Physical-Modeling Preview Drum Synthesizer
// Allows instant zero-latency auditioning of all 4 Drum Lanes & 16 Articulations
// in Standalone or in DAW before routing to an external Drum Rack.
//==============================================================================
class DrumPreviewSynth
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = (newSampleRate > 1000.0) ? newSampleRate : 44100.0;
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voices)
            v = DrumVoice{};
        noiseState = 0x12345678u;
    }

    void setEnabled (bool shouldEnable) noexcept { enabled = shouldEnable; }
    bool isEnabled() const noexcept { return enabled; }

    void triggerDrum (DrumRole role, int articulation, int velocity, ArtistStyle artist) noexcept
    {
        if (!enabled)
            return;

        articulation = juce::jlimit (0, 3, articulation);
        const float velNorm = juce::jlimit (0.05f, 1.0f, static_cast<float> (velocity) / 127.0f);

        // Hi-Hat Choke: If Closed Hat (0) or Pedal Hat (2) triggers, smoothly choke any active Open Hat (1)
        if (role == DrumRole::HatsCymbal && (articulation == 0 || articulation == 2))
        {
            for (auto& v : voices)
            {
                if (v.active && v.role == DrumRole::HatsCymbal && v.articulation == 1)
                {
                    v.ampDecay = std::exp (-1.0f / (static_cast<float> (sampleRate) * 0.014f));
                }
            }
        }

        // Find free voice or steal quietest voice (or same role+articulation for clean retrigger)
        int bestIdx = 0;
        float lowestEnv = 99.0f;
        for (int i = 0; i < kNumVoices; ++i)
        {
            auto& v = voices[static_cast<size_t>(i)];
            if (!v.active)
            {
                bestIdx = i;
                break;
            }
            if (v.role == role && v.articulation == articulation)
            {
                bestIdx = i;
                break;
            }
            if (v.ampEnv < lowestEnv)
            {
                lowestEnv = v.ampEnv;
                bestIdx = i;
            }
        }

        auto& v = voices[static_cast<size_t>(bestIdx)];
        const float invSr = static_cast<float> (1.0 / sampleRate);

        v.active = true;
        v.role = role;
        v.articulation = articulation;
        v.artist = artist;
        v.velocity = velNorm;
        v.ageSamples = 0;
        v.ampEnv = 1.0f;
        v.pitchEnv = 1.0f;
        v.clickEnv = 1.0f;

        if (role == DrumRole::KickSub)
        {
            const bool isClub909 = (artist == ArtistStyle::Fisher || artist == ArtistStyle::Classic909 || artist == ArtistStyle::UKGarage);
            const bool isFelt    = (artist == ArtistStyle::Kiasmos);

            v.baseFreq  = isClub909 ? 49.0f : (isFelt ? 44.0f : 46.5f);
            if (articulation == 3) v.baseFreq = 41.0f; // Sub Kick
            v.pitchSpan = isClub909 ? 145.0f : (isFelt ? 82.0f : 110.0f);

            const float decaySec = (articulation == 2) ? 0.14f : (isClub909 ? 0.28f : 0.24f);
            v.ampDecay   = std::exp (-invSr / decaySec);
            v.pitchDecay = std::exp (-invSr / (isClub909 ? 0.018f : 0.024f));
            v.clickDecay = std::exp (-invSr / (isFelt ? 0.002f : 0.0045f));
            v.pan = 0.0f;
        }
        else if (role == DrumRole::SnareRim)
        {
            if (articulation == 1) // Rimshot / Cross-Stick
            {
                v.baseFreq   = 465.0f;
                v.pitchSpan  = 320.0f;
                v.ampDecay   = std::exp (-invSr / 0.048f);
                v.pitchDecay = std::exp (-invSr / 0.006f);
                v.clickDecay = std::exp (-invSr / 0.003f);
                v.pan = -0.06f;
            }
            else if (articulation == 2) // Hand Clap (Multi-burst 909/Soul Clap)
            {
                v.baseFreq   = 980.0f;
                v.pitchSpan  = 0.0f;
                v.ampDecay   = std::exp (-invSr / 0.165f);
                v.pitchDecay = std::exp (-invSr / 0.015f);
                v.clickDecay = std::exp (-invSr / 0.010f);
                v.pan = 0.05f;
            }
            else // Main Snare (0) or Ghost Snare (3)
            {
                const bool isGhost = (articulation == 3);
                v.baseFreq   = (artist == ArtistStyle::Burial) ? 168.0f : 186.0f;
                v.pitchSpan  = 115.0f;
                v.ampDecay   = std::exp (-invSr / (isGhost ? 0.085f : 0.145f));
                v.pitchDecay = std::exp (-invSr / 0.012f);
                v.clickDecay = std::exp (-invSr / 0.055f);
                v.pan = 0.0f;
            }
        }
        else if (role == DrumRole::HatsCymbal)
        {
            float decaySec = 0.038f; // Closed Hat
            if (articulation == 1)      decaySec = 0.250f; // Open Hat
            else if (articulation == 2) decaySec = 0.026f; // Tight Pedal Hat
            else if (articulation == 3) decaySec = 0.360f; // Ride Bell

            v.baseFreq   = (articulation == 3) ? 540.0f : 380.0f;
            v.ampDecay   = std::exp (-invSr / decaySec);
            v.pitchDecay = std::exp (-invSr / 0.010f);
            v.clickDecay = std::exp (-invSr / 0.004f);
            v.pan = (articulation == 1) ? 0.18f : ((articulation == 3) ? -0.20f : 0.12f);
        }
        else // PercFoley
        {
            if (articulation == 0) // Shaker / Tambourine
            {
                v.baseFreq   = 4200.0f;
                v.ampDecay   = std::exp (-invSr / 0.052f);
                v.pitchDecay = std::exp (-invSr / 0.018f);
                v.pan = -0.18f;
            }
            else if (articulation == 1) // Woodblock / Kalimba Perc / Clave
            {
                v.baseFreq   = (artist == ArtistStyle::Bonobo) ? 680.0f : 790.0f;
                v.pitchSpan  = 120.0f;
                v.ampDecay   = std::exp (-invSr / 0.055f);
                v.pitchDecay = std::exp (-invSr / 0.005f);
                v.pan = 0.16f;
            }
            else if (articulation == 2) // Low-Mid Tom / Conga
            {
                v.baseFreq   = (artist == ArtistStyle::Fisher) ? 102.0f : 128.0f;
                v.pitchSpan  = 64.0f;
                v.ampDecay   = std::exp (-invSr / 0.145f);
                v.pitchDecay = std::exp (-invSr / 0.022f);
                v.pan = -0.14f;
            }
            else // Foley / Snap / Metallic Click
            {
                v.baseFreq   = (artist == ArtistStyle::Burial) ? 1680.0f : 1240.0f;
                v.pitchSpan  = 950.0f;
                v.ampDecay   = std::exp (-invSr / 0.042f);
                v.pitchDecay = std::exp (-invSr / 0.004f);
                v.pan = 0.22f;
            }
        }
    }

    void render (juce::AudioBuffer<float>& buffer, int startSample, int numSamples) noexcept
    {
        if (!enabled)
            return;

        float* left  = buffer.getWritePointer (0, startSample);
        float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, startSample) : nullptr;
        const float invSr = static_cast<float> (1.0 / sampleRate);

        for (int s = 0; s < numSamples; ++s)
        {
            float mixL = 0.0f;
            float mixR = 0.0f;

            // Fast deterministic white noise generator
            noiseState = noiseState * 1664525u + 1013904223u;
            const float whiteNoise = (static_cast<float> (static_cast<int32_t> (noiseState)) / 2147483648.0f);

            for (int i = 0; i < kNumVoices; ++i)
            {
                auto& v = voices[static_cast<size_t>(i)];
                if (!v.active)
                    continue;

                v.ampEnv   *= v.ampDecay;
                v.pitchEnv *= v.pitchDecay;
                v.clickEnv *= v.clickDecay;
                v.ageSamples++;

                if (v.ampEnv < 0.0004f)
                {
                    v.active = false;
                    v.ampEnv = 0.0f;
                    continue;
                }

                float sample = 0.0f;

                if (v.role == DrumRole::KickSub)
                {
                    const float freq = v.baseFreq + v.pitchSpan * v.pitchEnv;
                    v.phase += freq * invSr;
                    if (v.phase >= 1.0f) v.phase -= 1.0f;

                    const float body = std::sin (v.phase * juce::MathConstants<float>::twoPi);
                    const float click = whiteNoise * v.clickEnv * 0.22f;
                    sample = std::tanh ((body * 1.45f + click) * v.ampEnv) * v.velocity * 0.55f;
                }
                else if (v.role == DrumRole::SnareRim)
                {
                    if (v.articulation == 1) // Woody Rimshot
                    {
                        const float freq1 = v.baseFreq + v.pitchSpan * v.pitchEnv;
                        v.phase += freq1 * invSr;
                        if (v.phase >= 1.0f) v.phase -= 1.0f;
                        v.phase2 += (freq1 * 2.38f) * invSr;
                        if (v.phase2 >= 1.0f) v.phase2 -= 1.0f;

                        const float wood = std::sin (v.phase * juce::MathConstants<float>::twoPi) * 0.7f
                                         + std::sin (v.phase2 * juce::MathConstants<float>::twoPi) * 0.45f;
                        const float snap = whiteNoise * v.clickEnv * 0.35f;
                        sample = std::tanh ((wood + snap) * 1.6f) * v.ampEnv * v.velocity * 0.42f;
                    }
                    else if (v.articulation == 2) // Multi-Burst Hand Clap
                    {
                        const float ageMs = (static_cast<float> (v.ageSamples) * invSr) * 1000.0f;
                        float burstEnv = v.ampEnv;
                        // 3 micro-slaps at 0ms, 10ms, 20ms followed by diffused reverb tail
                        if (ageMs < 28.0f)
                        {
                            const float modMs = std::fmod (ageMs, 9.5f);
                            burstEnv = std::exp (-modMs * 0.32f);
                        }
                        // Bandpass filtered clap noise
                        const float f = 0.28f;
                        const float hp = whiteNoise - v.lp1 - 0.45f * v.bp1;
                        v.bp1 += f * hp;
                        v.lp1 += f * v.bp1;
                        sample = std::tanh (v.bp1 * 2.2f) * burstEnv * v.velocity * 0.44f;
                    }
                    else // Snare (0) & Ghost Snare (3)
                    {
                        const float freq = v.baseFreq + v.pitchSpan * v.pitchEnv;
                        v.phase += freq * invSr;
                        if (v.phase >= 1.0f) v.phase -= 1.0f;
                        v.phase2 += (freq * 1.58f) * invSr;
                        if (v.phase2 >= 1.0f) v.phase2 -= 1.0f;

                        const float drumHead = (std::sin (v.phase * juce::MathConstants<float>::twoPi) * 0.65f
                                              + std::sin (v.phase2 * juce::MathConstants<float>::twoPi) * 0.35f) * v.clickEnv;
                        // High-passed snare wires
                        v.lp1 += 0.32f * (whiteNoise - v.lp1);
                        const float wires = (whiteNoise - v.lp1) * v.ampEnv * 0.85f;
                        sample = std::tanh ((drumHead + wires) * 1.35f) * v.velocity * 0.44f;
                    }
                }
                else if (v.role == DrumRole::HatsCymbal)
                {
                    // Inharmonic Metallic Matrix + Crisp High-Pass Brilliance
                    v.phase  += 304.4f * invSr; if (v.phase  >= 1.0f) v.phase  -= 1.0f;
                    v.phase2 += 522.7f * invSr; if (v.phase2 >= 1.0f) v.phase2 -= 1.0f;
                    v.phase3 += 800.0f * invSr; if (v.phase3 >= 1.0f) v.phase3 -= 1.0f;

                    const float sq1 = (v.phase  < 0.5f) ? 1.0f : -1.0f;
                    const float sq2 = (v.phase2 < 0.5f) ? 1.0f : -1.0f;
                    const float sq3 = (v.phase3 < 0.5f) ? 1.0f : -1.0f;
                    const float metal = (sq1 + sq2 + sq3) * 0.25f + whiteNoise * 0.65f;

                    // High-pass filter around 5.5 kHz
                    v.lp1 += 0.52f * (metal - v.lp1);
                    const float hpHat = metal - v.lp1;

                    sample = hpHat * v.ampEnv * v.velocity * 0.30f;
                }
                else // PercFoley
                {
                    if (v.articulation == 0) // Shaker
                    {
                        const float ageMs = (static_cast<float> (v.ageSamples) * invSr) * 1000.0f;
                        const float swell = juce::jmin (1.0f, ageMs / 12.0f); // Soft shaker grain attack
                        v.lp1 += 0.45f * (whiteNoise - v.lp1);
                        const float hpShaker = whiteNoise - v.lp1;
                        sample = hpShaker * swell * v.ampEnv * v.velocity * 0.28f;
                    }
                    else if (v.articulation == 1 || v.articulation == 3) // Woodblock / Kalimba / Foley Click
                    {
                        const float freq = v.baseFreq + v.pitchSpan * v.pitchEnv;
                        v.phase += freq * invSr;
                        if (v.phase >= 1.0f) v.phase -= 1.0f;
                        v.phase2 += (freq * 1.47f) * invSr;
                        if (v.phase2 >= 1.0f) v.phase2 -= 1.0f;

                        const float ping = std::sin (v.phase * juce::MathConstants<float>::twoPi) * 0.75f
                                         + std::sin (v.phase2 * juce::MathConstants<float>::twoPi) * 0.35f;
                        const float click = (v.articulation == 3) ? (whiteNoise * v.pitchEnv * 0.55f) : 0.0f;
                        sample = std::tanh ((ping + click) * 1.4f) * v.ampEnv * v.velocity * 0.36f;
                    }
                    else // Low-Mid Tom / Conga
                    {
                        const float freq = v.baseFreq + v.pitchSpan * v.pitchEnv;
                        v.phase += freq * invSr;
                        if (v.phase >= 1.0f) v.phase -= 1.0f;
                        const float tom = std::sin (v.phase * juce::MathConstants<float>::twoPi);
                        sample = std::tanh (tom * 1.35f) * v.ampEnv * v.velocity * 0.45f;
                    }
                }

                if (!std::isfinite (sample))
                    sample = 0.0f;

                mixL += sample * (1.0f - v.pan);
                mixR += sample * (1.0f + v.pan);
            }

            // Master soft limiter / NaN guard
            mixL = std::tanh (mixL);
            mixR = std::tanh (mixR);
            if (!std::isfinite (mixL)) mixL = 0.0f;
            if (!std::isfinite (mixR)) mixR = 0.0f;

            left[s] += mixL;
            if (right != nullptr)
                right[s] += mixR;
        }
    }

private:
    static constexpr int kNumVoices = 12;

    struct DrumVoice
    {
        bool active = false;
        DrumRole role = DrumRole::KickSub;
        int articulation = 0;
        ArtistStyle artist = ArtistStyle::Masego;
        int ageSamples = 0;
        float phase = 0.0f;
        float phase2 = 0.0f;
        float phase3 = 0.0f;
        float baseFreq = 50.0f;
        float pitchSpan = 100.0f;
        float velocity = 0.8f;
        float ampEnv = 0.0f;
        float pitchEnv = 0.0f;
        float clickEnv = 0.0f;
        float ampDecay = 0.999f;
        float pitchDecay = 0.99f;
        float clickDecay = 0.98f;
        float lp1 = 0.0f;
        float bp1 = 0.0f;
        float pan = 0.0f;
    };

    double sampleRate = 44100.0;
    bool enabled = true;
    uint32_t noiseState = 0x12345678u;
    std::array<DrumVoice, kNumVoices> voices {};
};

} // namespace DrumForge
