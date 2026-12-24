# Brick Engine 1.1.0

A C++ game engine and editor for **Linux** and **Windows** that also builds **Android** games. Vulkan or OpenGL,
scripts in **C++** or **Lua**.

- **Full guide:** [`docs/MANUAL.md`](docs/MANUAL.md)
- **Scripting reference (C++ and Lua) + guides:** the **Documentation** button in the editor (Help > Documentation /
  F1), or `docs/index.html`

## Downloads

- **`BrickEditor-Linux` / `BrickEditor-Windows`** - the finished editor, without the engine's source code. Unzip, run
  `BrickEditor`. For making games.
- **`BrickEngine-Linux` / `BrickEngine-Windows`** - the whole engine folder: editor, source, everything. For changing the
  engine, and for Android games.
- **`BrickEngine-<version>-source`** - only the source (see *Compiling from source*).

## Minimum system requirements (the editor)

| | Minimum |
|---|---|
| Memory | 4 GB RAM |
| Processor | 64-bit dual-core, 4 GHz, 2 threads |
| Graphics | a GPU with **OpenGL 3.3** or **Vulkan 1.1** |

## Games you make

Games run on low-end devices too, as long as the project's settings are tuned for them (Project Settings >
Graphics: shadows, post effects, resolution, FPS limit). All they really need is a GPU with **OpenGL 3.3** or
**Vulkan 1.1**. Android games need **Android 11 or newer with Vulkan 1.1**.

## Software requirements

**Linux** - 64-bit, **glibc 2.38 or newer** (Debian 13, Ubuntu 24.04, Fedora 39 or newer - on older systems, compile
it from source), a Wayland or X11 desktop and your GPU's driver (Mesa or NVIDIA).
To compile your project's C++: `g++` and `make` (`sudo apt install g++ make`).
Optional: `curl` (Android setup), `zenity` (folder windows on desktops without their own picker).

**Windows** - Windows 10 or 11, 64-bit, and your GPU's driver. Nothing else: the C++ compiler comes with the
editor. It also runs under Wine / Proton.

**Android games** - the editor downloads Google's Android tools for you, after you've read and accepted Google's
license.

**VR** - a headset with an OpenXR runtime: Meta Quest (as an Android game, or on the PC through Quest Link / Air Link /
Virtual Desktop), SteamVR, or on Linux Monado, WiVRn or ALVR. Start the editor or a game with `--VR`; without a headset
it falls back to desktop mode (mouse + keyboard).

## New in 1.1.0

- **Triple Buffering** replaces VSync (no tearing, no drop to half the refresh rate when a frame is late), and **FPS Limit**
  is a tick with **Max FPS** (20 or more) below it.
- **First person in the VR Rig** without a headset: click the game to look around, click to pick things up, Escape frees
  the cursor. In VR the desktop window shows the left eye, and both eyes share one shadow map.
- **Slopes and stairs**: characters step up and stay on the ground going down; turned boxes work as ramps.
- **Freezes and crashes** leave a report in the game's `Log` folder that says what was running.
- **Editor-only downloads**, and every library the editor needs is in its own folder.
- **The source compiles with only a C++ compiler and `make`**, on Linux and on Windows: GLFW (X11 + Wayland) is included now.
- **Templates**: New Project starts from **Baseplate** (an empty grey world, like Roblox's), **Showcase** (the engine's
  features in one scene) or **VR Interaction Lab**. Any project can be a template: *File > Save as Template...* zips it,
  and *New Project > Add template...* adds anyone's zip.
- **VR** (a plugin): VR Rig with blue hands (controllers show inside them; hand tracking too), teleport / walk / snap
  turn, and Interactive Button, Slider, Grabbable, Snapper + Snap Receiver - all usable with the mouse in desktop mode.
  *Include VR Libraries* in the Build window puts the OpenXR loader in a game.
- **Characters**: **Capsule Collider** and **Character Controller** (walls, floors, steps, slopes, optional gravity),
  collider layers with **hitboxes** for shots (`Physics::Shots`), and a rig-ready **Box Person**
  (*Brick > Create > Character*). In VR the rig now has a body: arms reach for your hands, knees bend, feet step.
- **Protection**: *No Launcher* (DRM-free) or a launcher (keys built in, or not) that rates each PC's hardware
  (quality points -2 .. 10 in `Settings.json`), with optional PC lock, Steam ownership check and delete-on-fail.
  **Sandboxing** for any game: it may only write to its save folder (Linux Landlock, Windows AppContainer).
- **Speed**: only what the camera sees is drawn (and put in the shadow map), scene lookups and world matrices are kept
  until something changes, physics finds collisions with a sweep (25x faster with 2,000 bodies), and built games skip
  GPU debug messages. A 2,500-object scene runs 1.2 - 1.6x faster on OpenGL and 1.6x on Vulkan (2.4x where the Vulkan
  validation layer is installed). `--benchmark 20` measures a game or the editor on your PC (manual, 8c).

## Coming from Unity or Roblox?

| Unity | Roblox | Brick Engine |
|---|---|---|
| GameObject | Part / Model | **Brick** |
| Hierarchy | Explorer | **Foundation Explorer** |
| Inspector | Properties | **Inspector** |
| Scene | Workspace / place | **Scene** |
| MonoBehaviour (C#) | Script (Luau) | **C++ script** or **Lua script** (Lua 5.4) |
| Rigidbody | Unanchored part | **Dynamic Bone** |
| CharacterController | Humanoid | **Character Controller** |
| RenderTexture | - | **Stream Texture** |
| Unity Hub | Roblox Studio start page | the launcher you see when starting `BrickEditor` |
| `Debug.Log` | `print` | `Log::Info` / `print` |

```lua
function Start()
    print("Hello from " .. brick.name)      -- brick = the brick this script is on
end
function Update(dt)
    brick:Rotate(vec3(0, 90 * dt, 0))       -- spin 90 degrees a second
end
```

## Compiling from source

You only need a C++ compiler and `make`: every library is in the source and is compiled along with the editor.
Keep the engine in a folder **without spaces** in its path, open a terminal in that folder (the one with `Makefile`), then:

**On Linux** (`-j8` = 8 files at once)

```
sudo apt install build-essential            # Debian / Ubuntu. Arch: base-devel   Fedora: gcc-c++ make
make -j8                                    # -> build/BrickEditor
./build/BrickEditor
```

**On Windows**: install [MSYS2](https://www.msys2.org), open its **MSYS2 MINGW64** window and type

```
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-make
cd /c/BrickEngine                           # the folder you unzipped the source to
mingw32-make -j8                            # -> build/BrickEditor.exe
./build/BrickEditor.exe
```

Start the editor from that same window: it uses the same compiler for your project's C++. (Or give the engine its own
compiler, `ThirdParty/toolchain/windows-x64` - it's in the Windows downloads - and start it from anywhere.)

**The Windows editor, made on Linux**

```
sudo apt install mingw-w64                  # Arch: mingw-w64-gcc
make TARGET=windows -j8                     # -> build/windows/BrickEditor.exe
```

`make` puts every library the editor needs next to it and checks that none is missing.

Optional extras, each with its own script: the engine's own ffmpeg for videos and compressed sounds
(`sh ThirdParty/ffmpeg/build.sh linux|windows`; without it an installed ffmpeg is used), the compiler the Windows editor
ships with (`sh ThirdParty/toolchain/get_windows_toolchain.sh`), and the ready-to-share downloads (`sh Tools/package_linux.sh`,
`sh Tools/package_windows.sh`; without the engine's source: `sh Tools/package_editor.sh`).

## License

**What you make is yours.** Your code, your assets and scenes, and the games you build or compile with Brick Engine
belong to you: sell them, keep them closed-source, use any license you like - no fees, no royalties.

**Only the editor and the engine itself are MIT-licensed** ([`LICENSE`](LICENSE), Copyright (c) 2026 Lumine).
A built game contains parts of the engine and some open-source libraries, so the Build window puts a
`LICENSES.txt` next to every game with their license texts - keep it with your game. The libraries and their
licenses: [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md).
