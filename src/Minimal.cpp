//  g++ Minimal.cpp -o mEngine -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
// __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia ./mEngine

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <sstream>
#include <cstdio> 
#include <raylib.h>
#include <raymath.h>
#include "LevelLoader.h" 
#include "LoadSettings.h"
#include "Collisions.h"
#include "hud.h"
#define RLIGHTS_IMPLEMENTATION
#include "rlights.h"
#define GLSL_VERSION            330

LevelLoader level;
Model cubeModel;
float delayTime;

//----------------------------------------------------------------------------------
// Players actions && Worlds calculations helpers
//----------------------------------------------------------------------------------


// > Gravity ____________________


static void setGravity(bool grounded, float *velY, float delta) {
    if (!grounded) *velY -= (GetGravity()) * delta;
}

// > Frictions ____________________


float GetFrictionValue(bool crouching, bool running) {
    if (crouching) return (GetCrouchFriction());
    if (running) return (GetRunningFriction());	
    return (GetNormalFriction());
}

// > Back Direction ____________________


float GetDirBack(float rot, bool option) {
    return option ? cosf(rot) : sinf(rot);	
}

// > Sliding ____________________


static void Sliding(Body *body, float rot, bool crouching, bool running, float f) {
    if (IsKeyDown(KEY_W) && crouching && running) {
        body->velocity.x -= GetDirBack(rot, 0) * 1.85f * f;		
        body->velocity.z -= GetDirBack(rot, 1) * 1.85f * f;		
    }
}

// > Ammo Usage (Shotgun) ____________________


int AmmoLeft(Body *body){
    return body->ammo;
}

static void AmmoUsageShotgun(Body *body) {
    body->ammo--;
}

// reloding shotgun

static void ReloadShotgun(Body *body, bool reloadPressed) {
    if (reloadPressed) {  
            body->ammo = (int)(GetShotgunAmmo());
    }
}

// > ShotGun Impulse____________________
// (it get a little messy)

static void ShotImpulse(Body *body, float rot, bool shotPressed) {
    float shotForceY = (body->lookRotation.y < 0) ? -35.0f : 35.0f;	
    if (shotPressed && body->ammo > 0) {
        if (body->velocity.y > 5) body->velocity.y = 0;
        if (body->isGrounded) body->velocity.y += 10; 
        if (body->ammo == 1 && !body->isGrounded && !body->isJumping) {
			body->velocity.y += 15;
            body->velocity.x += GetDirBack(rot, 0) * 30.0f; 
            body->velocity.z += GetDirBack(rot, 1) * 30.0f;
            body->velocity.y += sinf(body->lookRotation.y) * 25.0f;
        } else {
            body->velocity.x += GetDirBack(rot, 0) * 90.0f;  
            body->velocity.z += GetDirBack(rot, 1) * 90.0f;
            body->velocity.y += sinf(body->lookRotation.y) * shotForceY;
            body->isJumping = false;
        }
        body->isGrounded = false;
        AmmoUsageShotgun(body);
    }
}

// > Jumping____________________


static void Jumping(Body *body, bool jumpPressed) {
    if (body->isGrounded && jumpPressed) {
        body->velocity.y = (GetJumpForce());
        body->isGrounded = false;
        body->isJumping = true; 
    }
}

//----------------------------------------------------------------------------------
// Update Body
//----------------------------------------------------------------------------------

static void UpdateBody(Body *body, float rot, char side, char forward, bool jumpPressed, bool shotPressed, bool reloadPressed, bool crouchHold, bool runningPressed, float delta) {
    float f = delta * 144.0f; // here is were the player get all the mayh working for the movement

    setGravity(body->isGrounded, &body->velocity.y, delta);
    Jumping(body, jumpPressed);
    ShotImpulse(body, rot, shotPressed);
    ReloadShotgun(body, reloadPressed);
    Sliding(body, rot, crouchHold, runningPressed, f);

    float baseFriction = body->isGrounded ? GetFrictionValue(crouchHold, runningPressed) : (GetAirDrag());
    float friction = powf(baseFriction, f);
    body->velocity.x *= friction;
    body->velocity.z *= friction;

    Vector3 front = { sinf(rot), 0, cosf(rot) };
    Vector3 right = { cosf(-rot), 0, sinf(-rot) };
    Vector3 desired = { side * right.x + (-forward) * front.x, 0, side * right.z + (-forward) * front.z };

    float lerpFactor = 1.0f - powf(1.0f - 0.9f, delta * (GetControl()));
    body->dir = Vector3Lerp(body->dir, desired, lerpFactor);

    float speed = Vector3DotProduct((Vector3){ body->velocity.x, 0, body->velocity.z }, body->dir);
    float maxSpeed = crouchHold ? (GetCrouchSpeed()) : (GetMaxSpeed());
    float accel = Clamp(maxSpeed - speed, 0, (GetMaxAccel()) * delta);

    body->velocity.x += body->dir.x * accel;
    body->velocity.z += body->dir.z * accel;
    
    ResolveCollisions(body, delta);
}

// > Camera ____________________

static void UpdateCameraFPS(Camera *camera, Body *body) {
    Vector3 up = { 0, 1, 0 }, targetOffset = { 0, 0, -1 };
    Vector3 yaw = Vector3RotateByAxisAngle(targetOffset, up, body->lookRotation.x);
    Vector3 right = Vector3Normalize(Vector3CrossProduct(yaw, up));
    float pitchAngle = Clamp(-body->lookRotation.y - body->lean.y, -PI/2 + 0.001f, PI/2 - 0.001f);
    Vector3 pitch = Vector3RotateByAxisAngle(yaw, right, pitchAngle);
    camera->up = Vector3RotateByAxisAngle(up, pitch, sinf(body->headTimer * PI) * 0.01f + body->lean.x);
    camera->target = Vector3Add(camera->position, pitch);
}

//----------------------------------------------------------------------------------
// Level Drawer
//----------------------------------------------------------------------------------

static void DrawLevel() {

    BeginShaderMode(cubeModel.materials[0].shader);
        for (int z = -25; z < 25; z++) {
            for (int x = -25; x < 25; x++) {
                DrawPlane((Vector3){ x * 5.0f, 0, z * 5.0f }, (Vector2){ 5, 5 }, LIGHTGRAY);
            }
        }
    EndShaderMode();

    level.Draw(cubeModel.materials[0].shader);

    DrawSphere((Vector3){ 300.0f, 300.0f, 0.0f }, 100.0f, RED);
}

//----------------------------------------------------------------------------------
// Main (Initalizations)
//----------------------------------------------------------------------------------

int main() {

	// initaliaze window blyat with SAA
    SetConfigFlags(FLAG_MSAA_4X_HINT); 
    InitWindow(1920, 980, "Kabum");


    // > Loading external configs____________________


    // loading the variables and models
    Load("Configs/configs.txt");
    level.Load("bldings/leveltest.txt"); // Cargamos el archivo
   


    // > Defining Meshes ____________________


    // defining our basic mesh
    Mesh cubeMesh = GenMeshCube(1.0f, 1.0f, 1.0f);
    cubeModel = LoadModelFromMesh(cubeMesh);

 
    // > Shaders ____________________


    //loading the shaders
	Shader shader = LoadShader(TextFormat("resources/shaders/glsl%i/lighting.vs", GLSL_VERSION),
    TextFormat("resources/shaders/glsl%i/lighting.fs", GLSL_VERSION));
    shader.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(shader, "viewPos");

    //putting the shader to models
    cubeModel.materials[0].shader = shader;
    cubeModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    // creating shaders for the ambient
    int ambientLoc = GetShaderLocation(shader, "ambient");
    float ambientValues[4] = { 0.15f, 0.18f, 0.22f, 1.0f}; 
    SetShaderValue(shader, ambientLoc, ambientValues, SHADER_UNIFORM_VEC4);

    // Create lights (for samples)
    Light lights[MAX_LIGHTS] = { 0 };
    lights[0] = CreateLight(LIGHT_POINT, (Vector3){ -2, 1, -2 }, Vector3Zero(), YELLOW, shader);
    lights[1] = CreateLight(LIGHT_POINT, (Vector3){ 2, 1, 2 }, Vector3Zero(), RED, shader);
    lights[2] = CreateLight(LIGHT_POINT, (Vector3){ -2, 1, 2 }, Vector3Zero(), GREEN, shader);
    lights[3] = CreateLight(LIGHT_POINT, (Vector3){ 2, 1, -2 }, Vector3Zero(), BLUE, shader);

    //aplying shaders for te objects
    for (int i = 0; i < MAX_LIGHTS; i++) UpdateLightValues(shader, lights[i]);


    // > Player Initalization ____________________


	// here is were the players are initaliaze in the world (it works but i have to fix it)
    Body players[3]; //it is gonna be a multiplayer
    for (int i = 0; i < 3; i++) { 
        players[i] = (Body){
            .position = { (float)i * 5.0f, 5, 0 },
            .velocity = { 0 },
            .isGrounded = false,
            .isJumping = false,
            .sensitivity = { 0.002f, 0.002f },
            .headLerp = (GetStandHeight()),
            .FPS = 144,
            .ammo = (int)(GetShotgunAmmo())
        };
    }

    Body *player = &players[0]; //only one player 

    
    // > Camara Initalization ____________________
    

    Camera camera = { 0 };
    camera.position = (Vector3){ 0, 0, 0 };
    camera.target = (Vector3){ 0, 0, 0 };
    camera.up = (Vector3){ 0, 1, 0 };
    camera.fovy = 90;
    camera.projection = CAMERA_PERSPECTIVE;

    DisableCursor();
    SetTargetFPS(player->FPS); 

    float accumulator = 0.0f;
    const float slice = 1.0f / 100.0f; 
    bool jumpQueued = false;
    bool shotQueued = false;
    bool reloadQueued = false;

//----------------------------------------------------------------------------------
// Game Loop
//----------------------------------------------------------------------------------

    while (!WindowShouldClose()) {
		
		delayTime = GetTime();
        float delta = GetFrameTime();
        if (delta > 0.25f) delta = 0.25f;
        accumulator += delta;

        // > More General Mechanics ____________________

        float cameraPos[3] = { camera.position.x, camera.position.y, camera.position.z };
            SetShaderValue(shader, shader.locs[SHADER_LOC_VECTOR_VIEW], cameraPos, SHADER_UNIFORM_VEC3);

        if (IsKeyPressed(KEY_F5)) level.Load("bldings/leveltest.txt"); 

        if (IsKeyPressed(KEY_SPACE)) jumpQueued = true;
        if (IsKeyPressed(KEY_Q)) shotQueued = true;
        if (IsKeyPressed(KEY_R) || (AmmoLeft(player)== 0 && IsKeyPressed(KEY_Q))) reloadQueued = true;

        if (IsKeyPressed(KEY_G)) { 
            lights[2].enabled = !lights[2].enabled; 
            UpdateLightValues(shader, lights[2]); }           
        if (IsKeyPressed(KEY_B)) { lights[3].enabled = !lights[3].enabled; }


        // > Mouse ____________________
        

        Vector2 mouse = GetMouseDelta();
        player->lookRotation.x -= mouse.x * player->sensitivity.x;
        player->lookRotation.y += mouse.y * player->sensitivity.y;


        // > Queued ____________________


        while (accumulator >= slice) {
            UpdateBody(player, player->lookRotation.x, (char)IsKeyDown(KEY_D) - (char)IsKeyDown(KEY_A), //consequence of the ticks
                   (char)IsKeyDown(KEY_W) - (char)IsKeyDown(KEY_S), 
                   jumpQueued, shotQueued, reloadQueued, 
                   IsKeyDown(KEY_LEFT_CONTROL), IsKeyDown(KEY_LEFT_SHIFT), slice);

                    reloadQueued = false;
                    jumpQueued = false; 
                    shotQueued = false;
                    accumulator -= slice;
        }

        // > Camera____________________

        player->headLerp = Lerp(player->headLerp, IsKeyDown(KEY_LEFT_CONTROL) ? (GetCrouchHeight()) : (GetStandHeight()), 20 * delta);
        camera.position = (Vector3){ player->position.x, player->position.y + (GetBottomHeight()) + player->headLerp, player->position.z };
        
        float fovTarget = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_LEFT_CONTROL)) ? 110.0f : 130.0f;
        camera.fovy = Lerp(camera.fovy, fovTarget, 10.0f * delta);

        player->headTimer = (player->isGrounded && (IsKeyDown(KEY_W)||IsKeyDown(KEY_S)||IsKeyDown(KEY_A)||IsKeyDown(KEY_D))) ? 
                            player->headTimer + delta * 3.0f : Lerp(player->headTimer, 0, 10.0f * delta);

        UpdateCameraFPS(&camera, player);

//----------------------------------------------------------------------------------
// HUD
//----------------------------------------------------------------------------------

    BeginDrawing();
        ClearBackground(RAYWHITE);
        BeginMode3D(camera);
        DrawLevel();
        for(int i = 1; i < 3; i++) DrawCube(players[i].position, 2, 2, 2, BLUE);
        EndMode3D();

        Hud(player);

        EndDrawing();
     
    }
    
    UnloadModel(cubeModel);
    level.Unload();
    CloseWindow();

    return 0;
}
