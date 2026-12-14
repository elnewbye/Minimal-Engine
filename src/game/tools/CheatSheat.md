# Cheat Sheet — `game/tools/`

Quick reference for the kits in `game/tools/`. Each kit is a small, self-contained module with a plain C-style API (`Kit_Verb(...)`), built to be combined: build a world, add physics, drop in actors and weapons, then draw.

| Kit | Purpose |
|---|---|
| [`WorldKit`](#1-worldkit) | Build and draw level pieces (boxes, ramps, stairs, zones...) with optional physics and 3D audio |
| [`PhysicsKit`](#2-physicskit) | Rigid bodies, raycasts, sensors (Jolt behind a small API) |
| [`MeshKit`](#3-meshkit) | Drop in a 3D model with a choice of collision presets |
| [`DrawKit`](#4-drawkit) | Lit primitives, materials, textures, models and debug shapes |
| [`ActorKit`](#5-actorkit) | Players, vehicles, turrets and props with simple built-in behavior |
| [`WeaponKit`](#6-weaponkit) | Hitscan and projectile weapons, ammo, reloading |
| [`CameraKit`](#7-camerakit) | First-person, chase, orbit, free-fly and fixed cameras |
| [`LightKit`](#8-lightkit) | Create and move lights on the shader's light slots |
| [`InputKit`](#9-inputkit) | Named input actions with keyboard, mouse and gamepad bindings |
| [`ObjGuard`](#10-objguard) | Makes `.obj` files safe to load (triangulates n-gons, drops bad faces) |

---

## 0. Conventions (read this first)

| Topic | Rule |
|---|---|
| **Axes** | Right-handed, **+Y is up**. At `yaw = 0` you look along **−Z**; positive yaw turns **right** (+X). |
| **Angles** | **Degrees** in `rotDeg` fields (WorldKit, PhysicsKit, MeshKit). **Radians** in `yaw` / `pitch` (ActorKit, CameraKit) and `spreadRad` (WeaponKit). |
| **Colors** | `uint32_t` as `0xRRGGBBAA` in WorldKit, ActorKit and WeaponKit. raylib `Color` in DrawKit, MeshKit and LightKit. |
| **IDs** | Every `Spawn` / `Create` / `Register` returns an id. **`0` means failure** (except `WorldKit_FindIdByName`, which returns `-1`). |
| **Box size** | PhysicsKit and WorldKit use **full** dimensions. DrawKit `DrawBox` takes **half** extents. |
| **Cylinder / capsule height** | PhysicsKit and WorldKit use the **total** height. DrawKit takes a **half** height. |
| **Capsule → DrawKit** | `halfHeight = height / 2 − radius` (the cylindrical middle part only; the two caps are added on top). |
| **Gravity** | Set once with `PhysicsKit_Init(gravityY)`. `gravityScale` on a body is on/off: `0` ignores gravity, any other value uses it. |

---

## 1. `WorldKit`
`WorldKit.h`

Builds, updates and draws world pieces. Pieces with `solid = true` (and all `Zone`s) get a PhysicsKit body automatically, linked by `ownerId = runtimeId`.

### Piece kinds (`WorldPieceKind`)
`Box` · `Cylinder` · `Sphere` · `Ramp` · `Capsule` · `Cone` · `Pipe` · `Arch` · `Stairs` · `Zone` · `Mesh`

### Lifecycle and batches
| Function | Description |
|---|---|
| `WorldKit_Clear()` | Removes all pieces and stops their audio loops. **Does not** destroy their physics bodies. |
| `WorldKit_ClearByTag(tag)` | Removes only pieces with that tag (`"map"`, `"zone"`...). |
| `WorldKit_Reserve(count)` | Reserves capacity before spawning many pieces. |
| `WorldKit_Spawn(desc)` | Creates one piece from a `WorldPieceDesc`. Returns its `runtimeId`. |
| `WorldKit_SpawnBatch(pieces, count)` | Creates an array of pieces in one call. |
| `WorldKit_Update(dt)` | Copies body transforms to dynamic pieces and updates 3D audio loops. |
| `WorldKit_Draw()` | Draws every active, visible piece. |

### Quick helpers
All return the piece's `runtimeId`. Defaults shown in parentheses.

| Helper | Arguments |
|---|---|
| `WorldKit_AddFloor` | `name, x, y, z, width, depth, thickness (1.0), color (0x4A5568FF)` |
| `WorldKit_AddWall` | `name, x, y, z, width, height, thickness (0.6), color` |
| `WorldKit_AddPlatform` | `name, x, y, z, width, depth, thickness (0.5), color` |
| `WorldKit_AddRamp` | `name, x, y, z, width, height, depth, pitchDeg (-20), color` |
| `WorldKit_AddCylinder` | `name, x, y, z, radius, height, staticBody (true), mass (20), color` |
| `WorldKit_AddSphere` | `name, x, y, z, radius, staticBody (false), mass (10), color` |
| `WorldKit_AddCapsule` | `name, x, y, z, radius, height, staticBody (true), mass (15), color` |
| `WorldKit_AddCone` | `name, x, y, z, radius, height, staticBody (true), mass (12), color` |
| `WorldKit_AddPipe` | `name, x, y, z, radius, height, rotX (0), rotZ (0), color` |
| `WorldKit_AddArch` | `name, x, y, z, width, height, thickness (0.8), color` |
| `WorldKit_AddStairs` | `name, x, y, z, width, totalHeight, totalDepth, steps (8), color` |
| `WorldKit_AddZone` | `name, tag, x, y, z, width, height, depth, wireColor (0x4FD1C5AA)` — non-solid trigger volume |
| `WorldKit_AddMesh` | `name, modelPath, x, y, z, sx, sy, sz (1), staticBody (true), material (nullptr), solid (false)` |

> `WorldKit_AddSphere` is **dynamic by default**; every other helper is static by default.

### Live editing and queries
| Function | Description |
|---|---|
| `WorldKit_SetPos(id, x, y, z)` | Moves the piece (and its body). |
| `WorldKit_SetRot(id, rx, ry, rz)` | Rotates the piece, in degrees (and its body). |
| `WorldKit_SetActive(id, active)` | Enables or disables the piece (and its body). |
| `WorldKit_SetVisible(id, visible)` | Shows or hides the piece. |
| `WorldKit_SetColor(id, rgba)` | Changes the color. |
| `WorldKit_FindIdByName(name)` | Returns the `runtimeId`, or `-1`. |
| `WorldKit_Count()` / `WorldKit_Get(index)` | Iterate over all pieces (`const WorldPieceInstance *`). |

### `WorldPieceDesc` fields
| Group | Fields |
|---|---|
| Identity | `name`, `tag`, `kind` |
| Transform | `pos`, `rotDeg`, `scale` (Mesh only) |
| Size | `size` (Box / Ramp / Arch / Zone / Stairs: full X, Y, Z), `radius` + `height` (Cylinder / Cone / Pipe / Capsule), `radius` (Sphere), `steps` (Stairs) |
| Look | `color`, `accentColor`, `material` (registered in DrawKit), `modelPath`, `wireframe`, `visible` |
| Physics | `solid`, `staticBody`, `mass`, `friction`, `restitution` |
| Audio | `loopSound`, `loopVol`, `loopPitch`, `muffleOnHit` |

### Physics link (what happens automatically)
- `solid = true` → a body is created (`WorldPieceInstance::physBodyId`). Non-solid pieces and Zones become **sensors**.
- Dynamic solid pieces (`staticBody = false`) are updated from their body in `WorldKit_Update`.
- To know which zone a point is in: `PhysicsKit_PointInSensor(point, ownerId)` returns the zone's `runtimeId`.

---

## 2. `PhysicsKit`
`PhysicsKit.h`

Generic rigid bodies on top of Jolt. Shapes: `Box`, `Sphere`, `Capsule`, `Cylinder`, `Mesh`. Motion: `Static`, `Dynamic`, `Kinematic`.

### Lifecycle and bodies
| Function | Description |
|---|---|
| `PhysicsKit_Init(gravityY = -18)` | Creates the world. |
| `PhysicsKit_Clear()` | Destroys **every** body (including those made by WorldKit and MeshKit). Rebuild your world after it. |
| `PhysicsKit_Shutdown()` | Destroys the world. |
| `PhysicsKit_CreateBody(desc)` | Creates a body from a `PhysBodyDesc`. Returns its id. |
| `PhysicsKit_CreateMeshBody(desc, vertices, vertexCount, indices, indexCount, allowBoxFallback = true)` | Static triangle-mesh body. Invalid triangles are filtered; meshes over 300,000 triangles are rejected. With `allowBoxFallback = false` it returns `0` instead of a box on failure. |
| `PhysicsKit_DestroyBody(id)` | Destroys one body. |
| `PhysicsKit_SetActive(id, active)` | Enables or disables a body. |

### Transform, velocity and forces
| Function | Description |
|---|---|
| `PhysicsKit_SetTransform(id, pos, rotDeg)` / `GetTransform(id, outPos, outRotDeg)` | Position and rotation (degrees). |
| `PhysicsKit_GetBodyDesc(id, outDesc)` | Copies the body's description. |
| `PhysicsKit_SetLinearVelocity(id, vel)` / `GetLinearVelocity(id, outVel)` | Linear velocity. |
| `PhysicsKit_ApplyImpulse(id, impulse)` | Instant change of momentum. |
| `PhysicsKit_ApplyForce(id, force)` | Force for the next step. |

`ApplyImpulse` and `ApplyForce` only work on **Dynamic** bodies (they return `false` otherwise).

### Queries and simulation
| Function | Description |
|---|---|
| `PhysicsKit_Raycast(origin, dir, maxDist)` | Returns `PhysRaycastHit { hit, bodyId, ownerId, distance, point, normal }`. |
| `PhysicsKit_PointInSensor(point, outOwnerId)` | `true` if the point is inside a sensor; returns that sensor's `ownerId`. |
| `PhysicsKit_Step(dt)` | Advances the simulation. |
| `PhysicsKit_OptimizeBroadPhase()` | Call after creating lots of static geometry (level, meshes). |
| `PhysicsKit_Count()` / `PhysicsKit_Get(index)` | Iterate over all bodies (`const PhysBodyState *`). |

### `PhysBodyDesc` fields
| Field | Default | Notes |
|---|---|---|
| `name` | `"body"` | |
| `kind` / `motion` | `Box` / `Static` | |
| `pos`, `rotDeg`, `vel` | zero | Degrees for `rotDeg`. |
| `size` | `{2, 2, 2}` | **Box only**, full dimensions. |
| `radius`, `height` | `1`, `2` | Sphere uses `radius`. Capsule and Cylinder use both; `height` is the **total** height. |
| `mass` | `10` | |
| `friction`, `restitution` | `0.6`, `0.15` | |
| `gravityScale` | `1` | `0` = ignores gravity. |
| `maxLinearSpeed` | `1e8` | |
| `isSensor` | `false` | `true` = trigger, no solid collision. |
| `ownerId` | `0` | Free link to your own data (WorldKit stores its `runtimeId` here). |

---

## 3. `MeshKit`
`MeshKit.h`

Spawns a 3D model (drawn through WorldKit) together with collision volumes built by a preset.

| Function | Description |
|---|---|
| `MeshKit_Init()` / `MeshKit_Shutdown()` | Lifecycle. |
| `MeshKit_Clear()` | Removes all spawned meshes. |
| `MeshKit_Spawn(desc)` | Spawns a mesh. Returns its id. |
| `MeshKit_Destroy(id)` | Removes one mesh. |
| `MeshKit_SetActive(id, active)` | Enables or disables a mesh and its volumes. |
| `MeshKit_Update(dt)` | Per-step update. |
| `MeshKit_DrawDebug(color = {0,0,0,0})` | Draws the collision volumes. A fully transparent `color` keeps each volume's own color. |
| `MeshKit_Count()` | Number of spawned meshes. |

### `MeshKitDesc`
`name`, `modelPath`, `material`, `pos`, `rotDeg`, `scale`, `staticBody`, `gridCellsX` / `gridCellsZ` (6 by default, clamped to 2–10), `preset`, `primaryColor`, `accentColor`.

### Collision presets (`MeshCollisionPreset`)
| Preset | Volumes | Notes |
|---|---|---|
| `SingleBox` | 1 box around the model | Cheapest. |
| `Stepped2` | 2 boxes (lower front, taller back) | Simple stepped silhouette. |
| `Architectural4` | 4 boxes (front base, two towers, center core) | Good for buildings. |
| `SubMeshes` | 1 box per sub-mesh | Models with more than 64 sub-meshes use `VertexGrid` instead. |
| `VertexGrid` | `gridCellsX × gridCellsZ` boxes from vertex heights | Good for terrain-like shapes. |
| `MeshExact` | Exact triangle mesh | Most accurate and most expensive. Falls back to `VertexGrid` if it cannot be built. |

Without a loaded model, `SubMeshes` and `VertexGrid` fall back to a single box.

---

## 4. `DrawKit`
`DrawKit.h`

Lit primitives, textures, materials and models. All drawing must happen between `DrawKit_BeginFrame` and `DrawKit_EndFrame` (the game host does this for you in `onRender3D`).

### Lifecycle and global state
| Function | Description |
|---|---|
| `DrawKit_Init(shader)` / `DrawKit_Shutdown()` | Lifecycle (`Display_Init` already calls them). |
| `DrawKit_BeginFrame(shader)` / `DrawKit_EndFrame()` | Wrap a 3D frame. |
| `DrawKit_SetDefaultShader(shader)` / `DrawKit_GetDefaultShader()` | Default lighting shader. |
| `DrawKit_SetDebugWireframes(on)` / `DrawKit_GetDebugWireframes()` | Global wireframe overlay. |
| `DrawKit_SetGridEnabled(on, slices = 20, spacing = 1)` / `DrawKit_IsGridEnabled()` | Built-in ground grid. |
| `DrawKit_DrawGrid(slices, spacing)` | Draws a grid immediately. |

### Textures and materials
| Function | Description |
|---|---|
| `DrawKit_GetTexture(path)` / `DrawKit_UnloadTextures()` | Cached textures by path. |
| `DrawKit_SetMaterial(name, texturePath = nullptr, tint = WHITE, uvScale = 1)` | Registers or edits a material. |
| `DrawKit_SetMaterialTexture(name, path)` · `SetMaterialTint(name, tint)` · `SetMaterialUvScale(name, scale)` | Edit one property. |
| `DrawKit_HasMaterial(name)` · `DrawKit_ClearMaterials()` | Query / clear. |

### Primitives
Each shape comes in three flavors. Every call ends with `forceWireframe = false`.

| Shape | By color | By material | By texture file |
|---|---|---|---|
| Box | `DrawBox(pos, rot, halfExtents, color)` | `DrawBoxMat(pos, rot, halfExtents, material)` | `DrawBoxFile(pos, rot, halfExtents, path, tint = WHITE)` |
| Cylinder | `DrawCylinder(pos, rot, radius, halfHeight, color)` | `DrawCylinderMat(..., material)` | `DrawCylinderFile(..., path, tint)` |
| Sphere | `DrawSphere(pos, rot, radius, color)` | `DrawSphereMat(..., material)` | `DrawSphereFile(..., path, tint)` |
| Capsule | `DrawCapsule(pos, rot, radius, halfHeight, color)` | `DrawCapsuleMat(..., material)` | `DrawCapsuleFile(..., path, tint)` |

`rot` is a raylib `Quaternion`. Remember the half-extent / half-height rules in [Conventions](#0-conventions-read-this-first).

### Models and debug
| Function | Description |
|---|---|
| `DrawKit_GetModel(path)` / `DrawKit_UnloadModels()` | Cached models by path. |
| `DrawKit_DrawModel(path, pos, rot, scale = {1,1,1}, tint = WHITE, forceWireframe = false)` | Draws a model with a tint. |
| `DrawKit_DrawModelMat(path, pos, rot, scale, materialName, forceWireframe)` | Draws a model with a material. |
| `DrawKit_DrawDebugShape(kind, pos, rot, size, radius, height, color)` | Wireframe `Box`, `Cylinder`, `Sphere` or `Capsule`. Uses the same size rules as `PhysBodyDesc`, so you can pass a body's values directly. |

---

## 5. `ActorKit`
`ActorKit.h`

Entities with built-in behavior per kind. Actors can be linked to a physics body (`physBodyId`) and/or a WorldKit piece (`worldPieceId`).

| Kind | Behavior |
|---|---|
| `Player` | First-person style movement: acceleration, ground friction, jump, ground check by raycast. |
| `Vehicle` | Free 3-axis thrust with damping. With `autoPilot = true` and no manual input it flies toward the shared target. |
| `Turret` | Tracks the shared target within `detectRange` and "fires" within `attackRange` (plays its sound, respects `cooldown`). |
| `Prop` | No behavior of its own. |

### Functions
| Function | Description |
|---|---|
| `ActorKit_Clear()` | Removes all actors and stops their loops. |
| `ActorKit_Spawn(desc)` | Creates an actor. Returns its id. |
| `ActorKit_Destroy(id)` | Removes one actor. |
| `ActorKit_SetInput(id, input)` | Sets this tick's `ActorInput`. |
| `ActorKit_SetTargetPos(pos)` | Sets the **shared target** used by Vehicle and Turret (usually the player). |
| `ActorKit_Damage(id, amount)` | Subtracts HP. At 0 the actor is marked `alive = false` and stops updating. |
| `ActorKit_Heal(id, amount)` | Adds HP, capped at `maxHp`. |
| `ActorKit_UpdateAll(dt)` | Updates every living actor. Call every fixed step, **before** `PhysicsKit_Step`. |
| `ActorKit_DrawAll()` | Draws simple placeholder shapes (skips actors that have a `worldPieceId`). |
| `ActorKit_Count()` / `ActorKit_Get(index)` / `ActorKit_FindById(id)` | Read-only access to `ActorState`. |

### `ActorInput`
`moveForward`, `moveRight`, `moveUp` (−1..1), `turnYaw`, `turnPitch`, `jump`, `boost`, `action` (fire / interact).

### `ActorDesc`
| Group | Fields |
|---|---|
| Identity | `name`, `kind`, `pos`, `yaw`, `pitch` (radians) |
| Movement | `moveSpeed`, `boostMult`, `turnSpeed`, `jumpSpeed` |
| Health | `hp`, `maxHp` |
| AI / combat | `autoPilot`, `detectRange`, `attackRange`, `cooldown`, `hoverHeight` |
| Links | `physBodyId`, `worldPieceId` |
| Look and audio | `drawSize`, `color` (`0xRRGGBBAA`), `moveSound`, `actionSound` |

> With a `physBodyId`, `ActorKit_UpdateAll` reads the body's position and velocity, then writes the new position and velocity back into it.

---

## 6. `WeaponKit`
`WeaponKit.h`

Weapon definitions are registered once, then equipped on actors. Needs `ActorKit` (shooters and targets are actors) and `Audio` (fire and empty sounds).

| Function | Description |
|---|---|
| `WeaponKit_Clear()` | Removes all definitions, equipment, projectiles and tracers. |
| `WeaponKit_Register(desc)` | Registers a `WeaponDesc`. Returns the weapon definition id. |
| `WeaponKit_GetDef(defId)` | Reads a definition. |
| `WeaponKit_Equip(actorId, defId)` / `WeaponKit_Unequip(actorId)` | Equip with full ammo / remove. |
| `WeaponKit_GetEquipped(actorId)` | Equipped definition id (`0` = none). |
| `WeaponKit_GetAmmo(actorId)` | Current ammo. |
| `WeaponKit_StartReload(actorId)` | Starts a reload (also automatic when the magazine empties). |
| `WeaponKit_TryFire(actorId, origin, dir)` | Fires if cooldown, ammo and reload state allow. Returns a `WeaponFireResult`. |
| `WeaponKit_Update(dt)` | Cooldowns, reloads, projectile movement and tracer fade. |
| `WeaponKit_Draw()` | Draws projectiles and tracers (call inside the 3D pass). |
| `WeaponKit_ProjectileCount()` | Projectiles currently in flight. |

### `WeaponDesc`
| Group | Fields |
|---|---|
| Fire | `fireMode` (`Hitscan` / `Projectile`), `damage`, `cooldown`, `range`, `spreadRad`, `pellets` |
| Ammo | `maxAmmo` (`<= 0` = infinite), `ammoPerShot`, `reloadTime` |
| Heat | `heatPerShot` (returned in the result so you can feed a HUD) |
| Projectile mode | `projectileSpeed`, `projectileRadius`, `projectileLife` |
| Look and audio | `color` (`0xRRGGBBAA`), `fireSound`, `emptySound` |

### `WeaponFireResult`
`fired`, `hitActor`, `hitActorId`, `hitPoint`, `heatAdded`.

> Hits are tested **against actors only** (ray vs. sphere). Weapons do not collide with world geometry.

---

## 7. `CameraKit`
`CameraKit.h`

Drives a raylib `Camera3D` from a `CameraKitDesc`. Pass `state.rlCam` to `BeginMode3D`.

### Modes (`CameraKitMode`)
| Mode | Behavior |
|---|---|
| `FirstPerson` | Eye at `targetPos` + `eyeOffsetY`, looking along `yaw` / `pitch`. |
| `Chase` | Follows `targetPos` from `distance` away plus `followOffset`, with smoothing (`smoothSpeed`). |
| `Orbit` | Circles `targetPos` using `yaw`, `pitch` and `distance`. |
| `FreeFly` | Free camera at `position`, moved with `CameraKit_AddFreeMove`. |
| `Fixed` | Stays at `position`, looking at `lookAt`. |

### Functions
| Function | Description |
|---|---|
| `CameraKit_Init(state, desc)` | Initializes a `CameraKitState` from a description. |
| `CameraKit_SetMode(state, mode)` | Switches mode. |
| `CameraKit_SetTarget(state, x, y, z)` | Sets `targetPos`. |
| `CameraKit_AddOrbitInput(state, dYaw, dPitch, dZoom)` | Adds to yaw, pitch and distance (clamped to the desc limits). Also useful to aim `FirstPerson` and `FreeFly`. |
| `CameraKit_AddFreeMove(state, forward, right, up, dt)` | Moves the `FreeFly` camera. |
| `CameraKit_Update(state, dt)` | Computes the new pose and refreshes `state.rlCam`. |

### `CameraKitDesc`
| Group | Fields |
|---|---|
| General | `mode`, `fov`, `smoothSpeed` (`0` = instant) |
| FirstPerson / Fixed | `position`, `lookAt`, `eyeOffsetY` |
| Chase / Orbit | `targetPos`, `followOffset`, `distance`, `minDistance`, `maxDistance` |
| Orientation | `yaw`, `pitch` (radians), `minPitch`, `maxPitch`, `rotSpeed`, `moveSpeed` |

---

## 8. `LightKit`
`LightKit.h`

Creates and moves lights on the lighting shader's fixed set of light slots (needs `Display`).

| Function | Description |
|---|---|
| `LightKit_Init()` / `LightKit_Shutdown()` | Lifecycle. |
| `LightKit_Clear()` | Turns off and removes every light. |
| `LightKit_Create(desc)` | Creates a light. Returns its id, or **`0` if every slot is in use**. |
| `LightKit_Destroy(id)` | Turns off and removes one light. |
| `LightKit_SetPosition(id, pos)` · `SetTarget(id, target)` · `SetColor(id, color)` · `SetEnabled(id, on)` | Edit a light. |
| `LightKit_IsEnabled(id)` | Query. |
| `LightKit_SyncAll()` | Pushes all lights to the shader. |

`LightKitDesc`: `type` (`Point` / `Directional`), `position`, `target`, `color`, `enabled`.

> `Create`, `Destroy` and `Clear` update the shader immediately, but the `Set*` calls only change the stored state. **Call `LightKit_SyncAll()` after moving or recoloring lights** (every frame for moving lights).

---

## 9. `InputKit`
`InputKit.h`

Connects the action system in `Input.h` to your game. Actions are loaded from and saved to `Configs/input.cfg`, so players can remap them.

```cpp
if (Input_Pressed(Act::Jump)) { ... }
float forward = Input_Axis(Act::MoveForward);
```

### Functions
| Function | Description |
|---|---|
| `InputKit_Init(cfgPath = "Configs/input.cfg")` | Loads the config, adds any missing default action, saves if something changed. Call after `InitWindow`. |
| `InputKit_Ensure(defs, count, cfgPath)` | Registers **your own** actions (an array of `InputKitDef`) the same way. Use it in a scene to add its controls. |
| `InputKit_Look(dt, mouseActive)` | Camera rotation for this frame, in radians: `x` right (+), `y` down (+). Mouse counts only when `mouseActive`. |
| `InputKit_SetMouseSensitivity(radPerPixel)` | Mouse sensitivity (default `0.0022`). |
| `InputKit_SetPadLookSpeed(radPerSec)` | Stick look speed at full tilt (default `2.6`). |

`InputKitDef`: `name, kind, keyPos, keyNeg, mousePos, mouseNeg, padBtnPos, padBtnNeg, padAxis, padScale, padTrigger`. Use `0` for "no key" and `-1` for "no mouse button / pad button / axis".

### Default actions (`Act::`)
| Action | Keyboard / mouse | Gamepad |
|---|---|---|
| `MoveForward` / `MoveRight` | W S / D A | Left stick |
| `LookX` / `LookY` | Arrow keys | Right stick |
| `Jump` | Space | A |
| `Boost` | Left Shift | Left stick click |
| `Fire` | Left mouse | Right trigger |
| `Drop` | Right mouse | Left trigger |
| `SpawnProp` | F | X |
| `CycleShape` | R | Y |
| `ToggleCursor` | Tab | Start |
| `DebugProfiler` | F3 | — |
| `Fullscreen` | F11 | — |
| `ReloadLevel` | F5 | — |
| `ReloadScript` | F9 | — |
| `ToggleModel` / `CyclePreset` | M / C | — |
| `ToggleHitboxes` / `ToggleWire` / `ToggleGrid` | V / Z / X | — |
| `ToggleLightG` / `ToggleLightB` | G / B | — |
| `Audio1` / `Audio2` / `Audio3` | 1 / 2 / 3 | — |

---

## 10. `ObjGuard`
`ObjGuard.h` (header only)

raylib's OBJ parser can crash on faces with many vertices (n-gons) or on invalid indices. `ObjGuard` cleans the file **before** raylib reads it.

| Function | Description |
|---|---|
| `ObjGuard::Install()` | Replaces raylib's text loader so every `.obj` is cleaned on load. Call once after `InitWindow`. |
| `ObjGuard::SanitizeObj(text, len, out, report)` | Pure function: returns a clean OBJ and fills a `Report` (counts, n-gons triangulated, faces dropped). |
| `ObjGuard::TriangulatePolygon(points, n, outTriangles)` | Ear-clipping triangulation that handles concave polygons. |

What it does: drops faces with out-of-range or zero indices and faces with fewer than 3 vertices; triangulates every face with more than 3 vertices; rejects a file that has no valid faces. It logs a one-line summary per model.

> Exporting your models already triangulated (Blender: *Triangulated Mesh*) is still the best option.

---

## 11. Typical frame

```cpp
// --- Fixed step (e.g. 100 Hz) ---
ActorKit_UpdateAll(tick);     // writes velocities into physics, so it goes first
PhysicsKit_Step(tick);
WeaponKit_Update(tick);
WorldKit_Update(tick);        // pulls transforms from physics
MeshKit_Update(tick);

// --- Every frame ---
CameraKit_Update(cam, dt);
LightKit_SyncAll();

// --- 3D pass (inside BeginMode3D and DrawKit_BeginFrame / EndFrame) ---
WorldKit_Draw();
ActorKit_DrawAll();
WeaponKit_Draw();
MeshKit_DrawDebug();
```

---

## 12. Recipes

**A world with a floor and a falling ball**
```cpp
PhysicsKit_Init(-9.81f);
WorldKit_AddFloor("ground", 0, 0, 0, 120, 120);
WorldKit_AddSphere("ball", 0, 5, 0, 0.75f);          // dynamic by default
```

**A player actor with a physics capsule and a weapon**
```cpp
PhysBodyDesc body{};
body.kind   = PhysBodyKind::Capsule;
body.motion = PhysMotionType::Dynamic;
body.radius = 0.45f;  body.height = 1.8f;  body.mass = 75.0f;
uint32_t bodyId = PhysicsKit_CreateBody(body);

ActorDesc a{};
a.kind = ActorKind::Player;
a.drawSize = { 0.9f, 1.8f, 0.9f };
a.physBodyId = bodyId;
uint32_t player = ActorKit_Spawn(a);

WeaponDesc w{};
w.name = "rifle";  w.damage = 20.0f;  w.cooldown = 0.1f;  w.maxAmmo = 30;
WeaponKit_Equip(player, WeaponKit_Register(w));

// on fire:
WeaponKit_TryFire(player, { eye.x, eye.y, eye.z }, { dir.x, dir.y, dir.z });
```

**A building with exact collision**
```cpp
MeshKitDesc m{};
m.modelPath = "bldings/church.obj";
m.pos       = { 0, 0, -8 };
m.preset    = MeshCollisionPreset::MeshExact;
MeshKit_Spawn(m);
PhysicsKit_OptimizeBroadPhase();
```

**A trigger zone**
```cpp
uint32_t zone = WorldKit_AddZone("lava", "hazard", 0, 1, 20, 6, 2, 6);
uint32_t owner = 0;
if (PhysicsKit_PointInSensor({ px, py, pz }, owner) && owner == zone) { /* inside */ }
```

---

## 13. Pitfalls

| Pitfall | What to do |
|---|---|
| `PhysicsKit_Raycast` cannot ignore a body | Start the ray outside the shooter's own body (for example a bit in front of the camera). |
| Weapons do not hit the world | `WeaponKit` tests actors only. Use `PhysicsKit_Raycast` if you need walls to stop shots. |
| `PhysicsKit_Clear()` removes all bodies | Bodies made by WorldKit and MeshKit disappear too. Rebuild the world afterwards. |
| `WorldKit_Clear()` leaves bodies alive | It only removes the pieces and their audio loops; clear physics separately. |
| Moving lights do not move | Call `LightKit_SyncAll()` after the `Set*` calls. |
| Capsule looks bigger than its hitbox | Pass `height / 2 − radius` to DrawKit, not `height / 2`. |
| `WorldKit_AddSphere` falls | It is dynamic by default; pass `staticBody = true` for a fixed sphere. |
| Mixed degrees and radians | `rotDeg` is degrees; `yaw`, `pitch` and `spreadRad` are radians. |
| An id of `0` | The call failed (for example no free light slot, or an invalid mesh). Check it before using the id. |
