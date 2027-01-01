// SPDX-License-Identifier: GPL-2.0-or-later
#include "ps4rt_menu_sounds.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    using namespace Ps4RtMenuSounds;
    constexpr int expected[] = {1680, 5040, 4560, 6480, 11520}; // 48kHz * duration
    static_assert(std::size(expected)==unsigned(Cue::Count));
    for (unsigned i = 0; i < unsigned(Cue::Count); ++i) {
        const auto wave = MakeCue(Cue(i));
        assert(int(wave.size()) == expected[i]);
        assert(wave.front() == 0.0f);
        assert(std::fabs(wave.back()) < 0.001f);
        bool audible = false;
        for (float sample : wave) {
            assert(std::isfinite(sample));
            assert(std::fabs(sample) <= 0.5f);
            if (std::fabs(sample) > 0.01f) audible = true;
        }
        assert(audible);
    }
    assert(TrophyGain(80,0.7f)==0.8f || std::fabs(TrophyGain(80,0.7f)-0.8f)<0.0001f);
    assert(std::fabs(TrophyGain(100,0.7f)-1.f)<0.0001f);
    assert(std::fabs(TrophyGain(200,0.35f)-2.f)<0.0001f);
    assert(TrophyGain(0,0.9f)==0.f);
    assert(TrophyGain(200,0.9f)*0.9f<=0.98001f);
    assert(TrophyGain(250,0.2f)<=2.f);
    // No device is required to create or test any UI tone.
    assert(MakeCue(Cue::Count).empty());
    // SDL dummy device tests actual queueing without touching system audio.
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER,"dummy");
#ifdef _WIN32
    assert(_putenv_s("PS4RT_MENU_SOUNDS","1")==0);
    assert(_putenv_s("PS4RT_MENU_SOUND_VOLUME","0")==0);
    assert(_putenv_s("PS4RT_MENU_SOUND_DIR","")==0);
#else
    assert(setenv("PS4RT_MENU_SOUNDS","1",1)==0);
    assert(setenv("PS4RT_MENU_SOUND_VOLUME","0",1)==0);
    assert(unsetenv("PS4RT_MENU_SOUND_DIR")==0);
#endif
    assert(std::getenv("PS4RT_MENU_SOUND_VOLUME") &&
           std::strcmp(std::getenv("PS4RT_MENU_SOUND_VOLUME"),"0")==0);
    Player player;
    player.Init();
    assert(!player.PlayTrophy(0,false,0));
    assert(player.PlayTrophy(0,false,80));
    assert(player.PlayTrophy(2,true,100));
    assert(player.PlayTrophy(-1,false,200));
    assert(SDL_GetCurrentAudioDriver() && std::strcmp(SDL_GetCurrentAudioDriver(),"dummy")==0);
    SDL_Quit();
    std::puts("Menu sounds: bounded gain, dummy playback and independent mute PASS");
}
