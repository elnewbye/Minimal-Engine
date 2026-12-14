#ifndef AUDIO_H
#define AUDIO_H

struct lua_State;

// Initializes the audio engine and optionally loads sounds from a manifest file.
bool Audio_Init(const char *manifestPath = "Configs/audio.txt");
// Updates audio state each frame, including 3D spatialization.
void Audio_Update();                  // Llamar cada frame
// Stops playback, releases audio resources, and shuts down the audio system.
void Audio_Shutdown();

// Oyente (cámara) para audio 3D
// Sets the position, forward direction, and up vector of the 3D audio listener.
void Audio_SetListener(float px, float py, float pz,
                       float fx, float fy, float fz,
                       float ux, float uy, float uz);

// Reproducción 2D por nombre de acción
// Plays a 2D sound effect by name with volume, pitch, pan, and pitch jitter.
void Audio_Play(const char *name, float volMul = 1.0f, float pitch = 1.0f,
                float pan = 0.0f, float pitchJitter = 0.0f);

// Reproducción 3D espacial
// Plays a 3D positioned sound effect by name with volume, pitch, and pitch jitter.
void Audio_PlayAt3D(const char *name, float x, float y, float z,
                    float volMul = 1.0f, float pitch = 1.0f,
                    float pitchJitter = 0.0f);

// Loops (2D o 3D)
// Starts or updates a 2D or 3D looping sound effect by name.
void Audio_SetLoop(const char *name, float volMul, float pitch = 1.0f,
                   bool is3D = false, float x = 0.0f, float y = 0.0f, float z = 0.0f);
// Stops a specific looping sound effect by name.
void Audio_StopLoop(const char *name);
// Stops all active looping sound effects.
void Audio_StopAllLoops();

// Música (streaming)
// Starts streaming and looping a named music track.
void Audio_Music(const char *name);
// Stops the currently playing music stream.
void Audio_StopMusic();
// Pauses or resumes the currently playing music stream.
void Audio_PauseMusic(bool pause);

// Volúmenes
// Sets the global master volume.
void  Audio_SetMasterVolume(float vol);
// Sets the sound effects volume multiplier.
void  Audio_SetSfxVolume(float vol);
// Sets the music stream volume.
void  Audio_SetMusicVolume(float vol);
// Returns the current master volume.
float Audio_GetMasterVolume();
// Returns the current sound effects volume multiplier.
float Audio_GetSfxVolume();
// Returns the current music stream volume.
float Audio_GetMusicVolume();

// DSP / efectos en tiempo real
// Sets the low-pass muffle amount from 0.0 (clear) to 1.0 (muffled).
void  Audio_SetMuffle(float amount); // 0.0 = claro, 1.0 = amortiguado
// Returns the current low-pass muffle amount.
float Audio_GetMuffle();
// Returns the current output audio peak level between 0.0 and 1.0.
float Audio_GetPeak();                // 0.0 .. 1.0 para HUD / osciloscopio

// Registers audio bindings into a Lua state.
void Script_RegisterAudio(lua_State *S);

#endif
