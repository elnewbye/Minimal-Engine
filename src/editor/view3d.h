// view3d.h: pestana 3D con camara libre, gizmo de mouse, texturas y modelos.
#pragma once
static std::map<std::string, Texture2D> texCache;
static std::map<std::string, Model> modelCache;

static Vector3 vec(const Obj &o, int i) { return {num(o, i), num(o, i + 1), num(o, i + 2)}; }

static void texturedCube(Vector3 s, Texture2D t, Color c) {
    static const float n[6][3] = {{0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}};
    static const float u[6][3] = {{1,0,0},{-1,0,0},{0,0,-1},{0,0,1},{1,0,0},{1,0,0}};
    static const float v[6][3] = {{0,1,0},{0,1,0},{0,1,0},{0,1,0},{0,0,-1},{0,0,1}};
    const float quad[4][2] = {{-1,-1},{1,-1},{1,1},{-1,1}};
    rlSetTexture(t.id);
    rlBegin(RL_QUADS);
    for (int f = 0; f < 6; f++) {
        float shade = f == 4 ? 1.0f : f < 2 ? 0.8f : f < 4 ? 0.65f : 0.5f;
        rlColor4ub(c.r * shade, c.g * shade, c.b * shade, 255);
        float tu = fabsf(u[f][0] * s.x + u[f][1] * s.y + u[f][2] * s.z);
        float tv = fabsf(v[f][0] * s.x + v[f][1] * s.y + v[f][2] * s.z);
        for (auto &q : quad) {
            rlTexCoord2f((q[0] + 1) / 2 * tu, (1 - q[1]) / 2 * tv);
            rlVertex3f((n[f][0] + q[0] * u[f][0] + q[1] * v[f][0]) * s.x / 2,
                       (n[f][1] + q[0] * u[f][1] + q[1] * v[f][1]) * s.y / 2,
                       (n[f][2] + q[0] * u[f][2] + q[1] * v[f][2]) * s.z / 2);
        }
    }
    rlEnd();
    rlSetTexture(0);
}

static void draw3D(const Obj &o, bool selected) {
    Vector3 s = vec(o, 4), r = {0, 0, 0};
    std::sscanf(o[12].c_str(), "%f , %f , %f", &r.x, &r.y, &r.z);
    Color c = colorOf(o), line = selected ? YELLOW : BLACK;
    rlPushMatrix();
    rlTranslatef(num(o, 1), num(o, 2), num(o, 3));
    rlRotatef(r.z, 0, 0, 1);
    rlRotatef(r.y, 0, 1, 0);
    rlRotatef(r.x, 1, 0, 0);
    Model *model = nullptr;
    if (!o[11].empty() && FileExists(o[11].c_str())) {
        if (!modelCache.count(o[11])) modelCache[o[11]] = LoadModel(o[11].c_str());
        if (modelCache[o[11]].meshCount > 0) model = &modelCache[o[11]];
    }
    if (model) {
        DrawModelEx(*model, {0, 0, 0}, {0, 1, 0}, 0, s, WHITE);
        if (selected) DrawCubeWiresV({0, 0, 0}, s, line);
    } else if (o[0] == "sphere") {
        DrawSphere({0, 0, 0}, s.x / 2, c);
        DrawSphereWires({0, 0, 0}, s.x / 2, 8, 8, line);
    } else if (o[0] == "cylinder" || o[0] == "capsule") {
        Vector3 a = {0, -s.y / 2, 0}, b = {0, s.y / 2, 0};
        DrawCylinderEx(a, b, s.x / 2, s.x / 2, 12, c);
        DrawCylinderWiresEx(a, b, s.x / 2, s.x / 2, 12, line);
    } else if (o[0] == "sensor") {
        DrawCubeWiresV({0, 0, 0}, s, selected ? line : c);
    } else {
        if (o[13] != "-" && FileExists(o[13].c_str())) {
            if (!texCache.count(o[13])) {
                Texture2D t = LoadTexture(o[13].c_str());
                SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
                texCache[o[13]] = t;
            }
            texturedCube(s, texCache[o[13]], WHITE);
        } else {
            texturedCube(s, {rlGetTextureIdDefault(), 1, 1, 1, 7}, c);
        }
        DrawCubeWiresV({0, 0, 0}, s, line);
    }
    rlPopMatrix();
}

static void view3DTab(const std::string &path) {
    static Camera3D cam = {{12, 10, 14}, {0, 0, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
    static float yaw = -2.4f, pitch = -0.5f, raw = 0;
    static int mode = 0, axis = -1;              // mode: mover, tamano, girar
    static bool pixel = true, snapping = true;
    static RenderTexture2D rt = {0};
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    Vector2 m = GetMousePosition(), d = GetMouseDelta();

    bool flying = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
    if (flying) { yaw -= d.x * 0.004f; pitch = Clamp(pitch - d.y * 0.004f, -1.5f, 1.5f); }
    Vector3 fwd = {cosf(pitch) * sinf(yaw), sinf(pitch), cosf(pitch) * cosf(yaw)};
    Vector3 side = Vector3Normalize(Vector3CrossProduct(fwd, {0, 1, 0}));
    float sp = GetFrameTime() * (IsKeyDown(KEY_LEFT_SHIFT) ? 30 : 10);
    auto go = [&](int k, Vector3 dir, float a) { if (IsKeyDown(k)) cam.position = Vector3Add(cam.position, Vector3Scale(dir, a)); };
    if (flying) {
        go(KEY_W, fwd, sp); go(KEY_S, fwd, -sp); go(KEY_D, side, sp); go(KEY_A, side, -sp);
        go(KEY_E, {0, 1, 0}, sp); go(KEY_Q, {0, 1, 0}, -sp);
    }
    cam.position = Vector3Add(cam.position, Vector3Scale(fwd, GetMouseWheelMove()));
    cam.target = Vector3Add(cam.position, fwd);

    for (int i = 0; i < 3; i++) if (IsKeyPressed(KEY_ONE + i)) mode = i;
    if (IsKeyPressed(KEY_P)) pixel = !pixel;
    if (IsKeyPressed(KEY_G)) snapping = !snapping;
    if (ctrl && IsKeyPressed(KEY_S) && save(path)) dirty = false;
    if (ctrl && IsKeyPressed(KEY_Z) && !history.empty()) { objs = history.back(); history.pop_back(); sel = -1; dirty = true; }
    if (IsKeyPressed(KEY_B)) {
        push();
        Vector3 p = Vector3Add(cam.position, Vector3Scale(fwd, 8));
        objs.push_back({"box", TextFormat("%g", snap(p.x)), TextFormat("%g", snap(p.y)), TextFormat("%g", snap(p.z)),
                        "1", "1", "1", "#C2C3C7", "default", "0", "0", "", "0,0,0", "-",
                        TextFormat("box_%02d", (int)objs.size())});
        sel = (int)objs.size() - 1;
    }
    if (sel >= (int)objs.size()) sel = -1;
    if (sel >= 0) {
        if (ctrl && IsKeyPressed(KEY_D)) { push(); Obj o = objs[sel]; setNum(o, 1, num(o, 1) + 1); objs.push_back(o); sel = (int)objs.size() - 1; }
        if (IsKeyPressed(KEY_T)) { push(); std::string p = browse("TEXTURA", ".png;.jpg", "Textures"); if (!p.empty()) objs[sel][13] = p; }
        if (IsKeyPressed(KEY_M)) { push(); std::string p = browse("MODELO", ".obj;.glb;.gltf", "Models"); if (!p.empty()) objs[sel][11] = p; }
        if (IsKeyPressed(KEY_F)) cam.position = Vector3Subtract(vec(objs[sel], 1), Vector3Scale(fwd, 8));
        if (IsKeyPressed(KEY_DELETE)) { push(); objs.erase(objs.begin() + sel); sel = -1; }
    }

    // Ejes del gizmo en pantalla
    Vector2 o2 = {0, 0}, end[3];
    Vector3 pos = {0, 0, 0};
    bool gizmo = sel >= 0;
    if (gizmo) {
        pos = vec(objs[sel], 1);
        gizmo = Vector3DotProduct(Vector3Subtract(pos, cam.position), fwd) > 0.5f;
    }
    float len = gizmo ? Vector3Distance(pos, cam.position) * 0.15f : 1;
    if (gizmo) {
        o2 = GetWorldToScreen(pos, cam);
        for (int i = 0; i < 3; i++)
            end[i] = GetWorldToScreen(Vector3Add(pos, {i == 0 ? len : 0, i == 1 ? len : 0, i == 2 ? len : 0}), cam);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !overTabs(m)) {
        axis = -1;
        for (int i = 0; gizmo && i < 3; i++)
            if (CheckCollisionPointLine(m, o2, end[i], 8)) axis = i;
        if (axis >= 0) {
            push();
            raw = mode == 0 ? num(objs[sel], 1 + axis) : mode == 1 ? num(objs[sel], 4 + axis) : yawOf(objs[sel]);
        } else {
            Ray ray = GetScreenToWorldRay(m, cam);
            float best = 1e30f;
            sel = -1;
            for (int i = 0; i < (int)objs.size(); i++) {
                Vector3 c = vec(objs[i], 1), s = vec(objs[i], 4);
                Matrix inv = MatrixRotateY(-yawOf(objs[i]) * DEG2RAD);
                Ray local = {Vector3Transform(Vector3Subtract(ray.position, c), inv), Vector3Transform(ray.direction, inv)};
                RayCollision hit = GetRayCollisionBox(local, {Vector3Scale(s, -0.5f), Vector3Scale(s, 0.5f)});
                if (hit.hit && hit.distance > 0 && hit.distance < best) { best = hit.distance; sel = i; }
            }
            gizmo = false;
        }
    }
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) || sel < 0) axis = -1;
    if (axis >= 0 && gizmo) {
        Vector2 s = Vector2Subtract(end[axis], o2);
        float units = Vector2DotProduct(d, s) / std::max(100.0f, Vector2LengthSqr(s)) * len;
        if (mode == 2) {
            raw += d.x;
            setYaw(objs[sel], snapping ? roundf(raw / 15) * 15 : raw);
        } else {
            raw += units;
            float v = snapping ? snap(raw) : raw;
            setNum(objs[sel], (mode == 0 ? 1 : 4) + axis, mode == 1 ? std::max(0.1f, v) : v);
        }
    }

    int div = pixel ? 3 : 1, w = GetScreenWidth() / div, h = GetScreenHeight() / div;
    if (rt.texture.width != w || rt.texture.height != h) {
        if (rt.id) UnloadRenderTexture(rt);
        rt = LoadRenderTexture(w, h);
    }
    BeginTextureMode(rt);
    ClearBackground({29, 43, 83, 255});
    BeginMode3D(cam);
    DrawGrid(60, 1);
    for (int i = 0; i < (int)objs.size(); i++) draw3D(objs[i], i == sel);
    EndMode3D();
    EndTextureMode();

    BeginDrawing();
    DrawTexturePro(rt.texture, {0, 0, (float)w, -(float)h}, {0, 0, (float)GetScreenWidth(), (float)GetScreenHeight()}, {0, 0}, 0, WHITE);
    for (int i = 0; sel >= 0 && gizmo && i < 3; i++) {
        Color c = i == 0 ? RED : i == 1 ? GREEN : BLUE;
        DrawLineEx(o2, end[i], axis == i ? 7 : 4, c);
        if (mode == 1) DrawRectangle(end[i].x - 6, end[i].y - 6, 12, 12, c); else DrawCircleV(end[i], 7, c);
    }
    DrawText(TextFormat("%s%s | %s | snap %s", path.c_str(), dirty ? " *" : "",
                        mode == 0 ? "MOVER" : mode == 1 ? "TAMANO" : "GIRAR", snapping ? "si" : "no"), 10, 10, 20, RAYWHITE);
    DrawText("Clic der + WASD/QE: volar (Shift rapido)  1 mover  2 tamano  3 girar  B crear  T textura  M modelo  F enfocar  G snap  P pixel  Ctrl+O abrir",
             10, GetScreenHeight() - 20, 10, RAYWHITE);
    drawTabs(3);
    EndDrawing();
}
