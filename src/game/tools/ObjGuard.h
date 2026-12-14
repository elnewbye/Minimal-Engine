#pragma once
// ObjGuard: prepares .obj files BEFORE raylib/tinyobj parses them.
//  1) Drops invalid faces (out-of-range indices, index 0, fewer than 3 vertices).
//  2) Triangulates faces with more than 3 vertices (n-gons) using ear clipping, preserving concave faces.
//     Large n-gons (e.g., 20 vertices exported from Blender without triangulation) overflow
//     an internal tinyobj buffer and cause a SIGSEGV.
// Installed with ObjGuard::Install().
#include <raylib.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

namespace ObjGuard {

struct Report {
    size_t verts = 0, uvs = 0, norms = 0;
    size_t faces = 0, droppedFaces = 0;
    size_t ngons = 0, trisFromNgons = 0;
};

// Returns true if c is a horizontal whitespace character (space or tab).
inline bool IsWs(char c) { return c == ' ' || c == '\t'; }

// Triangulates an n-vertex polygon (xyz positions in P) into local triangle indices preserving winding.
inline void TriangulatePolygon(const std::vector<float> &P, int n, std::vector<int> &tris) {
    tris.clear();
    if (n < 3) return;
    if (n == 3) { tris = { 0, 1, 2 }; return; }

    // Newell normal -> dominant axis to drop when projecting to 2D
    double nx = 0, ny = 0, nz = 0;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        const float *a = &P[(size_t)i * 3], *b = &P[(size_t)j * 3];
        nx += ((double)a[1] - b[1]) * ((double)a[2] + b[2]);
        ny += ((double)a[2] - b[2]) * ((double)a[0] + b[0]);
        nz += ((double)a[0] - b[0]) * ((double)a[1] + b[1]);
    }
    double ax = std::fabs(nx), ay = std::fabs(ny), az = std::fabs(nz);
    int drop = 2;
    if (ax >= ay && ax >= az) drop = 0; else if (ay >= az) drop = 1;

    // Extracts the first 2D projection coordinate for vertex i after dropping the dominant axis.
    auto U = [&](int i) -> double { return drop == 0 ? P[(size_t)i * 3 + 1] : drop == 1 ? P[(size_t)i * 3 + 2] : P[(size_t)i * 3 + 0]; };
    // Extracts the second 2D projection coordinate for vertex i after dropping the dominant axis.
    auto V = [&](int i) -> double { return drop == 0 ? P[(size_t)i * 3 + 2] : drop == 1 ? P[(size_t)i * 3 + 0] : P[(size_t)i * 3 + 1]; };
    // Computes the 2D signed cross product (b - a) x (c - a).
    auto cross2 = [&](int a, int b, int c) -> double {
        return (U(b) - U(a)) * (V(c) - V(a)) - (V(b) - V(a)) * (U(c) - U(a));
    };

    double area2 = 0;
    for (int i = 0; i < n; i++) { int j = (i + 1) % n; area2 += U(i) * V(j) - U(j) * V(i); }
    double s = (area2 >= 0.0) ? 1.0 : -1.0;
    const double eps = 1e-12;

    std::vector<int> idx((size_t)n);
    for (int i = 0; i < n; i++) idx[(size_t)i] = i;

    while (idx.size() > 3) {
        bool clipped = false;
        size_t m = idx.size();
        for (size_t i = 0; i < m && !clipped; i++) {
            int a = idx[(i + m - 1) % m], b = idx[i], c = idx[(i + 1) % m];
            if (cross2(a, b, c) * s <= eps) continue;            // Reflex or degenerate corner
            bool ear = true;
            for (size_t k = 0; k < m; k++) {
                int p = idx[k];
                if (p == a || p == b || p == c) continue;
                if ((U(p) == U(a) && V(p) == V(a)) || (U(p) == U(b) && V(p) == V(b)) ||
                    (U(p) == U(c) && V(p) == V(c))) continue;    // Duplicate vertex at the same position
                if (cross2(a, b, p) * s >= -eps && cross2(b, c, p) * s >= -eps && cross2(c, a, p) * s >= -eps) {
                    ear = false; break;
                }
            }
            if (!ear) continue;
            tris.push_back(a); tris.push_back(b); tris.push_back(c);
            idx.erase(idx.begin() + (long)i);
            clipped = true;
        }
        if (!clipped) {                                           // Degenerate polygon: fan fallback
            tris.push_back(idx[0]); tris.push_back(idx[1]); tris.push_back(idx[2]);
            idx.erase(idx.begin() + 1);
        }
    }
    tris.push_back(idx[0]); tris.push_back(idx[1]); tris.push_back(idx[2]);
}

struct Corner { long v = 0, vt = 0, vn = 0; bool hasVt = false, hasVn = false; };

// Writes a sanitized OBJ text buffer into 'out' and records statistics in 'rep'.
inline void SanitizeObj(const char *text, size_t len, std::string &out, Report &rep) {
    std::vector<float> positions; // xyz coordinates of each 'v' vertex

    // Pass 1: count v / vt / vn and store vertex positions
    for (size_t s = 0; s < len;) {
        size_t e = s;
        while (e < len && text[e] != '\n') e++;
        if (e - s >= 3 && text[s] == 'v') {
            if (IsWs(text[s + 1])) {
                rep.verts++;
                std::string ln(text + s + 1, e - s - 1);
                const char *p = ln.c_str();
                float xyz[3] = { 0, 0, 0 };
                for (int k = 0; k < 3; k++) {
                    char *end = nullptr;
                    float f = std::strtof(p, &end);
                    if (end == p) break;
                    xyz[k] = std::isfinite(f) ? f : 0.0f;
                    p = end;
                }
                positions.push_back(xyz[0]); positions.push_back(xyz[1]); positions.push_back(xyz[2]);
            }
            else if (text[s + 1] == 't' && IsWs(text[s + 2])) rep.uvs++;
            else if (text[s + 1] == 'n' && IsWs(text[s + 2])) rep.norms++;
        }
        s = e + 1;
    }

    size_t vSo = 0, vtSo = 0, vnSo = 0; // Running counts so far (for negative indices)

    // Positive index: may reference any defined element; negative: relative to elements seen so far.
    auto resolve = [](long idx, size_t total, size_t soFar, long &absOut) -> bool {
        if (idx > 0) { if ((size_t)idx > total) return false; absOut = idx; return true; }
        if (idx < 0) { if ((size_t)(-idx) > soFar) return false; absOut = (long)soFar + idx + 1; return true; }
        return false;
    };

    out.clear();
    out.reserve(len + len / 4);

    // Pass 2
    for (size_t s = 0; s < len;) {
        size_t e = s;
        while (e < len && text[e] != '\n') e++;

        bool keep = true;
        std::string replacement;
        bool replaced = false;

        if (e - s >= 3 && text[s] == 'v') {
            if (IsWs(text[s + 1])) vSo++;
            else if (text[s + 1] == 't' && IsWs(text[s + 2])) vtSo++;
            else if (text[s + 1] == 'n' && IsWs(text[s + 2])) vnSo++;
        } else if (e - s >= 2 && text[s] == 'f' && IsWs(text[s + 1])) {
            rep.faces++;
            std::string ln(text + s + 1, e - s - 1);
            const char *p = ln.c_str();
            std::vector<Corner> corners;
            bool valid = true;

            while (*p && valid) {
                while (*p && (IsWs(*p) || *p == '\r')) p++;
                if (!*p) break;
                Corner c;
                char *end = nullptr;
                long v = std::strtol(p, &end, 10);
                if (end == p) { valid = false; break; }
                if (!resolve(v, rep.verts, vSo, c.v)) { valid = false; break; }
                p = end;
                if (*p == '/') {
                    p++;
                    long vt = std::strtol(p, &end, 10);
                    if (end != p) {
                        if (!resolve(vt, rep.uvs, vtSo, c.vt)) { valid = false; break; }
                        c.hasVt = true; p = end;
                    }
                    if (*p == '/') {
                        p++;
                        long vn = std::strtol(p, &end, 10);
                        if (end != p) {
                            if (!resolve(vn, rep.norms, vnSo, c.vn)) { valid = false; break; }
                            c.hasVn = true; p = end;
                        }
                    }
                }
                corners.push_back(c);
            }

            if (!valid || corners.size() < 3) {
                keep = false; rep.droppedFaces++;
            } else if (corners.size() > 3) {
                rep.ngons++;
                int n = (int)corners.size();
                std::vector<float> P((size_t)n * 3);
                for (int i = 0; i < n; i++) {
                    size_t vi = (size_t)(corners[(size_t)i].v - 1) * 3;
                    P[(size_t)i * 3 + 0] = positions[vi + 0];
                    P[(size_t)i * 3 + 1] = positions[vi + 1];
                    P[(size_t)i * 3 + 2] = positions[vi + 2];
                }
                std::vector<int> tris;
                TriangulatePolygon(P, n, tris);

                char buf[96];
                // Appends a formatted OBJ face corner token with available v/vt/vn indices.
                auto fmt = [&](const Corner &c) {
                    if (c.hasVt && c.hasVn) std::snprintf(buf, sizeof(buf), " %ld/%ld/%ld", c.v, c.vt, c.vn);
                    else if (c.hasVt)       std::snprintf(buf, sizeof(buf), " %ld/%ld", c.v, c.vt);
                    else if (c.hasVn)       std::snprintf(buf, sizeof(buf), " %ld//%ld", c.v, c.vn);
                    else                    std::snprintf(buf, sizeof(buf), " %ld", c.v);
                    replacement += buf;
                };
                for (size_t t = 0; t + 2 < tris.size(); t += 3) {
                    replacement += "f";
                    fmt(corners[(size_t)tris[t]]);
                    fmt(corners[(size_t)tris[t + 1]]);
                    fmt(corners[(size_t)tris[t + 2]]);
                    replacement += "\n";
                    rep.trisFromNgons++;
                }
                replaced = true;
            }
        }

        if (replaced) {
            out += replacement;
        } else if (keep) {
            out.append(text + s, e - s);
            if (e < len) out.push_back('\n');
        }
        s = e + 1;
    }
}

// Returns true if fileName ends with a case-insensitive ".obj" extension.
inline bool EndsWithObj(const char *f) {
    size_t n = std::strlen(f);
    return n >= 4 && f[n - 4] == '.' && std::tolower((unsigned char)f[n - 3]) == 'o' &&
           std::tolower((unsigned char)f[n - 2]) == 'b' && std::tolower((unsigned char)f[n - 1]) == 'j';
}

// Loads a text file into Raylib memory and sanitizes .obj files before parsing.
inline char *LoadFileTextGuarded(const char *fileName) {
    if (!fileName) return nullptr;
    FILE *f = std::fopen(fileName, "rb");
    if (!f) {
        TraceLog(LOG_WARNING, "FILEIO: [%s] Failed to open text file", fileName);
        return nullptr;
    }
    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (size <= 0) { std::fclose(f); return nullptr; }

    std::string data((size_t)size, '\0');
    size_t rd = std::fread(&data[0], 1, (size_t)size, f);
    std::fclose(f);
    data.resize(rd);

    if (EndsWithObj(fileName)) {
        std::string clean;
        Report rep;
        SanitizeObj(data.data(), data.size(), clean, rep);
        TraceLog(LOG_INFO, "[ObjGuard] %s: v=%d vt=%d vn=%d faces=%d (ngons triangulated=%d -> %d tris) dropped=%d",
                 fileName, (int)rep.verts, (int)rep.uvs, (int)rep.norms, (int)rep.faces,
                 (int)rep.ngons, (int)rep.trisFromNgons, (int)rep.droppedFaces);
        if (rep.droppedFaces > 0) {
            TraceLog(LOG_WARNING, "[ObjGuard] %s had %d invalid faces (out-of-range indices); dropped",
                     fileName, (int)rep.droppedFaces);
        }
        if (rep.faces - rep.droppedFaces == 0) {
            TraceLog(LOG_WARNING, "[ObjGuard] %s has no valid faces; rejecting file", fileName);
            return nullptr;
        }
        data.swap(clean);
    }

    char *text = (char *)MemAlloc((unsigned int)data.size() + 1);
    std::memcpy(text, data.data(), data.size());
    text[data.size()] = '\0';
    return text;
}

// Registers LoadFileTextGuarded as Raylib's text file loading callback.
inline void Install() { SetLoadFileTextCallback(LoadFileTextGuarded); }

} // namespace ObjGuard
