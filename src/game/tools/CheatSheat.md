# Cheatsheet — `game/tools/` (WorldKit, CameraKit, PhysicsKit)

> Referencia rápida de los kits ya creados en `game/tools/` para armar escenas, cámaras y física a partir de estructuras de datos.

---

## 1. `WorldKit` (`WorldKit.h` / `WorldKit.cpp`)
Construye, actualiza y dibuja piezas del mundo (cajas, cilindros, esferas, rampas, cápsulas, conos, tuberías, arcos, escaleras y zonas) usando `raylib` / `rlgl`, con soporte opcional de loops de audio 3D y enlace a física.

### Ciclo de vida y lote
- `WorldKit_Clear()` — Elimina todas las piezas y detiene sus loops de audio activos.
- `WorldKit_ClearByTag(const char *tag)` — Elimina solo piezas que coincidan con `tag` (ej. `"map"`, `"zone"`).
- `WorldKit_Reserve(size_t count)` — Reserva capacidad en el contenedor antes de spawnear en masa.
- `WorldKit_Spawn(const WorldPieceDesc &desc)` — Crea una pieza y devuelve su `runtimeId` (`uint32_t`).
- `WorldKit_SpawnBatch(const WorldPieceDesc *pieces, size_t count)` — Crea un arreglo de piezas en una llamada.
- `WorldKit_Update(float dt)` — Sincroniza piezas dinámicas y actualiza loops 3D.
- `WorldKit_Draw()` — Dibuja todas las piezas activas y visibles.

### Helpers rápidos de geometría
- `WorldKit_AddFloor(name, x, y, z, width, depth, thickness, color)` — Suelo estático.
- `WorldKit_AddWall(name, x, y, z, width, height, thickness, color)` — Muro estático.
- `WorldKit_AddPlatform(name, x, y, z, width, depth, thickness, color)` — Plataforma elevada.
- `WorldKit_AddRamp(name, x, y, z, width, height, depth, pitchDeg, color)` — Rampa inclinada.
- `WorldKit_AddCylinder(name, x, y, z, radius, height, staticBody, mass, color)` — Cilindro / columna.
- `WorldKit_AddSphere(name, x, y, z, radius, staticBody, mass, color)` — Esfera / orbe.
- `WorldKit_AddCapsule(name, x, y, z, radius, height, staticBody, mass, color)` — Cápsula / poste redondeado.
- `WorldKit_AddCone(name, x, y, z, radius, height, staticBody, mass, color)` — Cono / baliza.
- `WorldKit_AddPipe(name, x, y, z, radius, height, rotX, rotZ, color)` — Tubería con anillos.
- `WorldKit_AddArch(name, x, y, z, width, height, thickness, color)` — Arco de dos pilares y viga.
- `WorldKit_AddStairs(name, x, y, z, width, totalHeight, totalDepth, steps, color)` — Escalera escalonada.
- `WorldKit_AddZone(name, tag, x, y, z, width, height, depth, wireColor)` — Zona/trigger wireframe no sólida.

### Edición en vivo y consulta
- `WorldKit_SetPos(runtimeId, x, y, z)`
- `WorldKit_SetRot(runtimeId, rx, ry, rz)`
- `WorldKit_SetActive(runtimeId, bool active)`
- `WorldKit_SetVisible(runtimeId, bool visible)`
- `WorldKit_SetColor(runtimeId, uint32_t rgba)`
- `int WorldKit_FindIdByName(const char *name)` — Devuelve `runtimeId` o `-1`.
- `size_t WorldKit_Count()` / `const WorldPieceInstance *WorldKit_Get(size_t index)`

---

## 2. `CameraKit` (`CameraKit.h` / `CameraKit.cpp`)
Gestiona una `Camera3D` de Raylib a través de `CameraKitDesc` y `CameraKitState`.

### Modos (`CameraKitMode`)
- `FirstPerson` — Anclada a `targetPos` + `eyeOffsetY` con `yaw` y `pitch`.
- `Chase` — Sigue a `targetPos` con `distance`, `followOffset` y suavizado (`smoothSpeed`).
- `Orbit` — Orbita alrededor de `targetPos` con `yaw`, `pitch` y `distance`.
- `FreeFly` — Cámara libre con desplazamiento en 3D y orientación angular.
- `Fixed` — Posición (`position`) y punto de mira (`lookAt`) fijos.

### Funciones
- `CameraKit_Init(CameraKitState &state, const CameraKitDesc &desc)`
- `CameraKit_SetMode(CameraKitState &state, CameraKitMode mode)`
- `CameraKit_SetTarget(CameraKitState &state, float x, float y, float z)`
- `CameraKit_AddOrbitInput(CameraKitState &state, float dYaw, float dPitch, float dZoom)`
- `CameraKit_AddFreeMove(CameraKitState &state, float forward, float right, float up, float dt)`
- `CameraKit_Update(CameraKitState &state, float dt)` — Actualiza `state.rlCam`.

---

## 3. `PhysicsKit` (`PhysicsKit.h` / `PhysicsKit.cpp`)
Capa genérica para cuerpos rígidos (`Box`, `Sphere`, `Capsule`, `Cylinder`), modos `Static` / `Dynamic` / `Kinematic`, sensores, fuerzas/impulsos, *raycasts* y sincronización con `WorldKit`.

### Ciclo de vida y cuerpos
- `PhysicsKit_Init(float gravityY = -18.0f)`
- `PhysicsKit_Clear()` / `PhysicsKit_Shutdown()`
- `uint32_t PhysicsKit_CreateBody(const PhysBodyDesc &desc)`
- `bool PhysicsKit_DestroyBody(uint32_t bodyId)`
- `bool PhysicsKit_SetActive(uint32_t bodyId, bool active)`

### Transformación, velocidad y fuerzas
- `bool PhysicsKit_SetTransform(uint32_t bodyId, PhysVec3 pos, PhysVec3 rotDeg)`
- `bool PhysicsKit_GetTransform(uint32_t bodyId, PhysVec3 &outPos, PhysVec3 &outRotDeg)`
- `bool PhysicsKit_SetLinearVelocity(uint32_t bodyId, PhysVec3 vel)`
- `bool PhysicsKit_GetLinearVelocity(uint32_t bodyId, PhysVec3 &outVel)`
- `bool PhysicsKit_ApplyImpulse(uint32_t bodyId, PhysVec3 impulse)`
- `bool PhysicsKit_ApplyForce(uint32_t bodyId, PhysVec3 force)`

### Consultas y sincronización
- `PhysRaycastHit PhysicsKit_Raycast(PhysVec3 origin, PhysVec3 dir, float maxDist)`
- `bool PhysicsKit_PointInSensor(PhysVec3 point, uint32_t &outOwnerId)`
- `void PhysicsKit_Step(float dt)`
- `void PhysicsKit_SyncToWorldKit()` — Copia `pos` y `rotDeg` de cuerpos dinámicos hacia piezas de `WorldKit` enlazadas por `ownerId`.
- `size_t PhysicsKit_Count()` / `const PhysBodyState *PhysicsKit_Get(size_t index)`

---

## 4. Patrón de uso por frame
```cpp
PhysicsKit_Step(dt);
PhysicsKit_SyncToWorldKit();
WorldKit_Update(dt);
CameraKit_Update(cam, dt);

BeginMode3D(cam.rlCam);
    WorldKit_Draw();
EndMode3D();
