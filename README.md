# Minimal-Engine

A small game engine built on [raylib](https://www.raylib.com/), focused on **indie FPS games** and **simplicity**.

The goals are simple:

- **Easy for people starting in game dev.** Ready-made mechanics and a scripting layer, so you can make something playable without learning a huge engine first.
- **Pleasant for programmers.** Clean C++17, a small codebase you can read in an afternoon, and everything tunable from text files and Lua.
- **Runs on modest hardware.** Built with low-end PCs in mind (dual-core CPUs, integrated graphics, 8 GB of RAM).

> **Status:** early and under active development. APIs may change.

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
- **Editor** (work in progress): a web editor in `mEngine-editor/`, packaged with Tauri (`src-tauri/`).
- **One Makefile** that compiles everything it finds in `engine/` and `game/`.

---

## Quick start

```bash
# 1. Clone WITH the dependencies (raylib, Jolt, SoLoud)
git clone --recurse-submodules https://github.com/elnewbye/Minimal-Engine.git
cd Minimal-Engine/src      # the engine lives in src/

# Already cloned without --recurse-submodules? Run this instead:
git submodule update --init --recursive

# 2. Install the system packages (see the list for your OS below)

# 3. Build and run
make run
```

The first build takes a while because it compiles raylib, Jolt and SoLoud once. After that, only your own code is rebuilt.

> Run `make` and the game **from `src/`**, because `Configs/`, `scripts/` and the level files are loaded with relative paths. `make run` already does this.

---

## Requirements

You need a C++17 compiler, `make`, `cmake` (used to build Jolt), `git`, `pkg-config` and the Lua 5.4 development files. raylib, Jolt and SoLoud come with the project as submodules in `src/third_party/`.

**Debian / Ubuntu**
```bash
sudo apt install build-essential git cmake pkg-config liblua5.4-dev \
  libgl1-mesa-dev libglu1-mesa-dev libx11-dev libxrandr-dev libxi-dev \
  libxcursor-dev libxinerama-dev libasound2-dev
```

**Fedora**
```bash
sudo dnf install gcc-c++ make cmake git pkgconf-pkg-config lua-devel \
  mesa-libGL-devel libX11-devel libXrandr-devel libXi-devel libXcursor-devel libXinerama-devel
```

**Arch**
```bash
sudo pacman -S base-devel git cmake lua mesa libx11 libxrandr libxi libxcursor libxinerama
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

| Dependency | Location | How you get it |
|---|---|---|
| raylib | `src/third_party/raylib` | git submodule (built automatically) |
| Jolt Physics | `src/third_party/JoltPhysics` | git submodule (built automatically with CMake) |
| SoLoud | `src/third_party/soloud` | git submodule (built automatically) |
| Lua 5.4 | system | package manager (see above) |

If you would rather use a raylib that is already installed on your system, skip `third_party/raylib`, or point to your own copy with `make RAYLIB_DIR=/path/to/raylib`.

---

## Building

Run these from `src/`:

```bash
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
  core/            Math, memory arenas, settings, input, profiler
  physics/         Jolt wrapper (PhysicsWorld)
  render/          Display, levels, noise
  audio/           Audio engine (SoLoud)
  scripting/       Lua bindings and hot reload
game/              Game layer
  tools/           WorldKit, PhysicsKit, MeshKit, DrawKit
scripts/           Lua gameplay scripts
Configs/           Text configuration files
bldings/           Levels (.lvl) and 3D models
resources/         Sounds and other assets
Textures/          Textures
mEngine-editor/    Web editor (work in progress)
src-tauri/         Desktop wrapper for the editor
third_party/       raylib, JoltPhysics, SoLoud (git submodules)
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
| `libJolt.a` not found | Run `make jolt`. Make sure the submodules were downloaded: `git submodule update --init --recursive`. |
| Crash or *Illegal instruction* on an older CPU | Rebuild with `make distclean && make ISA=baseline`. |
| Strange physics crashes after changing flags | Jolt and the game must be built with the **same** flags. The Makefile reads them from Jolt's `flags.make`. Run `make distclean` and rebuild. |
| raylib errors about missing symbols or different versions | Use the bundled raylib (`third_party/raylib`) and avoid keeping a different `raylib.h` in the project root. |
| Black screen or wrong GPU on a laptop with NVIDIA | `make run` uses the dedicated GPU when it detects one. Force it with `PRIME=1` or disable it with `PRIME=0`. |
| `raymath.h` or `rlgl.h: No such file or directory` | These headers live in raylib's source (`third_party/raylib/src`). Make sure the submodule was downloaded (`git submodule update --init --recursive`); the Makefile then uses it automatically. Remove any broken symlink or stray copy in the project (for example a `raymath.h` pointing to `/usr/include/raymath.h`). To use a raylib somewhere else: `make RAYLIB_DIR=/path/to/raylib`. As a last resort: `make CXXFLAGS_EXTRA="-I/path/to/raylib/src"`. |
| `E: Unable to locate package libraylib-dev` | Debian and Ubuntu do not package raylib under that name, and you do not need it: the Makefile builds the bundled raylib in `third_party/raylib` by itself. To use your own copy, build it with `make -C /path/to/raylib/src PLATFORM=PLATFORM_DESKTOP RAYLIB_LIBTYPE=STATIC` (this produces `libraylib.a`) and then run `make RAYLIB_DIR=/path/to/raylib`. |
| `/usr/bin/ld: cannot find -lraylib` | `libraylib.a` is missing. With the bundled raylib the Makefile builds it automatically on the first `make`. If you use your own copy (`RAYLIB_DIR=...`), build it first so that `$(RAYLIB_DIR)/src/libraylib.a` exists. |
| `make: warning: Clock skew detected` | Some files have a modification time in the future (common after extracting an archive made on another machine), so `make` may skip rebuilding. Run `find . -type f -exec touch {} +` and then `make clean && make`. |

Run `make info` and include its output when you report a build problem.

---

## For maintainers: adding the dependencies the first time

If `third_party/` is not set up as submodules yet, run this once from `src/` and commit the result:

```bash
cd src
git submodule add https://github.com/raysan5/raylib.git       third_party/raylib
git submodule add https://github.com/jrouwe/JoltPhysics.git   third_party/JoltPhysics
git submodule add https://github.com/jarikomppa/soloud.git    third_party/soloud

# Pin each dependency to the version you develop against (tag or commit):
git -C third_party/JoltPhysics checkout <tag-or-commit>
git add third_party && git commit -m "Pin third-party dependencies"
```

Pinning matters: Jolt and raylib change their APIs between releases, so everyone should build against the same versions.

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
