#include "Audio.h"
#include "soloud.h"
#include "soloud_wav.h"
#include "soloud_wavstream.h"
#include "soloud_biquadresonantfilter.h"
#include <lua.hpp>
#include <unordered_map>
#include <memory>
#include <string>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

struct SfxEntry {
    SoLoud::Wav wav;
    float baseVol = 1.0f;
};

struct LoopEntry {
    SoLoud::Wav wav;
    SoLoud::handle handle = 0;
    float baseVol = 1.0f;
    bool is3D = false;
};

SoLoud::Soloud g_soloud;
SoLoud::BiquadResonantFilter g_muffleFilter;
bool g_initialized = false;

std::unordered_map<std::string, std::unique_ptr<SfxEntry>>  g_sfxMap;
std::unordered_map<std::string, std::unique_ptr<LoopEntry>> g_loopMap;
std::unordered_map<std::string, std::string>                 g_musicMap;

SoLoud::WavStream g_musicStream;
SoLoud::handle    g_musicHandle = 0;
bool              g_musicLoaded = false;

float g_masterVol = 1.0f;
float g_sfxVol    = 1.0f;
float g_musicVol  = 0.7f;
float g_muffle    = 0.0f;

float Clamp01(float v) {
    return (v < 0.0f) ? 0.0f : ((v > 1.0f) ? 1.0f : v);
}

float RandomRange(float a, float b) {
    return a + (b - a) * ((float)std::rand() / (float)RAND_MAX);
}

void ApplyMuffleFilter() {
    if (!g_initialized) return;
    float m = Clamp01(g_muffle);
    float freq = 18000.0f * std::pow(450.0f / 18000.0f, m);
    g_muffleFilter.setParams(SoLoud::BiquadResonantFilter::LOWPASS, freq, 1.0f);
    g_soloud.setGlobalFilter(0, m > 0.001f ? &g_muffleFilter : nullptr);
}

} // namespace

bool Audio_Init(const char *manifestPath) {
    if (g_initialized) return true;

    SoLoud::result res = g_soloud.init(
        SoLoud::Soloud::CLIP_ROUNDOFF,
        SoLoud::Soloud::AUTO,
        SoLoud::Soloud::AUTO,
        SoLoud::Soloud::AUTO,
        2
    );
    if (res != SoLoud::SO_NO_ERROR) {
        return false;
    }

    g_initialized = true;
    g_soloud.setGlobalVolume(g_masterVol);

    if (!manifestPath) return true;
    std::ifstream file(manifestPath);
    if (!file.is_open()) return true;

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        std::string type, name, path;
        float vol = 1.0f;
        if (!(iss >> type >> name >> path)) continue;
        iss >> vol;

        if (type == "sfx") {
            auto entry = std::make_unique<SfxEntry>();
            if (entry->wav.load(path.c_str()) == SoLoud::SO_NO_ERROR) {
                entry->baseVol = vol;
                g_sfxMap[name] = std::move(entry);
            }
        } else if (type == "loop") {
            auto entry = std::make_unique<LoopEntry>();
            if (entry->wav.load(path.c_str()) == SoLoud::SO_NO_ERROR) {
                entry->wav.setLooping(true);
                entry->baseVol = vol;
                g_loopMap[name] = std::move(entry);
            }
        } else if (type == "music") {
            g_musicMap[name] = path;
        }
    }

    return true;
}

void Audio_Update() {
    if (!g_initialized) return;
    g_soloud.update3dAudio();
}

void Audio_Shutdown() {
    if (!g_initialized) return;

    Audio_StopMusic();
    Audio_StopAllLoops();

    g_loopMap.clear();
    g_sfxMap.clear();
    g_musicMap.clear();

    if (g_musicLoaded) {
        g_musicStream.stop();
        g_musicLoaded = false;
    }

    g_soloud.setGlobalFilter(0, nullptr);
    g_soloud.deinit();
    g_initialized = false;
}

void Audio_SetListener(float px, float py, float pz,
                       float fx, float fy, float fz,
                       float ux, float uy, float uz) {
    if (!g_initialized) return;
    g_soloud.set3dListenerParameters(px, py, pz, fx, fy, fz, ux, uy, uz);
}

void Audio_Play(const char *name, float volMul, float pitch,
                float pan, float pitchJitter) {
    if (!g_initialized || !name) return;
    auto it = g_sfxMap.find(name);
    if (it == g_sfxMap.end() || !it->second) return;

    SfxEntry &entry = *it->second;
    float jitter = (pitchJitter > 0.0f) ? RandomRange(-pitchJitter, pitchJitter) : 0.0f;
    float finalPitch = std::max(0.1f, pitch + jitter);
    float finalVol = Clamp01(entry.baseVol * volMul * g_sfxVol);

    float slPan = std::max(-1.0f, std::min(1.0f, (pan - 0.5f) * 2.0f));

    SoLoud::handle h = g_soloud.play(entry.wav, finalVol, slPan);
    if (h != 0 && std::fabs(finalPitch - 1.0f) > 0.001f) {
        g_soloud.setRelativePlaySpeed(h, finalPitch);
    }
}

void Audio_PlayAt3D(const char *name, float x, float y, float z,
                    float volMul, float pitch, float pitchJitter) {
    if (!g_initialized || !name) return;
    auto it = g_sfxMap.find(name);
    if (it == g_sfxMap.end() || !it->second) return;

    SfxEntry &entry = *it->second;
    float jitter = (pitchJitter > 0.0f) ? RandomRange(-pitchJitter, pitchJitter) : 0.0f;
    float finalPitch = std::max(0.1f, pitch + jitter);
    float finalVol = Clamp01(entry.baseVol * volMul * g_sfxVol);

    SoLoud::handle h = g_soloud.play3d(entry.wav, x, y, z, 0.0f, 0.0f, 0.0f, finalVol);
    if (h != 0) {
        g_soloud.set3dSourceAttenuation(h, SoLoud::AudioSource::INVERSE_DISTANCE, 1.0f);
        g_soloud.set3dSourceMinMaxDistance(h, 1.5f, 50.0f);
        if (std::fabs(finalPitch - 1.0f) > 0.001f) {
            g_soloud.setRelativePlaySpeed(h, finalPitch);
        }
    }
}

void Audio_SetLoop(const char *name, float volMul, float pitch,
                   bool is3D, float x, float y, float z) {
    if (!g_initialized || !name) return;
    auto it = g_loopMap.find(name);
    if (it == g_loopMap.end() || !it->second) return;

    LoopEntry &lp = *it->second;
    float finalVol = Clamp01(lp.baseVol * volMul * g_sfxVol);

    if (finalVol <= 0.005f) {
        if (lp.handle != 0 && g_soloud.isValidVoiceHandle(lp.handle)) {
            g_soloud.stop(lp.handle);
        }
        lp.handle = 0;
        return;
    }

    lp.is3D = is3D;
    if (lp.handle == 0 || !g_soloud.isValidVoiceHandle(lp.handle)) {
        if (is3D) {
            lp.handle = g_soloud.play3d(lp.wav, x, y, z, 0.0f, 0.0f, 0.0f, finalVol);
            if (lp.handle != 0) {
                g_soloud.set3dSourceAttenuation(lp.handle, SoLoud::AudioSource::INVERSE_DISTANCE, 1.0f);
                g_soloud.set3dSourceMinMaxDistance(lp.handle, 1.5f, 50.0f);
            }
        } else {
            lp.handle = g_soloud.play(lp.wav, finalVol);
        }
    } else {
        g_soloud.setVolume(lp.handle, finalVol);
        if (is3D) {
            g_soloud.set3dSourcePosition(lp.handle, x, y, z);
        }
    }

    if (lp.handle != 0 && g_soloud.isValidVoiceHandle(lp.handle)) {
        g_soloud.setRelativePlaySpeed(lp.handle, std::max(0.1f, pitch));
    }
}

void Audio_StopLoop(const char *name) {
    if (!g_initialized || !name) return;
    auto it = g_loopMap.find(name);
    if (it == g_loopMap.end() || !it->second) return;
    if (it->second->handle != 0 && g_soloud.isValidVoiceHandle(it->second->handle)) {
        g_soloud.stop(it->second->handle);
    }
    it->second->handle = 0;
}

void Audio_StopAllLoops() {
    if (!g_initialized) return;
    for (auto &kv : g_loopMap) {
        if (!kv.second) continue;
        if (kv.second->handle != 0 && g_soloud.isValidVoiceHandle(kv.second->handle)) {
            g_soloud.stop(kv.second->handle);
        }
        kv.second->handle = 0;
    }
}

void Audio_Music(const char *name) {
    if (!g_initialized || !name) return;
    auto it = g_musicMap.find(name);
    if (it == g_musicMap.end()) return;

    Audio_StopMusic();
    if (g_musicLoaded) {
        g_musicStream.stop();
        g_musicLoaded = false;
    }

    if (g_musicStream.load(it->second.c_str()) == SoLoud::SO_NO_ERROR) {
        g_musicStream.setLooping(true);
        g_musicLoaded = true;
        g_musicHandle = g_soloud.play(g_musicStream, Clamp01(g_musicVol));
    }
}

void Audio_StopMusic() {
    if (!g_initialized) return;
    if (g_musicHandle != 0 && g_soloud.isValidVoiceHandle(g_musicHandle)) {
        g_soloud.stop(g_musicHandle);
    }
    g_musicHandle = 0;
}

void Audio_PauseMusic(bool pause) {
    if (!g_initialized || g_musicHandle == 0) return;
    if (g_soloud.isValidVoiceHandle(g_musicHandle)) {
        g_soloud.setPause(g_musicHandle, pause);
    }
}

void Audio_SetMasterVolume(float vol) {
    g_masterVol = Clamp01(vol);
    if (g_initialized) g_soloud.setGlobalVolume(g_masterVol);
}

void Audio_SetSfxVolume(float vol) {
    g_sfxVol = Clamp01(vol);
}

void Audio_SetMusicVolume(float vol) {
    g_musicVol = Clamp01(vol);
    if (g_initialized && g_musicHandle != 0 && g_soloud.isValidVoiceHandle(g_musicHandle)) {
        g_soloud.setVolume(g_musicHandle, g_musicVol);
    }
}

float Audio_GetMasterVolume() { return g_masterVol; }
float Audio_GetSfxVolume()    { return g_sfxVol; }
float Audio_GetMusicVolume()  { return g_musicVol; }

void Audio_SetMuffle(float amount) {
    g_muffle = Clamp01(amount);
    ApplyMuffleFilter();
}

float Audio_GetMuffle() {
    return g_muffle;
}

float Audio_GetPeak() {
    if (!g_initialized) return 0.0f;
    float l = g_soloud.getApproximateVolume(0);
    float r = g_soloud.getApproximateVolume(1);
    return Clamp01(0.5f * (l + r));
}

static int l_play(lua_State *S) {
    Audio_Play(luaL_checkstring(S, 1),
               (float)luaL_optnumber(S, 2, 1.0),
               (float)luaL_optnumber(S, 3, 1.0),
               (float)luaL_optnumber(S, 4, 0.5),
               (float)luaL_optnumber(S, 5, 0.0));
    return 0;
}

static int l_play3d(lua_State *S) {
    Audio_PlayAt3D(luaL_checkstring(S, 1),
                   (float)luaL_checknumber(S, 2),
                   (float)luaL_checknumber(S, 3),
                   (float)luaL_checknumber(S, 4),
                   (float)luaL_optnumber(S, 5, 1.0),
                   (float)luaL_optnumber(S, 6, 1.0),
                   (float)luaL_optnumber(S, 7, 0.05));
    return 0;
}

static int l_loop(lua_State *S) {
    Audio_SetLoop(luaL_checkstring(S, 1),
                  (float)luaL_checknumber(S, 2),
                  (float)luaL_optnumber(S, 3, 1.0),
                  lua_toboolean(S, 4) != 0,
                  (float)luaL_optnumber(S, 5, 0.0),
                  (float)luaL_optnumber(S, 6, 0.0),
                  (float)luaL_optnumber(S, 7, 0.0));
    return 0;
}

static int l_stop_loop(lua_State *S) {
    Audio_StopLoop(luaL_checkstring(S, 1));
    return 0;
}

static int l_music(lua_State *S)      { Audio_Music(luaL_checkstring(S, 1)); return 0; }
static int l_stop_music(lua_State *S) { Audio_StopMusic(); return 0; }
static int l_muffle(lua_State *S)     { Audio_SetMuffle((float)luaL_checknumber(S, 1)); return 0; }
static int l_peak(lua_State *S)       { lua_pushnumber(S, Audio_GetPeak()); return 1; }

static const luaL_Reg audioFuncs[] = {
    { "play",       l_play },
    { "play3d",     l_play3d },
    { "loop",       l_loop },
    { "stop_loop",  l_stop_loop },
    { "music",      l_music },
    { "stop_music", l_stop_music },
    { "muffle",     l_muffle },
    { "peak",       l_peak },
    { nullptr, nullptr }
};

void Script_RegisterAudio(lua_State *S) {
    lua_newtable(S);
    luaL_setfuncs(S, audioFuncs, 0);
    lua_setglobal(S, "audio");
}
