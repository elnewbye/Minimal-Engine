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
#include <hud.h>
#define RLIGHTS_IMPLEMENTATION
#include "rlights.h"
#define GLSL_VERSION            330



//----------------------------------------------------------------------------------
// Level Loader Data
//----------------------------------------------------------------------------------

struct LevelEntity {
    Vector3 position;
    Vector3 size; // this is temporaly for the experimental cubes
    std::string textPath; // type | pos.x | pos.y | pos.z | size.x | size.y | size.z | color
    Texture2D texture;
};

std::vector<LevelEntity> worldObjects;

Model cubeModel;


void LoadLevelFromFile(const char* fileName) {
    worldObjects.clear();
    std::ifstream file(fileName);		// the engine read a extern .txt
    std::string line;					// we store it on a vector for drawing it next 
    if (!file.is_open()) return;

    while (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string part;
        std::vector<std::string> parts;
        while (std::getline(ss, part, '|')) parts.push_back(part);
        if (parts.size() >= 8) {
            LevelEntity e;
            e.position = { std::stof(parts[1]), std::stof(parts[2]), std::stof(parts[3]) };
            e.size     = { std::stof(parts[4]), std::stof(parts[5]), std::stof(parts[6]) };
            e.textPath    = (parts[7]);
            e.texture = LoadTexture(e.textPath.c_str());
            
            worldObjects.push_back(e);
        }
    }
    file.close();
}

//----------------------------------------------------------------------------------
// Global Settings 
//----------------------------------------------------------------------------------

float settings[14] = {};

void LoadGlobalsValuesFromFile(const char* fileName) {
    std::ifstream file(fileName);
    if (!file.is_open()) return;		// Reads a .txt for some of the worlds and players initalization variables
										
    std::string line;
    int i = 0;
    while (std::getline(file, line) && i < 14) {
        if (!line.empty()) {
            settings[i] = std::stof(line);
            i++;
        }
    }
    file.close();
}

//----------------------------------------------------------------------------------
// Settings Values
//----------------------------------------------------------------------------------

float* pGravity         = &settings[0];
float* pMaxSpeed        = &settings[1];
float* pCrouchSpeed     = &settings[2];
float* pJumpForce       = &settings[3];
float* pMaxAccel        = &settings[4];
float* pNormalFriction  = &settings[5];		// pointers to make it easy 
float* pCrouchFriction  = &settings[6];
float* pRunningFriction = &settings[7];
float* pAirDrag         = &settings[8];
float* pControl         = &settings[9];
float* pCrouchHeight    = &settings[10];
float* pStandHeight     = &settings[11];
float* pBottomHeight    = &settings[12];
float* pShotgunAmmo     = &settings[13];
float delayTime;

//----------------------------------------------------------------------------------
// Player body
//----------------------------------------------------------------------------------

typedef struct {
    Vector3 position;
    Vector3 velocity;
    Vector3 dir;
    bool isGrounded;
    bool isJumping; 		//this is the "Player"
    float stamina;
    Vector2 sensitivity;
    Vector2 lookRotation;
    float headTimer;
    float walkLerp;
    float headLerp;
    Vector2 lean;
    int FPS;
    int ammo;
    double cooldown;
} Body;

//----------------------------------------------------------------------------------
// Players actions && Worlds calculations helpers
//----------------------------------------------------------------------------------

// > Collisions ____________________


void ResolveCollisions(Body* player, float delta) { //collisions were vibe coding 100% lol
    float pRad = 0.45f;
    float pHeight = (*pBottomHeight) + player->headLerp;
    float stepHeight = 0.45f;

    player->position.x += player->velocity.x * delta;
    player->position.z += player->velocity.z * delta;
    player->position.y += player->velocity.y * delta;

    float groundY = 0.0f;
    for (const auto& obj : worldObjects) {
        float maxY = obj.position.y + obj.size.y * 0.5f;
        if (player->position.x + pRad > obj.position.x - obj.size.x * 0.5f &&
            player->position.x - pRad < obj.position.x + obj.size.x * 0.5f &&
            player->position.z + pRad > obj.position.z - obj.size.z * 0.5f &&
            player->position.z - pRad < obj.position.z + obj.size.z * 0.5f &&
            player->position.y >= maxY - stepHeight - 0.2f) 
        {
            groundY = fmaxf(groundY, maxY);
        }
    }

    for (const auto& obj : worldObjects) {
        float minX = obj.position.x - obj.size.x * 0.5f;
        float maxX = obj.position.x + obj.size.x * 0.5f;
        float minY = obj.position.y - obj.size.y * 0.5f;
        float maxY = obj.position.y + obj.size.y * 0.5f;
        float minZ = obj.position.z - obj.size.z * 0.5f;
        float maxZ = obj.position.z + obj.size.z * 0.5f;

        if (player->position.x + pRad > minX && player->position.x - pRad < maxX &&
            player->position.z + pRad > minZ && player->position.z - pRad < maxZ &&
            player->position.y + pHeight > minY && player->position.y < maxY) 
        {
            if (maxY > player->position.y + stepHeight) {
                float pL = (player->position.x + pRad) - minX;
                float pR = maxX - (player->position.x - pRad);
                float pF = (player->position.z + pRad) - minZ;
                float pB = maxZ - (player->position.z - pRad);

                float minP = fminf(fminf(pL, pR), fminf(pF, pB));

                if (minP == pL)      player->position.x -= pL;
                else if (minP == pR) player->position.x += pR;
                else if (minP == pF) player->position.z -= pF;
                else if (minP == pB) player->position.z += pB;
            }
        }
    } // here finish the vibe coding 

    if (player->position.y < groundY) {
        player->position.y = Lerp(player->position.y, groundY, 15.0f * delta);
        if (fabs(player->position.y - groundY) < 0.001f) player->position.y = groundY;
        player->velocity.y = 0;
        player->isGrounded = true;
    } else if (player->position.y <= groundY + 0.1f) { 
        player->position.y = groundY;
        player->isGrounded = true;
        player->velocity.y = 0;
    } else {
        player->isGrounded = false;
    }

    if (player->position.y <= 0) {
        player->position.y = 0;
        player->velocity.y = 0;		
        player->isGrounded = true;
        player->isJumping = false; 
    }
}

// > Gravity ____________________


static void setGravity(bool grounded, float *velY, float delta) {
    if (!grounded) *velY -= (*pGravity) * delta;
}

// > Frictions ____________________


float GetFrictionValue(bool crouching, bool running) {
    if (crouching) return (*pCrouchFriction);
    if (running) return (*pRunningFriction);	
    return (*pNormalFriction);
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
            body->ammo = (int)(*pShotgunAmmo);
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
        body->velocity.y = (*pJumpForce);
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

    float baseFriction = body->isGrounded ? GetFrictionValue(crouchHold, runningPressed) : (*pAirDrag);
    float friction = powf(baseFriction, f);
    body->velocity.x *= friction;
    body->velocity.z *= friction;

    Vector3 front = { sinf(rot), 0, cosf(rot) };
    Vector3 right = { cosf(-rot), 0, sinf(-rot) };
    Vector3 desired = { side * right.x + (-forward) * front.x, 0, side * right.z + (-forward) * front.z };

    float lerpFactor = 1.0f - powf(1.0f - 0.9f, delta * (*pControl));
    body->dir = Vector3Lerp(body->dir, desired, lerpFactor);

    float speed = Vector3DotProduct((Vector3){ body->velocity.x, 0, body->velocity.z }, body->dir);
    float maxSpeed = crouchHold ? (*pCrouchSpeed) : (*pMaxSpeed);
    float accel = Clamp(maxSpeed - speed, 0, (*pMaxAccel) * delta);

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

    for (const auto& obj : worldObjects) {
        cubeModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = obj.texture;
        
        DrawModelEx(cubeModel, obj.position, (Vector3){0, 1, 0}, 0.0f, obj.size, WHITE);
        
        DrawCubeWiresV(obj.position, obj.size, BLACK);
    }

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
    LoadGlobalsValuesFromFile("Configs/configs.txt");
    LoadLevelFromFile("bldings/leveltest.txt");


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
            .headLerp = (*pStandHeight),
            .FPS = 144,
            .ammo = (int)(*pShotgunAmmo)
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

        if (IsKeyPressed(KEY_F5)) LoadLevelFromFile("bldings/leveltest.txt"); 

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

        player->headLerp = Lerp(player->headLerp, IsKeyDown(KEY_LEFT_CONTROL) ? (*pCrouchHeight) : (*pStandHeight), 20 * delta);
        camera.position = (Vector3){ player->position.x, player->position.y + (*pBottomHeight) + player->headLerp, player->position.z };
        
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
        DrawText(TextFormat("Ammo: %d", player->ammo), 15, 60, 20, BLACK);
        DrawText(TextFormat("FPS: %d", GetFPS()), 15, 20, 20, DARKGREEN);
        DrawText("+", 960, 490, 20, RED);
        EndDrawing();
     
    }
    
    UnloadModel(cubeModel);
    CloseWindow();

    return 0;
}
