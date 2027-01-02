// =============================================================================
//  platform/Solid.cpp — draws the 3D shapes, and lights them.
//
//  Every shape is one of four small meshes (ball, little ball, box, rod, cone),
//  stretched and turned into place by a MATRIX: sixteen numbers that say where
//  each corner goes. The light is worked out by a SHADER, a tiny program that
//  runs on the graphics card for every single pixel. It is written in GLSL, a
//  language that looks a lot like C++.
// =============================================================================
#include "platform/Solid.hpp"

#include "core/MathUtil.hpp"
#include "platform/Gfx.hpp"

#if defined(__GNUC__) // raylib's own header warns about itself; that is not ours to fix
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include <raymath.h>
#pragma GCC diagnostic pop
#else
#include <raymath.h>
#endif
#include <rlgl.h>

#include <array>
#include <cstring>
#include <map>

namespace lumbra::solid {

using namespace gfx;

namespace {

constexpr int kMaxLights = 8;

#if defined(PLATFORM_ANDROID) || defined(__EMSCRIPTEN__)
// OpenGL ES 2: what cheap phones and every browser understand.
#define GLSL_VERTEX "#version 100\n#define IN attribute\n#define OUT varying\n"
#define GLSL_FRAGMENT                                                                              \
    "#version 100\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\n"             \
    "precision mediump float;\n#endif\n#define IN varying\n#define TEX texture2D\n"                \
    "#define RESULT gl_FragColor\n"
#else
#define GLSL_VERTEX "#version 330\n#define IN in\n#define OUT out\n"
#define GLSL_FRAGMENT                                                                              \
    "#version 330\n#define IN in\n#define TEX texture\nout vec4 result;\n#define RESULT result\n"
#endif

const char* const kVertex = GLSL_VERTEX R"(
IN vec3 vertexPosition;
IN vec2 vertexTexCoord;
IN vec3 vertexNormal;
IN vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
OUT vec3 pos;
OUT vec3 normal;
OUT vec2 uv;
OUT vec4 tint;
void main() {
    pos = vec3(matModel * vec4(vertexPosition, 1.0));
    normal = vec3(matNormal * vec4(vertexNormal, 0.0));
    uv = vertexTexCoord;
    tint = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

const char* const kFragment = GLSL_FRAGMENT R"(
IN vec3 pos;
IN vec3 normal;
IN vec2 uv;
IN vec4 tint;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec2 uvScale;
uniform float glow;
uniform float drain;
uniform float warmth;
uniform float darkFrom;
uniform vec4 lamp[8];      // x, y, radius, on
uniform vec3 lampColor[8];
void main() {
    vec4 base = TEX(texture0, uv * uvScale) * colDiffuse * tint;
    vec3 n = normalize(normal);
    // The sun: from above (y is down), from the left and from the front.
    float sun = max(dot(n, normalize(vec3(-0.42, -0.72, 0.80))), 0.0);
    // The sky lights what faces up, the red soil what faces down.
    vec3 sky = mix(vec3(0.50, 0.56, 0.72), vec3(0.62, 0.58, 0.60), warmth);
    vec3 earth = mix(vec3(0.26, 0.27, 0.36), vec3(0.40, 0.28, 0.24), warmth);
    vec3 light = mix(earth, sky, 0.5 - 0.5 * n.y);
    light += sun * mix(vec3(0.55, 0.60, 0.72), vec3(0.86, 0.74, 0.58), warmth);
    light += pow(1.0 - max(n.z, 0.0), 3.0) * 0.16; // a bright edge, so shapes stand out
    // Night: the sun goes, and only lamps are left.
    float night = smoothstep(darkFrom - 170.0, darkFrom, pos.x);
    light *= mix(1.0, 0.13, night);
    for (int i = 0; i < 8; i++) {
        vec3 to = vec3(lamp[i].xy, 60.0) - pos;
        float near = clamp(1.0 - length(to) / max(lamp[i].z, 1.0), 0.0, 1.0);
        float facing = 0.45 + 0.55 * max(dot(n, normalize(to)), 0.0);
        light += lampColor[i] * near * near * facing * 1.7 * night * lamp[i].w;
    }
    vec3 c = base.rgb * mix(light, vec3(1.15), glow);
    float grey = dot(c, vec3(0.30, 0.59, 0.11));
    c = mix(c, vec3(grey) * vec3(0.94, 0.96, 1.02), drain * (1.0 - 0.6 * glow));
    RESULT = vec4(c, base.a);
}
)";

using ShaderHandle = rl::Handle<Shader, UnloadShader>;

/// The corners of a mesh, kept in ordinary memory so that we can bake them.
struct Shape {
    std::vector<Vector3> at;
    std::vector<Vector3> normal;
    std::vector<Vector2> uv;
};

Shape shapeOf(const Mesh& m) {
    Shape s;
    const int n = m.indices ? m.triangleCount * 3 : m.vertexCount;
    for (int i = 0; i < n; ++i) {
        const int k = m.indices ? m.indices[i] : i;
        s.at.push_back({m.vertices[k * 3], m.vertices[k * 3 + 1], m.vertices[k * 3 + 2]});
        s.normal.push_back({m.normals[k * 3], m.normals[k * 3 + 1], m.normals[k * 3 + 2]});
        s.uv.push_back({m.texcoords[k * 2], m.texcoords[k * 2 + 1]});
    }
    return s;
}

/// What `bake` collects.
struct Recording {
    std::vector<float> at;
    std::vector<float> normal;
    std::vector<float> uv;
    std::vector<unsigned char> color;
    void corner(Vector3 p, Vector3 n, Vector2 t, Color c) {
        at.insert(at.end(), {p.x, p.y, p.z});
        normal.insert(normal.end(), {n.x, n.y, n.z});
        uv.insert(uv.end(), {t.x, t.y});
        color.insert(color.end(), {c.r, c.g, c.b, c.a});
    }
};

template <typename T> T* copyForRaylib(const std::vector<T>& v) {
    // UnloadMesh frees these with raylib's own MemFree, so they must come from MemAlloc.
    const auto bytes = static_cast<unsigned int>(v.size() * sizeof(T));
    T* out = static_cast<T*>(MemAlloc(bytes));
    std::memcpy(out, v.data(), bytes);
    return out;
}

Vector3 v3(Vec3 v) {
    return {v.x, v.y, v.z};
}

/// A matrix from where its three axes and its origin go.
Matrix axes(Vec3 x, Vec3 y, Vec3 z, Vec3 o) {
    Matrix m{};
    m.m0 = x.x, m.m1 = x.y, m.m2 = x.z;
    m.m4 = y.x, m.m5 = y.y, m.m6 = y.z;
    m.m8 = z.x, m.m9 = z.y, m.m10 = z.z;
    m.m12 = o.x, m.m13 = o.y, m.m14 = o.z, m.m15 = 1.0f;
    return m;
}

/// Stand a shape of height 1 on `from`, so that it reaches to `to`.
Matrix along(Vec3 from, Vec3 to, float radius) {
    const Vec3 y = to - from;
    const Vec3 dir = y.normalized();
    const Vec3 side = std::fabs(dir.z) < 0.9f ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 x = cross(dir, side).normalized();
    return axes(x * radius, y, cross(x, dir) * radius, from);
}

} // namespace

struct Kit::Impl {
    Model bigBall, ball, smallBall, box, rod, cone;
    Shape bigBallShape, ballShape, smallBallShape, boxShape, rodShape, coneShape;
    ShaderHandle shader;
    Material material{};
    int uvScale = 0, glow = 0, drain = 0, warmth = 0, darkFrom = 0, lamp = 0, lampColor = 0;
    std::map<std::string, Model> models;
    Recording* recording = nullptr;
    bool inWorld = false;
    int layer = 0;
};

namespace {
Kit::Impl* kit = nullptr; // the one Kit, while it lives
} // namespace

Kit::Kit() : impl_(std::make_unique<Impl>()) {
    Impl& k = *impl_;
    k.bigBall = Model(GenMeshSphere(1.0f, 30, 40));
    k.ball = Model(GenMeshSphere(1.0f, 14, 20));
    k.smallBall = Model(GenMeshSphere(1.0f, 7, 9));
    k.box = Model(GenMeshCube(1.0f, 1.0f, 1.0f));
    k.rod = Model(GenMeshCylinder(1.0f, 1.0f, 12));
    k.cone = Model(GenMeshCone(1.0f, 1.0f, 12));
    k.bigBallShape = shapeOf(k.bigBall.get());
    k.ballShape = shapeOf(k.ball.get());
    k.smallBallShape = shapeOf(k.smallBall.get());
    k.boxShape = shapeOf(k.box.get());
    k.rodShape = shapeOf(k.rod.get());
    k.coneShape = shapeOf(k.cone.get());

    k.shader = ShaderHandle(LoadShaderFromMemory(kVertex, kFragment));
    Shader& s = k.shader.get();
    s.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(s, "matModel");
    s.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(s, "matNormal");
    k.uvScale = GetShaderLocation(s, "uvScale");
    k.glow = GetShaderLocation(s, "glow");
    k.drain = GetShaderLocation(s, "drain");
    k.warmth = GetShaderLocation(s, "warmth");
    k.darkFrom = GetShaderLocation(s, "darkFrom");
    k.lamp = GetShaderLocation(s, "lamp");
    k.lampColor = GetShaderLocation(s, "lampColor");
    k.material = LoadMaterialDefault();
    k.material.shader = s;
    kit = impl_.get();
    setMood({});
}

Kit::~Kit() {
    kit = nullptr;
    MemFree(impl_->material.maps); // the shader has its own owner above
}

void setMood(const Mood& mood) {
    if (!kit) return;
    const Shader& s = kit->shader.get();
    SetShaderValue(s, kit->drain, &mood.drain, SHADER_UNIFORM_FLOAT);
    SetShaderValue(s, kit->warmth, &mood.warmth, SHADER_UNIFORM_FLOAT);
    SetShaderValue(s, kit->darkFrom, &mood.darkFrom, SHADER_UNIFORM_FLOAT);
    std::array<float, 4 * kMaxLights> lamp{};
    std::array<float, 3 * kMaxLights> color{};
    for (std::size_t i = 0; i < mood.lights.size() && i < kMaxLights; ++i) {
        const Light& l = mood.lights[i];
        lamp[i * 4] = l.pos.x;
        lamp[i * 4 + 1] = l.pos.y;
        lamp[i * 4 + 2] = l.radius;
        lamp[i * 4 + 3] = 1.0f;
        color[i * 3] = static_cast<float>(l.color.r) / 255.0f;
        color[i * 3 + 1] = static_cast<float>(l.color.g) / 255.0f;
        color[i * 3 + 2] = static_cast<float>(l.color.b) / 255.0f;
    }
    SetShaderValueV(s, kit->lamp, lamp.data(), SHADER_UNIFORM_VEC4, kMaxLights);
    SetShaderValueV(s, kit->lampColor, color.data(), SHADER_UNIFORM_VEC3, kMaxLights);
}

void newFrame() {
    if (kit) kit->layer = 0;
}

namespace {

void show(const Mesh& mesh, const Matrix& m, Color col, float glow, Vector2 uvScale,
          const Texture2D* texture) {
    rlDrawRenderBatchActive(); // first show the flat shapes that were asked for earlier
    const Shader& s = kit->shader.get();
    SetShaderValue(s, kit->glow, &glow, SHADER_UNIFORM_FLOAT);
    SetShaderValue(s, kit->uvScale, &uvScale, SHADER_UNIFORM_VEC2);
    MaterialMap& map = kit->material.maps[MATERIAL_MAP_DIFFUSE];
    map.color = col;
    map.texture =
        texture ? *texture
                : Texture2D{rlGetTextureIdDefault(), 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    rlEnableDepthTest();
    if (kit->inWorld) {
        DrawMesh(mesh, kit->material, m);
        return;
    }
    // On a flat page: squeeze the depth of this model into its own thin layer, so
    // that it is solid by itself but never cuts into the model drawn before it.
    const Matrix page = rlGetMatrixProjection();
    Matrix squeezed = page;
    squeezed.m10 = -0.00004f;
    squeezed.m14 = 0.90f - 0.029f * static_cast<float>(kit->layer % 62);
    rlSetMatrixProjection(squeezed);
    DrawMesh(mesh, kit->material, m);
    rlSetMatrixProjection(page);
    rlDisableDepthTest();
}

void place(const Mesh& mesh, const Shape& shape, const Matrix& m, Color col, float glow) {
    if (!kit) return;
    if (!kit->recording) {
        show(mesh, m, col, glow, {1, 1}, nullptr);
        return;
    }
    const Matrix all = MatrixMultiply(m, rlGetMatrixTransform());
    const Matrix forNormals = MatrixTranspose(MatrixInvert(all));
    for (std::size_t i = 0; i < shape.at.size(); ++i) {
        const Vector3 n = shape.normal[i];
        const Vector3 turned =
            Vector3Normalize({forNormals.m0 * n.x + forNormals.m4 * n.y + forNormals.m8 * n.z,
                              forNormals.m1 * n.x + forNormals.m5 * n.y + forNormals.m9 * n.z,
                              forNormals.m2 * n.x + forNormals.m6 * n.y + forNormals.m10 * n.z});
        kit->recording->corner(Vector3Transform(shape.at[i], all), turned, {0, 0}, col);
    }
}

} // namespace

void ball(Vec3 c, Vec3 r, Color col, float glow) {
    if (!kit) return;
    // More corners for big ones, fewer for small ones: nobody can see the difference.
    const float size = std::max({r.x, r.y, r.z});
    const Model& m = size > 90.0f ? kit->bigBall : (size < 7.0f ? kit->smallBall : kit->ball);
    const Shape& shape =
        size > 90.0f ? kit->bigBallShape : (size < 7.0f ? kit->smallBallShape : kit->ballShape);
    place(m.get(), shape, axes({r.x, 0, 0}, {0, r.y, 0}, {0, 0, r.z}, c), col, glow);
}
void leaf(Vec3 from, Vec3 to, float width, float thick, Color col, float glow) {
    if (!kit) return;
    const Vec3 half = (to - from) * 0.5f;
    const Vec3 across = cross(half.normalized(), Vec3{0, 1, 0}).normalized();
    place(
        kit->ball.get(), kit->ballShape,
        axes(half, cross(half.normalized(), across) * thick, across * (width * 0.5f), from + half),
        col, glow);
}
void box(Vec3 c, Vec3 size, Color col, float glow) {
    if (!kit) return;
    place(kit->box.get(), kit->boxShape, axes({size.x, 0, 0}, {0, size.y, 0}, {0, 0, size.z}, c),
          col, glow);
}
void rod(Vec3 from, Vec3 to, float radius, Color col, float glow) {
    if (!kit) return;
    place(kit->rod.get(), kit->rodShape, along(from, to, radius), col, glow);
}
void cone(Vec3 base, Vec3 tip, float radius, Color col, float glow) {
    if (!kit) return;
    place(kit->cone.get(), kit->coneShape, along(base, tip, radius), col, glow);
}

void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 normal, Color col) {
    if (!kit || !kit->recording) return; // only makes sense inside bake()
    const auto corner = [&](Vec3 p) {
        // The soil texture repeats every 256 px, whichever way the face points.
        const Vector2 uv = std::fabs(normal.z) > 0.5f   ? Vector2{p.x, p.y}
                           : std::fabs(normal.y) > 0.5f ? Vector2{p.x, p.z}
                                                        : Vector2{p.z, p.y};
        kit->recording->corner(v3(p), v3(normal), {uv.x / 256.0f, uv.y / 256.0f}, col);
    };
    for (const Vec3& p : {a, b, c, a, c, d})
        corner(p);
}

void patternBox(Vec3 c, Vec3 size, const Texture2D& pattern, Color tint, float glow) {
    if (!kit) return;
    show(kit->box.get(), axes({size.x, 0, 0}, {0, size.y, 0}, {0, 0, size.z}, c), tint, glow,
         {size.x / 64.0f, size.y / 64.0f}, &pattern);
}

void shadow(Vec2 floor, float radius, float strength, float z) {
    rlDisableDepthMask();
    for (int i = 0; i < 3; ++i) {
        const float r = radius * (1.0f - 0.25f * static_cast<float>(i));
        ball({floor.x, floor.y - 0.6f - 0.2f * static_cast<float>(i), z}, {r, 0.4f, r * 0.62f},
             fade(BLACK, strength * 0.4f), 1.0f);
    }
    rlEnableDepthMask();
}

Model bake(const std::function<void()>& drawShapes) {
    Recording rec;
    if (kit) {
        Recording* before = kit->recording;
        kit->recording = &rec;
        rlPushMatrix();
        rlLoadIdentity();
        drawShapes();
        rlPopMatrix();
        kit->recording = before;
    }
    if (rec.at.empty()) return {};
    Mesh m{};
    m.vertexCount = static_cast<int>(rec.at.size() / 3);
    m.triangleCount = m.vertexCount / 3;
    m.vertices = copyForRaylib(rec.at);
    m.normals = copyForRaylib(rec.normal);
    m.texcoords = copyForRaylib(rec.uv);
    m.colors = copyForRaylib(rec.color);
    UploadMesh(&m, false);
    return Model(m);
}

const Model& cached(const std::string& name, const std::function<void()>& drawShapes) {
    static const Model nothing;
    if (!kit) return nothing;
    auto it = kit->models.find(name);
    if (it == kit->models.end()) it = kit->models.emplace(name, bake(drawShapes)).first;
    return it->second;
}

void nextModel() {
    if (kit) ++kit->layer;
}

void draw(const Model& model, Color tint, float glow, const Texture2D* texture) {
    if (kit && model) show(model.get(), MatrixIdentity(), tint, glow, {1, 1}, texture);
}

// ---- The camera --------------------------------------------------------------------
WorldView::WorldView(const View3D& v, const Letterbox& lb, Rect frame) {
    rlDrawRenderBatchActive();
    projection_ = rlGetMatrixProjection();
    modelview_ = rlGetMatrixModelview();
    fullWidth_ = static_cast<int>(lb.offset.x * 2 + lb.destination.w + 0.5f);
    fullHeight_ = static_cast<int>(lb.offset.y * 2 + lb.destination.h + 0.5f);
    // Draw only into our frame. OpenGL measures from the BOTTOM of the window.
    const Vec2 corner = lb.toScreen({frame.x, frame.y});
    const float h = frame.h * lb.scale;
    rlViewport(static_cast<int>(corner.x),
               static_cast<int>(static_cast<float>(fullHeight_) - corner.y - h),
               static_cast<int>(frame.w * lb.scale), static_cast<int>(h));
    const Vec3 r = v.right();
    const Vec3 u = v.down() * -1.0f;
    const Vec3 b = v.forward() * -1.0f;
    const Vec3 e = v.eye();
    Matrix look{};
    look.m0 = r.x, look.m4 = r.y, look.m8 = r.z, look.m12 = -r.dot(e);
    look.m1 = u.x, look.m5 = u.y, look.m9 = u.z, look.m13 = -u.dot(e);
    look.m2 = b.x, look.m6 = b.y, look.m10 = b.z, look.m14 = -b.dot(e);
    look.m15 = 1.0f;
    const double top = 60.0 * static_cast<double>(v.tanHalfFov);
    const double side = top * static_cast<double>(frame.w / frame.h);
    Matrix lens = MatrixFrustum(-side, side, -top, top, 60.0, 9000.0);
    // Keep the world in the far half of the depth range. The near half is for the
    // little models on menus and hints, which are drawn on top afterwards.
    lens.m10 = 0.5f * lens.m10 + 0.5f * lens.m11;
    lens.m14 = 0.5f * lens.m14;
    rlSetMatrixProjection(lens);
    rlSetMatrixModelview(look);
    rlEnableDepthTest();
    rlDisableBackfaceCulling(); // mirrored characters turn their faces inside out
    if (kit) kit->inWorld = true;
}

WorldView::~WorldView() {
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    rlSetMatrixProjection(projection_);
    rlSetMatrixModelview(modelview_);
    rlViewport(0, 0, fullWidth_, fullHeight_);
    if (kit) kit->inWorld = false;
}

} // namespace lumbra::solid
