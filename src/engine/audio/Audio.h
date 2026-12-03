#ifndef AUDIO_H
#define AUDIO_H

struct lua_State;

bool Audio_Init(const char *manifestPath = "Configs/audio.txt");
void Audio_Update();                  // Llamar cada frame
void Audio_Shutdown();

// Oyente (cámara) para audio 3D
void Audio_SetListener(float px, float py, float pz,
                       float fx, float fy, float fz,
                       float ux, float uy, float uz);

// Reproducción 2D por nombre de acción
void Audio_Play(const char *name, float volMul = 1.0f, float pitch = 1.0f,
                float pan = 0.0f, float pitchJitter = 0.0f);

// Reproducción 3D espacial
void Audio_PlayAt3D(const char *name, float x, float y, float z,
                    float volMul = 1.0f, float pitch = 1.0f,
                    float pitchJitter = 0.0f);

// Loops (2D o 3D)
void Audio_SetLoop(const char *name, float volMul, float pitch = 1.0f,
                   bool is3D = false, float x = 0.0f, float y = 0.0f, float z = 0.0f);
void Audio_StopLoop(const char *name);
void Audio_StopAllLoops();

// Música (streaming)
void Audio_Music(const char *name);
void Audio_StopMusic();
void Audio_PauseMusic(bool pause);

// Volúmenes
void  Audio_SetMasterVolume(float vol);
void  Audio_SetSfxVolume(float vol);
void  Audio_SetMusicVolume(float vol);
float Audio_GetMasterVolume();
float Audio_GetSfxVolume();
float Audio_GetMusicVolume();

// DSP / efectos en tiempo real
void  Audio_SetMuffle(float amount); // 0.0 = claro, 1.0 = amortiguado
float Audio_GetMuffle();
float Audio_GetPeak();                // 0.0 .. 1.0 para HUD / osciloscopio

void Script_RegisterAudio(lua_State *S);

#endif
