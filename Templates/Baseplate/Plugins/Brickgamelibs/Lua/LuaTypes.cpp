// =============================================================================
//  LuaTypes.cpp (Brickgamelibs for Lua) - the basic value types.
//
//    vec2 / vec3 / vec4      local p = vec3(0, 2, 0);  p.y = 5;  p = p + vec3.up * 2
//                            p.length  p.normalized  p:Dot(q)  vec3.Cross(a, b)  vec3.Distance(a, b)
//    color(r, g, b, a=1)     a vec4 with r g b a names:  color(1, 0.5, 0)  color.red
//    bricks                  b.name  b.id  b.valid  b.active  +  b:SetPosition(...)  (Transforms,
//                            BrickObjects and Comps functions work as methods on a brick)
//    BrickRef()              in  props = { target = BrickRef() }  -> a brick slot in the Inspector
//    Log.Info/Warn/Error(...), print(...)   -> the Logs panel
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Scene/Scene.h"
#include "Core/Log.h"
#include <cmath>
#include <cstring>

namespace BE {
namespace LuaLibs {

// ============================== vectors ========================================
struct LVec { float v[4]; int n; };
static const char* kVecMeta[5] = { nullptr, nullptr, "BE.vec2", "BE.vec3", "BE.vec4" };

static LVec* ToVec(lua_State* L, int idx)
{
    for (int n = 2; n <= 4; ++n)
        if (void* p = luaL_testudata(L, idx, kVecMeta[n])) return (LVec*)p;
    return nullptr;
}

static LVec* NewVec(lua_State* L, int n)
{
    LVec* v = (LVec*)lua_newuserdatauv(L, sizeof(LVec), 0);
    v->v[0] = v->v[1] = v->v[2] = v->v[3] = 0.0f;
    v->n = n;
    luaL_setmetatable(L, kVecMeta[n]);
    return v;
}

void PushVec2(lua_State* L, const vec2& a) { LVec* v = NewVec(L, 2); v->v[0] = a.x; v->v[1] = a.y; }
void PushVec3(lua_State* L, const vec3& a) { LVec* v = NewVec(L, 3); v->v[0] = a.x; v->v[1] = a.y; v->v[2] = a.z; }
void PushVec4(lua_State* L, const vec4& a) { LVec* v = NewVec(L, 4); v->v[0] = a.x; v->v[1] = a.y; v->v[2] = a.z; v->v[3] = a.w; }

bool IsVec(lua_State* L, int idx, int components) { LVec* v = ToVec(L, idx); return v && v->n == components; }

// Reads a vector argument: a vecN value, or a table {x, y, z} / {x=.., y=.., z=..}
static void ReadVec(lua_State* L, int idx, int n, float* out, float wDefault)
{
    out[0] = out[1] = out[2] = 0.0f; out[3] = wDefault;
    if (LVec* v = ToVec(L, idx)) { for (int i = 0; i < std::min(n, v->n); ++i) out[i] = v->v[i]; return; }
    if (lua_istable(L, idx)) {
        static const char* names[4] = { "x", "y", "z", "w" };
        idx = lua_absindex(L, idx);
        for (int i = 0; i < n; ++i) {
            if (lua_rawgeti(L, idx, i + 1) == LUA_TNUMBER) out[i] = (float)lua_tonumber(L, -1);
            else { lua_pop(L, 1); if (lua_getfield(L, idx, names[i]) == LUA_TNUMBER) out[i] = (float)lua_tonumber(L, -1); }
            lua_pop(L, 1);
        }
        return;
    }
    static const char* expect[5] = { "", "", "vec2", "vec3", "vec4 (or color)" };
    luaL_typeerror(L, idx, expect[n]);
}

vec2 CheckVec2(lua_State* L, int idx) { float f[4]; ReadVec(L, idx, 2, f, 0); return vec2(f[0], f[1]); }
vec3 CheckVec3(lua_State* L, int idx) { float f[4]; ReadVec(L, idx, 3, f, 0); return vec3(f[0], f[1], f[2]); }
vec4 CheckVec4(lua_State* L, int idx) { float f[4]; ReadVec(L, idx, 4, f, 1); return vec4(f[0], f[1], f[2], f[3]); }
vec3 OptVec3(lua_State* L, int idx, const vec3& d) { return lua_isnoneornil(L, idx) ? d : CheckVec3(L, idx); }
vec4 OptVec4(lua_State* L, int idx, const vec4& d) { return lua_isnoneornil(L, idx) ? d : CheckVec4(L, idx); }
bool OptBool(lua_State* L, int idx, bool d)        { return lua_isnoneornil(L, idx) ? d : lua_toboolean(L, idx) != 0; }
float CheckFloat(lua_State* L, int idx)            { return (float)luaL_checknumber(L, idx); }
float OptFloat(lua_State* L, int idx, float d)     { return (float)luaL_optnumber(L, idx, d); }
std::string CheckString(lua_State* L, int idx)     { size_t n = 0; const char* s = luaL_checklstring(L, idx, &n); return std::string(s, n); }
std::string OptString(lua_State* L, int idx, const char* d) { return lua_isnoneornil(L, idx) ? std::string(d) : CheckString(L, idx); }

static LVec* CheckAnyVec(lua_State* L, int idx)
{
    LVec* v = ToVec(L, idx);
    if (!v) luaL_typeerror(L, idx, "vector");
    return v;
}

static int ComponentIndex(int n, const char* k)
{
    if (!k[0] || k[1]) return -1;
    int i = -1;
    switch (k[0]) {
        case 'x': case 'r': i = 0; break;
        case 'y': case 'g': i = 1; break;
        case 'z': case 'b': i = 2; break;
        case 'w': case 'a': i = 3; break;
    }
    return i < n ? i : -1;
}

static float Length(const LVec* v) { float s = 0; for (int i = 0; i < v->n; ++i) s += v->v[i] * v->v[i]; return std::sqrt(s); }

static int Vec_Index(lua_State* L)
{
    LVec* v = CheckAnyVec(L, 1);
    if (lua_type(L, 2) == LUA_TSTRING) {
        const char* k = lua_tostring(L, 2);
        int i = ComponentIndex(v->n, k);
        if (i >= 0) { lua_pushnumber(L, v->v[i]); return 1; }
        if (!strcmp(k, "length") || !strcmp(k, "magnitude")) { lua_pushnumber(L, Length(v)); return 1; }
        if (!strcmp(k, "sqrLength")) { float l = Length(v); lua_pushnumber(L, l * l); return 1; }
        if (!strcmp(k, "normalized")) {
            float l = Length(v); LVec* o = NewVec(L, v->n);
            for (int j = 0; j < v->n; ++j) o->v[j] = l > 1e-8f ? v->v[j] / l : 0.0f;
            return 1;
        }
    } else if (lua_type(L, 2) == LUA_TNUMBER) {        // v[1], v[2] ...
        lua_Integer i = lua_tointeger(L, 2);
        if (i >= 1 && i <= v->n) { lua_pushnumber(L, v->v[i - 1]); return 1; }
        lua_pushnil(L); return 1;
    }
    // methods: v:Dot(o) == vec3.Dot(v, o)
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(1));
    return 1;
}

static int Vec_NewIndex(lua_State* L)
{
    LVec* v = CheckAnyVec(L, 1);
    int i = -1;
    if (lua_type(L, 2) == LUA_TSTRING) i = ComponentIndex(v->n, lua_tostring(L, 2));
    else if (lua_type(L, 2) == LUA_TNUMBER) { lua_Integer k = lua_tointeger(L, 2); i = (k >= 1 && k <= v->n) ? (int)k - 1 : -1; }
    if (i < 0) return luaL_error(L, "vec%d has no field '%s'", v->n, luaL_tolstring(L, 2, nullptr));
    v->v[i] = (float)luaL_checknumber(L, 3);
    return 0;
}

// a (+ - * /) b with vectors and numbers
static int Arith(lua_State* L, char op)
{
    LVec* a = ToVec(L, 1);
    LVec* b = ToVec(L, 2);
    int n = a ? a->n : (b ? b->n : 0);
    if (a && b && a->n != b->n) return luaL_error(L, "can't mix vec%d and vec%d", a->n, b->n);
    if (!a && !b) return luaL_error(L, "vector math needs a vector");
    if ((op == '+' || op == '-') && (!a || !b)) return luaL_error(L, "can't %s a number and a vector (use vec%d(n))", op == '+' ? "add" : "subtract", n);
    if (op == '/' && !a) return luaL_error(L, "can't divide a number by a vector");
    float sa = a ? 0 : (float)luaL_checknumber(L, 1);
    float sb = b ? 0 : (float)luaL_checknumber(L, 2);
    LVec* o = NewVec(L, n);
    for (int i = 0; i < n; ++i) {
        float x = a ? a->v[i] : sa, y = b ? b->v[i] : sb;
        o->v[i] = op == '+' ? x + y : op == '-' ? x - y : op == '*' ? x * y : x / y;
    }
    return 1;
}
static int Vec_Add(lua_State* L) { return Arith(L, '+'); }
static int Vec_Sub(lua_State* L) { return Arith(L, '-'); }
static int Vec_Mul(lua_State* L) { return Arith(L, '*'); }
static int Vec_Div(lua_State* L) { return Arith(L, '/'); }
static int Vec_Unm(lua_State* L) { LVec* a = CheckAnyVec(L, 1); LVec* o = NewVec(L, a->n); for (int i = 0; i < a->n; ++i) o->v[i] = -a->v[i]; return 1; }

static int Vec_Eq(lua_State* L)
{
    LVec* a = ToVec(L, 1); LVec* b = ToVec(L, 2);
    bool eq = a && b && a->n == b->n;
    for (int i = 0; eq && i < a->n; ++i) eq = a->v[i] == b->v[i];
    lua_pushboolean(L, eq);
    return 1;
}

static int Vec_ToString(lua_State* L)
{
    LVec* v = CheckAnyVec(L, 1);
    char buf[160];
    if (v->n == 2) snprintf(buf, sizeof(buf), "vec2(%g, %g)", v->v[0], v->v[1]);
    else if (v->n == 3) snprintf(buf, sizeof(buf), "vec3(%g, %g, %g)", v->v[0], v->v[1], v->v[2]);
    else snprintf(buf, sizeof(buf), "vec4(%g, %g, %g, %g)", v->v[0], v->v[1], v->v[2], v->v[3]);
    lua_pushstring(L, buf);
    return 1;
}

static int Concat(lua_State* L)   // "pos: " .. v
{
    luaL_tolstring(L, 1, nullptr);
    luaL_tolstring(L, 2, nullptr);
    lua_pushfstring(L, "%s%s", lua_tostring(L, -2), lua_tostring(L, -1));
    return 1;
}

// ---- functions in the vec2 / vec3 / vec4 tables (also usable as v:Name(...)) ----
static int V_Dot(lua_State* L)
{
    LVec* a = CheckAnyVec(L, 1); LVec* b = CheckAnyVec(L, 2);
    float s = 0; for (int i = 0; i < std::min(a->n, b->n); ++i) s += a->v[i] * b->v[i];
    lua_pushnumber(L, s); return 1;
}
static int V_Cross(lua_State* L)    { PushVec3(L, glm::cross(CheckVec3(L, 1), CheckVec3(L, 2))); return 1; }
static int V_Length(lua_State* L)   { lua_pushnumber(L, Length(CheckAnyVec(L, 1))); return 1; }
static int V_Distance(lua_State* L)
{
    LVec* a = CheckAnyVec(L, 1); LVec* b = CheckAnyVec(L, 2);
    float s = 0; for (int i = 0; i < std::min(a->n, b->n); ++i) { float d = a->v[i] - b->v[i]; s += d * d; }
    lua_pushnumber(L, std::sqrt(s)); return 1;
}
static int V_Normalize(lua_State* L)
{
    LVec* a = CheckAnyVec(L, 1); float l = Length(a); LVec* o = NewVec(L, a->n);
    for (int i = 0; i < a->n; ++i) o->v[i] = l > 1e-8f ? a->v[i] / l : 0.0f;
    return 1;
}
static int V_Lerp(lua_State* L)     // unclamped like glm::mix; use Mathf.Lerp for clamped
{
    LVec* a = CheckAnyVec(L, 1); LVec* b = CheckAnyVec(L, 2); float t = CheckFloat(L, 3);
    LVec* o = NewVec(L, a->n);
    for (int i = 0; i < a->n; ++i) o->v[i] = a->v[i] + ((i < b->n ? b->v[i] : 0) - a->v[i]) * t;
    return 1;
}
static int V_Copy(lua_State* L)     { LVec* a = CheckAnyVec(L, 1); LVec* o = NewVec(L, a->n); *o = *a; return 1; }
static int V_Angle(lua_State* L)    // degrees between two directions
{
    vec3 a = glm::normalize(CheckVec3(L, 1)), b = glm::normalize(CheckVec3(L, 2));
    lua_pushnumber(L, glm::degrees(std::acos(glm::clamp(glm::dot(a, b), -1.0f, 1.0f)))); return 1;
}
static int V_Scale(lua_State* L)    // component-wise multiply (same as a * b)
{
    lua_settop(L, 2); return Arith(L, '*');
}

// vecN(...) constructor:  vec3()  vec3(5)  vec3(other)  vec3(x, y, z)
static int Construct(lua_State* L, int n, float wDefault)
{
    // arg 1 is the vec3 table itself (called through __call)
    int argc = lua_gettop(L) - 1;
    LVec* o = NewVec(L, n);
    if (n == 4) o->v[3] = wDefault;
    if (argc == 1 && ToVec(L, 2)) {
        LVec* src = ToVec(L, 2);
        for (int i = 0; i < std::min(n, src->n); ++i) o->v[i] = src->v[i];
    } else if (argc == 1 && lua_type(L, 2) == LUA_TNUMBER) {
        float s = (float)lua_tonumber(L, 2);
        for (int i = 0; i < n; ++i) o->v[i] = s;
        if (n == 4 && wDefault == 1.0f) o->v[3] = 1.0f;     // color(0.5) = gray, opaque
    } else {
        for (int i = 0; i < n && i < argc; ++i) o->v[i] = (float)luaL_checknumber(L, i + 2);
    }
    return 1;
}
static int New2(lua_State* L) { return Construct(L, 2, 0.0f); }
static int New3(lua_State* L) { return Construct(L, 3, 0.0f); }
static int New4(lua_State* L) { return Construct(L, 4, 0.0f); }
static int NewColor(lua_State* L) { return Construct(L, 4, 1.0f); }

// vec3.up, color.red ... (a fresh value each time, so changing it can't break anything)
struct Named { const char* name; float v[4]; };
static const Named kVec2Consts[] = { {"zero",{0,0}}, {"one",{1,1}}, {"up",{0,1}}, {"down",{0,-1}}, {"left",{-1,0}}, {"right",{1,0}}, {nullptr,{}} };
static const Named kVec3Consts[] = { {"zero",{0,0,0}}, {"one",{1,1,1}}, {"up",{0,1,0}}, {"down",{0,-1,0}}, {"left",{-1,0,0}},
                                     {"right",{1,0,0}}, {"forward",{0,0,-1}}, {"back",{0,0,1}}, {nullptr,{}} };
static const Named kVec4Consts[] = { {"zero",{0,0,0,0}}, {"one",{1,1,1,1}}, {nullptr,{}} };
static const Named kColorConsts[] = { {"white",{1,1,1,1}}, {"black",{0,0,0,1}}, {"red",{1,0,0,1}}, {"green",{0,1,0,1}},
                                      {"blue",{0,0,1,1}}, {"yellow",{1,0.92f,0.016f,1}}, {"cyan",{0,1,1,1}},
                                      {"magenta",{1,0,1,1}}, {"gray",{0.5f,0.5f,0.5f,1}}, {"grey",{0.5f,0.5f,0.5f,1}},
                                      {"orange",{1,0.5f,0,1}}, {"clear",{0,0,0,0}}, {nullptr,{}} };

static int ConstIndex(lua_State* L)
{
    const Named* table = (const Named*)lua_touserdata(L, lua_upvalueindex(1));
    int n = (int)lua_tointeger(L, lua_upvalueindex(2));
    const char* k = lua_tostring(L, 2);
    for (const Named* c = table; k && c->name; ++c)
        if (!strcmp(c->name, k)) { LVec* o = NewVec(L, n); memcpy(o->v, c->v, sizeof(o->v)); return 1; }
    lua_pushnil(L);
    return 1;
}

static const luaL_Reg kVecFunctions[] = {
    {"Dot", V_Dot}, {"Cross", V_Cross}, {"Length", V_Length}, {"Distance", V_Distance}, {"Normalize", V_Normalize},
    {"Lerp", V_Lerp}, {"Copy", V_Copy}, {"Angle", V_Angle}, {"Scale", V_Scale}, {nullptr, nullptr}
};

// Creates the metatable for vecN and the global table `global` (callable constructor)
static void MakeVecType(lua_State* L, int n, const char* global, lua_CFunction ctor, const Named* consts, bool makeMeta)
{
    // global table with functions
    lua_newtable(L);
    luaL_setfuncs(L, kVecFunctions, 0);
    int funcs = lua_gettop(L);
    // its metatable: __call = constructor, __index = constants
    lua_newtable(L);
    lua_pushcfunction(L, ctor);                     lua_setfield(L, -2, "__call");
    lua_pushlightuserdata(L, (void*)consts);
    lua_pushinteger(L, n);
    lua_pushcclosure(L, ConstIndex, 2);             lua_setfield(L, -2, "__index");
    lua_setmetatable(L, funcs);

    if (makeMeta) {
        luaL_newmetatable(L, kVecMeta[n]);
        lua_pushvalue(L, funcs); lua_pushcclosure(L, Vec_Index, 1); lua_setfield(L, -2, "__index");
        static const luaL_Reg meta[] = {
            {"__newindex", Vec_NewIndex}, {"__add", Vec_Add}, {"__sub", Vec_Sub}, {"__mul", Vec_Mul}, {"__div", Vec_Div},
            {"__unm", Vec_Unm}, {"__eq", Vec_Eq}, {"__tostring", Vec_ToString}, {"__concat", Concat}, {nullptr, nullptr} };
        luaL_setfuncs(L, meta, 0);
        lua_pushfstring(L, "vec%d", n); lua_setfield(L, -2, "__name");
        lua_pop(L, 1);
    }
    lua_setglobal(L, global);   // pops funcs
}

// ============================== bricks ===========================================
struct LBrick { uint64_t id; };
static const char* kBrickMeta = "BE.Brick";

// A brick handle works in every playing scene (a Window Popup's scene too): the current one first
static Brick* Resolve(uint64_t id)
{
    if (!id) return nullptr;
    Scene* s = Scene::Active();
    if (s) if (Brick* b = s->Find(id)) return b;
    for (Scene* other : Scene::PlayingScenes())
        if (other != s) if (Brick* b = other->Find(id)) return b;
    return nullptr;
}

void PushBrick(lua_State* L, Brick* b)
{
    if (!b) { lua_pushnil(L); return; }
    LBrick* h = (LBrick*)lua_newuserdatauv(L, sizeof(LBrick), 0);
    h->id = b->id;
    luaL_setmetatable(L, kBrickMeta);
}

bool IsBrick(lua_State* L, int idx) { return luaL_testudata(L, idx, kBrickMeta) != nullptr; }

Brick* CheckBrick(lua_State* L, int idx)
{
    LBrick* h = (LBrick*)luaL_testudata(L, idx, kBrickMeta);
    if (!h) luaL_typeerror(L, idx, "brick");
    return Resolve(h->id);
}

Brick* OptBrick(lua_State* L, int idx) { return lua_isnoneornil(L, idx) ? nullptr : CheckBrick(L, idx); }

uint64_t BrickId(lua_State* L, int idx)
{
    LBrick* h = (LBrick*)luaL_testudata(L, idx, kBrickMeta);
    return h ? h->id : 0;
}

static int Brick_Index(lua_State* L)
{
    LBrick* h = (LBrick*)luaL_checkudata(L, 1, kBrickMeta);
    if (lua_type(L, 2) == LUA_TSTRING) {
        const char* k = lua_tostring(L, 2);
        Brick* b = Resolve(h->id);
        if (!strcmp(k, "id"))     { lua_pushinteger(L, (lua_Integer)h->id); return 1; }
        if (!strcmp(k, "valid"))  { lua_pushboolean(L, b != nullptr); return 1; }
        if (!strcmp(k, "name"))   { if (b) lua_pushstring(L, b->name.c_str()); else lua_pushnil(L); return 1; }
        if (!strcmp(k, "active")) { lua_pushboolean(L, b && b->active); return 1; }
    }
    // b:SetPosition(...) -> Transforms.SetPosition(b, ...)  (see BuildBrickMethods)
    lua_getfield(L, LUA_REGISTRYINDEX, "BE.BrickMethods");
    if (!lua_istable(L, -1)) { lua_pushnil(L); return 1; }
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    return 1;
}

static int Brick_NewIndex(lua_State* L)
{
    LBrick* h = (LBrick*)luaL_checkudata(L, 1, kBrickMeta);
    const char* k = luaL_checkstring(L, 2);
    Brick* b = Resolve(h->id);
    if (!strcmp(k, "name"))   { if (b) b->name = CheckString(L, 3); return 0; }
    if (!strcmp(k, "active")) { if (b) b->active = lua_toboolean(L, 3) != 0; return 0; }
    return luaL_error(L, "can't set '%s' on a brick (use b.name, b.active or the Transforms functions)", k);
}

static int Brick_Eq(lua_State* L) { lua_pushboolean(L, BrickId(L, 1) != 0 && BrickId(L, 1) == BrickId(L, 2)); return 1; }

static int Brick_ToString(lua_State* L)
{
    LBrick* h = (LBrick*)luaL_checkudata(L, 1, kBrickMeta);
    Brick* b = Resolve(h->id);
    if (b) lua_pushfstring(L, "Brick(%s)", b->name.c_str());
    else   lua_pushstring(L, "Brick(destroyed)");
    return 1;
}

// ---- BrickRef(): marks a brick slot in props ----
bool IsBrickRefMarker(lua_State* L, int idx)
{
    idx = lua_absindex(L, idx);
    lua_getfield(L, LUA_REGISTRYINDEX, "BE.BrickRefMarker");
    bool same = lua_rawequal(L, idx, -1) != 0;
    lua_pop(L, 1);
    return same;
}
static int L_BrickRef(lua_State* L) { lua_getfield(L, LUA_REGISTRYINDEX, "BE.BrickRefMarker"); return 1; }

// ============================== Log / print ======================================
static std::string JoinArgs(lua_State* L)
{
    std::string out;
    int n = lua_gettop(L);
    for (int i = 1; i <= n; ++i) {
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len);
        if (i > 1) out += ' ';
        out.append(s, len);
        lua_pop(L, 1);
    }
    return out;
}
static int L_Info(lua_State* L)  { Log::Write(LogLevel::Info,    JoinArgs(L)); return 0; }
static int L_Warn(lua_State* L)  { Log::Write(LogLevel::Warning, JoinArgs(L)); return 0; }
static int L_Error(lua_State* L) { Log::Write(LogLevel::Error,   JoinArgs(L)); return 0; }
static int L_Silent(lua_State*)  { return 0; }

void OpenTypes(lua_State* L, bool sandbox)
{
    MakeVecType(L, 2, "vec2", New2, kVec2Consts, true);
    MakeVecType(L, 3, "vec3", New3, kVec3Consts, true);
    MakeVecType(L, 4, "vec4", New4, kVec4Consts, true);
    MakeVecType(L, 4, "color", NewColor, kColorConsts, false);   // same type as vec4, opaque by default

    luaL_newmetatable(L, kBrickMeta);
    static const luaL_Reg brickMeta[] = { {"__index", Brick_Index}, {"__newindex", Brick_NewIndex}, {"__eq", Brick_Eq},
                                          {"__tostring", Brick_ToString}, {"__concat", Concat}, {nullptr, nullptr} };
    luaL_setfuncs(L, brickMeta, 0);
    lua_pushstring(L, "brick"); lua_setfield(L, -2, "__name");
    lua_pop(L, 1);

    lua_newtable(L); lua_setfield(L, LUA_REGISTRYINDEX, "BE.BrickRefMarker");
    lua_register(L, "BrickRef", L_BrickRef);

    // In the editor's sandbox (reading props) printing would spam the Logs, so it's silent
    static const luaL_Reg logFns[] = { {"Info", L_Info}, {"Warn", L_Warn}, {"Error", L_Error}, {nullptr, nullptr} };
    static const luaL_Reg silentFns[] = { {"Info", L_Silent}, {"Warn", L_Silent}, {"Error", L_Silent}, {nullptr, nullptr} };
    AddFunctions(L, "Log", sandbox ? silentFns : logFns);
    lua_register(L, "print", sandbox ? L_Silent : L_Info);
}

} // namespace LuaLibs
} // namespace BE
