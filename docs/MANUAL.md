# Brick Engine - Manual

The complete guide (the short overview is README.md in the engine folder).

A C++ game engine + editor with a Unity-style workflow.
OpenGL 3.3 - 4.6 (picked automatically for your GPU) with GLSL shaders, built with GCC + make, runs on Linux (Wayland first) and Windows.

| Unity | Brick Engine |
|---|---|
| GameObject / empty GameObject | **Brick** / **empty Brick** (no components) |
| Hierarchy | **Foundation Explorer** |
| MonoBehaviour (C#) | **Component** (C++) |
| `[SerializeField]` / public fields | fields listed in `Reflect()` |
| Rigidbody | **Dynamic Bone** |
| SkinnedMeshRenderer + bones | **Skinmesh** + **Skin Skeleton** (fed by a `.sf` Skinmesh Foundation) |
| Material asset | **Material** component (attached to a shader) |
| Standard shader | **Cornerstone** shader |
| RenderTexture | **Stream Texture** (`.stex`) |
| Unity Hub | the launcher you see when starting `BrickEditor` |
| `Debug.Log` | `Log::Info` (or plain `printf`) |
| Library/ | `tmp/` |

---

**Documentation:** open `docs/index.html` in any browser - guides, the full scripting API (C++ and Lua) and
everything below, as one small page (in the editor: the Documentation button / Help > Documentation / F1).

## 1. Build the editor (once), or download it

There are two kinds of download, each for Linux and for Windows:

| | Editor only: `BrickEditor-Linux` / `BrickEditor-Windows` | Full engine: `BrickEngine-Linux` / `BrickEngine-Windows` |
|---|---|---|
| Start | `BrickEditor` / `BrickEditor.exe`, right in the folder | `build/BrickEditor` / `build\windows\BrickEditor.exe` |
| The engine's source code | no | yes - you can change the engine and run `make` |
| Making games, C++ and Lua scripts, VR | yes | yes |
| Games for the other OS (Linux from Windows, Windows from Linux) | yes, its player is included | yes (from Linux it's compiled the first time) |
| Android games | no - the engine itself has to be compiled for Android | yes |

**The editor-only download** still has three folders besides the editor's own files: `Engine/`, `ThirdParty/` and `Tools/`.
They hold the *headers* (`.h`: names and descriptions of what your C++ code can call), the licenses, and on Windows the C++
compiler. No `.cpp` of the engine is in there. A project's own C++ can't be compiled without them, so keep the folder
together. Engine internals (the Vulkan backend, encryption, the PC lock, the sandbox ...) have no header in it, so code
that includes those needs the full engine. Made with `sh Tools/package_editor.sh`.

**Linux, full engine**: the download (`BrickEngine-Linux-<version>.zip`, made with `sh Tools/package_linux.sh`) is ready to
run: unzip it and start `build/BrickEditor`. To compile projects' C++ you need `g++` and `make`
(`sudo apt install g++ make`). Keep the editor inside the engine folder: it compiles projects against the
`Engine/`, `Tools/` and `ThirdParty/` folders around it.

To build the editor yourself:
```
sudo pacman -S base-devel gdb           # gdb = full memory dumps on crashes (optional)
cd Gameengine
make                                    # optimized (Release, -O2)
./build/BrickEditor
```
Everything the build makes goes into `build/` (`build/BrickEditor` + `build/obj/`); `make clean` deletes it.
**The libraries the editor needs are in that same folder** (Windows: `build/windows/`), nothing has to be installed for
them. `make` ends by checking it (`Tools/local_libs.sh`): a missing one is copied in, and one it can't find, or of the
wrong version, is named:

| Linux (`build/`) | Windows (`build/windows/`) | For |
|---|---|---|
| `libglfw.so.3` | (inside the .exe) | window + input |
| `libbrick_glslang.so` | `brick_glslang.dll` | Vulkan's shaders |
| `libopenxr_loader.so.1` | `openxr_loader.dll` | VR headsets |
| `ffmpeg`, `ffprobe` | `ffmpeg.exe`, `ffprobe.exe` | videos, sounds other than WAV |
| (the system's) | `libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libssp-0.dll` | the C++ runtime |

Still the computer's own, on purpose: the graphics driver with OpenGL / Vulkan, X11 / Wayland, the sound system, and on
Linux the C and C++ runtime. The driver uses that same runtime, so an older copy next to the editor could stop it from
loading. Every Linux desktop has them. The folders around `build/` (`Engine/`, `Tools/`, `ThirdParty/`) are still needed
to compile projects' C++.
`make` builds the fast version. For a debugger use `make CONFIG=Debug` (-O0 -g: steps line by line, runs much slower);
`make CONFIG=Profile` is the fast version with symbols, for profilers such as `perf`. Each keeps its own `build/obj/<config>`.
Fedora: `sudo dnf install gcc-c++ make`. Debian / Ubuntu: `sudo apt install build-essential`.
GLFW comes with the engine as source (`ThirdParty/glfw`, X11 + Wayland): `make` compiles it to `libglfw.so.3` next to the
editor, so games get it too. (A ready-made one in `ThirdParty/glfw/linux-x64` is used instead if there is one.) The editor uses Wayland on
a Wayland desktop and X11 on an X11 one (Project Settings can force X11).

**Windows, full engine**: nothing to install. Get the Windows download (`BrickEngine-Windows.zip`, made on Linux with
`sh Tools/package_windows.sh`), unzip it anywhere and run `BrickEngine\build\windows\BrickEditor.exe`.
The editor compiles your project's C++ with the engine's own compiler, `ThirdParty/toolchain/windows-x64` (GCC 16 for
Windows with make and a small shell - see `ThirdParty/toolchain/README.md`). Keep the editor inside the BrickEngine
folder: it finds the engine files (headers, `Tools/Project.mk`, the compiler) two folders up.
(Prefer your own MinGW, e.g. MSYS2? Set Project Settings > Scripting > Make Command to its `mingw32-make`.)
The compiler is ordinary Windows programs, so this also works when you run the Windows editor under Wine / Proton.

To make the Windows editor yourself **on Windows**: install [MSYS2](https://www.msys2.org), open its *MSYS2 MINGW64* window,
`pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-make`, go to the engine's folder (`cd /c/BrickEngine`) and run
`mingw32-make -j8` (-> `build/BrickEditor.exe`). Start the editor from that window, so it finds the same compiler for your
projects' C++ - or put the engine's own compiler in `ThirdParty/toolchain/windows-x64` (it's in the Windows downloads).
**On Linux**: `sudo apt install mingw-w64`, then `make TARGET=windows CONFIG=Release`
(-> `build/windows/BrickEditor.exe`); `sh ThirdParty/toolchain/get_windows_toolchain.sh` fetches the compiler it uses.
Keep the engine in a folder **without spaces** in its path (make doesn't like spaces).

**Windows editor from Linux** (cross-compile, optional): `sudo apt install mingw-w64` (Arch: `sudo pacman -S mingw-w64-gcc`),
then `make TARGET=windows` (or `make TARGET=windows CONFIG=Release`). It goes to `build/windows/`: `BrickEditor.exe`, its
export list `BrickEditor.def`, and the DLLs it needs. GLFW and Lua are compiled in from `ThirdParty/` - nothing else to install.
The Build window does this by itself the first time you build a Windows game.

Lua 5.4 is compiled into the editor from `ThirdParty/lua/src`, so it doesn't need to be installed.

**ffmpeg (videos and non-WAV sounds), optional but recommended**: the engine has its own small ffmpeg (LGPL, statically
linked, only the decoders it uses - a few MB). Build it once per OS; afterwards `make` copies it next to the editor and the
Build window bundles it into every game that has videos or non-WAV sounds, so players need nothing installed:
```
sudo apt install nasm                                   # Arch: sudo pacman -S nasm
git clone --depth 1 --branch n7.1.1 https://github.com/FFmpeg/FFmpeg.git ThirdParty/ffmpeg/src
sh ThirdParty/ffmpeg/build.sh linux                     # -> ThirdParty/ffmpeg/bin/linux-x64/ffmpeg, ffprobe
sh ThirdParty/ffmpeg/build.sh windows                   # -> bin/windows-x64/ffmpeg.exe, ffprobe.exe (needs mingw-w64)
make
```
Without it a system ffmpeg is used (`sudo apt install ffmpeg`), but games then need ffmpeg installed on the player's PC.

## 2. Engine vs. project

The engine is installed once, in this folder. Each game is a separate **project** folder:

```
Gameengine/                 <- the engine (this folder)
  build/BrickEditor         the editor you run (made by `make`)
  Engine/                   core: Bricks, scenes, rendering, platform code
  Editor/                   the editor UI
  ThirdParty/               Dear ImGui, ImGuizmo, GLM, nlohmann/json, ufbx (FBX), stb_image
  Tools/Project.mk          how a project's C++ is compiled
  Templates/                the project templates (Baseplate, Showcase, VRInteractionLab) - built into the editor by `make`
  build/Templates/          the editor's own copy of them, unpacked on its first start (see below)

MyGame/                     <- a project (anywhere you like)
  Assets/                   scenes, models (.obj/.fbx), textures, .sf / .stex files, C++ scripts
  Shaders/                  GLSL shaders (Cornerstone, Toon, Unlit) + Include/ files they share
  Plugins/                  component code: Mesh Renderer, Material, Camera, Light, Skinmesh,
                            Skin Skeleton, Dynamic Bone, colliders, physics, Brickgamelibs
  Log/                      Editor_<date>_<time>.log  (+ _crash.txt and a dump after a crash)
  tmp/                      compiled code, object files, scene backups, editor layout
  Project.brick             project settings - this is what makes a folder a project
```

**The project templates travel with the editor.** `make` packs the `Templates` folder into the editor program
itself, so a downloaded `BrickEditor` / `BrickEditor.exe` on its own can still create projects: on its first start it
unpacks them into a `Templates` folder next to itself (or `~/.config/BrickEngine/Templates` /
`%APPDATA%\BrickEngine\Templates` if it can't write there). You can edit that copy to change what new projects
start with. When a newer editor brings a changed template, the old folder is kept as `<Template>.old-<date>` and the
new one is unpacked. To change a built-in template itself, edit it in the engine's `Templates/` and run `make`.
(Compiling a project's C++ still needs the engine's headers and `Tools/Project.mk`; every download has them. A template's
`Plugins/` are C++ files on purpose: they become part of your project, for you to change.)

**Engine versions.** Every project has an `EngineVersion.json`: the Brick Engine version that last updated its engine
files (the template's `Plugins/` and `Shaders/` files) plus a fingerprint of that template. When you open a project
made with another editor version, before anything is compiled, the editor compares the template's `Plugins/` and
`Shaders/` files with the project's and tells you how many files would be **overwritten**, how many **added** and
how many already match (*Show the files* lists them):
- **older project** (or one made before version stamps): *Update this project?*
- **newer project** (made with a newer editor): a warning that this editor is older, with the same counts.

Answers: **Yes** (copy this editor's files in and stamp the project), **Yes, and back up the old files** (the files
that get overwritten are copied to `Backups/Upgrade-<date>-from-<old>-to-<new>/` first), or **No** (open it as it
is; you're asked again next time). Your own files - anything not in the template, and everything in `Assets/` - are
never touched. If nothing differs, an older project is just stamped silently. The version number is
`BRICK_ENGINE_VERSION` in `Engine/Core/Version.h` - raise it when you release an editor whose project files changed.

Start `./build/BrickEditor` and use **New Project**, or open one directly with `./build/BrickEditor /path/to/MyGame`.

## 2b. The launcher

Starting `BrickEditor` without a project shows the launcher:

- **Projects** (left): your projects with their graphics API, display server, when they were last opened and whether
  they're trusted yet. Search box at the top. **Open** (or double-click), **Settings**, and **...** for *Show in File
  Manager* / *Remove from list* (the files stay).
- **New Project**: a **template** (see *2c. Templates*), name + location, and *Settings for the new project* - every
  Project Settings page (graphics API, display server, product name, start scene, scripting, physics ...) so a project
  starts set up the way you want. The settings and the template you pick are remembered for the next new project.
- **Open Folder**: any folder with a `Project.brick`. *Settings first* lets you look at and change its settings without
  opening it (no code of it runs).
- **Project Settings**: the settings of the project picked on the left, saved to its `Project.brick` as you change them.
- **Browse...** next to a folder field (Location, Folder, and the Build window's Output folder) opens your system's own
  folder window: Windows - Explorer's *Select Folder*; Linux - your desktop's folder picker (through the desktop portal,
  or zenity / kdialog). A Linux desktop that has none gets the editor's own small folder browser.
- **Documentation** (top right, and *Help > Documentation* / **F1** in the editor) opens this documentation - the
  scripting reference for C++ and Lua and these guides - in your web browser. It's built into the editor, so it always
  matches your version and works offline: the editor writes it to `BrickEngine/Docs/` in your user folder
  (`~/.config` / `%APPDATA%`) and opens that file.

If the project you open uses another graphics API or display server than the launcher is running with, the editor
starts again directly on that project, so the setting takes effect right away.

## 2c. Templates

A template is just a project that new projects are copied from. Three come with the engine (built into the editor):

| Template | What's in it |
|---|---|
| **Baseplate** | an empty 512 x 512 grey grid floor with a camera, a sun, a sky and a Spawn Point - no scripts, no demo files |
| **VR Interaction Lab** | a small room with a VR Rig and one station per VR component (see *4e. VR*); it turns on Vulkan and *Include VR Libraries* |
| **Showcase** | one scene showing most of the engine: C++ and Lua scripts, lights and PBR, video, particles, animation, a popup window |

Every template carries the engine's standard plugins (Rendering, Physics, Scripting, Brickgamelibs ...), so *Add
Component* works the same in all of them; they differ in their scenes, scripts and assets.

**Your own templates.** *File > Save as Template...* zips the open project (without `tmp/`, `Builds/`, `Log/`,
`Backups/` and key files such as `GameKey.brickkey`) with a `Template.json` (name, description, engine version). Put
a 16:9 `TemplatePreview.png` in the project folder to give its card a picture. Saved in your templates folder
(`BrickEngine/Templates` in `~/.config` / `%APPDATA%`), it shows up in New Project right away; anywhere else, it's a
zip you can share. *New Project > Add template...* copies someone's zip into that folder (dropping zips there works
too; a project folder zipped by hand works as well). Right-click a card of yours to remove it.

- A template made from a project keeps that project's settings (with the new name); the built-in ones use the
  launcher's *Settings for the new project*.
- Projects made from someone else's template ask whether you trust them before any of their C++ or Lua runs.
- A template made with a newer engine shows a warning first; one from an older engine goes through the usual
  *update project files* when the new project opens.
- `Project.brick` records which template a project came from, so updating its engine files compares it with that
  template.

## 3. The editor

- **Left:** Foundation Explorer | **UI Layers** tabs. Foundation Explorer: every brick in the scene. Solid brick icon = has components, outline icon = empty brick.
  UI Layers: the scene's menus / HUD / world-space panels (see 4c) - their own object system, so they don't clutter the bricks.
  Drag a brick onto another to make it a child ("a brick under a brick"); drop on the top/bottom edge to reorder.
- **Middle:** Scene | Game tabs. Pressing **Play** switches to Game, **Stop** switches back.
- **Right:** Inspector | Scene Settings tabs. Inspector: Transform plus every component. Right-click a header for
  Reset / Remove / Copy / Paste. Scene Settings: the sky, ambient light, fog and baking for the open scene (see 5c).
- **Bottom:** Logs | Project | Animation Controller tabs (see 5e). Logs: red = errors (incl. compiler errors and `stderr`), yellow = warnings, white = info
  (`Log::Info`, `printf`, `std::cout`). Project = the file explorer (Assets, Plugins, read-only Engine API).
- **Middle** also has a **Code** tab: double-click any script/shader/header in Project to read it there.

Scene view: **WASD moves** the camera (Q/E down/up, Shift faster) while the view is focused or under the mouse.
**Middle-drag rotates** the scene around the point you're looking at, Shift+middle-drag pans, right-drag looks around,
the wheel zooms, F frames the selection.
Move / Rotate / Scale gizmo: keys **1** / **2** / **3** in the Scene view (or the toolbar buttons), **4** switches the
gizmo between **Global** (world axes) and **Local** (the brick's own axes); hold Ctrl while dragging to snap.
Ctrl+S save, Ctrl+Z/Y undo/redo, Ctrl+D duplicate, Del delete, F2 rename, Ctrl+P play/stop, Ctrl+R recompile.

Changes made while playing are thrown away on Stop (like Unity). The scene is also backed up to
`tmp/PlayModeBackup.scene` when you press Play, so a crashing script can't lose your work.

## 4. Scripts (C++)

Make one with **Project > Create > C++ Script**, or straight from a brick: **Add Component > Scripting > New C++ Script...**
(it's made in `Assets/Scripts/`, compiled, and added to the brick as soon as it has compiled). Or write it by hand in `Assets/`:

```cpp
#include "Engine.h"
using namespace BE;

class Spinner : public Component {
    BRICK_COMPONENT(Spinner)
public:
    float speed = 90.0f;
    void Reflect(Reflector& r) override { r.Field("Speed", speed); }   // shows in the Inspector, saved in the scene
    void Update(float dt) override { transform().rotation.y += speed * dt; }
};
REGISTER_COMPONENT(Spinner, "Scripts/Spinner")
```

Save it and the editor recompiles in the background (`make -f Tools/Project.mk`). Errors show up in Logs; if it
compiles, the new code is swapped in and your scene is kept. Lifecycle: `Awake`, `Start`, `FixedUpdate`, `Update`,
`LateUpdate`, `OnDestroy`, `OnCollisionEnter/Exit`, `OnTriggerEnter/Exit`.
If a script throws a C++ exception, it's logged with the brick and component name, and that component is switched off.

**Brickgamelibs** (in `Plugins/Brickgamelibs/`) is included automatically. It has helper functions for every component
and brick, Transforms included (`Transforms::`, `Comps::`, `BrickObjects::`, `MeshRenderers::`, `Cameras::`,
`Lights::`, `Bodies::`, `Colliders::`, `Bricks::`, `Timers::`, `Mathf::`, `Random::`, `Physics::`):
```cpp
Transforms::SetPosition(b, {0, 2, 0});   Transforms::Rotate(b, {0, 90 * dt, 0});   Transforms::SetParent(b, other);
MeshRenderers::SetColor(b, {1, 0, 0, 1});   Bodies::AddImpulse(b, {0, 5, 0});   Colliders::SetTrigger(b, true);
Brick* player = Bricks::Find("Player");
Brick* ball = Bricks::SpawnShape(Bricks::Sphere, {0, 5, 0}, Random::Color());
Bricks::Destroy(ball, 3.0f);
Timers::Every(0.5f, [this] { Shoot(); }, GetBrick());
RaycastHit hit; if (Physics::Raycast(origin, dir, 50.0f, hit)) { ... }
```

### Reaching everything inside a brick (C++ and Lua)

Every component lists its fields once, in `Reflect()`, so scripts can reach **every Inspector field of every component**
by the name shown in the Inspector: built-in components, your own C++ scripts, Lua scripts' props, list elements and
shader values. That includes fields the Inspector is hiding right now, like a point light's Spot Angle.

```cpp
Comps::SetField(b, "Light", "Type", "Spot");                        // dropdowns: option name or number
float h = Comps::Field<float>(b, "Spinner", "Bob Height");          // ANOTHER C++ script's field
Comps::SetField(b, "Orbiter", "speed", 90.0f);                      // a Lua script's prop (live while playing)
Comps::SetField(b, "Material", "u_Color", vec4(1, 0, 0, 1));        // shader values + textures
vec3 r = Comps::Field<vec3>(b, "SkinSkeleton", "Bones[3].Rotation");  // list element (C++ counts from 0)
int  n = Comps::Field<int>(b, "SkinSkeleton", "Bones");               // list length
Comps::SetField(b, "BoxCollider#2", "Is Trigger", true);            // the 2nd component of a type
Comps::SetField(b, "Transform", "Position", vec3(0, 2, 0));         // the built-in Transform
for (auto& name : Comps::Fields(b, "ParticleSystem")) Log::Info("%s", name.c_str());

// Lua scripts from C++ (Play mode)
Scripts::Call(b, "Orbiter", "Jump", { 5.0f });                      // call a function in Orbiter.lua
int score = Scripts::Get(b, "GameState", "score").AsInt();          // read a global
```
Lua has the same: `Comps.GetField / SetField / HasField / Fields` (list elements count from 1: `Bones[1].Rotation`;
a dropdown also returns its option's name: `local t, name = Comps.GetField(b, "Light", "Type")`).
A wrong name or type gives a clear message (C++: in Logs; Lua: an error with the line). Changing a shared material
gives that brick its own copy first. List lengths can't be changed from scripts (set the elements instead), and a C++
script's *functions* can't be called by name - only its fields.

## 4b. Lua scripts

Scripts can also be written in **Lua 5.4**, with **Brickgamelibs recreated for Lua**: the same tables and functions as
the C++ version. Project panel > Create > **Lua Script**, then drag the `.lua` file onto a brick (or Add Component >
Scripting > **Lua Script** and pick the file). See the sample `Assets/Scripts/Orbiter.lua`.

```lua
props = { speed = 90.0, target = BrickRef(), tint = color(1, 0.5, 0) }   -- Inspector fields, saved with the scene

function Start()
    print("Hello from " .. brick.name)                -- brick = the brick this script is on
end

function Update(dt)
    brick:Rotate(vec3(0, props.speed * dt, 0))         -- same as Transforms.Rotate(brick, ...)
    if Input.GetKeyDown(Key.Space) then
        local ball = Bricks.SpawnShape(Bricks.Sphere, brick:GetPosition() + vec3.up, props.tint)
        Comps.Add(ball, "DynamicBone")                  -- rigidbody
        Bodies.AddImpulse(ball, vec3(0, 5, 0))
        Bricks.Destroy(ball, 3)
    end
end
```

- Callbacks: `Awake`, `Start`, `Update(dt)`, `FixedUpdate(dt)`, `LateUpdate(dt)`, `OnDestroy`,
  `OnCollisionEnter(other)` / `Exit`, `OnTriggerEnter(other)` / `Exit`.
- Tables: `Transforms` `BrickObjects` `Comps` `Materials` `MeshRenderers` `Cameras` `Lights` `Bodies` `Colliders`
  `Scenes` `Skins` `Bricks` `Timers` `Physics` `Characters` `Quality` `UI` `Popups` `GameData` `GPU` `Mathf` `Random` `Input` `Key` `Log`, plus `vec2` `vec3` `vec4` `color`.
  Any component's Inspector field works too: `Comps.SetField(b, "Spinner", "Bob Height", 1.5)` (see
  "Reaching everything inside a brick" above). `Scenes.Set("Bloom Intensity", 1.5)` works even while Bloom is off.
- Lua-style differences: indices start at 1 (children, bones); "out" values are extra results
  (`local lo, hi = Colliders.GetWorldBounds(b)`); a destroyed brick's handle just stops doing anything (`b.valid`).
- Each script has its own globals. Share data through `Shared`, call another script with `Scripts.Get(b, "Orbiter")`,
  or put shared code in a module: `local helpers = require("Scripts.Helpers")` loads `Assets/Scripts/Helpers.lua`.
- **Save = reload**, even while playing. An error shows in Logs with the file and line, and that script pauses
  until you save a fix. A script stuck in an endless loop is stopped after 5 seconds.
- The bindings are normal C++ in `Plugins/Brickgamelibs/Lua/` - add your own functions there.

**What Lua scripts may do** (Project Settings > Scripting > **Lua Full System Access**, off by default): scripts can read
any file in the project, write data files in it (`Saves/settings.json`, `Assets/levels/1.json` ...) and keep save games in
`os.savefolder()` / `GameData.SaveFolder()` (your user folder, one per project). They can't run programs (`os.execute`,
`io.popen`), load native libraries or compiled bytecode, use `os.exit` / `os.getenv`, read or change files elsewhere on
the computer, or change `Plugins/`, `tmp/`, `Log/`, `Project.brick` or code files. That keeps a game's (or a mod's) Lua
from doing anything a game doesn't need. Turn the setting on if a script really needs more - it then has full access.

**Lua runtime:** Lua 5.4 is built into the editor (and games) from `ThirdParty/lua/src`, which comes with the engine, so
nothing needs installing. Without that folder, the editor loads the system's Lua 5.4 when the first Lua Script runs
(Arch: `sudo pacman -S lua54`, Fedora: `lua`, Ubuntu: `liblua5.4-0`, Windows: `lua54.dll` next to `BrickEditor.exe`).

## 4c. UI Layers (menus, HUD, panels in the 3D world)

UI is its **own object system**, separate from bricks: the **UI Layers** tab next to the Foundation Explorer.
Each scene has its own UI layers (saved in the .scene file, undo works, Play-mode changes are thrown away on Stop).

- **+ Layer**: a **Screen** layer (drawn over the Game view: menus, HUD) or a **World** layer (a flat panel placed in the
  3D scene: signs, in-game screens, health bars - 3D objects in front of it hide it).
- **+ Element** (or right-click > Add Child): **Panel**, **Text**, **Image**, **Button**, **Toggle**, **Slider**. Elements nest:
  drag one onto another to put it inside, onto the top/bottom edge of a row to reorder. Double-click or F2 renames,
  Ctrl+D duplicates, Del deletes, right-click > **Copy Path** gives the path scripts use.
- Select a layer or element and the **Inspector** shows it.
  - **Anchor**: which point of the parent it sticks to (a corner, an edge, the center, or Stretch to fill it with margins).
    **Position** moves it away from that point, in pixels, with y going down. A Top Right element at (-20, 20) sits 20 px in from that corner.
  - Images can be any picture or a **.stex**, so a camera stream or video can show up in the UI (minimaps).
  - Screen layers: **Scale With Screen Size** keeps the layout the same on any window size (designed at the Reference Resolution).
    **Sort Order**: higher layers draw on top and get clicks first.
  - World layers: Canvas Size (pixels), Pixels Per Unit, Position / Rotation, **Follow Brick** (stays with a brick),
    **Face Camera** (name tags), **Draw On Top**, Clickable. Their outline shows in the Scene view.
- **Game view, not playing**: click a screen-layer element to select it, drag it to move it, drag its orange corner to resize it.
- **Play mode**: buttons, toggles and sliders work with the mouse in the Game view, world layers too (aim at them).

From scripts (elements are found by path, in Play mode):
```cpp
UI::SetText(UI::Find("HUD/TopBar/Score"), "Score: " + std::to_string(score));
UI::OnClick(UI::Find("HUD/Pause"), [] { UI::ShowLayer("PauseMenu"); });
UI::OnValueChanged(UI::Find("Settings/Volume"), [](float v) { Sounds::SetVolume(music, v); });
if (!UI::IsPointerOverUI() && Input::GetMouseButtonDown(0)) Shoot();     // ignore clicks that landed on UI
Input::LockCursor(true);    // first-person mouse look: the cursor hides and stays put while the game has input
                            // (Escape or losing focus frees it, a left click takes it back - that click isn't
                            // passed to the game); Input::MouseDelta() turns the camera
UI::SetField(UI::Find("HUD/Title"), "Font Size", 48);                    // any Inspector field
UIElement* e = UI::Create("HUD", UIType::Text, "Combo");  UI::Destroy(e);
```
```lua
UI.SetText("HUD/TopBar/Score", "Score: " .. score)
UI.OnClick("HUD/Pause", function() UI.ShowLayer("PauseMenu", true) end)
UI.OnValueChanged("Settings/Volume", function(v) print("volume", v) end)
local id = UI.Find("HUD/Title")   -- a number; any UI function takes it or the path
```
No code needed for simple buttons: in the Inspector set **Event Brick** (a brick with a Lua Script) and **Event Function**
(`function OnPlay(name) ... end` in that script; toggles and sliders get `(name, value)` when they change).
Text uses the editor's font.

## 4d. Window Popups (a second window, a second play space)

A **Window Popup** component (Add Component > Windows > Window Popup) opens a **separate desktop window** in Play mode.
- **Scene** set: the window **plays that scene** next to the main one - its own bricks, camera, physics, scripts and UI
  layers. A second play space: settings, an inventory, a map, a debug panel ...
- **Scene** empty: the window shows **this same scene** through the chosen **Camera** (a second view of one world).
- Title, Size, Resizable, Always On Top, **Can Close** (the window's X), **Show UI** (the window scene's screen UI layers and
  their buttons work in it), **Open On Start**. The window scene's screen layers scale to the window
  (set their Reference Resolution to the window size).
- Edit the window's scene like any scene (double-click the .scene in the Project panel).

Scripts on both sides work together - neither needs the other's code:
```cpp
GameData::Set("volume", 0.8f);                         // any scene can write ...
float v = GameData::Value("volume", 1.0f);             // ... and read (with a fallback)
GameData::SaveToFile("Saves/settings.json");           // keep it between runs (LoadFromFile to read it back)
Popups::Toggle(b);  Popups::IsOpen(b);                 // the Window Popup on brick b
Brick* preview = Popups::FindIn(b, "Preview");         // a brick in the window's scene
Brick* player  = Popups::FindInMain("Player");         // from inside the window: the main scene
Popups::CloseThisWindow();                             // a Close button in the window's scene
```
Lua: the same `GameData.Set / Get(key, fallback) / SaveToFile / LoadFromFile / SaveFolder()` and `Popups.Toggle / IsOpen / FindIn /
FindInMain / CloseThisWindow`. Bricks found in the other scene work with every function (`Comps.SetField`, `Sounds` ...).
Lua's `Shared` table is shared too (one Lua state for the whole Play session).
Inside each scene, `Bricks::Find` / `Bricks.Find` look in that scene. A Window Popup's keyboard goes to the game
while its window has focus.

**Full screen instead of a window** (Project Settings > General > **Window Popups** = *Full screen*; Android games always
work this way, since a phone has one screen): the popup's scene **takes over the game's screen** and everything under it
**pauses** - the main scene, and older popups if one popup opens another. When it closes, the game carries on exactly where
it was. It closes the same ways (`Popups::Close`, `Popups::CloseThisWindow()` from a button in its scene) plus **Back** on
a phone / **Escape** on a PC when its *Can Close* is on. Its screen UI layers get the touches / mouse; a popup scene with
no camera (a menu that's only UI) gets a dark background. Size, Resizable and Always On Top don't apply. A same-scene popup
(no Scene) shows the paused world through its Camera - handy for a map. Pick Full screen on the PC to try how your popups
behave on a phone; if a desktop can't make a second window, the popup is shown full screen too.

**The sample scene shows it**: press Play and click **Open Settings** (top right). The window plays
`Assets/Scenes/SettingsWindow.scene` (camera, light, a preview cube and a UI layer with sliders, `SettingsWindow.lua`).
Its sliders write GameData; `SettingsLink.lua` on the "Settings Window" brick in the main scene applies them: the
Spinning Brick's speed, the TV's volume and fog. **Save** writes `Saves/settings.json`, loaded again on the next Play.

**Which graphics API / GPU is in use:** the window also shows "Running on OpenGL 4.6 / <your GPU>" top right. That's
`Assets/Scripts/GPUInfo.lua` on the "GPU Info" brick: put it on any brick, set its *Text Element* to a UI Text path, and it
writes the API and card there (and the details to the Logs). In your own code: `GPU::API()` ("OpenGL" / "Vulkan"),
`GPU::Version()`, `GPU::Name()`, `GPU::Type()`, `GPU::Driver()`, `GPU::IsVulkan()`, `GPU::Summary()` - Lua: `GPU.Summary()`
etc. It reports the device the engine is really drawing with, so it switches to Vulkan by itself once the game renders with Vulkan.
Scripts can also change the frame pacing while the game runs: `GPU::SetTripleBuffering(false)`,
`GPU::SetFrameRateLimit(60)` (at least 20; 0 = no limit) - Lua `GPU.SetTripleBuffering(false)`,
`GPU.SetFrameRateLimit(60)`. (`SetVSync` is the older name of `SetTripleBuffering` and still works.) In the editor, Stop puts the Project Settings
values back. The graphics API itself is picked when the game starts (Project Settings, or `--renderer=vulkan` /
`--renderer=opengl` on the game's command line).

## 4e. VR (the VR plugin)

VR is a plugin: `Plugins/VR` in projects made from the **VR Interaction Lab** template (copy that folder into any
project to add VR to it). It works with any OpenXR headset: Meta Quest (as an Android game, or on the PC through
Quest Link / Air Link / Virtual Desktop), SteamVR headsets, and on Linux Monado, WiVRn or ALVR.

**Starting in VR.** On the PC, start the editor or a game with `--VR` (built games with *Include VR Libraries* also
get a `<Game>-VR.sh` / `<Game>-VR.bat`). Quest games built with it always start in VR. In the editor, press Play: the
headset shows the game and the Game view (a built game: its window) shows the headset's left eye - the scene isn't drawn
a third time for it, so the GPU's time goes to the headset. Both eyes share one sun shadow map. No headset, no runtime,
or no loader -> **desktop mode**, and the log says why. VR works with both Vulkan and OpenGL on the PC (OpenGL on Linux needs X11);
Quest games use Vulkan.

**Desktop mode** (no headset) is a first-person player run by the VR Rig (*Look: First Person*): the mouse looks
around (the cursor hides and stays in the middle; **Escape** - or the window losing focus - frees it, and a **left click**
in the game takes it back and hides it again; that click only takes the cursor, it doesn't pick anything up), WASD walks,
and the dot in the middle of the view is what you point at. Your right hand stays low on the right of the view (on the
VR Body's arm, or a wrist and forearm) - it never follows the mouse, not even while the cursor is free. **Click** a
thing to pick it up: it goes into your hand and stays there; **click again** to let go (or throw it while turning).
Buttons and sliders: click / press and hold as usual. *Look: Mouse Pointer* is the old way: hold the right mouse
button to look, the left button grabs what the mouse points at (while held). *Smooth Steps*: the view glides up and
down stairs.

**Jumping** (VR Rig > *Jumping*, off by default): **A / X** on the controllers, **Space** on the desktop, as high as
*Jump Height* - only from the ground (it needs the rig's Character Controller with gravity).

**Arm-swing games (like Gorilla Tag):** set *Move Speed* to **0** - the sticks / WASD stop moving the rig - and move the
rig from your own script (push off the ground with the hands); untick the VR Body's *Include Legs* for a body without
legs.

| Component (Add Component > VR) | What it does | Lua events on the same brick |
|---|---|---|
| **VR Rig** | the player; children: *Head* (a Camera) and two *VR Hand*s. Left stick walks, right stick snap / smooth turns, push it forward to aim a teleport and let go | - |
| **VR Hand** | a blue hand. Holding a controller: the controller shows inside the hand and the fingers follow grip and trigger. Hand tracking: the hand's joints (the controller hides until you pick it up again) | - |
| **Interactive Button** | press with a fingertip (or click). Momentary or Toggle; the cap is the brick and moves along its -Y | `OnPressed()`, `OnReleased()`, `OnToggled(on)` |
| **Slider** | a knob on a track along its X axis: grab and slide. Value, Min/Max, optional Notches (each one buzzes) | `OnValueChanged(value)`, `OnNotch(index)` |
| **Grabbable** | grip (or pinch) to pick it up, let go while moving to throw. A Dynamic Bone on it is held still while held | `OnGrabbed(hand)`, `OnDropped(hand)` (1 left, 2 right, 3 mouse) |
| **Snapper** + **Snap Receiver** | let go of a Snapper near a receiver with the same Tag: a see-through copy shows where it goes, then it clicks in; pick it up to take it out | `OnSnapped(other)`, `OnUnsnapped(other)` on both |
| **VR Body** | on a Box Person under the VR Rig (the template's *Body*): the body follows your head, the arms reach for your hands (elbows bend out and back), the legs bend at the knees and the feet step when you walk - onto stairs and tilted along slopes. Your own head and box hands hide, and its forearms slim down to wrist size so the VR hands sit at the end of them - the arms end at your wrists (not in your palms), the elbow bends so the forearm carries on from the back of the hand, and a forearm stretches a little when you reach further than the body's arm. On the desktop the body is sized to *Eye Height*. **Include Legs** off: no legs (they hide with their hitboxes) | - |

Read values from any script: `Comps.GetField(b, "Slider", "Value")`, `Comps.GetField(b, "InteractiveButton", "On")`,
`Comps.GetField(b, "SnapReceiver", "Occupied")`.

**How it fits in the engine.** A few things have to happen inside the engine, so it has a small door for VR,
`Engine/XR/XR.h`: before the GPU starts it loads the OpenXR loader, finds the headset and starts the GPU the way the
headset's runtime asks; it gives the plugin what the OpenXR session needs and copies each eye's picture into the
headset. Components that draw the scene themselves implement `IFrameRenderer` (`Rendering/RenderHooks.h`); the VR Rig
draws both eyes there once per frame.

**Include VR Libraries** (Build window, and Project Settings > General): puts the OpenXR loader in the game
(`libopenxr_loader.so.1` / `openxr_loader.dll`; Android: `libopenxr_loader.so` plus the headset entries in the app
manifest). Off by default; on in projects from the VR template. The loader is built from `ThirdParty/openxr/src`
(`sh ThirdParty/openxr/build.sh linux|windows`; Android builds compile it themselves).

**Walking into walls, stairs and gravity.** The VR Rig has a **Character Controller** (see 4f): walls stop you, you
walk up and down steps and slopes (the lab has three steps and a platform), fall off real drops and land. In a headset the capsule follows your
head when you walk around your room, so you can't put your head through a wall by leaning either.

## 4f. Characters: Capsule Collider, Character Controller, hitboxes, Box Person

Games like TF2 give every player two kinds of collider: **one capsule for moving** (it stops at walls, stands on
floors, bumps into other players) and **a set of boxes for getting shot** (head, body, arms, legs). Brick Engine does
the same, in `Plugins/Physics`:

| Component (Add Component > Physics) | What it does |
|---|---|
| **Capsule Collider** | a pill shape: Radius, Height (end to end), Direction (X, Y or Z axis), Center. Works for physics, triggers and raycasts like the other colliders |
| **Character Controller** | the environment collider: a capsule that you *move* (it isn't pushed around by physics). Walls stop it and it slides along them, it stands on floors and slopes up to **Slope Limit** degrees, walks up and down steps up to **Step Height** (its round bottom rolls over a step's edge, so stairs are smooth) and stays on the ground walking down slopes and stairs instead of flying off each edge, and with **Use Gravity** (optional) it falls and lands. It pushes Dynamic Bones it walks into (**Push Power**) |

**Layers.** Every collider has a **Layer**: *Default* (the world), *Character* (Character Controllers) or *Hitbox*.
Hitboxes don't take part in physics and characters walk through them - they are only for shots:

```cpp
#include "Physics/CharacterController.h"
auto* cc = brick->GetComponent<CharacterController>();
int flags = cc->Move(dir * speed * dt);              // CharacterController::Sides / Above / Below
if (cc->IsGrounded() && Input::GetKeyDown(Key::Space)) cc->Jump(5.0f);   // jump at 5 m/s
RaycastHit hit;                                      // a shot: the world and hitboxes, not the movement capsules
if (Physics::Raycast(gun, aim, 100.0f, hit, false, Physics::Shots)) Log::Info("hit %s", hit.brick->name.c_str());
```

```lua
local hit = Characters.Move(brick, vec3(x, 0, z) * 4 * dt)    -- returns { sides, above, below }
if Characters.IsGrounded(brick) and Input.GetKeyDown(Key.Space) then Characters.Jump(brick, 5) end
local h = Physics.Raycast(origin, dir, 100, false, Physics.Shots)   -- layers: Default, Character, Hitbox,
                                                                    -- World (the default), Shots, Everything
Characters.Teleport(brick, vec3(0, 1, 0))
```

`Physics.OverlapSphere(center, radius, triggers, layers)` takes the same layers. A hit also says which way the surface
faces there: `hit.normal` (up = a floor; Lua `h.normal`).

**Slopes and ramps:** a turned Box Collider (or a tilted Plane with a Mesh Collider) is a real slope - characters walk
up it (up to *Slope Limit*), balls roll and crates slide down it, and raycasts hit its surface. (Before, a turned box
behaved like the upright box around it.)

**Box Person** (Brick > Create > Character > Box Person): a 1.8 m person made of boxes, ready to rig. Every place it
bends is its own empty brick - a joint: *Hips, Spine, Neck, Head, Left/Right Shoulder, Elbow, Hand, Hip, Knee,
Foot*. The boxes (Pelvis, Torso, Head Box, Upper Arm, Forearm, Hand Box, Thigh, Shin, Foot Box) hang under the joints,
so turning a joint moves everything below it, like a bone - animate the joints with the Animation tab, or later
point a Skin Skeleton's bones at them and swap the boxes for a real model. Every box is a **hitbox**, and the person
has a Character Controller (gravity on), so it's a player or an enemy you can already walk around and shoot.

## 5. Shaders, Materials and textures

Shaders live in the project's **`Shaders/`** folder. One `.glsl` file holds both stages (`#type vertex` / `#type fragment`)
and can `#include "Include/BrickVertex.glsl"` / `"Include/BrickLighting.glsl"` for the engine's shared code (skinning,
lights, soft shadows, tangent frames). The engine compiles **variants**: a Skinmesh gets the shader with `BE_SKINNED`
defined, so the same shader works on static and skinned meshes. Save a shader and it reloads instantly; a broken one turns
magenta and the error goes to Logs.

A **Material** component attaches to a shader. **Every uniform that doesn't start with `be_` shows up in the Material**:
numbers and colors (starting from the GLSL default, e.g. `uniform float u_Smoothness = 0.5;`) and every `sampler2D` becomes
a **texture slot** with a thumbnail (drag an image in). Blend Mode: Opaque / Cutout / Transparent, plus a **Transparency
Layer** to order see-through objects.

| Shader | What it does |
|---|---|
| `Cornerstone.glsl` | realistic (PBR): albedo, normal map, metallic + smoothness map, height map (parallax), emission, opacity, real-time soft shadows |
| `Toon.glsl` | cel shading: light bands, shadow tint, rim light, crisp highlight |
| `Unlit.glsl` | flat color / texture (screens, UI-like objects) |

Images: PNG, JPG, TGA, BMP, PSD, GIF (first frame), HDR, PIC, PNM. Shadows come from a Directional Light with
**Cast Shadows** on (strength, distance and softness are on the Light).

**Stream Texture (`.stex`)**: Project > Create > Stream Texture. Set a Camera's **Stream To** to it and that camera renders
into the file (at its own **Resolution** and **Frame Rate**) instead of the Game view; put the `.stex` in any Material
texture slot to show it live (monitors, security cameras, minimaps). The Game view also follows the main camera's
Resolution / Frame Rate (0 = fit the window / every frame).

**Frame rate of a `.stex`**: click the file and set **frameRate** (pictures per second, 0 = every frame). Every camera
streaming into it uses that, unless the camera's own **Frame Rate** isn't 0 - then the camera's wins. A video or GIF
(Animated Texture) playing into a `.stex` ignores it and always runs at the video's / GIF's own frame rate.
The sample `SecurityCam.stex` streams at 12 fps this way.

**Lights:** Directional (the sun, with soft shadows), Point (shines in every direction) and **Spot** (a cone).
Brick > Light > Spot Light, then rotate the brick to aim it - it shines along the brick's forward (the cone is drawn
in the Scene view). Spot Angle = how wide the cone is, Spot Softness = how soft its edge is. Up to 8 point + spot
lights light the scene at once. From scripts: `Lights::SetSpotAngle(b, 30.0f)` / Lua `Lights.SetSpotAngle(b, 30)`.

### Post processing

Scene Settings > **Use Post Processing**, then switch on effects: Anti-aliasing (FXAA), Sharpen, **Ambient Occlusion**,
**Depth of Field**, **Motion Blur**, **Bloom**, **Color Grading** (exposure, contrast, saturation, brightness, hue,
temperature / tint, color filter, looks: Black & White, Sepia, Invert, Night Vision, Warm, Cold, Faded Film),
**Split Toning**, **Chromatic Aberration**, **Lens Distortion**, **Vignette**, **Outline**, **Pixelate**, **Posterize**,
**Scanlines** and **Film Grain**. They apply to the Game view, stream cameras and the Scene view (toolbar: Post FX).
The effects are shaders in `Shaders/PostProcessing/` - edit them like any shader.
Ambient Occlusion has no grain and doesn't shimmer when the camera or a VR headset moves (a fixed 4 x 4 pattern that its
blur averages away). *AO Radius* is how far (meters) corners reach, *AO Intensity* how dark they get.
From scripts: `Scenes::SetBloom(true, 0.8f)`, `Scenes::Post()->vignetteIntensity = 0.5f;`
Lua: `Scenes.SetBloom(true, 0.8)`, or any setting by its name in the tab: `Scenes.Set("Bloom Intensity", 1.5)`.

### Material files (.mat)

Project > Create > **Material**, or **Save as Material File** on any Material in the Inspector. Drag a `.mat` onto bricks
(in the Scene view or the Foundation Explorer): they **share** it - one copy in memory, edit it (click the file, or on
any brick using it) and every brick changes. Bricks sharing a material are drawn one after another and the material is
only set up once for them. **Make Unique** stops sharing. A script that changes one brick's material gives that brick
its own copy (`Materials::SetFile` / `Materials::MakeUnique` to control it). Sample: `Assets/Materials/Gold.mat`.

### Blend modes
Opaque, Cutout (alpha test), Transparent, **Additive** (adds light: glows, fire, lasers - black = invisible) and
**Multiply** (darkens: shadows, stains - white = invisible). Works on any material, meshes included.

## 5f. Particle System

**Brick > Effects > Particle System** (or Add Component > Effects > Particle System). Particles shoot out along the
brick's **Up** (green line). Select the brick and it plays in the Scene view (its child particle systems too).

The Inspector shows it in **sections**. Main, Emission, Shape and Renderer are what every effect needs; every other
section is a feature you **switch on with its checkbox** only when you need it - switched-off sections cost nothing:

| Section | What it does |
|---|---|
| Main | duration, looping, prewarm, delay, start lifetime / speed / size / rotation / color (random between two values), gravity, Local or World space, max particles, play on start, what happens when finished |
| Emission | particles per second, per meter moved, **bursts** (time, count, repeats) |
| Shape | cone, sphere, hemisphere, box, circle, edge, point; radius, thickness, angle, arc, offset, random direction |
| Velocity / Limit Velocity / Inherit Velocity / Force over Lifetime | extra speed, orbit (whirlpools), radial, speed limit, drag, take the brick's movement, wind / buoyancy |
| Color over Lifetime / Color by Speed | color + fade (a list of color keys) |
| Size over Lifetime / Size by Speed | curves: linear, ease in/out, smooth, grow-then-shrink, or custom points |
| Rotation over Lifetime | spin |
| Noise | swirling turbulence (smoke, magic, embers) |
| Collision | bounce off a ground plane and/or the scene's colliders; lose life on hit, die when slow |
| Sub Emitters | on birth / death / collision, another Particle System emits there (fireworks!) |
| Texture Sheet Animation | flipbook frames from a grid image (whole sheet or one row, random start frame) |
| Lights | some particles become real point lights (the scene has 8 point/spot lights in total) |
| Trails | ribbons behind particles: lifetime, width curve, colors, stretch or repeat texture, own material |
| Renderer | the Particle Material, billboard / stretched / horizontal / vertical, sorting, transparency layer |

**Particle Materials (.pmat)** - Project > Create > Particle Material. The same thing as a `.mat`, but its own group,
made for particles: it starts with `Shaders/Particles/Unlit.glsl` and **Additive** blending. Drag one onto a particle
brick (or into Renderer > Particle Material). `Particles/Lit.glsl` is lit by the sun, lights and shadows (smoke, dust).
An empty "Particle Texture" slot draws a soft round dot. (You *can* put a .pmat on a normal brick - it just works like a .mat.)
Write your own particle shader with `Include/BrickParticles.glsl` (inputs and `BE_ParticleFinish` are explained in it).

The sample scene has a **Campfire** (fire + smoke + embers with trails and a flickering light), a **Fountain**
(gravity + collision) and **Fireworks** (rockets with trails that explode through a sub emitter).

From scripts (C++ Brickgamelibs, and the same in Lua):
`ParticleSystems::Play / Stop / Pause / Clear / Restart / Emit(b, 50) / EmitAt(b, pos, 50) / IsPlaying / IsAlive / Count`,
`SetEmissionRate / SetStartColor / SetStartSize / SetStartSpeed / SetStartLifetime / SetGravity / SetLooping / SetSimulationSpeed / SetMaterial`.

## 5g. Graphics quality (Settings.json)

Every built game has **quality points from -2 to 10**, kept in `Settings.json` in its save folder:

- **With a launcher** (see 6a) the launcher works them out on the game's first start from the PC's hardware: the graphics
  card and its memory (0 - 6), processor threads (-1 - 2) and memory (-1 - 2). No real graphics card (software
  drawing) is -2.
- **Without a launcher** (and on Android) the game uses *Project Settings > Quality > Default Points*. That page also
  shows what each number turns on and how many points the PC you're on gets.

| Points | Resolution | Shadows | Effects | FPS |
|---|---|---|---|---|
| -2 | 50 % | off | off | 30 |
| -1 | 60 % | off | off | 30 |
| 0 | 70 % | off | off | 60 |
| 1 - 2 | 80 - 90 % | 1024 | anti-aliasing (+ bloom at 2) | - |
| 3 - 5 | 100 % | 1024 - 2048 | + motion blur (4), depth of field (5) | - |
| 6 - 8 | 100 % | 2048 - 4096 | + ambient occlusion | - |
| 9 - 10 | 100 % | 4096, 1.25 - 1.5x as far | everything | - |

Quality only turns things **down**: an effect a scene doesn't use stays off at 10 points, and a scene's *Shadow
Resolution* is the most it gets. Players can edit `Settings.json` (every value has a plain name: `"Render Scale"`,
`"Shadows"`, `"Bloom"`, `"FPS Limit"` ...), and scripts can change it from a settings menu:

```lua
Quality.SetPoints(3)                 -- every value to that level's
Quality.Set("Bloom", false)          -- or one value; Quality.Get("Render Scale") reads one
Quality.Save()                       -- keep it for next time (Settings.json)
print(Quality.DetectPoints(), Quality.Hardware())   -- this PC's points and what it has
```

C++: `#include "Project/Quality.h"` - `Quality::SetPoints(3)`, `Quality::Set("Bloom", 0)`, `Quality::Save()`.
Resolution, shadows and effects change at once; `"Triple Buffering"` and `"FPS Limit"` (0 = none, else at least 20) with `Quality.Set` too; anisotropic filtering at
the next start. In the editor nothing is limited.

## 5a. The File Inspector (import settings)

Click any file in the Project panel and the **Inspector shows its settings**, saved next to it as `<file>.meta`:
- **Images**: preview, size in the file vs. on the GPU (and memory used), Filter (Smooth / Pixel Art), Wrap, Mipmaps,
  **Max Size**, **Compression** (None / Compressed ~4x smaller / 16-bit).
- **Models** (.obj/.fbx): Import Scale, Up Axis (Y / Z), Flip Faces, triangle count, size.
- **Sounds**: length, rate, a Listen button, Load Type (into memory / stream from disk), Volume.
- **Videos / GIFs**: resolution, fps, frames, length, sound or not.
- **.mat** files: the material itself. **.stex / .sf** and other JSON files: their values.
- Scenes, scripts, shaders: info + Open buttons.
Changing a setting reloads the file immediately.

## 5d. Video, GIF and Sound

- **Animated Texture** (Add Component > Media): plays a **video** (MP4, WEBM, MKV, MOV, AVI ...) or an animated **GIF**
  into a Stream Texture (.stex) - use the .stex in any Material, like a camera stream. Loop, Speed, Play On Start, and it
  previews in the editor. Drag a video/GIF onto a brick and everything is set up (Stream Texture, Material slot, Sound).
- **Sound**: **Sound Type** = **Stream** plays the soundtrack of an Animated Texture's video, in sync (a GIF or image has
  no sound - that's an error in the Inspector and Logs), or **Normal** plays a sound file (WAV, OGG, MP3, FLAC, M4A,
  OPUS ...). Volume, Loop, Play On Start, Spatial (3D) with Range. Pausing the game pauses sound.
- Scripts: `Sounds::Play(b)`, `Sounds::PlayOneShot("Assets/Media/Click.wav")`, `AnimatedTextures::Pause(b)` ... (Lua: `Sounds.Play(brick)`).
- Sound comes out through PipeWire/PulseAudio or ALSA (Linux) / waveOut (Windows). Videos and non-WAV sounds need
  **ffmpeg** - the engine's own (see 1. Build the editor; it's bundled with games) or an installed one. GIFs and WAVs don't.
- Samples: the TV (video + Sound Stream), the GIF Sign, and the Bouncy Ball's click (Sound Normal, `ClickOnHit.lua`).

## 5e. Animation

Two kinds of files, both made in the **Animation Controller** tab (bottom middle, next to Logs / Project):
- **Animation (.anim)** - values over time. Select a brick, **New Animation** (it gets an Animator), press **Record**,
  move the time cursor and change things: move / rotate / scale it (or bricks under it) in the Scene view, change any
  Inspector value, switch components on/off (e.g. a Skinmesh), pose Skin Skeleton bones, change material colors. Each
  change becomes a key. Or **+ Add Property** to pick a track by hand. Drag keys, double-click a row to add one,
  right-click a key to delete it, scrub the ruler, Play to preview (the pose is put back when you stop previewing).
- **Animation Controller (.controller)** - the Controller page: states (each plays an animation), **parameters**
  (Float, Int, Bool, Trigger) and **transitions** with conditions (`Speed > 0.1`, `Jump`) and/or an exit time, with a
  crossfade. Right-click the graph to add states, right-click a state for Make Transition / Set as Default. While
  playing, the current state is green and you can change parameters to test.
- **Animator** component (Add Component > Animation): a Controller, or a single Animation that loops.
  Scripts: `Animators::SetFloat(b, "Speed", 2)`, `Animators::SetTrigger(b, "Jump")`, `Animators::Play(b, "Idle", 0.2f)`;
  Lua: `Animators.SetTrigger(brick, "Jump")`.
- Sample: the **Animated Cube** (Idle bobs, spins and pulses its color; press **J** in the Game view or wait 3 s to Jump).

## 5b. FBX, Skinmesh and Skin Skeleton

`.fbx` files (binary or ASCII) work as static models in a Mesh Renderer, like `.obj`. For a **skinned** model:
right-click the `.fbx` in the Project window > **Create Skinmesh Foundation (.sf)**, then drag the `.sf` into the scene.
You get a brick with **Skinmesh** (draws it, bends it on the GPU) + **Skin Skeleton** (the foundation sends it the
skeleton: one long array of bones, each with local position / rotation / scale - edit any bone in the Inspector or from a
script and the mesh follows) + **Material**. The `.sf` file is small JSON: `model`, `importScale`, `maxWeightsPerVertex`.
From scripts: `Skins::SetBoneRotation(brick, "Arm", {0, 0, 45})`. See the sample `Assets/Models/Noodle.sf`.

## 5c. Scene Settings and the skybox

Each scene has one **Scene Settings** component. It lives on a hidden brick called "Scene Settings" (tick the small box
next to the Foundation Explorer search to see it) and you edit it in the **Scene Settings** tab next to the Inspector.
If a scene doesn't have one, that tab has an **Add Scene Settings** button; new scenes get one automatically.

- **Sky:** Skybox shader or a solid background colour. The default sky shader is `Shaders/Skybox.glsl`: top / horizon /
  ground colours, sun disc and glow (follows the Directional Light), moving clouds, stars, and an optional panorama
  image (any equirectangular picture). Every value shows up in the tab. Write your own sky shader the same way.
- **Ambient Light:** Flat colour, Gradient (sky / horizon / ground), or **Baked from the sky**.
- **Fog:** Off, Linear (start/end) or Exponential (density). "Match Horizon" uses the sky's horizon colour.
- **Baked:** baking renders the sky in 6 directions and stores the averaged sky / horizon / ground colours in the scene.
  With **Auto Bake** on it re-bakes whenever you change a setting; otherwise press **Bake Environment Lighting Now**.
  Shadow resolution (1024 / 2048 / 4096) is here too.

Cameras have **Clear With: Skybox / Solid Color**. From scripts: `Scenes::SetFog(...)`, `Scenes::SetAmbient(...)`,
`Scenes::BakeEnvironment()` (Brickgamelibs) - and **every** setting of the tab by its name: `Scenes::Set("Fog Density", 0.05f)`,
`Scenes::Get("Sky")`, `Scenes::Fields()` lists the names (Lua: `Scenes.Set`, `Scenes.Get`, `Scenes.Fields()`). Shaders get the fog and ambient light from `BE_ApplyFog` / `BE_AmbientLight`
in `Shaders/Include/BrickLighting.glsl`.

## 6. Project Settings (Edit > Project Settings)

General (Product / Company Name, Start Scene, **Window Popups**: separate windows or full screen, see 4d) · **Graphics** (see below) · **Memory** (how destroyed bricks are freed: Immediate / End of Frame / Incremental) ·
Physics (gravity, fixed timestep) · Scripting (compiler, make command, Debug/Release, extra flags, auto recompile; new
projects compile their C++ in **Release** for a fast Play mode - pick Debug only to step through your code in a debugger) ·
**Linux** (Wayland or X11, X11 fallback) · **Windows** (DPI scaling, dark title bar) · **Android** (package name,
version code / name, orientation - see 6c). Saved in `Project.brick`.

### Graphics: the engine picks the best your GPU can do

Like a program that uses the newest CPU instructions your processor has, the renderer uses the newest graphics
features your card has - you don't need to know which versions your GPU supports.

| Setting | What it does |
|---|---|
| Graphics API | OpenGL (3.3 - 4.6) or Vulkan (1.1 - 1.3) - see "Vulkan" below |
| OpenGL / Vulkan Version | **Automatic** = the highest the card supports (tries 4.6, then 4.5 ... down to 3.3). Pick a lower one if a driver misbehaves; if the card can't do the one you picked, the next lower one is used. |
| Graphics Card | Automatic (the fast dedicated card on laptops with two), Power saving, High performance, or one specific card from the list. |
| GPU features | Anisotropic filtering, shader cache, fixed-size textures, GPU messages. Each is used only if **this card really has it** (checked one by one - makers can leave features out whatever the version number says); switch one off if it causes trouble. |
| Triple Buffering | **On** (default): the game draws as fast as it can and the screen shows the newest finished frame - no tearing, and a late frame doesn't drop you to half the refresh rate like VSync does. What NVIDIA calls Fast Sync, AMD Enhanced Sync and Intel Speed Sync. **Off**: every frame at once, it may tear. Applies right away. Scripts: `GPU::SetTripleBuffering` |
| FPS Limit | a tick: keep your game and Play mode at **Max FPS** or below - saves power and keeps laptops cool. Applies right away. Scripts: `GPU::SetFrameRateLimit` |
| Max FPS | the limit's number, 20 or more (greyed out while FPS Limit is off). A little under the monitor's refresh rate works well, e.g. 141 on 144 Hz |

**Triple buffering, where:** it replaced VSync in 1.1.0. With Vulkan it's the `MAILBOX` present mode, on any NVIDIA, AMD or
Intel card whose driver offers it. OpenGL can't ask for it: on Wayland the desktop does it, elsewhere OpenGL uses VSync.
VSync is also the fallback when the driver has no triple buffering, and what phones use (frames nobody sees would empty
the battery). **Sync in use** at the bottom of the page (and `Sync:` in the Logs) says which one you really have. Nothing
holds the game back now, so the graphics card runs at full speed: tick FPS Limit if it gets hot or loud. While you edit
(not in Play mode) the editor stays at the monitor's refresh rate by itself. Projects from before keep their choice: VSync
becomes Triple Buffering, an FPS Limit number becomes the tick + Max FPS. Off here is off in the built game too.

The bottom of the Graphics page shows **Running on** (the version, card and features in use right now) and what Vulkan
your computer has.

**Apply:** graphics settings take effect when the editor starts (the window and GPU connection are made then), so the top
of the Graphics page lists what's *waiting for a restart* and has an **Apply (restarts the editor)** button. It saves,
closes the editor (asking "Save changes?" first if the scene changed - Cancel calls the restart off), starts it again on
the same project and reopens this page so you can check *Running on / Using*. Triple Buffering and FPS Limit apply right away, no restart.
Switching **Graphics API** to Vulkan and pressing Apply restarts the editor on Vulkan - check *Running on* (it says
`Vulkan 1.x`), the Settings popup in the demo, or `GPU::API()`.

- **Shader cache**: compiled shaders are kept in your user folder (`~/.config/BrickEngine/Cache/ShaderCache`, Windows `%APPDATA%\BrickEngine\Cache\ShaderCache`), so the editor starts faster. A new driver = a new cache. (Not in the project: a project from someone else can't bring its own compiled shaders.)
- **Per-frame data in one buffer**: camera, sun, ambient, fog, shadows and the 8 point/spot lights go to the GPU once per
  view (`Shaders/Include/BrickFrame.glsl`, a uniform block) instead of once per object. Your shaders get it by including
  `Include/BrickVertex.glsl` / `Include/BrickLighting.glsl` as before. Shaders that declare the old plain `uniform` values
  still work (a slower path).
- **GPU messages**: driver errors/warnings appear in the Logs as `GPU: ...` (each one at most 3 times).
- **Graphics card on Linux**: uses `DRI_PRIME` (AMD/Intel/nouveau) or NVIDIA PRIME render offload. If you start the
  editor with those variables already set, yours win. **On Windows** it sets the same per-app preference as
  *Settings > System > Display > Graphics* (Power saving / High performance); NVIDIA/AMD control panel settings override it.

### Vulkan

The engine reaches the GPU through a **GraphicsDevice** (`Engine/Graphics/GraphicsDevice.h`): the window, starting and
showing frames, vsync and "which GPU" go through it, so the rest of the engine doesn't depend on one graphics API.

| Stage | What | Status |
|---|---|---|
| 1 | GraphicsDevice seam; OpenGL moved behind it (`OpenGLDevice.cpp`) | done |
| 2 | Vulkan device: GPU choice, device + queues, swapchain (rebuilt on resize / vsync change), 2 frames in flight, validation layer messages in the Logs (`VulkanDevice.cpp`) | done |
| 3 | Buffers, textures, render targets, runtime GLSL -> SPIR-V shaders (`VulkanGL.cpp`, `VulkanGLShader.cpp`) | done |
| 4 | Scene renderer on Vulkan: lighting, shadows, post-processing, particles, skinning, editor UI, popup windows (`VulkanGLDevice.cpp`) | done |
| 5 | Plugins / project code keep compiling and running on both | done - nothing to change |

**Turning it on:** *Project Settings > Graphics > Graphics API = Vulkan*, then **Apply**. The editor restarts on Vulkan:
the Scene and Game views, play mode, particles, shadows, post FX, the editor UI and Window Popups all draw with Vulkan.
To check: *Running on* at the bottom of the Graphics page, the demo's *Open Settings* popup ("Running on Vulkan 1.3"),
`GPU::API()` / `GPU.API()` in code, the `Renderer:` line in the Logs, or an overlay like MangoHud (`mangohud build/BrickEditor`).
For one run without changing the project: `build/BrickEditor <project> --renderer=vulkan` (or `opengl`).

**How it works:** the engine, the editor and your plugins call OpenGL-style functions (`glDrawElements`, `glBindTexture`
...) through one table of function pointers (`Engine/Graphics/GL.h`). On Vulkan that table is filled with
`VulkanGL.cpp`, which turns those calls into Vulkan: buffers, images, render passes, pipelines (cached), descriptor sets
and 2 frames in flight. So your code and plugins are the same for both APIs - no `#ifdef VULKAN` anywhere.

**Shaders stay GLSL.** The same `.vert` / `.frag` files run on both. On Vulkan they're compiled to SPIR-V when loaded by
**glslang** (Khronos' official GLSL compiler), which ships next to the editor as `libbrick_glslang.so` /
`brick_glslang.dll` - `make` copies it into `build/` from `ThirdParty/glslang/bin/`. Uniforms, uniform blocks, samplers,
`#include`s and `layout(location = N)` all work as written; the engine also converts OpenGL's depth range and handles
the other small differences between the two APIs for you.

If Vulkan can't start (no Vulkan driver, or the glslang library is missing), the editor **falls back to OpenGL**, says
why in the Logs, and the Graphics page shows a warning.

- **Needs** a Vulkan driver: Debian/Ubuntu `sudo apt install libvulkan1 mesa-vulkan-drivers` (NVIDIA's driver brings its own).
  For GPU messages also install `vulkan-validationlayers`.
- The engine doesn't link against Vulkan: it opens `libvulkan.so.1` / `vulkan-1.dll` when needed, so building the
  engine needs nothing extra, and PCs without Vulkan still run on OpenGL. The headers are in `ThirdParty/vulkan/`.
- *Shader cache*, *Fixed-size textures* and *GPU messages* are OpenGL options; on Vulkan the validation layer gives the
  GPU messages instead.
- Rebuilding the glslang library (only needed to update it): `ThirdParty/glslang/build_linux.sh` and, for Windows
  from Linux, `ThirdParty/glslang/build_windows.sh` (needs `git cmake g++`, plus `mingw-w64` for Windows).
- Environment overrides for testing drivers: `BRICK_VULKAN_VALIDATION=1` / `0` (force the validation layer on / off),
  `BRICK_VULKAN_DEVICE=<part of the GPU name>` (pick a GPU).
- **Performance counters:** start with `BRICK_VK_STATS=1 ./build/BrickEditor` and the Logs get a `Vulkan stats:` line every
  second: FPS, draws, render passes, buffer copies, texture uploads, waits for the GPU and new pipelines per frame. Useful
  to see what changes when something gets slow (press Play and compare). Turn the validation layer off while measuring
  (`BRICK_VULKAN_VALIDATION=0`) - it slows everything down a lot.

**Vulkan Test Window:** *Help > Vulkan Test Window* (or `build/BrickEditor --vulkan-test`) opens a small separate program
drawn with raw Vulkan (a scrolling brick wall and a spinning triangle) - handy to check a driver without opening a
project. Options: `--frames N` (quit after N frames; exit code 0 when there were no validation messages), `--no-vsync`.
Its shaders are `Tools/Shaders/VulkanTest.vert/.frag`; after editing run `Tools/Shaders/build_vulkan_test.sh` (needs
`glslang-tools`), which writes `Editor/VulkanTestShaders.inl`.

## 6a. Building a game (Build > Build Game..., Ctrl+B)

The **Build** window makes a standalone game from the project:

1. compiles Plugins + scripts in **Release** (into `tmp/GameBuild`, separate from the editor's own build),
2. packs `Assets/`, `Shaders/`, `Project.brick` and the compiled code into **`<Product Name>.brickpak`**,
3. copies the player (`<Product Name>`, the engine in game mode, debug info removed) and the libraries it needs
   (shader compiler, GLFW; Windows: the MinGW runtime DLLs) next to it, plus a `README.txt`.

**Target** picks the OS the game is for:

| Building on | Target | Needs | Notes |
|---|---|---|---|
| Linux | Linux (this PC) | make + g++ | |
| Linux | Windows (cross-compile with MinGW) | `sudo apt install mingw-w64` | the full engine makes the Windows player on the first build (`make TARGET=windows CONFIG=Release`, a few minutes), the editor-only download has it in `build/windows`; code goes to `tmp/GameBuildWindows` |
| Windows | Windows (this PC) | nothing | compiled with the engine's own compiler (`ThirdParty/toolchain/windows-x64`) |
| Windows | Linux | nothing - unless the project has its own C++ | uses the ready-made Linux player (`build/linux`) and the template's plugins and scripts already compiled for Linux (`build/linux/Prebuilt`). A project whose C++ differs from the template's (a new or changed `.cpp` in `Plugins/` or `Assets/`) needs WSL to compile that for Linux: `wsl --install`, then in Ubuntu `sudo apt install make g++`. No AppImage from Windows (a folder / .zip instead). |

**From the command line** (scripts, build servers): `build/BrickEditor <project> --build-game [output folder]` builds with
the project's Build settings and quits - exit code 0 when it worked, the build log on the terminal. Add `--windows` or
`--linux` for that OS (without: the one you're on), `--appimage` for one AppImage file, `--zip` for the .zip. `--trust-project` vouches for the project if this
PC hasn't opened it before.

The default output folder is `Builds/Linux` or `Builds/Windows`. **Run the game** only shows for games made for the
OS you're on - test a Windows game made on Linux on Windows, or with Wine (the engine doesn't use Wine itself).
How it works: a Windows game's DLLs call the engine inside the game's `.exe`, so the Build window makes an import
library naming `<Product Name>.exe` from the player's export list (`dlltool`) and links the game code against it.

**What's bundled** (players install nothing): the shader compiler, GLFW, the MinGW C++ runtime DLLs (Windows), and the
engine's ffmpeg / ffprobe when the game has videos or non-WAV sounds (with `FFMPEG_LICENSE.txt` - ffmpeg is LGPL; if you
ship it, also say where its source is: FFmpeg 7.1.1 from ffmpeg.org). Only the graphics driver comes from the system.
If ffmpeg is needed but hasn't been built, the log says so and shows the command.

**.zip** (on by default for Windows games and Linux folder builds): *Also pack it into one .zip* puts
`<Product Name>-Windows.zip` (or `-Linux.zip`) in the output folder - the whole game in a `<Product Name>/` folder, one
file to send. Players unzip it and run the game. The loose files stay next to it so **Run the game** still works.

**Graphics API**: the game starts with the project's *Graphics API*. When that's OpenGL the Build window says so before
you build - players can still start the game with `--renderer=vulkan` (or `--renderer=opengl`), and the game's
`README.txt` tells them.

**Protection: the Launcher.** One choice, *Protection > Launcher*, decides how players start the game:

| Launcher | Encrypted | Quality points | PC lock / Steam |
|---|---|---|---|
| **No Launcher (DRM-free)** | no | from the editor: *Project Settings > Quality > Default Points* | no |
| **Launcher (keys built in)** | yes, the key is inside the launcher | the player's hardware, on the first start | optional |
| **Launcher (without keys built in)** | yes, the key is `<Game>.brickkey` next to the launcher, or passed with `--key-file <file>` / `--key <hex>` | the player's hardware, on the first start | optional |

With a launcher, `<Game>` / `<Game>.exe` is a small program with no window and the game itself is in `<Game>_Data/`.
Everything in the game's archive - assets, scenes, scripts, the compiled code, even the file names - is encrypted
(ChaCha20) with the project's key, `GameKey.brickkey` in the project folder (made on the first launcher build; keep it
private - new projects' `.gitignore` leaves it out; *Make a new key...* if it ever leaks). Before starting the game the
launcher:

1. **rates the PC** the first time (no `Settings.json` yet): graphics card and its memory, processor threads and memory
   give **quality points from -2 to 10** (see 5g), written to `Settings.json` in the game's save folder;
2. **PC lock** (optional): remembers the first PC (a fingerprint of the OS's machine id in `<Game>_Data/<Game>.pclock`)
   and won't start on another one. Upgrading parts is fine; reinstalling the OS counts as a new PC. The game comes
   with **READ ME - IMPORTANT.txt** telling players. Linux games become a folder (an AppImage is read-only and couldn't
   remember its PC). A copy made before its first start still works anywhere - it stops casual copying, not crackers;
3. **Build for Steam** (optional): checks through the Steam API that the logged-in account owns the game (and lets
   Steam restart it when it wasn't started from Steam). Set *Project Settings > Steam*: your App ID and the folder of
   the **Steamworks SDK** you downloaded from partner.steamgames.com (its license is between you and Valve; the
   engine never downloads it). `libsteam_api.so` / `steam_api64.dll` from the SDK goes next to the launcher;
4. **Delete files if checks fail** (optional, PC lock or Steam): a failed check deletes the game's data pack -
   never saves. Honest players who reinstall their OS lose it too, and antivirus programs may distrust programs that
   delete files, so it's off by default;
5. starts `<Game>_Data/<Game>` with its key, passes on its own arguments (`--renderer=vulkan` ...), hides the console on
   Windows and waits until the game ends.

Which to pick: *keys built in* is the strictest - for stores with no DRM of their own. **GOG doesn't accept games with
DRM**, and **Amazon Luna** runs games on cloud PCs that change every session, so leave the PC lock off for those (or use
No Launcher). With the key next to the game it travels with it: that stops people from unpacking or changing its files,
not a determined cracker (and a command line can be seen by other programs on the same PC). A game started without its
key, or with a wrong one, says so and stops. The launcher is `Tools/GameLauncher/Launcher.cpp`; `make` builds it once
and the Build window writes each game's settings into a copy, so no compiler is needed for it.

**Sandboxing** (*Protection > Sandboxing*, with or without a launcher): the game sandboxes itself as it starts, before
any of its code is loaded. It can read and run the system's files and its own folder, **write only to its save
folder** (saves, logs, `Settings.json`, its caches), and use the network (multiplayer). So its C++ and Lua - or a mod's,
or anything it downloads - can't change, delete or read the rest of the computer, and can't change its own files
(launcher, data, the opt-in file) either.
- **Linux:** Landlock (kernel 5.13+; Debian 12+, Ubuntu 22.04+, Fedora, Arch have it). An AppImage on its own is *not*
  a sandbox - it's one file holding the game's folder - but a sandboxed game is sandboxed inside an AppImage too.
- **Windows:** AppContainer. A program can't put itself into one, so the game starts itself again inside one (and the
  first copy waits for it). Wine and Proton don't have AppContainers.
- A computer that can't sandbox still runs the game and shows a warning over it.
- **VR is the one exception** - only for games built with **Include VR Libraries** (without them the sandbox stays
  strict, even with `--VR`). Linux: the game may also read and run the VR runtime the OpenXR loader will use, wherever
  it is - Monado, **WiVRn** (also its Flathub flatpak: its app folder and `~/.var/app/io.github.wivrn.wivrn`), SteamVR
  (plus writing its own log and settings folders from `~/.config/openvr/openvrpaths.vrpath`), and a runtime Steam's
  container brings in with `PRESSURE_VESSEL_IMPORT_OPENXR_1_RUNTIMES=1 %command%`. Runtime sockets
  (`$XDG_RUNTIME_DIR/wivrn/comp_ipc`, `monado_comp_ipc`) connect as normal. Everything else stays locked.
  Windows: VR headset software (SteamVR, Meta, Virtual Desktop) can't work inside an AppContainer, so a VR game runs
  without the sandbox there and says so.
- Off in the build: players can still turn it on with an empty file named **Sandbox.on** next to the game (or its
  launcher, or its AppImage).

**AppImage** (Linux games built on Linux, on by default): *Pack as one AppImage file* turns the game into a single
`<Product Name>-x86_64.AppImage` that runs on most Linux distributions (double-click or `./Game-x86_64.AppImage`).
It's the AppImage runtime (`ThirdParty/appimage/runtime-x86_64`, MIT) with a compressed image of the game folder
appended, so it needs `mksquashfs` while building: `sudo apt install squashfs-tools`. Players need FUSE (installed on
almost every desktop distro; otherwise `./Game.AppImage --appimage-extract-and-run`). Untick it to get a plain folder.
The game still needs a glibc as new as the build machine's - build on an older distro for the widest reach.

The output folder (default `Builds/Linux` in the project) is the whole game - zip it and send it. Run the game file;
it starts the *Start Scene* straight away in a full window, with Window Popups, UI layers, sound, Lua and C++ scripts
working as in Play mode. **Run the game** / **Open folder** appear after a build. *Product Name* (Project Settings >
General) names the game.

**The game streams from its archive.** Nothing of the game is unpacked to disk:
- the `.brickpak` is memory-mapped and each file is copied out only when the engine asks for it; afterwards its pages
  are handed back to the OS, so the archive doesn't sit in RAM (no read-ahead either),
- the game's code (`Code/Plugins`, `Code/GameScripts`) is loaded straight from memory (Linux: an in-memory file;
  Windows: a private temp folder, as Windows can't load a DLL from memory),
- videos / non-WAV sounds that ffmpeg decodes get an in-memory file too,
- every file in the archive has a checksum (damaged archives give an error, not a crash), and the whole archive can be
  **encrypted** (see below).

Press **F3** in the game to see how much of it is in memory: the archive size, how much has been loaded from it so
far, how much of the archive is in RAM right now, and the whole game's memory (also written to the game's log every
10 s). The game's saves and logs go to `~/.config/BrickEngine/Saves/<game>` (Windows `%APPDATA%\BrickEngine\Saves\<game>`);
paths like `Saves/settings.json` in scripts end up there.

Notes:
- Projects made before this version have `Plugins/Rendering/Material.cpp` / `Plugins/Scripting/LuaScript.cpp` that read
  only from the disk; the Build window offers to update them from the engine template (the old files are kept as `.bak`).
- The player is the editor program in game mode (it runs a game when `<its name>.brickpak` is next to it, or with
  `--play <archive>`), so build the editor with `make release` for smaller, faster games.
- Lua scripts in a game read the game's own files with `require` / `loadfile` (they come from the archive); `io.open`
  works on the save folder.

## 6b. Security

Games and projects are code, so the engine treats a project from someone else like a program from someone else:

- **Trust prompt.** The first time a project is opened on this PC, the editor asks *Do you trust this project?* before
  any of its code runs (C++ Plugins and scripts are compiled and loaded when a project opens). It lists how much code
  there is, and if the project brought ready-made compiled code (`tmp/Build`) it offers to delete it and rebuild from the
  source files, so what runs is what you can read. Projects you create, and the ones you'd opened before this check
  existed, are trusted automatically. The list is `~/.config/BrickEngine/trusted_projects.json`
  (`%APPDATA%\BrickEngine\...` on Windows); `--trust-project` on the command line vouches for the project given there.
- **Lua scripts** are limited to the project and a save folder unless you allow more (see "What Lua scripts may do" in 4b).
- **Build settings** (Compiler, Make Command, Extra Flags) may only contain program names and compiler flags - no
  `;` `|` `$` quotes and the like - and `make` / `ffmpeg` / `gdb` are always taken from the system, never from the
  project folder. On Windows the editor also never loads DLLs from the project folder.
- **Files the engine reads** (WAV, GIF, images, FBX, videos, scenes, UI layers) are checked for sizes and nesting
  limits, so a broken or hostile file gives an error message instead of a crash or using up all memory. Videos and sounds
  are decoded by ffmpeg as plain local files only (no web addresses or playlists pulling in other files).
- **Saves are all-or-nothing:** scenes, settings, materials and save games are written to a temporary file and then
  swapped in, so a crash or a full disk during a save keeps the previous version.
- **Opening files from the editor** ("Open Externally", double-click in the Project panel) never *runs* programs or
  scripts (`.exe`, `.bat`, `.sh`, `.desktop` ...): their folder opens instead.
- **The shader cache** is kept in your user folder, not the project, so a project can't hand the graphics driver its own
  pre-compiled shaders. Crash reports and memory dumps are only readable by you.
- **Compiled with hardening** (editor and project code): stack protection, bounds-checked containers (an out-of-range
  index stops with a crash report instead of corrupting memory), PIE / RELRO / non-executable stack, and on Windows
  ASLR + DEP. `make HARDEN=0` builds without, if you ever need to measure the difference (it's a few percent at most).

Built games can be encrypted and sandboxed (see *Protection* in 6a). As with any engine, a project's C++ code itself can do anything
once you trust it, so only trust projects from people you trust.

## 6c. Android games (APK)

The Build window also makes Android games: **Target > Android (APK)**. It works the same on Linux and Windows and
needs no Java or Android Studio - the engine compiles, packs and signs the APK itself.

It needs the **full engine folder**: the first Android build compiles the engine for the phone, and the editor-only
download has no source to do that with (the Build window says so). If you have both, you can also copy the full one's
`build/android/` into the editor-only folder after a first Android build there.

**First time: set up Android.** Press the **Set up Android...** button. The editor looks up Google's newest Android NDK (the
compiler for phones) and platform-tools (`adb`, to install on a phone), then shows **Google's Android SDK License**.
Read it; nothing is downloaded or built until you tick *I have read and agree* and press *Accept and download*. The
tools (about 1 GB to download, 2-3 GB unpacked) go to your user folder (`~/.config/BrickEngine/Android`, Windows `%APPDATA%\BrickEngine\Android`),
not the project, and are checked against Google's checksums. Your acceptance is recorded there; if Google changes the
license text, or another person uses the editor on that PC, the license is shown again before the next download or build.
The engine never ships Google's tools and never accepts the license for you.

In short, the license says: you may use the tools to make Android apps, and what you make is yours; you may not share,
sell or take apart the tools themselves; protect your players' data; Google gives no warranty.

**Then build.** Pick the phone type and a key:

| Choice | What it means |
|---|---|
| **ARM64** (`arm64-v8a`) | real phones and tablets - almost every Android device |
| **x86_64** | the Android emulator on a PC, Chromebooks |
| **Debug key** | made once per PC (`android-debug-key.pem` in the user folder). For testing on your own phone. |
| **Release key** | your own key file (*Make a release key...* makes `AndroidReleaseKey.pem` in the project; keep it private - an update of a published game must be signed with the same key, and nobody can sign updates for you if it's lost) |

The output is `Builds/Android/<Product Name>-arm64-v8a.apk` (or `-x86_64.apk`). With a phone connected by USB (USB
debugging on), **Install on phone** installs and starts it (`adb install`). Or copy the APK to the phone and open it
(allow "install unknown apps").

What the Build window does: compiles the engine and its shader compiler (glslang, from `ThirdParty/glslang/src`) for
Android once per phone type (`make -f Tools/Android.mk`, several minutes the first time; later builds only redo what
changed), compiles the project's Plugins + scripts with the NDK (`tmp/GameBuildAndroid/<abi>`), packs
the archive, and writes the APK: the game's archive (`assets/game.brickpak`, read straight from the APK, never unpacked),
the engine, the shader compiler, the C++ runtime, the game's code, a small manifest (*Project Settings > Android*:
package name, version, orientation) and `assets/LICENSES.txt`. It's signed with APK Signature Scheme v2.

Android games:
- need **Android 11 or newer with Vulkan** (practically every phone since 2020); there's no OpenGL on Android.
- start the *Start Scene* full screen; a touch acts as the left mouse button (`Input` mouse functions work), the Back
  button is `Escape`.
- show Window Popups full screen, pausing the game under them; Back closes the top one (see 4d).
- play videos and MP3 / OGG / M4A ... sounds with the phone's own decoders (there's no ffmpeg on a phone). Every phone plays
  **H.264 (AVC) MP4** with AAC sound; WebM (VP8/VP9) and others depend on the phone. Videos filmed upright are turned the
  right way like on the PC.
- have the project's Plugins and C++ scripts in one library (`libPlugins.so`): there's no script reloading on a phone,
  and as one library, objects a script makes (e.g. a ball with a Dynamic Bone) are recognised by the Plugins.
- save to the app's own storage (paths like `Saves/settings.json` work as on the PC).

Not yet on Android (later steps): coming back after the game was sent to the background (for now it closes, and starts
again when opened), multi-touch, the on-screen keyboard, encryption, an app icon, and
Google Play's AAB format.

## 7. Licenses

Third-party code and its licenses: see `THIRD_PARTY_LICENSES.md`. Most of it is permissive (MIT / zlib / BSD /
Apache-2.0 / public domain); FFmpeg is LGPL and the Windows compiler (GCC) is GPL - that file explains what that means
for you and for the games you ship.

## 8. Crashes, freezes and logs

Every editor session writes `Log/Editor_<date>_<time>.log` in the project; a built game writes `Log/Game_<date>_<time>.log`
in its save folder (Linux `~/.config/BrickEngine/Saves/<Game>/Log/`, Windows `%APPDATA%\BrickEngine\Saves\<Game>\Log\`).
If it **crashes** you also get, with the same name:
- `..._crash.txt`: what happened, what it was doing (e.g. `Update: Grabbable` - the component whose code ran), a
  backtrace, which library it was in (`GameScripts`/`Plugins` - in a built game `/proc/self/fd/N` - is your project
  code) and the end of the log. `_ZN2BE...` names are functions: `c++filt` makes them readable.
- Linux, the editor only: every thread's stack in the report and `..._crash.core`, a full memory dump (both need `gdb`;
  only you can read the dump; gdb gets at most 15 + 30 s). Open it with `gdb build/BrickEditor Log/<name>_crash.core`,
  then type `bt`. Games never run gdb: with a GPU driver loaded a dump can take minutes, the window hanging "not
  responding" all that time - a game closes at once instead.
- Windows: `..._crash.dmp`, a minidump. Open it in Visual Studio or WinDbg.

If it **freezes** - no frame for 6 s in a game, 12 s in the editor; the desktop says "not responding" - the watchdog
writes `..._freeze.txt`: what it was doing (the component whose Update was running, or *present* = waiting for the
screen, *xrWaitFrame* = waiting for the VR runtime) and the main thread's call stack, and says so in the log. Stuck 10 s
longer: the editor adds `..._freeze_threads.txt` (every thread, through gdb); Windows writes `..._freeze.dmp` (every
thread, as it was). When frames come again the log says how long it was stuck. Send these files with a bug report.

## 8b. The icon

The brick-with-a-cord icon is drawn by `Tools/make_icon.py` (pixel art at 16 and 32 px, scaled up without smoothing).
Change it there, run `python3 Tools/make_icon.py` (needs Pillow), then `make`. It writes `Editor/Icons/` and
`Engine/Platform/WindowIcon.h`.
- **X11 and Windows:** the icon is built into the editor and set on the window (title bar + taskbar). On Windows it's
  also inside `BrickEditor.exe` (Explorer, shortcuts).
- **Wayland:** programs can't set their own window icon there - the desktop looks it up by the window's app id
  (`brick-editor`). So on Linux the editor keeps `~/.local/share/applications/brick-editor.desktop` and
  `~/.local/share/icons/hicolor/*/apps/brick-editor.png` up to date (no sudo; from `Editor/Icons/`, or the icon built into
  the editor when that folder isn't there). That also puts **Brick Engine** in your
  app menu. Some docks only pick it up from the editor's second start. Whether a Wayland title bar shows an icon at
  all depends on the desktop (GNOME-style title bars never do).

## 8c. Speed: measuring, and what the engine does by itself

**Measure** with `--benchmark <seconds>` (Linux and Windows):
```
./MyGame --benchmark 20                      # a built game (or its launcher)
build/BrickEditor <project> --benchmark 20   # the editor, with that project open
```
Triple buffering and the FPS limit are turned off, the first 2 seconds don't count (shaders, first loads), then it prints - and writes
to the log - one line and closes:
`BENCHMARK frames=1180 avg_fps=59.0 avg_ms=16.9 median_ms=16.7 p99_ms=21.3 low1_fps=44.1`
(*p99* = 99 % of frames were at least this fast, *low1* = the average FPS of the slowest 1 %). Add `--size 1280x720` for
a fixed window size (normally 1600 x 900), so two runs are comparable. Compare like with like: same scene, same
Settings.json, same window size, laptop plugged in.

**What it does for you:**
- **Only what the camera sees is drawn** (frustum culling), in the camera's view and in the sun's shadow map. A Mesh
  Renderer is skipped while its box is off screen. If a shader moves an object's vertices far from its mesh (wind,
  waves) and it vanishes at the edge of the screen, untick the Mesh Renderer's **Off-Screen Culling**. Your own
  renderers can take part by overriding `IRenderable::WorldBounds` (return false = always drawn).
- **Scene lookups are kept** until the scene's bricks or components change: the renderer's lights / cameras / renderable
  lists, the physics and character-controller collider lists, `Bricks.Find`. Moving, rotating or enabling things
  doesn't count as a change - creating, destroying, re-parenting and adding/removing components do.
- **World matrices are kept** per brick and worked out again only when its transform or a parent's changes.
- **Physics** looks for possible collisions with a sweep along X (sort and sweep) instead of testing every pair, so big
  scenes with many bodies stay fast. Results are the same as before.
- **Materials** look up their shader's uniform locations once (not by name every draw), and on Vulkan each draw finds its
  pipeline by a number instead of a text key and skips binding the same buffers again.
- **Built games don't turn on GPU debug messages.** In the editor *GPU Messages In Logs* uses an OpenGL debug context,
  or the Vulkan validation layer when it's installed - which can halve the frame rate. It's off in new projects, and the
  editor's top bar says **GPU Messages on: slower** while it's on. Games start without them; to get them in a game for a
  bug report: `BRICK_GPU_MESSAGES=1 ./MyGame` (on Vulkan that uses the validation layer if it's installed).
- **Sound starts in the background**: the sound device (PulseAudio / PipeWire, ALSA; Windows audio) opens on the mixer's
  own thread when a game starts, so a slow or stuck sound server can't hold the game up - the first sounds just start a
  moment later.
- **Your C++ in Release**: new projects compile Plugins and scripts with optimizations (Project Settings > Scripting >
  Configuration). Projects made before 1.1.0's speed update keep the setting they had; switch it to Release for a faster
  Play mode.

**Where a frame's time goes:** the editor's top bar (and **F3** in a game) shows *work* - the game and editor on the CPU
- and *GPU + screen* - waiting for the graphics card, the screen and the desktop (plus *limit*, the FPS limit's sleep).
Mostly GPU + screen: the graphics card (or, with VSync, the screen) sets the pace. Turn **GPU Messages** off (Project Settings > Graphics)
when you measure on Vulkan: the validation layer makes every draw much slower.

**Many objects?** Each visible object is one draw, and draws cost CPU time on every GPU. Thousands of separate small
objects are slower than a few bigger ones: merge static scenery into fewer meshes where you can.

## 9. Where the code is OS-specific

Everything that differs between Linux and Windows is in `Engine/Platform/Linux/` and `Engine/Platform/Windows/`
(library loading, running make, opening files, crash handling, window system). The Makefile only compiles the folder for
the OS you build on. Android has `Engine/Platform/Android/` (start-up, a small GLFW replacement for touch and the
window, AAudio sound) and is compiled by `Tools/Android.mk`; the editor's Android tools (SDK download, APK writer and
signing) are in `Editor/Android/`.

## Status / known limits (first version)

- Vulkan runs the whole editor and game through an OpenGL-style layer (see "Vulkan" above). It's new: if something
  looks different from OpenGL, switch the project back to OpenGL and tell us what it was. Compute shaders, program
  binaries and GPU-side debug labels are OpenGL-only for now.
- Physics is a small, simple solver: turned boxes work as ramps and walls, but moving bodies don't rotate from collisions. Swap `PhysicsSystem.cpp` for Jolt/Bullet later.
- MeshCollider uses the mesh's bounding box.
- FBX: meshes + skin + skeleton are imported; FBX animations/takes and embedded textures aren't yet (pose bones from scripts).
- Toon shader has no outline pass yet.
- Only the directional light casts shadows; point and spot lights don't (yet).
- The game player is the editor program in game mode.
- Windows has only been tested on a few PCs (and under Wine / Proton) so far.
- Building a Linux game on Windows needs WSL when the project has its own C++ code.
- The editor-only downloads can't build Android games.
- Android is new: see the end of 6c for what isn't there yet.
- VR is new (1.1.0): tested with Monado's simulated headset and controllers on Linux (Vulkan and OpenGL); not yet on a
  real headset. Quest games copy each eye's picture with a CPU wait per eye (simple, not the fastest), and the poke
  panel uses 3D buttons - fingertip input for UI Layers isn't there yet.
- Modules loaded with `require` don't hot-reload (the scripts that use them do). A system Lua (used only without
  `ThirdParty/lua/src`) must be 5.4 exactly.

## License

Brick Engine is under the **MIT License** (`LICENSE`, Copyright (c) 2026 Lumine). Games you make with it are yours:
any license, free or paid, open or closed. Built games get a `LICENSES.txt` with the engine's license and the
credits of the libraries inside them - keep it with the game. Details, including FFmpeg's conditions:
`THIRD_PARTY_LICENSES.md`.
