// core.h: formato de nivel y dibujo 3D.
#pragma once
// Campos: type|x|y|z|sx|sy|sz|color|tag|mass|sensor|model|rx,ry,rz|texture|name
// Se guardan como texto: lo que el editor no toca queda igual.
using Obj = std::vector<std::string>;

static std::vector<Obj> objs;
static std::vector<std::string> extras;              // @luces, @gravity, comentarios
static std::vector<std::vector<Obj>> history;
static int sel = -1;
static bool dirty = false;

static const char *TYPES[] = {"box", "sphere", "capsule", "cylinder", "mesh", "sensor"};
static const char *PAL[] = {"#000000", "#1D2B53", "#7E2553", "#008751", "#AB5236", "#5F574F", "#C2C3C7", "#FFF1E8",
                            "#FF004D", "#FFA300", "#FFEC27", "#00E436", "#29ADFF", "#83769C", "#FF77A8", "#FFCCAA"};

static std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static float num(const Obj &o, int i) { return std::strtof(o[i].c_str(), nullptr); }
static void setNum(Obj &o, int i, float v) { o[i] = TextFormat("%g", v); }
static float snap(float v) { return roundf(v * 2) / 2; }
static float yawOf(const Obj &o) {
    float x = 0, y = 0;
    std::sscanf(o[12].c_str(), "%f , %f", &x, &y);
    return y;
}
static void setYaw(Obj &o, float yaw) {
    float x = 0, y = 0, z = 0;
    std::sscanf(o[12].c_str(), "%f , %f , %f", &x, &y, &z);
    o[12] = TextFormat("%g,%g,%g", x, yaw, z);
}
static Color colorOf(const Obj &o) {
    unsigned v = 0x8DA2B5;
    if (o[7].size() >= 7) std::sscanf(o[7].c_str() + 1, "%6x", &v);
    return GetColor((v << 8) | 0xFF);
}
static void push() {                                 // llamar ANTES de cambiar algo
    history.push_back(objs);
    if (history.size() > 100) history.erase(history.begin());
    dirty = true;
}

static void load(const char *path) {
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        std::string t = trim(line);
        if (t.empty()) continue;
        Obj o;
        std::stringstream ss(t);
        for (std::string f; std::getline(ss, f, '|');) o.push_back(trim(f));
        if (t[0] == '#' || t[0] == '@' || o.size() < 8) { extras.push_back(t); continue; }
        const char *def[] = {"box", "0", "0", "0", "1", "1", "1", "#8DA2B5", "default", "0", "0", "", "0,0,0", "-", ""};
        while (o.size() < 15) o.push_back(def[o.size()]);
        objs.push_back(o);
    }
}

static bool save(const std::string &path) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp);
        for (auto &e : extras) out << e << "\n";
        for (auto &o : objs) {
            for (size_t i = 0; i < o.size(); i++) out << (i ? "|" : "") << o[i];
            out << "\n";
        }
        out.flush();
        if (!out) return false;
    }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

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

