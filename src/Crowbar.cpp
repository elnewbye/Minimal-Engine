// g++ crowbar.cpp -o crowbar -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
// __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia ./crowbar
// Level file format: type | pos.x | pos.y | pos.z | size.x | size.y | size.z | color

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <sstream>
#include <cstdio>
#include <raylib.h>
#include <raymath.h>
#define RLIGHTS_IMPLEMENTATION
#include "rlights.h"
#define GLSL_VERSION            330

// Simple container representing an entity loaded from the level file.
// `position` and `size` are used to draw a cube; `color` determines its tint.
struct LevelEntity {
    Vector3 position;
    Vector3 size;
    std::string textPath; // type | pos.x | pos.y | pos.z | size.x | size.y | size.z | color
    Texture2D texture;
};

// In-memory list of objects parsed from the level text file.
std::vector<LevelEntity> worldObjects;


Model cubeModel;

// Load a level from a simple '|' separated text file. Each non-empty line
// is expected to contain at least 8 fields: type and seven numeric/color parts.
// The function clears any previously loaded objects and repopulates
// `worldObjects` with parsed `LevelEntity` instances.
void LoadLevelFromFile(const char* fileName) {
    worldObjects.clear();
    std::ifstream file(fileName);
    std::string line;
    if (!file.is_open()) return; // If file missing, silently return (caller may reload later)

    while (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string part;
        std::vector<std::string> parts;
        while (std::getline(ss, part, '|')) parts.push_back(part);
        if (parts.size() >= 8) {
            LevelEntity e;
            // parts[0] is the type (e.g., "cube") and is ignored for now
            e.position = { std::stof(parts[1]), std::stof(parts[2]), std::stof(parts[3]) };
            e.size     = { std::stof(parts[4]), std::stof(parts[5]), std::stof(parts[6]) };
            e.textPath    = (parts[7]);
            e.texture = LoadTexture(e.textPath.c_str());
            worldObjects.push_back(e);
        }
    }
    file.close();
}


//------------------------------------------------------------------------------------
// Program main entry point
// Initializes raylib, loads a level, and runs a simple free-camera 3D loop.
//------------------------------------------------------------------------------------
int main(void)
{

    // Initialization
    const int screenWidth = 800;
    const int screenHeight = 450;

    
    SetConfigFlags(FLAG_MSAA_4X_HINT); 
    // Create the window and OpenGL context
    InitWindow(screenWidth, screenHeight, "raylib [core] example - 3d camera free");

    // Load initial level data from disk (relative path inside `src/bldings`).
    LoadLevelFromFile("bldings/leveltest.txt");

    Mesh cubeMesh = GenMeshCube(1.0f, 1.0f, 1.0f);
    cubeModel = LoadModelFromMesh(cubeMesh);
    cubeModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].color = WHITE;

    // Configure a basic 3D camera looking at origin
    Camera3D camera = { 0 };
    camera.position = (Vector3){ 10.0f, 10.0f, 10.0f }; // Camera position
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };      // Camera looking at point
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };          // Camera up vector (world Y)
    camera.fovy = 45.0f;                                // Camera field-of-view Y
    camera.projection = CAMERA_PERSPECTIVE;             // Perspective projection

      // Load basic lighting shader
    Shader shader = LoadShader(TextFormat("resources/shaders/glsl%i/lighting.vs", GLSL_VERSION),
                               TextFormat("resources/shaders/glsl%i/lighting.fs", GLSL_VERSION));
    // Get some required shader locations
    shader.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(shader, "viewPos");
    // NOTE: "matModel" location name is automatically assigned on shader loading,
    // no need to get the location again if using that uniform name
    //shader.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(shader, "matModel");

    // Ambient light level (some basic lighting)
    int ambientLoc = GetShaderLocation(shader, "ambient");
    SetShaderValue(shader, ambientLoc, (float[4]){ 0.1f, 0.1f, 0.1f, 1.0f }, SHADER_UNIFORM_VEC4);

    // Create lights
    Light lights[MAX_LIGHTS] = { 0 };
    lights[0] = CreateLight(LIGHT_POINT, (Vector3){ -2, 1, -2 }, Vector3Zero(), YELLOW, shader);
    lights[1] = CreateLight(LIGHT_POINT, (Vector3){ 2, 1, 2 }, Vector3Zero(), RED, shader);
    lights[2] = CreateLight(LIGHT_POINT, (Vector3){ -2, 1, 2 }, Vector3Zero(), GREEN, shader);
    lights[3] = CreateLight(LIGHT_POINT, (Vector3){ 2, 1, -2 }, Vector3Zero(), BLUE, shader);

    SetTargetFPS(60);                   // Run at 60 frames per second

    // Main game loop
    while (!WindowShouldClose()){    // Exit when window close or ESC pressed

        if (IsMouseButtonDown(MOUSE_LEFT_BUTTON))  DisableCursor(); else EnableCursor();

        // Update camera based on input (free-fly style provided by raylib)
        UpdateCamera(&camera, CAMERA_FREE);

        // Update the shader with the camera view vector (points towards { 0.0f, 0.0f, 0.0f })
        float cameraPos[3] = { camera.position.x, camera.position.y, camera.position.z };
        SetShaderValue(shader, shader.locs[SHADER_LOC_VECTOR_VIEW], cameraPos, SHADER_UNIFORM_VEC3);

        for (int i = 0; i < MAX_LIGHTS; i++) UpdateLightValues(shader, lights[i]);

        // Quick controls: press Z to reset camera target to origin
        if (IsKeyPressed(KEY_Z)) camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };

        // Press F5 to reload the level file while running (handy for iteration)
        if (IsKeyPressed(KEY_F5)) LoadLevelFromFile("bldings/leveltest.txt");


        // Draw phase
        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode3D(camera);

                // Draw each parsed cube and its wireframe for visual clarity
               for (const auto& obj : worldObjects) { //here
		cubeModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = obj.texture;
        DrawModelEx(cubeModel, obj.position, (Vector3){0, 1, 0}, 0.0f, obj.size, WHITE);
        DrawCubeWiresV(obj.position, obj.size, BLACK);
    }

    
                // Simple infinite-ish grid to provide spatial reference
                DrawGrid(10000, 1.0f);

            EndMode3D();

            // UI overlay showing basic controls
            DrawRectangle(10, 10, 320, 93, Fade(SKYBLUE, 0.5f));
            DrawRectangleLines(10, 10, 320, 93, BLUE);
            DrawText("Free camera default controls:", 20, 20, 10, BLACK);
            DrawText("- Mouse Wheel to Zoom in-out", 40, 40, 10, DARKGRAY);
            DrawText("- Mouse Wheel Pressed to Pan", 40, 60, 10, DARKGRAY);
            DrawText("- Z to zoom to (0, 0, 0)", 40, 80, 10, DARKGRAY);


        EndDrawing();
    }

    // Clean up and close the window/context before exiting
    CloseWindow();

    return 0;
}
