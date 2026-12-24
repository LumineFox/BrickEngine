// =============================================================================
//  Components.h (Brickgamelibs) - one helper set per built-in component.
//  Every function takes the BRICK, finds the component on it, and does the job.
//  If the brick doesn't have that component, you get a warning in Logs (once
//  per brick + function) and a safe default value - never a crash.
//
//      MeshRenderers::SetColor(b, {1, 0, 0, 1});
//      Bodies::AddImpulse(b, {0, 5, 0});            // Dynamic Bone (rigidbody)
//      Colliders::SetTrigger(b, true);
//      Lights::SetIntensity(b, 2.0f);
//      Cameras::SetFieldOfView(Cameras::MainBrick(), 75.0f);
//
//      Comps::Add(b, "BoxCollider");  Comps::SetEnabled<Light>(b, false);
//      Skins::SetBoneRotation(b, "Arm", {0, 0, 45});    // Skinmesh + Skin Skeleton
//
//  EVERY Inspector field of EVERY component - built-in ones, your C++ scripts, Lua scripts -
//  by its Inspector name (see Comps::GetField below):
//      Comps::SetField(b, "Spinner", "Bob Height", 1.5f);         // another C++ script's field
//      float s = Comps::Field<float>(b, "Orbiter", "speed");      // a Lua script's prop
//      Scripts::Call(b, "Orbiter", "Jump", { 5.0f });             // a Lua script's function
// =============================================================================
#pragma once
#include "Scene/Brick.h"
#include <string>
#include <vector>
#include <cmath>
#include <cstddef>
#include <functional>

namespace BE {

class MeshRenderer; class Camera; class Light; class DynamicBone; class Collider;
class Skinmesh; class SkinSkeleton; class Material; class SceneSettings; struct PostProcessing;
class Sound; class AnimatedTexture; class Animator; class ParticleSystem; class LuaScript;

// ---- A value of any field type (what GetField returns / SetField takes) -------------
//  Converts by itself:  Comps::SetField(b, "Light", "Intensity", 2.0f)   (float -> FieldValue)
//  and back:            Comps::GetField(b, "Light", "Color").AsVec3()   or   Comps::Field<vec3>(...)
struct FieldValue {
    enum Type { None = 0, Bool, Number, Text, Vec2, Vec3, Vec4, BrickRef };
    Type        type = None;        // None = no value (field not found, Lua nil)
    double      number = 0.0;       // Number (Bool too: 0 / 1)
    bool        integer = false;    // Number from a whole-number field (int, dropdown, list length)
    std::string text;               // Text - and for a dropdown: the picked option's name
    vec4        vec { 0.0f };       // Vec2 / Vec3 / Vec4 (unused parts are 0)
    Brick*      brick = nullptr;    // BrickRef (null = no brick)

    FieldValue() = default;
    FieldValue(std::nullptr_t)       : type(BrickRef) {}
    FieldValue(bool v)               : type(Bool), number(v ? 1.0 : 0.0) {}
    FieldValue(int v)                : type(Number), number(v), integer(true) {}
    FieldValue(float v)              : type(Number), number(v) {}
    FieldValue(double v)             : type(Number), number(v) {}
    FieldValue(const char* v)        : type(Text), text(v ? v : "") {}
    FieldValue(const std::string& v) : type(Text), text(v) {}
    FieldValue(const vec2& v)        : type(Vec2), vec(v, 0.0f, 0.0f) {}
    FieldValue(const vec3& v)        : type(Vec3), vec(v, 0.0f) {}
    FieldValue(const vec4& v)        : type(Vec4), vec(v) {}
    FieldValue(Brick* b)             : type(BrickRef), brick(b) {}
    FieldValue(const Brick* b)       : type(BrickRef), brick(const_cast<Brick*>(b)) {}

    bool        IsNone() const   { return type == None; }
    const char* TypeName() const;                    // "number", "vec3", ... (for messages)
    bool        AsBool() const   { return type == Text ? !text.empty() : type == BrickRef ? brick != nullptr : number != 0.0; }
    double      AsNumber() const { return number; }
    float       AsFloat() const  { return (float)number; }
    int         AsInt() const    { return (int)std::lround(number); }
    std::string AsText() const;                      // Text, a dropdown's option name, or the value written out
    vec2        AsVec2() const   { return type == Number ? vec2((float)number) : vec2(vec); }
    vec3        AsVec3() const   { return type == Number ? vec3((float)number) : vec3(vec); }
    vec4        AsVec4() const   { return type == Number ? vec4((float)number) : type == Vec3 ? vec4(vec3(vec), 1.0f) : vec; }
    Brick*      AsBrick() const  { return brick; }
    template<class T> T As() const;                  // As<float>(), As<vec3>(), As<std::string>() ...
};
template<> inline bool        FieldValue::As<bool>() const        { return AsBool(); }
template<> inline int         FieldValue::As<int>() const         { return AsInt(); }
template<> inline float       FieldValue::As<float>() const       { return AsFloat(); }
template<> inline double      FieldValue::As<double>() const      { return AsNumber(); }
template<> inline std::string FieldValue::As<std::string>() const { return AsText(); }
template<> inline vec2        FieldValue::As<vec2>() const        { return AsVec2(); }
template<> inline vec3        FieldValue::As<vec3>() const        { return AsVec3(); }
template<> inline vec4        FieldValue::As<vec4>() const        { return AsVec4(); }
template<> inline Brick*      FieldValue::As<Brick*>() const      { return AsBrick(); }
template<> inline FieldValue  FieldValue::As<FieldValue>() const  { return *this; }

// ---- Any component (generic) -------------------------------------------------
struct Comps {
    template<class T> static T*   Get(const Brick* b)    { return b ? b->GetComponent<T>() : nullptr; }
    template<class T> static bool Has(const Brick* b)    { return Get<T>(b) != nullptr; }
    template<class T> static T*   GetOrAdd(Brick* b)     { if (!b) return nullptr; if (T* c = b->GetComponent<T>()) return c; return b->AddComponent<T>(); }
    template<class T> static T*   Add(Brick* b)          { return b ? b->AddComponent<T>() : nullptr; }
    template<class T> static bool Remove(Brick* b)       { if (T* c = Get<T>(b)) { b->RemoveComponent(c); return true; } return false; }
    template<class T> static void SetEnabled(Brick* b, bool on) { if (T* c = Get<T>(b)) c->enabled = on; }
    template<class T> static void SetHidden(Brick* b, bool hide) { if (T* c = Get<T>(b)) c->SetHidden(hide); }
    template<class T> static T*   InChildren(const Brick* b) { return b ? b->GetComponentInChildren<T>() : nullptr; }

    // By name (works for script components too): Comps::Add(b, "Spinner")
    // Get / Remove / SetEnabled also take "BoxCollider#2" (the second one) or a Lua script's name ("Orbiter").
    static Component* Add(Brick* b, const std::string& typeName);
    static Component* Get(const Brick* b, const std::string& typeName);
    static bool       Remove(Brick* b, const std::string& typeName);
    static void       SetEnabled(Brick* b, const std::string& typeName, bool on);
    static std::vector<std::string> List(const Brick* b);    // type names on the brick
    static int        Count(const Brick* b, bool includeHidden = true);

    // ---- Any Inspector field of any component, by the name shown in the Inspector ----
    //   Comps::SetField(b, "Light", "Intensity", 2.0f);
    //   Comps::SetField(b, "Light", "Type", "Spot");                      // dropdowns: option name or index
    //   float h = Comps::Field<float>(b, "Spinner", "Bob Height");        // a C++ script's field
    //   Comps::SetField(b, "Orbiter", "speed", 90);                       // a Lua script's prop (live while playing)
    //   Comps::SetField(b, "Material", "u_Color", vec4(1, 0, 0, 1));      // shader values + textures
    //   vec3 r = Comps::Field<vec3>(b, "SkinSkeleton", "Bones[3].Rotation");   // list element (C++ counts from 0)
    //   int  n = Comps::Field<int>(b, "SkinSkeleton", "Bones");                // list length
    //   Comps::SetField(b, "ParticleSystem", "Noise", true);              // a section's on/off checkbox
    //   Comps::SetField(b, "Transform", "Position", vec3(0, 2, 0));       // the built-in Transform (local)
    // Every field is reachable, also ones the Inspector hides right now (a point light's Spot Angle ...).
    // Component: its type ("BoxCollider"), "BoxCollider#2" for the second one, or a Lua script's name.
    // Problems (no such component / field, wrong type) go to *error, or to Logs (once) when error is null.
    // Changing a Material that shares a .mat file gives that brick its own copy first (like Materials::).
    static FieldValue GetField(const Brick* b, const std::string& component, const std::string& field,
                               std::string* error = nullptr, int listIndexBase = 0);
    static bool       SetField(Brick* b, const std::string& component, const std::string& field,
                               const FieldValue& value, std::string* error = nullptr, int listIndexBase = 0);
    template<class T> static T Field(const Brick* b, const std::string& component, const std::string& field, const T& fallback = T()) {
        FieldValue v = GetField(b, component, field);
        return v.IsNone() ? fallback : v.template As<T>();
    }
    static bool HasField(const Brick* b, const std::string& component, const std::string& field);
    static std::vector<std::string> Fields(const Brick* b, const std::string& component);   // the names you can use

    // Same, when you already have the component
    static FieldValue GetField(Component* c, const std::string& field, std::string* error = nullptr, int listIndexBase = 0);
    static bool       SetField(Component* c, const std::string& field, const FieldValue& value, std::string* error = nullptr, int listIndexBase = 0);
    static std::vector<std::string> Fields(Component* c);

    // Anything else with a Reflect(Reflector&) function (UI elements use this: UI::GetField)
    static FieldValue GetFieldOf(const std::function<void(Reflector&)>& reflect, const std::string& what, const std::string& field,
                                 std::string* error = nullptr, int listIndexBase = 0);
    static bool       SetFieldOf(const std::function<void(Reflector&)>& reflect, const std::string& what, const std::string& field,
                                 const FieldValue& value, std::string* error = nullptr, int listIndexBase = 0);
    static std::vector<std::string> FieldsOf(const std::function<void(Reflector&)>& reflect);
};

// ---- Brick objects -------------------------------------------------------------
struct BrickObjects {
    static void        SetActive(Brick* b, bool active);
    static bool        IsActive(const Brick* b);               // active and all parents active
    static void        SetName(Brick* b, const std::string& name);
    static std::string GetName(const Brick* b);
    static uint64_t    GetId(const Brick* b);
    static bool        IsEmpty(const Brick* b);                // no components
};

// ---- Material (shader + values + textures) -------------------------------------
struct Materials {
    enum Blend { Opaque = 0, Cutout = 1, Transparent = 2, Additive = 3, Multiply = 4 };
    static Material* Get(const Brick* b);
    static void SetShader(Brick* b, const std::string& glslPath);           // "Shaders/Toon.glsl"
    static void SetColor(Brick* b, const vec4& color, const std::string& uniform = "u_Color");
    static vec4 GetColor(const Brick* b, const std::string& uniform = "u_Color");
    static void SetFloat(Brick* b, const std::string& uniform, float value);
    static float GetFloat(const Brick* b, const std::string& uniform);
    static void SetVector(Brick* b, const std::string& uniform, const vec4& value);
    static void SetTexture(Brick* b, const std::string& uniform, const std::string& imagePath);   // image or .stex
    static void SetBlendMode(Brick* b, Blend mode);
    static void SetTransparencyLayer(Brick* b, int layer);
    static void SetOpacity(Brick* b, float opacity);
    // Material files (.mat) - bricks using the same file share it
    static void SetFile(Brick* b, const std::string& matPath);      // "Assets/Materials/Gold.mat" ("" = own values)
    static std::string GetFile(const Brick* b);
    static void MakeUnique(Brick* b);                                // stop sharing, keep the look   // makes it Transparent when < 1 (Cornerstone: u_Opacity)
};

// ---- Mesh Renderer ------------------------------------------------------------
struct MeshRenderers {
    enum Shape { Cube = 0, Sphere = 1, Plane = 2, Cylinder = 3, CustomModel = 4 };
    static MeshRenderer* Get(const Brick* b);
    static void SetShape(Brick* b, Shape shape);
    static void SetModel(Brick* b, const std::string& modelPath);    // "Assets/Models/Rock.obj" or .fbx
    static void SetVisible(Brick* b, bool visible);
    static bool IsVisible(const Brick* b);
    static void SetCastShadows(Brick* b, bool cast);
    // Shortcuts to the brick's Material (same as Materials::...)
    static void SetShader(Brick* b, const std::string& glslPath)  { Materials::SetShader(b, glslPath); }
    static void SetColor(Brick* b, const vec4& c, const std::string& uniform = "u_Color") { Materials::SetColor(b, c, uniform); }
    static vec4 GetColor(const Brick* b, const std::string& uniform = "u_Color")         { return Materials::GetColor(b, uniform); }
    static void SetFloat(Brick* b, const std::string& uniform, float v)                  { Materials::SetFloat(b, uniform, v); }
    static float GetFloat(const Brick* b, const std::string& uniform)                    { return Materials::GetFloat(b, uniform); }
};

// ---- Camera --------------------------------------------------------------------
struct Cameras {
    static Camera* Get(const Brick* b);
    static Camera* Main();                    // the camera the game renders from
    static Brick*  MainBrick();
    static void  SetFieldOfView(Brick* b, float degrees);
    static float GetFieldOfView(const Brick* b);
    static void  SetOrthographic(Brick* b, bool ortho, float size = 5.0f);
    static void  SetClipPlanes(Brick* b, float nearClip, float farClip);
    static void  SetBackground(Brick* b, const vec4& color);
    static void  SetDepth(Brick* b, int depth);             // highest depth = main camera
    // Screen pixel (e.g. Input::MousePosition()) -> ray into the world
    static Ray   ScreenPointToRay(const Brick* cameraBrick, const vec2& pixel, const vec2& screenSize);
    // World point -> screen pixel (z = distance; < 0 means behind the camera)
    static vec3  WorldToScreenPoint(const Brick* cameraBrick, const vec3& world, const vec2& screenSize);
};

// ---- Light ---------------------------------------------------------------------
struct Lights {
    enum Type { Directional = 0, Point = 1, Spot = 2 };
    static Light* Get(const Brick* b);
    static void  SetType(Brick* b, Type type);
    static void  SetColor(Brick* b, const vec3& color);
    static vec3  GetColor(const Brick* b);
    static void  SetIntensity(Brick* b, float intensity);
    static float GetIntensity(const Brick* b);
    static void  SetRange(Brick* b, float range);
    static void  SetSpotAngle(Brick* b, float degrees);    // spot: cone width, edge to edge
    static float GetSpotAngle(const Brick* b);
    static void  SetSpotSoftness(Brick* b, float softness); // spot: 0 hard edge .. 1 very soft
    static void  SetShadows(Brick* b, bool cast, float strength = 0.85f);
};

// ---- Dynamic Bone (rigidbody) ------------------------------------------------------
struct Bodies {
    static DynamicBone* Get(const Brick* b);
    static vec3  GetVelocity(const Brick* b);
    static void  SetVelocity(Brick* b, const vec3& v);
    static void  AddForce(Brick* b, const vec3& force);      // over the next physics step
    static void  AddImpulse(Brick* b, const vec3& impulse);  // instant kick
    static void  Stop(Brick* b);                             // velocity = 0
    static void  SetMass(Brick* b, float mass);
    static float GetMass(const Brick* b);
    static void  SetDrag(Brick* b, float drag);
    static void  SetGravity(Brick* b, bool useGravity);
    static void  SetKinematic(Brick* b, bool kinematic);
    static bool  IsKinematic(const Brick* b);
};

// ---- Colliders (Box / Sphere / Mesh) -----------------------------------------------
struct Colliders {
    static Collider* Get(const Brick* b);                    // first collider of any kind
    static void SetTrigger(Brick* b, bool trigger);
    static bool IsTrigger(const Brick* b);
    static void SetBounciness(Brick* b, float v);
    static void SetFriction(Brick* b, float v);
    static void SetCenter(Brick* b, const vec3& localCenter);
    static void SetBoxSize(Brick* b, const vec3& size);      // BoxCollider
    static void SetSphereRadius(Brick* b, float radius);     // SphereCollider
    static void GetWorldBounds(const Brick* b, vec3& outMin, vec3& outMax);
    static bool Overlaps(const Brick* a, const Brick* b);    // do their colliders touch?
};

// ---- Scene Settings (sky, ambient light, fog, baking) ----------------------------
//  Works on the scene that is playing.
struct Scenes {
    static SceneSettings* Settings();                               // null if the scene has none
    static void SetSkybox(bool useSkyShader);                       // false = solid background color
    static void SetSkyValue(const std::string& uniform, const vec4& value);   // e.g. "u_TopColor"
    static void SetBackground(const vec4& color);
    static void SetAmbient(const vec3& color, float intensity = 1.0f);         // flat ambient
    static void SetAmbientGradient(const vec3& sky, const vec3& horizon, const vec3& ground);
    static void SetFog(bool on, const vec3& color, float density = 0.02f);     // exponential fog
    static void SetLinearFog(float start, float end, const vec3& color);
    static void BakeEnvironment();                                  // re-bake ambient from the sky
    // Post processing (all of it: Scenes::Post()->bloomIntensity = 1.5f;)
    static PostProcessing* Post();                                  // null if the scene has no Scene Settings
    static void SetPostProcessing(bool on);
    static void SetBloom(bool on, float intensity = 0.7f);
    static void SetVignette(bool on, float intensity = 0.35f);
    static void SetDepthOfField(bool on, float focusDistance = 8.0f);
    static void SetExposure(float stops);                           // turns on Color Grading
    static void SetSaturation(float amount);                        // -1 gray .. 1 vivid
    static void SetLook(int look);                                  // 0 none, 1 b&w, 2 sepia, 3 invert, 4 night vision, 5 warm, 6 cold, 7 faded
    // Any setting by its name in the Scene Settings tab:  Scenes::Set("Bloom Intensity", 1.5f)
    static bool       Set(const std::string& setting, const FieldValue& value);
    static FieldValue Get(const std::string& setting);
    static std::vector<std::string> Fields();                       // every setting name Set / Get take
};

// ---- Skinmesh + Skin Skeleton ------------------------------------------------------
//  Bones by name or by index (index = position in the Skin Skeleton's bone array).
//  Positions / rotations / scales are LOCAL (relative to the parent bone), rotations in degrees.
struct Skins {
    static Skinmesh*     Get(const Brick* b);
    static SkinSkeleton* Skeleton(const Brick* b);
    static void SetFoundation(Brick* b, const std::string& sfPath);   // a .sf file
    static int  BoneCount(const Brick* b);
    static int  FindBone(const Brick* b, const std::string& boneName); // -1 if missing
    static std::string BoneName(const Brick* b, int index);

    static vec3 GetBonePosition(const Brick* b, const std::string& bone);
    static void SetBonePosition(Brick* b, const std::string& bone, const vec3& local);
    static vec3 GetBoneRotation(const Brick* b, const std::string& bone);
    static void SetBoneRotation(Brick* b, const std::string& bone, const vec3& degrees);
    static void RotateBone(Brick* b, const std::string& bone, const vec3& deltaDegrees);
    static void SetBoneScale(Brick* b, const std::string& bone, const vec3& scale);
    static vec3 GetBoneWorldPosition(const Brick* b, const std::string& bone);

    // same, by index (fast in loops)
    static vec3 GetBoneRotation(const Brick* b, int index);
    static void SetBoneRotation(Brick* b, int index, const vec3& degrees);
    static void SetBonePosition(Brick* b, int index, const vec3& local);

    static void ResetPose(Brick* b);                                   // back to the .fbx rest pose
};

// ---- Sound -----------------------------------------------------------------------
struct Sounds {
    static Sound* Get(const Brick* b);
    static void  Play(Brick* b);
    static void  Stop(Brick* b);
    static void  Pause(Brick* b, bool paused = true);
    static bool  IsPlaying(const Brick* b);
    static void  SetVolume(Brick* b, float volume);
    static void  SetClip(Brick* b, const std::string& soundFile);   // Normal sound type
    // Fire and forget (no component needed): a click, a coin, an explosion
    static void  PlayOneShot(const std::string& soundFile, float volume = 1.0f);
};

// ---- Animated Texture (video / GIF player) ----------------------------------------
struct AnimatedTextures {
    static AnimatedTexture* Get(const Brick* b);
    static void   Play(Brick* b);
    static void   Pause(Brick* b);
    static void   Stop(Brick* b);
    static bool   IsPlaying(const Brick* b);
    static double Time(const Brick* b);          // seconds
    static double Duration(const Brick* b);
    static void   SetSpeed(Brick* b, float speed);
    static void   SetSource(Brick* b, const std::string& videoOrGif);
};

// ---- Particle System -------------------------------------------------------------------
//   ParticleSystems::Emit(explosion, 80);      ParticleSystems::Stop(fire);
struct ParticleSystems {
    static ParticleSystem* Get(const Brick* b);
    static void  Play(Brick* b);
    static void  Stop(Brick* b, bool clearParticles = false);   // no new particles; the rest live out their life
    static void  Pause(Brick* b);
    static void  Clear(Brick* b);
    static void  Restart(Brick* b);
    static void  Emit(Brick* b, int count);                     // right now, from the Shape
    static void  EmitAt(Brick* b, const vec3& worldPosition, int count);
    static bool  IsPlaying(const Brick* b);
    static bool  IsAlive(const Brick* b);                       // still emitting, or particles still visible
    static int   Count(const Brick* b);
    static void  SetEmissionRate(Brick* b, float perSecond);
    static void  SetStartColor(Brick* b, const vec4& color);
    static void  SetStartSize(Brick* b, float size);
    static void  SetStartSpeed(Brick* b, float speed);
    static void  SetStartLifetime(Brick* b, float seconds);
    static void  SetGravity(Brick* b, float gravity);
    static void  SetLooping(Brick* b, bool looping);
    static void  SetSimulationSpeed(Brick* b, float speed);
    static void  SetMaterial(Brick* b, const std::string& pmatPath);
};

// ---- Animator ------------------------------------------------------------------------
struct Animators {
    static Animator* Get(const Brick* b);
    static void  SetFloat(Brick* b, const std::string& parameter, float value);
    static void  SetInt(Brick* b, const std::string& parameter, int value);
    static void  SetBool(Brick* b, const std::string& parameter, bool value);
    static void  SetTrigger(Brick* b, const std::string& parameter);
    static float GetFloat(const Brick* b, const std::string& parameter);
    static void  Play(Brick* b, const std::string& state, float crossfade = 0.0f);
    static void  Stop(Brick* b);
    static std::string CurrentState(const Brick* b);
    static void  SetSpeed(Brick* b, float speed);
};

// ---- Lua scripts, from C++ ------------------------------------------------------------
//  A Lua script is found by its name: Assets/Scripts/Orbiter.lua -> "Orbiter".
//      Scripts::Call(b, "Orbiter", "Jump", { 5.0f });                // call one of its functions
//      int score = Scripts::Get(b, "GameState", "score").AsInt();   // read a global variable
//      Scripts::Set(b, "Orbiter", "speed", 90.0f);                  // a global, or a prop if there's no such global
//  Get / Set / Call need Play mode (the script has to be running). Its props also work outside
//  Play mode through Comps::GetField / SetField (the Inspector values).
struct Scripts {
    static LuaScript* Find(const Brick* b, const std::string& scriptName);   // null if the brick has no such script
    static bool       IsRunning(const Brick* b, const std::string& scriptName);
    static FieldValue Get(const Brick* b, const std::string& scriptName, const std::string& variable);  // "score", "props.speed"
    static bool       Set(Brick* b, const std::string& scriptName, const std::string& variable, const FieldValue& value);
    static FieldValue Call(Brick* b, const std::string& scriptName, const std::string& function,
                           const std::vector<FieldValue>& args = {});        // its first return value
};

} // namespace BE
