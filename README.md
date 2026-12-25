# Minimal-Engine

A small game engine built on [raylib](https://www.raylib.com/), focused on **indie FPS games** and **simplicity**.

The goals are simple:

- **Easy for people starting in game dev.** Ready-made mechanics and a scripting layer, so you can make something playable without learning a huge engine first.
- **Pleasant for programmers.** Clean C++17, a small codebase you can read in an afternoon, and everything tunable from text files and Lua.
- **Runs on modest hardware.** Built with low-end PCs in mind (dual-core CPUs, integrated graphics, 8 GB of RAM).

> **Status:** **v1.0**, the first official release. Minimal-Engine is out of alpha and under active development.

---

## Features

- **Rendering** on top of raylib, with a configurable render scale and a retro vector / CRT look (custom shaders).
- **Physics** with [Jolt](https://github.com/jrouwe/JoltPhysics) behind a small wrapper (`PhysicsWorld`):
  - Boxes, spheres, capsules, cylinders, convex hulls and triangle meshes.
  - Physics materials, breakable constraints (fixed, hinge, slider, distance), buoyancy and point attractors.
  - FPS-style character controller.
  - Raycasts, sphere casts and overlap queries.
  - Contact and trigger events that can be forwarded to audio and scripts.
- **Scripting** in Lua 5.4 with **hot reload**: save a `.lua` file while the game is running and it reloads.
- **Audio** with [SoLoud](https://github.com/jarikomppa/soloud), including 3D sound.
- **Levels** in a simple text format (`.lvl`), batched into chunks for fast drawing.
- **World building kits** in `game/tools/`: `WorldKit`, `PhysicsKit`, `MeshKit` and `DrawKit` (floors, walls, ramps, stairs, zones, meshes with collision, materials and textures).
- **Text-file configuration** in `Configs/` (window, display, audio, HUD, input).
- **Editor** (work in progress): a native desktop editor built with [Dear ImGui](https://github.com/ocornut/imgui) on top of raylib.
- **One Makefile** that compiles everything it finds in `engine/` and `game/`.

---

## Quick start

```bash
git clone https://github.com/elnewbye/Minimal-Engine.git
cd Minimal-Engine/src      # the engine lives in src/

# 1. Install the system packages (see the list for your OS below)

# 2. Download the libraries into third_party/ (only the missing ones)
make deps

# 3. Build and run the game
make run

# 4. Build and open the editor (Linux)
make editor
```

The first build takes a while because it compiles raylib, Jolt and SoLoud once. After that, only your own code is rebuilt.

> Run `make`, the game and the editor **from `src/`**, because `Configs/`, `scripts/` and the level files are loaded with relative paths.

---

## Requirements

You need a C++17 compiler, `make`, `cmake` (used to build Jolt), `git`, `pkg-config` and the Lua 5.4 development files. The C++ libraries are downloaded into `src/third_party/` by `make deps`. The editor also uses `zip` to export projects and `bash` for its terminal.

**Debian / Ubuntu**
```bash
sudo apt install build-essential git cmake zip pkg-config liblua5.4-dev \
  libgl1-mesa-dev libglu1-mesa-dev libx11-dev libxrandr-dev libxi-dev \
  libxcursor-dev libxinerama-dev libasound2-dev
```

**Fedora**
```bash
sudo dnf install gcc-c++ make cmake git zip pkgconf-pkg-config lua-devel \
  mesa-libGL-devel libX11-devel libXrandr-devel libXi-devel libXcursor-devel libXinerama-devel
```

**Arch**
```bash
sudo pacman -S base-devel git cmake zip lua mesa libx11 libxrandr libxi libxcursor libxinerama
```

**macOS** (Xcode command line tools + Homebrew)
```bash
brew install cmake lua pkg-config
```

**Windows**: use [MSYS2](https://www.msys2.org/) (UCRT64 shell):
```bash
pacman -S git make mingw-w64-ucrt-x86_64-{gcc,cmake,lua,pkgconf}
```

> The project is developed and tested on **Linux**. The Makefile has macOS and Windows code paths, but they are less tested.

### Where everything lives

| Dependency | Location | Used by |
|---|---|---|
| raylib | `third_party/raylib` | game and editor (built automatically) |
| Jolt Physics | `third_party/JoltPhysics` | game (built automatically with CMake) |
| SoLoud | `third_party/soloud` | game (built automatically) |
| Dear ImGui (`docking` branch) | `third_party/imgui-docking` | editor |
| rlImGui | `third_party/rlImGui` | editor |
| ImGuizmo | `third_party/ImGuizmo` | editor |
| ImGuiColorTextEdit (goossens) | `third_party/TextEditGoossens` | editor |
| Lua 5.4 | system | game (package manager) |

Build output goes to `build/`. For example, `build/soloud-native/` mirrors SoLoud's source tree but only holds compiled objects and `libsoloud.a`. It is safe to delete and should not be committed.

If you would rather use your own raylib, run `make RAYLIB_DIR=/path/to/raylib`.

---

## Building

Run these from `src/`:

```bash
make deps             # download missing libraries into third_party/
make editor           # build and open the editor (same as make medit)
make                  # release build (-O3, LTO)
make run              # build and run
make DEBUG=1          # debug symbols, no LTO  (binary: mEngine-debug)
make DEBUG=1 SAN=1    # plus AddressSanitizer and UBSan
make LTO=0            # faster build while developing (LTO linking is the slowest step)
make ISA=baseline     # SSE4.2 only, for CPUs without AVX2
make jolt             # (re)build Jolt only
make info             # show what the Makefile detected (OS, CPU, libraries, flags)
make clean            # remove the game's objects and binary (keeps Jolt, SoLoud, raylib)
make distclean        # remove the whole build/ folder
```

Useful options (all optional): `CXX=clang++`, `JOBS=8`, `EXCLUDE="game/old.cpp"`, `SRC_DIRS="engine game"`, `PRIME=0`.

New `.cpp` and `.h` files inside `engine/` and `game/` are picked up automatically, so there is no source list to maintain.

### Low-end PCs (e.g. Intel Celeron N4000)

Build with:

```bash
make ISA=baseline LTO=0
```

- `ISA=baseline` builds the game **and** Jolt for plain SSE4.2. Without it, a binary built on a modern CPU can crash with *Illegal instruction* on older processors, even if you build it on a powerful machine.
- `LTO=0` keeps compile times and memory use low.
- In `Configs/`, lower the render scale and turn off MSAA.

### Faster rebuilds (optional)

If you install [`ccache`](https://ccache.dev/) and/or [`mold`](https://github.com/rui314/mold), the Makefile uses them automatically.

---

## Editor

Open it with `make editor` (Linux). It starts in full screen on the **Projects** screen, where you can browse folders, create or open a project, choose its scene and export it as a ZIP.

Inside the editor you get a 2D map next to a 3D view with move, rotate and scale gizmos, an object list and inspector, a code editor and a built-in terminal (simple: no full-screen programs such as `vim` or `htop`).

| Key | Action |
|---|---|
| `F1` / `F2` / `F3` | Scene / Code / Console |
| `F4` | Projects screen |
| `F5` | Build and run |
| `F11` | Toggle full screen |
| `Ctrl+S` | Save |

---

## Project layout

```
Minimal-Engine/
├── README.md, LICENSE, .gitignore
└── src/               The engine and the game
    ├── Makefile
    └── ...
```

Inside `src/`:

```
engine/            Core systems
game/              Game layer (tools/: WorldKit, PhysicsKit, MeshKit, DrawKit)
editor/            Desktop editor (Dear ImGui + raylib)
scripts/           Lua gameplay scripts
Configs/           Text configuration files
Levels/            Levels
Textures/          Textures
Models/            3D models
resources/         Sounds, shaders and other assets
third_party/       Libraries downloaded by make deps
Minimal.cpp        Entry point
```

---

## Scripting

Gameplay lives in Lua. The engine calls your functions at the right moments, and any change you save is picked up while the game is running:

```lua
-- scripts/Main.lua
function on_load()
    print("Level loaded")
end

function on_update(dt)
    -- runs every frame; dt is the frame time in seconds
end
```

Tunable values, input, HUD and audio are exposed to Lua as tables. See the files in `scripts/` for working examples.

---

## Troubleshooting

| Problem | Fix |
|---|---|
| `lua.hpp: No such file or directory` | Install the Lua 5.4 development package (see Requirements). |
| `libJolt.a` not found | Run `make jolt`. Make sure it was downloaded: `make deps`. |
| Crash or *Illegal instruction* on an older CPU | Rebuild with `make distclean && make ISA=baseline`. |
| Strange physics crashes after changing flags | Jolt and the game must be built with the **same** flags. The Makefile reads them from Jolt's `flags.make`. Run `make distclean` and rebuild. |
| raylib errors about missing symbols or different versions | Use the bundled raylib (`third_party/raylib`) and avoid keeping a different `raylib.h` in the project root. |
| Black screen or wrong GPU on a laptop with NVIDIA | `make run` uses the dedicated GPU when it detects one. Force it with `PRIME=1` or disable it with `PRIME=0`. |
| `raymath.h` or `rlgl.h: No such file or directory` | These headers live in raylib's source (`third_party/raylib/src`). Make sure it was downloaded (`make deps`); the Makefile then uses it automatically. Remove any broken symlink or stray copy in the project (for example a `raymath.h` pointing to `/usr/include/raymath.h`). To use a raylib somewhere else: `make RAYLIB_DIR=/path/to/raylib`. As a last resort: `make CXXFLAGS_EXTRA="-I/path/to/raylib/src"`. |
| `E: Unable to locate package libraylib-dev` | Debian and Ubuntu do not package raylib under that name, and you do not need it: the Makefile builds the bundled raylib in `third_party/raylib` by itself. To use your own copy, build it with `make -C /path/to/raylib/src PLATFORM=PLATFORM_DESKTOP RAYLIB_LIBTYPE=STATIC` (this produces `libraylib.a`) and then run `make RAYLIB_DIR=/path/to/raylib`. |
| `/usr/bin/ld: cannot find -lraylib` | `libraylib.a` is missing. With the bundled raylib the Makefile builds it automatically on the first `make`. If you use your own copy (`RAYLIB_DIR=...`), build it first so that `$(RAYLIB_DIR)/src/libraylib.a` exists. |
| Editor build cannot find an ImGui, rlImGui, ImGuizmo or TextEditor file | Run `make deps`. |
| `make: warning: Clock skew detected` | Some files have a modification time in the future (common after extracting an archive made on another machine), so `make` may skip rebuilding. Run `find . -type f -exec touch {} +` and then `make clean && make`. |

Run `make info` and include its output when you report a build problem.

---

## For maintainers: pinning versions

`make deps` downloads the latest version of each library and never updates a folder that already exists. These libraries change their APIs between releases, so note the versions you develop against:

```bash
for d in third_party/*/; do echo "$d $(git -C "$d" rev-parse --short HEAD)"; done
```

---

## Roadmap

- More FPS-oriented mechanics ready to use.
- Beginner-friendly documentation and starter templates.
- A more complete editor.

---

## Credits

Built with [raylib](https://www.raylib.com/), [Jolt Physics](https://github.com/jrouwe/JoltPhysics), [SoLoud](https://github.com/jarikomppa/soloud) and [Lua](https://www.lua.org/).

## License

Minimal-Engine is released under the [MIT License](LICENSE).

The libraries in `third_party/` (raylib, Jolt Physics, SoLoud) and Lua keep their own licenses.
