#pragma once
#include "../core/MathTypes.hpp"
#include <vector>
#include <cstdint>

namespace Engine::Physics {

// ---- Materiales físicos (estilo surfaceproperties.txt de Source) ----
struct PhysicsMaterial {
    float      density     = 1000.0f; // kg/m^3 (calcula masa/inercia automática si mass <= 0)
    float      friction    = 0.5f;
    float      restitution = 0.3f;
    SurfaceTag surfaceTag  = 0;       // ID acústico/visual para AudioEngine y VFX
};

// ---- Capas de colisión ----
enum class CollisionLayer : uint8_t {
    Static  = 0, // Nivel, terreno, estaciones fijas
    Dynamic = 1, // Props, naves, vehículos, personajes
    Debris  = 2, // Fragmentos que chocan con el mundo pero no entre sí
    Sensor  = 3  // Volúmenes trigger (atmósferas, zonas acústicas, gravedad)
};

enum class MotionType : uint8_t {
    Static,    // Inmóvil (masa infinita)
    Kinematic, // Movido por código/rieles (empuja dinámicos sin ser empujado)
    Dynamic    // Simulado 100% por Jolt
};

// ---- Formas de colisión ----
enum class ShapeType : uint8_t {
    Sphere,
    Box,
    Capsule,
    Cylinder,
    ConvexHull,
    TriangleMesh, // Solo para cuerpos Static
    Compound      // Varias sub-formas en un solo cuerpo rígido
};

struct SubShapeDesc {
    ShapeType type         = ShapeType::Box;
    Vec3      halfExtents  = { 0.5f, 0.5f, 0.5f }; // Box (half), Sphere (x=r), Capsule/Cyl (x=r, y=halfH)
    float     convexRadius = 0.05f;
    Vec3      localPos     = { 0.0f, 0.0f, 0.0f };
    Quat      localRot     = Quat::Identity();
};

struct ShapeDesc {
    ShapeType type         = ShapeType::Sphere;
    Vec3      halfExtents  = { 0.5f, 0.5f, 0.5f }; // Box: half-size | Sphere: x=r | Capsule/Cyl: x=r, y=halfH
    float     convexRadius = 0.05f;

    // Para ConvexHull o TriangleMesh
    const Vec3*     vertices    = nullptr;
    size_t          vertexCount = 0;
    const uint32_t* indices     = nullptr;
    size_t          indexCount  = 0;

    // Para CompoundShape
    std::vector<SubShapeDesc> subShapes;
};

struct BodyDesc {
    ShapeDesc      shape;
    Transform      transform;
    MotionType     motionType       = MotionType::Dynamic;
    CollisionLayer layer            = CollisionLayer::Dynamic;
    MaterialID     material         = 0;
    float          mass             = 0.0f;    // <= 0 calcula masa real usando densidad del material
    float          linearDamping    = 0.0f;
    float          angularDamping   = 0.05f;
    float          maxLinearSpeed   = 5000.0f;
    bool           useCCD           = false;   // LinearCast anti-túneles para objetos rápidos
    bool           isSensor         = false;   // Trigger sin respuesta física
    bool           useGlobalGravity = true;
    uint64_t       userData         = 0;       // EntityID del juego/escena
};

// ---- Constraints / Articulaciones ----
enum class ConstraintType : uint8_t {
    Fixed,    // Soldadura rígida (rompible por impacto)
    Hinge,    // Bisagra (puertas, ruedas, torretas)
    Slider,   // Pistón lineal (compuertas, suspensiones)
    Distance  // Cuerda / resorte
};

struct ConstraintDesc {
    ConstraintType type          = ConstraintType::Fixed;
    BodyHandle     bodyA;
    BodyHandle     bodyB;
    Vec3           anchorA       = { 0, 0, 0 }; // En espacio mundo
    Vec3           anchorB       = { 0, 0, 0 };
    Vec3           axis          = { 0, 1, 0 }; // Eje para Hinge / Slider
    float          minLimit      = 0.0f;
    float          maxLimit      = 0.0f;
    float          springFreq    = 0.0f;        // > 0 activa comportamiento de resorte
    float          springDamping = 0.0f;
    float          breakForce    = 0.0f;        // > 0 rompe la unión si se supera (estilo Source/RDR2)
};

// ---- CharacterVirtual (Controlador estilo Source para FPS / Tercera Persona) ----
struct CharacterDesc {
    Vec3       position         = { 0, 0, 0 };
    Quat       rotation         = Quat::Identity();
    float      radius           = 0.4f;
    float      height           = 1.8f;
    float      mass             = 80.0f;
    float      maxSlopeAngleDeg = 45.0f;
    float      maxStrength      = 150.0f; // Fuerza máxima al empujar props físicos
    float      stepUpHeight     = 0.35f;  // Altura automática para subir escalones
    Vec3       upVector         = { 0, 1, 0 };
    uint64_t   userData         = 0;
};

enum class GroundState : uint8_t {
    OnGround,       // Apoyado firme en suelo caminable
    OnSteepGround,  // En pendiente demasiado inclinada (resbalando)
    NotSupported,   // Tocando algo pero sin soporte debajo
    InAir           // En el aire
};

struct CharacterGroundInfo {
    GroundState state        = GroundState::InAir;
    Vec3        groundNormal = { 0, 1, 0 };
    Vec3        groundVel    = { 0, 0, 0 };
    BodyHandle  groundBody;
    SurfaceTag  surface      = 0;
};

// ---- Flotabilidad y Medios Densos (Agua / Atmósfera) ----
struct BuoyancyDesc {
    Vec3  surfacePosition = { 0, 0, 0 };
    Vec3  surfaceNormal   = { 0, 1, 0 };
    float buoyancy        = 1.1f;  // > 1.0 flota, < 1.0 se hunde, ~0.05 atmósfera ligera
    float linearDrag      = 0.5f;
    float angularDrag     = 0.5f;
    Vec3  fluidVelocity   = { 0, 0, 0 }; // Corrientes de agua o viento atmosférico
};

// ---- Consultas Espaciales (Queries) ----
struct RayHit {
    bool       hit      = false;
    BodyHandle body;
    uint64_t   userData = 0;
    Vec3       point    = { 0, 0, 0 };
    Vec3       normal   = { 0, 1, 0 };
    float      distance = 0.0f;
    SurfaceTag surface  = 0;
};

// ---- Eventos generados en el Step (Puente hacia Audio y Lua) ----
enum class ContactEventType : uint8_t {
    Enter,   // Golpe inicial -> dispara sonido de impacto
    Persist, // Rozamiento continuo -> dispara sonido de raspado (scraping)
    Exit
};

struct ContactEvent {
    ContactEventType type      = ContactEventType::Enter;
    BodyHandle       bodyA;
    BodyHandle       bodyB;
    uint64_t         userDataA = 0;
    uint64_t         userDataB = 0;
    Vec3             point     = { 0, 0, 0 };
    Vec3             normal    = { 0, 1, 0 };
    float            impulse   = 0.0f; // Velocidad de aproximación / magnitud
    SurfaceTag       surfaceA  = 0;
    SurfaceTag       surfaceB  = 0;
};

struct TriggerEvent {
    bool       entered         = true; // true = Enter, false = Exit
    BodyHandle sensorBody;
    BodyHandle visitorBody;
    uint64_t   sensorUserData  = 0;
    uint64_t   visitorUserData = 0;
};

// ---- Debug Renderer Agnóstico (sin dependencias de Raylib/OpenGL/Vulkan) ----
struct DebugDrawCallbacks {
    void (*drawLine)(Vec3 from, Vec3 to, uint32_t rgbaColor, void* userCtx) = nullptr;
    void (*drawTriangle)(Vec3 v0, Vec3 v1, Vec3 v2, uint32_t rgbaColor, void* userCtx) = nullptr;
    void* userContext = nullptr;
    bool  drawShapes      = true;
    bool  drawConstraints = true;
    bool  drawBoundingBox = false;
};

} // namespace Engine::Physics

