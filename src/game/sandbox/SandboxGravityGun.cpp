#include "SandboxGravityGun.h"

uint32_t SbGun_Held() { return 0; }
void SbGun_Reset() {}
void SbGun_Tick(float dt) { (void)dt; }
void SbGun_Update(Vector3 camPos, Vector3 forward) { (void)camPos; (void)forward; }
void SbGun_FixedStep(Vector3 camPos, Vector3 forward) { (void)camPos; (void)forward; }
void SbGun_DrawDebug(Vector3 camPos, Vector3 forward) { (void)camPos; (void)forward; }