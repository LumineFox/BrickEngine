# Plugins

This folder holds the component definitions your game is built from. It's ordinary C++ that belongs to the
project, and the editor compiles it into `tmp/Build/Plugins` (`.so` on Linux, `.dll` on Windows) together with your scripts.

| Folder | What's inside |
|---|---|
| `Rendering/` | Mesh Renderer, Material, Camera (incl. streaming to `.stex`), Light (directional with shadows, point, spot), Scene Settings (sky, ambient, fog, baking) |
| `Skinning/` | Skinmesh (draws `.sf` skin meshes), Skin Skeleton (the bone array) |
| `Physics/` | Dynamic Bone (rigidbody), Box / Sphere / Capsule / Mesh Collider, Character Controller (a capsule that walks: walls, steps, optional gravity), the physics step |
| `Animation/` | Animator (plays .anim files / a .controller state machine; the data and editor live in the engine) |
| `Media/` | Animated Texture (video / GIF player), Sound (Stream = a video's sound, Normal = a sound file) |
| `Scripting/` | Lua Script (runs a `.lua` file on a brick) |
| `Windows/` | Window Popup (a second desktop window that plays its own scene, or this one through another camera) |
| `Brickgamelibs/` | helper functions for every component and brick, Transforms included: `Transforms::`, `Comps::`, `BrickObjects::`, `Materials::`, `MeshRenderers::`, `Cameras::`, `Lights::`, `Bodies::`, `Colliders::`, `Scenes::`, `Skins::`, `Bricks::`, `Timers::`, `Mathf::`, `Random::`, `Physics::`, `UI::`, `Popups::`, `GameData::`, `GPU::` |
| `Brickgamelibs/Lua/` | the same Brickgamelibs for Lua scripts: one file per area (LuaTransforms.cpp, LuaComponents.cpp, ...) |

You can change any of it: save a file and it recompiles and hot-reloads, like a script.
The editor finds these components through small interfaces in the engine
(`Engine/Rendering/RenderHooks.h`: IRenderable, ICameraSource, ILightSource, IPickable, IGizmoSource, IEnvironmentSource),
so you can also add brand-new kinds of rendered or gizmo-drawing components here.
