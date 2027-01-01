// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Optional game-recorded WAV cues for the PS4RT settings menu.
// The original synthesized cues remain the fallback when WAVs are absent.
// Multiple SDL3 streams allow long ringing tails to overlap during fast scrolling.
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace Ps4RtMenuSounds {

enum class Cue : unsigned { Navigate, Confirm, Cancel, Open, Trophy, Count };
constexpr int kSampleRate = 48000;
// Preserve the user's requested gain up to 200% when there is headroom.
// The cue peak cap is not a master-volume change and avoids hard clipping.
inline float TrophyGain(int percent,float peak) {
    if(!std::isfinite(peak) || peak<0.f)return 0.f;
    const float requested=float(std::clamp(percent,0,200))*.01f;
    return peak>0.f?std::min(requested,0.98f/peak):requested;
}

// Retained as a device-independent synthetic fallback (also used by the unit test).
inline std::vector<float> MakeCue(Cue cue) {
    const float duration = cue == Cue::Navigate ? 0.035f :
                           cue == Cue::Confirm ? 0.105f :
                           cue == Cue::Cancel ? 0.095f :
                           cue == Cue::Trophy ? 0.24f : 0.135f;
    const int count = int(float(kSampleRate) * duration);
    std::vector<float> samples(size_t(count), 0.0f);
    constexpr float kTau = 6.2831853071795864769f;
    float phase = 0.0f;
    for (int i = 0; i < count; ++i) {
        const float progress = float(i) / float(count - 1);
        const float t = float(i) / float(kSampleRate);
        const float attack = std::min(t / 0.004f, 1.0f);
        const float release = (1.0f - progress) * (1.0f - progress);
        float frequency = 0.0f;
        float overtone = 0.0f;
        switch (cue) {
        case Cue::Navigate:
            frequency = 950.0f + 220.0f * progress;
            overtone = 0.20f;
            break;
        case Cue::Confirm:
            frequency = progress < 0.35f ? 685.0f : 920.0f;
            overtone = 0.32f;
            break;
        case Cue::Cancel:
            frequency = 580.0f - 230.0f * progress;
            overtone = 0.10f;
            break;
        case Cue::Open:
            frequency = 520.0f + 520.0f * progress;
            overtone = 0.30f;
            break;
        case Cue::Trophy:
            frequency = 1050.0f - 410.0f * std::exp(-11.0f * progress);
            overtone = 0.24f * (1.0f - progress);
            break;
        default:
            return {};
        }
        phase += kTau * frequency / float(kSampleRate);
        const float tone = std::sin(phase) + overtone * std::sin(2.0f * phase);
        samples[size_t(i)] = 0.32f * attack * release * tone;
    }
    return samples;
}

class Player {
    struct Sample {
        SDL_AudioSpec format{};
        std::vector<Uint8> pcm;
        bool recorded = false;
        float peak = 0.5f;
    };

    std::array<Sample, unsigned(Cue::Count)> samples_{};
    std::array<std::vector<SDL_AudioStream*>, unsigned(Cue::Count)> voices_{};
    std::array<size_t, unsigned(Cue::Count)> next_voice_{};
    std::array<Sample,4> trophy_samples_{};
    std::array<SDL_AudioStream*,4> trophy_voices_{};
    SDL_AudioDeviceID device_ = 0;
    Uint64 last_navigation_ms_ = 0;
    float gain_ = 0.0f;
    bool initialized_ = false;

    static constexpr const char* kFilenames[] = {
        "navigate.wav", "confirm.wav", "cancel.wav", "open.wav", nullptr
    };
    static constexpr unsigned kVoiceCounts[] = {12, 2, 2, 1, 1};

    static Sample Synth(Cue cue) {
        Sample sample;
        const std::vector<float> wave = MakeCue(cue);
        sample.format.format = SDL_AUDIO_F32;
        sample.format.channels = 1;
        sample.format.freq = kSampleRate;
        sample.pcm.resize(wave.size() * sizeof(float));
        if (!wave.empty()) std::memcpy(sample.pcm.data(), wave.data(), sample.pcm.size());
        return sample;
    }

    static bool LoadSample(const char* directory, const char* filename, Sample& out) {
        if (!directory || !*directory || !filename) return false;
        const std::string path = std::string(directory) + "/" + filename;
        SDL_AudioSpec spec{};
        Uint8* raw = nullptr;
        Uint32 length = 0;
        if (!SDL_LoadWAV(path.c_str(), &spec, &raw, &length)) return false;
        // Guard against accidentally loading a giant recording instead of one menu cue.
        const bool valid = length > 0 && length <= 2u * 1024u * 1024u &&
                           spec.channels >= 1 && spec.channels <= 2 &&
                           spec.freq >= 8000 && spec.freq <= 192000;
        if (valid) {
            out.format = spec;
            out.pcm.assign(raw, raw + length);
            out.recorded = true;
        } else {
            std::fprintf(stderr, "Overlay sounds: invalid/oversized WAV: %s\n", path.c_str());
        }
        SDL_free(raw);
        return valid;
    }

    static bool MeasureTrophyPeak(Sample& sample) {
        SDL_AudioSpec dst=sample.format;
        dst.format=SDL_AUDIO_F32;
        Uint8* raw=nullptr;int length=0;
        if(!SDL_ConvertAudioSamples(&sample.format,sample.pcm.data(),int(sample.pcm.size()),
                                    &dst,&raw,&length))return false;
        // Meter only: original WAV bytes and playback PCM remain unchanged.
        float peak=0.f;
        bool valid=raw && length>0 && length%int(sizeof(float))==0;
        for(int at=0;valid && at<length;at+=int(sizeof(float))) {
            float value=0.f;std::memcpy(&value,raw+at,sizeof(value));
            if(!std::isfinite(value)){valid=false;break;}
            peak=std::max(peak,std::fabs(value));
        }
        SDL_free(raw);
        if(valid)sample.peak=peak;
        return valid;
    }

public:
    void Init(const char* trophy_directory=nullptr) {
        if (initialized_) return;
        initialized_ = true;
        if (const char* setting = std::getenv("PS4RT_MENU_SOUNDS");
            setting && (!std::strcmp(setting, "0") || !std::strcmp(setting, "off"))) {
            std::printf("Overlay sounds: disabled by PS4RT_MENU_SOUNDS\n");
            return;
        }
        const char* volume = std::getenv("PS4RT_MENU_SOUND_VOLUME");
        gain_ = volume ? float(std::clamp(std::atoi(volume), 0, 100)) / 100.0f : 0.65f;
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            std::fprintf(stderr, "Overlay sounds: SDL audio init failed: %s\n", SDL_GetError());
            return;
        }

        const char* directory = std::getenv("PS4RT_MENU_SOUND_DIR");
        unsigned recorded_count = 0;
        for (unsigned i = 0; i < unsigned(Cue::Count); ++i) {
            if (LoadSample(directory,kFilenames[i],samples_[i])) {
                ++recorded_count;
            } else {
                samples_[i] = Synth(Cue(i));
            }
        }
        device_ = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
        if (!device_) {
            std::fprintf(stderr, "Overlay sounds: could not open audio device: %s\n", SDL_GetError());
            return;
        }

        for (unsigned i = 0; i < unsigned(Cue::Count); ++i) {
            const Sample& sample = samples_[i];
            auto& voices = voices_[i];
            for (unsigned j = 0; j < kVoiceCounts[i]; ++j) {
                SDL_AudioStream* voice = SDL_CreateAudioStream(&sample.format, nullptr);
                if (!voice) break;
                if (!SDL_BindAudioStream(device_, voice)) {
                    SDL_DestroyAudioStream(voice);
                    break;
                }
                // Repeated navigation chimes overlap; reduce their gain slightly.
                SDL_SetAudioStreamGain(voice, gain_ * (i == unsigned(Cue::Navigate) ? 0.80f : 1.0f));
                voices.push_back(voice);
            }
        }

        unsigned streams = 0;
        for (const auto& voices : voices_) streams += unsigned(voices.size());
        if (!streams) {
            std::fprintf(stderr, "Overlay sounds: failed to bind audio streams: %s\n", SDL_GetError());
            SDL_CloseAudioDevice(device_);
            device_ = 0;
            return;
        }
        // These optional WAVs are supplied locally by the owner; missing or invalid
        // files use the existing synthesized trophy cue, never network access.
        static constexpr const char* filenames[]={"legacy.wav","legacy-platinum.wav","modern.wav","modern-platinum.wav"};
        for(unsigned i=0;i<trophy_samples_.size();++i) {
            auto& sample=trophy_samples_[i];
            if(!LoadSample(trophy_directory,filenames[i],sample) || !MeasureTrophyPeak(sample))continue;
            auto* voice=SDL_CreateAudioStream(&sample.format,nullptr);
            if(!voice)continue;
            if(!SDL_BindAudioStream(device_,voice)) {SDL_DestroyAudioStream(voice);continue;}
            SDL_SetAudioStreamGain(voice,gain_);trophy_voices_[i]=voice;++recorded_count;++streams;
        }
        SDL_ResumeAudioDevice(device_);
        std::printf("Overlay sounds: ready (%u WAV cues, %u voices, volume %d%%)\n",
                    recorded_count, streams, int(gain_ * 100.0f));
    }

    bool PlayTrophy(int style_base,bool platinum,int volume_percent) {
        if(!device_ || volume_percent<=0)return false;
        const int index=style_base+(platinum?1:0);
        if((style_base==0||style_base==2) && trophy_voices_[index] && !trophy_samples_[index].pcm.empty()) {
            auto* voice=trophy_voices_[index]; const auto& sample=trophy_samples_[index];
            SDL_ClearAudioStream(voice);
            if(!SDL_SetAudioStreamGain(voice,TrophyGain(volume_percent,sample.peak)))return false;
            return SDL_PutAudioStreamData(voice,sample.pcm.data(),int(sample.pcm.size()));
        } else {
            // Same independent volume for the existing generic fallback.
            const unsigned cue=unsigned(Cue::Trophy);
            if(voices_[cue].empty() || samples_[cue].pcm.empty())return false;
            auto* voice=voices_[cue].front();
            SDL_ClearAudioStream(voice);
            if(!SDL_SetAudioStreamGain(voice,TrophyGain(volume_percent,samples_[cue].peak)))return false;
            return SDL_PutAudioStreamData(voice,samples_[cue].pcm.data(),int(samples_[cue].pcm.size()));
        }
    }

    void Play(Cue cue) {
        const unsigned index = unsigned(cue);
        if (index >= unsigned(Cue::Count) || !device_) return;
        if (cue == Cue::Navigate) {
            const Uint64 now = SDL_GetTicks();
            // Don't let analog jitter or frame-rate variation create an audio storm.
            // Shorter than ImGui's held-key repeat interval so each repeat can sound.
            if (last_navigation_ms_ && now - last_navigation_ms_ < 40) return;
            last_navigation_ms_ = now;
        }
        auto& voices = voices_[index];
        const Sample& sample = samples_[index];
        if (voices.empty() || sample.pcm.empty()) return;

        // Rotate through voices so tails overlap instead of truncating one another.
        SDL_AudioStream* stream = voices[next_voice_[index]++ % voices.size()];
        SDL_ClearAudioStream(stream); // clears only a voice last used many repeats ago
        SDL_PutAudioStreamData(stream, sample.pcm.data(), int(sample.pcm.size()));
    }
};

} // namespace Ps4RtMenuSounds
