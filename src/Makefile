# =============================================================================
#  Makefile universal — Minimal Engine
#
#  make                 compila TODO lo que haya en engine/ y game/ (+ Minimal.cpp). Release (-O3, LTO).
#  make run             compila y ejecuta
#  make DEBUG=1         símbolos de depuración, sin LTO (binario: mEngine-debug)
#  make DEBUG=1 SAN=1   además AddressSanitizer + UBSan
#  make ISA=baseline    solo SSE4.2: corre en CPUs sin AVX2 (p. ej. Celeron N4000)
#  make jolt            compila Jolt con las mismas instrucciones que el juego
#  make RAYLIB_DIR=/ruta usa otro raylib (por defecto: third_party/raylib, que se compila solo)
#  make info            muestra lo que detectó (SO, CPU, librerías, flags, archivos)
#  make clean           borra objetos y binarios del juego (conserva Jolt)
#  make distclean       borra todo build/ (incluye Jolt compilado)
#  make deps            descarga en third_party/ las dependencias que falten
#  make editor          compila y abre el editor (igual que make medit)

# ---------- Configuración básica ----------
MAIN       ?= Minimal.cpp
SRC_DIRS   ?= engine game
EXCLUDE    ?=
JOLT_DIR   ?= third_party/JoltPhysics
ISA        ?= native
PKG        ?= pkg-config
BUILD_ROOT ?= build

# ---------- Sistema operativo y arquitectura ----------
ifeq ($(OS),Windows_NT)
  PLATFORM := windows
else
  UNAME_S := $(shell uname -s 2>/dev/null)
  ifeq ($(UNAME_S),Darwin)
    PLATFORM := macos
  else ifneq ($(findstring MINGW,$(UNAME_S))$(findstring MSYS,$(UNAME_S)),)
    PLATFORM := windows
  else
    PLATFORM := linux
  endif
endif
UNAME_M := $(shell uname -m 2>/dev/null)
ifneq ($(filter x86_64 amd64 AMD64 i%86,$(UNAME_M)),)
  IS_X86 := 1
endif

ifeq ($(PLATFORM),windows)
  EXE := .exe
endif

# ---------- Modo ----------
ifdef DEBUG
  MODE := debug
else
  MODE := release
endif
OBJDIR := $(BUILD_ROOT)/$(MODE)
BIN    := mEngine$(if $(DEBUG),-debug,)$(EXE)

# ---------- Paralelismo ----------
JOBS ?= $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)
ifeq ($(findstring j,$(firstword $(MAKEFLAGS))),)
  MAKEFLAGS += -j$(JOBS)
endif

# ---------- Compilador ----------
CXX ?= g++
CC  ?= gcc
ifneq ($(findstring clang,$(shell $(CXX) --version 2>/dev/null)),)
  IS_CLANG := 1
endif
ifeq ($(LTO),0)
  LTO_FLAG :=
else ifdef DEBUG
  LTO_FLAG :=
else ifdef IS_CLANG
  LTO_FLAG := -flto=thin
else
  LTO_FLAG := -flto=auto
endif

# ---------- Herramientas opcionales: ccache (reutiliza compilaciones) y mold (enlazado rápido) ----------
CCACHE ?= $(shell command -v ccache 2>/dev/null)
GCC_MAJOR := $(shell $(CXX) -dumpversion 2>/dev/null | cut -d. -f1)
ifeq ($(PLATFORM),linux)
  ifneq ($(shell command -v mold 2>/dev/null),)
    ifneq ($(or $(IS_CLANG),$(shell test "$(GCC_MAJOR)" -ge 12 2>/dev/null && echo 1)),)
      FUSE_LD ?= mold
    endif
  endif
endif
LD_FAST := $(if $(FUSE_LD),-fuse-ld=$(FUSE_LD))

# Elimina funciones y datos que nadie usa (binario más chico, menos trabajo para el enlazador)
GC_FLAGS := -ffunction-sections -fdata-sections
ifeq ($(PLATFORM),macos)
  GC_LD := -Wl,-dead_strip
else
  GC_LD := -Wl,--gc-sections
endif

# ---------- Archivos fuente (recursivo, sin depender de `find`) ----------
rwildcard = $(foreach d,$(wildcard $(1:=/*)),$(call rwildcard,$d,$2) $(filter $(subst *,%,$2),$d))

SRC      := $(filter-out $(EXCLUDE),$(wildcard $(MAIN)) $(foreach d,$(SRC_DIRS),$(call rwildcard,$d,*.cpp)))
# ---------- Proyecto externo: make PROYECTO=/ruta ----------
# Si el proyecto tiene src/, su código reemplaza a game/sandbox y game/projects.
PROYECTO ?=
ifneq ($(PROYECTO),)
  BIN := $(PROYECTO)/$(BIN)
  PROJ_CPP := $(call rwildcard,$(PROYECTO)/src,*.cpp)
endif
ifneq ($(PROJ_CPP),)
  SRC := $(filter-out game/sandbox/% game/projects/%,$(SRC))
  PROJ_OBJDIR := $(PROYECTO)/build/$(MODE)
  PROJ_OBJ := $(patsubst $(PROYECTO)/src/%.cpp,$(PROJ_OBJDIR)/%.o,$(PROJ_CPP))
  PROJ_INC := $(addprefix -I,$(sort $(patsubst %/,%,$(dir $(call rwildcard,$(PROYECTO)/src,*.h)))))
endif

HDRS     := $(foreach d,$(SRC_DIRS),$(call rwildcard,$d,*.h) $(call rwildcard,$d,*.hpp))
INC_DIRS := $(sort $(patsubst %/,%,$(dir $(HDRS))))
OBJ      := $(patsubst %.cpp,$(OBJDIR)/%.o,$(SRC))
DEP      := $(OBJ:.o=.d)
OBJ_DIRS := $(sort $(dir $(OBJ)))

# ---------- CPU: instrucciones disponibles (solo Linux x86; en otros sistemas se usan los valores por defecto) ----------
ifeq ($(PLATFORM)$(IS_X86),linux1)
  CPUFLAGS := $(shell grep -m1 '^flags' /proc/cpuinfo 2>/dev/null | cut -d: -f2)
  has = $(if $(filter $(1),$(CPUFLAGS)),ON,OFF)
endif

ifdef IS_X86
  ifeq ($(ISA),baseline)
    CPU_AVX2 := OFF
    CPU_FMA  := OFF
    CPU_F16C := OFF
    CPU_LZCNT:= OFF
    CPU_TZCNT:= OFF
  else ifeq ($(PLATFORM),linux)
    CPU_AVX2 := $(call has,avx2)
    CPU_FMA  := $(call has,fma)
    CPU_F16C := $(call has,f16c)
    CPU_LZCNT:= $(call has,abm)
    CPU_TZCNT:= $(call has,bmi1)
  else
    # Sin /proc/cpuinfo: conservador, solo SSE4.2 (usa ISA=native con Jolt compilado a mano si quieres más)
    CPU_AVX2 := OFF
    CPU_FMA  := OFF
    CPU_F16C := OFF
    CPU_LZCNT:= OFF
    CPU_TZCNT:= OFF
  endif
  DETECT_ARCH := -msse4.2 -mpopcnt
  DETECT_DEFS := -DJPH_USE_SSE4_1 -DJPH_USE_SSE4_2
  ifeq ($(CPU_AVX2),ON)
    DETECT_ARCH += -mavx -mavx2
    DETECT_DEFS += -DJPH_USE_AVX -DJPH_USE_AVX2
  endif
  ifeq ($(CPU_FMA),ON)
    DETECT_ARCH += -mfma
    DETECT_DEFS += -DJPH_USE_FMADD
  endif
  ifeq ($(CPU_F16C),ON)
    DETECT_ARCH += -mf16c
    DETECT_DEFS += -DJPH_USE_F16C
  endif
  ifeq ($(CPU_LZCNT),ON)
    DETECT_ARCH += -mlzcnt
    DETECT_DEFS += -DJPH_USE_LZCNT
  endif
  ifeq ($(CPU_TZCNT),ON)
    DETECT_ARCH += -mbmi
    DETECT_DEFS += -DJPH_USE_TZCNT
  endif
  JOLT_ISA_ARGS := -DUSE_SSE4_1=ON -DUSE_SSE4_2=ON -DUSE_AVX=$(CPU_AVX2) -DUSE_AVX2=$(CPU_AVX2) -DUSE_AVX512=OFF \
                   -DUSE_LZCNT=$(CPU_LZCNT) -DUSE_TZCNT=$(CPU_TZCNT) -DUSE_F16C=$(CPU_F16C) -DUSE_FMADD=$(CPU_FMA)
endif

# ---------- Jolt: biblioteca y flags REALES con que se compiló ----------
JOLT_BUILD := $(BUILD_ROOT)/jolt-$(ISA)
ifneq ($(JOLT_LIB),)
  JOLT_CAND := $(JOLT_LIB)
else
  JOLT_CAND := $(JOLT_BUILD)/libJolt.a
  ifeq ($(ISA),native)   # la compilación antigua del proyecto solo se reutiliza en modo native
    JOLT_CAND += $(JOLT_DIR)/Build/Linux_Release/libJolt.a $(JOLT_DIR)/Build/Linux_Distribution/libJolt.a
  endif
endif
JOLT_LIB   := $(firstword $(wildcard $(JOLT_CAND)))
JOLT_FOUND := $(JOLT_LIB)
ifeq ($(JOLT_LIB),)
  JOLT_LIB := $(JOLT_BUILD)/libJolt.a
endif
JOLT_FLAGSFILE := $(dir $(JOLT_LIB))CMakeFiles/Jolt.dir/flags.make

JOLT_DR ?= $(if $(filter 0,$(JOLT_DEBUG_RENDERER)),OFF,ON)

ifneq ($(wildcard $(JOLT_FLAGSFILE)),)
  JOLT_RAW   := $(shell sed -n 's/^CXX_FLAGS = //p' $(JOLT_FLAGSFILE))
  JOLT_DEFS  := $(shell sed -n 's/^CXX_DEFINES = //p' $(JOLT_FLAGSFILE)) $(filter -D%,$(JOLT_RAW))
  JOLT_ARCH  := $(filter -msse% -mavx% -mbmi% -mpopcnt -mlzcnt -mf16c -mfma -ffp-contract%,$(JOLT_RAW))
  FLAGS_FROM := flags.make de Jolt ($(JOLT_FLAGSFILE))
else
  JOLT_DEFS  := -DNDEBUG -DJPH_OBJECT_LAYER_BITS=16 -DJPH_OBJECT_STREAM $(DETECT_DEFS) $(if $(filter ON,$(JOLT_DR)),-DJPH_DEBUG_RENDERER)
  JOLT_ARCH  := $(DETECT_ARCH)
  FLAGS_FROM := detección de CPU (Jolt aún no está compilado: usa 'make jolt')
endif

# ---------- raylib y Lua ----------
# Prioridad: 1) make RAYLIB_DIR=/ruta   2) third_party/raylib (submódulo, se compila solo)   3) pkg-config / -lraylib del sistema
ifeq ($(RAYLIB_DIR),)
  ifneq ($(wildcard third_party/raylib/src/raylib.h),)
    RAYLIB_DIR := third_party/raylib
  endif
endif
ifneq ($(RAYLIB_DIR),)
  RAYLIB_CFLAGS  := -isystem $(RAYLIB_DIR)/src
  RAYLIB_LIBS    := -L$(RAYLIB_DIR)/src -lraylib
  RAYLIB_LIBFILE := $(RAYLIB_DIR)/src/libraylib.a
else
  RAYLIB_PC := $(shell $(PKG) --exists raylib 2>/dev/null && echo raylib)
  ifneq ($(RAYLIB_PC),)
    RAYLIB_CFLAGS := $(shell $(PKG) --cflags raylib)
    RAYLIB_LIBS   := $(shell $(PKG) --libs $(if $(RAYLIB_STATIC),--static) raylib)
  else
    RAYLIB_LIBS   := -lraylib
    # sin raylib instalada: usa las cabeceras copiadas en la raíz del proyecto, si existen
    ifneq ($(wildcard raylib.h),)
      RAYLIB_CFLAGS := -isystem .
    endif
  endif
endif

LUA_PC := $(firstword $(foreach p,lua5.4 lua-5.4 lua54 lua5.3 lua-5.3 lua,$(shell $(PKG) --exists $(p) 2>/dev/null && echo $(p))))
LUA_STATIC := $(firstword $(wildcard /usr/lib/liblua5.4.a /usr/lib/x86_64-linux-gnu/liblua5.4.a))
ifneq ($(LUA_PC),)
  LUA_CFLAGS := $(shell $(PKG) --cflags $(LUA_PC))
  ifneq ($(LUA_STATIC),)
    LUA_LIBS := $(LUA_STATIC)
  else
    LUA_LIBS := $(shell $(PKG) --libs $(LUA_PC))
  endif
else
  LUA_LIBS   := -llua
endif

ifeq ($(PLATFORM),linux)
  SYS_LIBS := -lGL -lm -lpthread -ldl -lrt -lX11
else ifeq ($(PLATFORM),macos)
  SYS_LIBS := -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo \
              -framework CoreFoundation -framework CoreAudio -framework AudioToolbox -lm -lpthread
else
  SYS_LIBS := -lopengl32 -lgdi32 -lwinmm -lole32 -lm
endif

# ---------- SoLoud (audio): se compila UNA vez como libsoloud.a, aparte del juego ----------
SOLOUD_DIR ?= third_party/soloud
ifneq ($(wildcard $(SOLOUD_DIR)/include/soloud.h),)
  SOLOUD_BACKEND ?= -DWITH_MINIAUDIO
  SOLOUD_CPP   := $(wildcard $(SOLOUD_DIR)/src/core/*.cpp $(SOLOUD_DIR)/src/audiosource/wav/*.cpp \
                             $(SOLOUD_DIR)/src/filter/*.cpp $(SOLOUD_DIR)/src/backend/miniaudio/*.cpp)
  SOLOUD_C     := $(wildcard $(SOLOUD_DIR)/src/audiosource/wav/*.c)
  SOLOUD_BUILD := $(BUILD_ROOT)/soloud-$(ISA)
  SOLOUD_LIB   := $(SOLOUD_BUILD)/libsoloud.a
  SOLOUD_OBJ   := $(patsubst %.cpp,$(SOLOUD_BUILD)/%.o,$(SOLOUD_CPP)) $(patsubst %.c,$(SOLOUD_BUILD)/%.o,$(SOLOUD_C))
  SOLOUD_INC   := -isystem $(SOLOUD_DIR)/include
  # Mismas instrucciones que el juego (así nada usa AVX/LZCNT en una CPU que no las tiene). Sin LTO: la librería se enlaza rápido.
  SOLOUD_COMMON := -O3 -DNDEBUG -pipe $(JOLT_ARCH) $(GC_FLAGS) $(SOLOUD_BACKEND) $(SOLOUD_INC)
  SOLOUD_CXXFLAGS := -std=c++17 $(SOLOUD_COMMON)
  SOLOUD_CFLAGS   := $(SOLOUD_COMMON)
endif

# ---------- Flags finales ----------
ifdef DEBUG
  OPT_FLAGS := -Og -g3 -fno-omit-frame-pointer
else
  OPT_FLAGS := -O3 -fno-math-errno
endif
ifdef SAN
  SAN_FLAGS := -fsanitize=address,undefined -fno-sanitize=vptr
endif

WARN ?= -Wall
INC_FLAGS := $(addprefix -I,$(INC_DIRS)) -isystem $(JOLT_DIR) $(RAYLIB_CFLAGS) $(LUA_CFLAGS)

CXXFLAGS := -std=c++17 -pipe $(OPT_FLAGS) $(LTO_FLAG) $(JOLT_ARCH) $(GC_FLAGS) -fno-exceptions -fno-rtti $(SAN_FLAGS) \
            $(WARN) $(JOLT_DEFS) $(INC_FLAGS) $(SOLOUD_INC) $(CXXFLAGS_EXTRA)
LDFLAGS  := $(OPT_FLAGS) $(LTO_FLAG) $(JOLT_ARCH) $(SAN_FLAGS) $(GC_LD) $(LD_FAST) -static-libstdc++ -static-libgcc $(LDFLAGS_EXTRA)
LDLIBS   := $(SOLOUD_LIB) $(JOLT_LIB) $(LUA_LIBS) $(RAYLIB_LIBS) $(SYS_LIBS)

# ---------- Ejecución (NVIDIA Optimus: usa la GPU dedicada) ----------
# PRIME=auto (defecto): solo si hay nvidia-smi Y al menos 2 GPUs. PRIME=1 fuerza, PRIME=0 desactiva.
# Variables recursivas (=): el chequeo corre únicamente cuando se usa (run/info), no en make, clean, etc.
PRIME ?= auto
PRIME_OK = $(if $(filter 1,$(PRIME)),1,$(shell command -v nvidia-smi >/dev/null 2>&1 && [ $$(ls -d /sys/class/drm/card[0-9] 2>/dev/null | wc -l) -ge 2 ] && echo 1))
RUN_ENV  = $(if $(filter linux,$(PLATFORM)),$(if $(filter-out 0,$(PRIME)),$(if $(PRIME_OK),__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia)))

# =============================================================================
#  Reglas
# =============================================================================
.PHONY: all run clean distclean jolt info help

ifeq ($(JOLT_FOUND),)
# Jolt no está compilado: primero se compila, y DESPUÉS se vuelve a invocar make para que lea sus flags reales.
all:
	@test -z "$(JOLT_TRIED)" || { echo "ERROR: tras compilar Jolt sigue sin existir $(JOLT_LIB)"; exit 1; }
	@echo ">> No se encontró libJolt.a: compilándola con ISA=$(ISA)..."
	@$(MAKE) --no-print-directory JOLT_TRIED=1 jolt
	@$(MAKE) --no-print-directory JOLT_TRIED=1 $(BIN)
$(BIN):
	@$(MAKE) --no-print-directory all
else
all: $(BIN)

# '+' deja pasar el jobserver de make: con LTO el enlazado se reparte entre los núcleos disponibles
$(BIN): $(OBJ) $(PROJ_OBJ) $(SOLOUD_LIB) $(JOLT_LIB) $(RAYLIB_LIBFILE)
	@echo "  LINK  $@"
	+@$(CXX) $(LDFLAGS) $(OBJ) $(PROJ_OBJ) -o $@ $(LDLIBS)

# Si cambia cualquier flag (modo, ISA, defines...) todo se recompila. Aquí se crean TODAS las carpetas de objetos, una sola vez.
$(OBJDIR)/.flags: FORCE
	@mkdir -p $(OBJ_DIRS)
	@echo '$(CXX) $(CXXFLAGS)' | cmp -s - $@ || echo '$(CXX) $(CXXFLAGS)' > $@

$(OBJDIR)/%.o: %.cpp $(OBJDIR)/.flags
	@echo "  CXX   $<"
	@$(CCACHE) $(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

ifneq ($(PROJ_CPP),)
$(PROJ_OBJDIR)/%.o: $(PROYECTO)/src/%.cpp $(OBJDIR)/.flags
	@mkdir -p $(dir $@)
	@echo "  CXX   $<"
	@$(CCACHE) $(CXX) $(PROJ_INC) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include $(PROJ_OBJ:.o=.d)
endif

ifdef SOLOUD_LIB
$(SOLOUD_LIB): $(SOLOUD_OBJ)
	@echo "  AR    $@"
	@rm -f $@
	@$(AR) rcs $@ $(SOLOUD_OBJ)

$(SOLOUD_BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@echo "  CXX   $<"
	@$(CCACHE) $(CXX) $(SOLOUD_CXXFLAGS) -MMD -MP -c $< -o $@

$(SOLOUD_BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(CCACHE) $(CC) $(SOLOUD_CFLAGS) -MMD -MP -c $< -o $@

-include $(SOLOUD_OBJ:.o=.d)
endif

FORCE:
-include $(DEP)
endif

# Compila raylib (estática) si falta libraylib.a. Equivale a:
#   make -C third_party/raylib/src PLATFORM=PLATFORM_DESKTOP RAYLIB_LIBTYPE=STATIC
ifneq ($(RAYLIB_LIBFILE),)
$(RAYLIB_LIBFILE):
	@echo "  BUILD raylib ($(RAYLIB_DIR)/src)"
	@$(MAKE) --no-print-directory -C $(RAYLIB_DIR)/src PLATFORM=PLATFORM_DESKTOP RAYLIB_LIBTYPE=STATIC
endif

run: all
	$(RUN_ENV) ./$(BIN)

jolt:
	@command -v cmake >/dev/null 2>&1 || { echo "Falta cmake (necesario solo para compilar Jolt)."; exit 1; }
	@test -d $(JOLT_DIR)/Build || { echo "No existe $(JOLT_DIR)/Build: descarga JoltPhysics en $(JOLT_DIR)"; exit 1; }
	cmake -S $(JOLT_DIR)/Build -B $(JOLT_BUILD) -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
	  -DTARGET_UNIT_TESTS=OFF -DTARGET_HELLO_WORLD=OFF -DTARGET_PERFORMANCE_TEST=OFF \
	  -DTARGET_SAMPLES=OFF -DTARGET_VIEWER=OFF \
	  -DCPP_RTTI_ENABLED=OFF -DCPP_EXCEPTIONS_ENABLED=OFF -DINTERPROCEDURAL_OPTIMIZATION=ON \
	  -DOBJECT_LAYER_BITS=16 -DDEBUG_RENDERER_IN_DEBUG_AND_RELEASE=$(JOLT_DR) \
	  $(JOLT_ISA_ARGS) $(JOLT_CMAKE_ARGS)
	cmake --build $(JOLT_BUILD) --target Jolt -j$(JOBS)

clean:
	rm -rf $(BUILD_ROOT)/release $(BUILD_ROOT)/debug mEngine mEngine-debug mEngine.exe mEngine-debug.exe mEditor mEditor.exe

distclean:
	rm -rf $(BUILD_ROOT) mEngine mEngine-debug mEngine.exe mEngine-debug.exe mEditor mEditor.exe

info:
	@echo "Plataforma     : $(PLATFORM) ($(UNAME_M))"
	@echo "Compilador     : $(CXX) $(if $(IS_CLANG),(clang),(gcc))"
	@echo "Modo           : $(MODE)   binario: $(BIN)   LTO: $(if $(LTO_FLAG),$(LTO_FLAG),no)"
	@echo "ISA            : $(ISA)   flags de CPU: $(JOLT_ARCH)"
	@echo "Jolt lib       : $(JOLT_LIB) $(if $(JOLT_FOUND),,[NO ENCONTRADA -> 'make jolt'])"
	@echo "Flags desde    : $(FLAGS_FROM)"
	@echo "Defines Jolt   : $(JOLT_DEFS)"
	@echo "raylib         : $(if $(RAYLIB_DIR),$(RAYLIB_DIR),$(if $(RAYLIB_PC),pkg-config,sin pkg-config: -lraylib))  $(RAYLIB_CFLAGS)"
	@echo "Lua            : $(if $(LUA_PC),pkg-config ($(LUA_PC)),sin pkg-config: -llua) $(if $(LUA_STATIC),[ESTÁTICO: $(LUA_STATIC)],)  $(LUA_CFLAGS)"
	@echo "Archivos .cpp  : $(words $(SRC))   carpetas -I: $(words $(INC_DIRS))   jobs: $(JOBS)"
	@echo "SoLoud         : $(if $(SOLOUD_LIB),$(SOLOUD_LIB) ($(words $(SOLOUD_OBJ)) archivos),no encontrado en $(SOLOUD_DIR))"
	@echo "Acelerar build : ccache: $(if $(CCACHE),$(CCACHE),no)   enlazador: $(if $(FUSE_LD),$(FUSE_LD),por defecto)   LTO: $(if $(LTO_FLAG),sí (LTO=0 para build rápido),no)"
	@echo "Ejecutar con   : $(if $(RUN_ENV),$(RUN_ENV),(entorno normal))"

help:
	@sed -n '2,30p' Makefile | sed 's/^# \{0,1\}//'

# ---------- Editor de niveles: make editor ----------
NIVEL ?=
EDITOR_SRC := $(firstword $(wildcard editor/leveled.cpp leveled.cpp) editor/leveled.cpp)

leveled: $(EDITOR_SRC) $(wildcard $(dir $(EDITOR_SRC))pico.h) $(RAYLIB_LIBFILE)
	$(CXX) -std=c++17 -O2 -Wall $(RAYLIB_CFLAGS) $< -o $@ $(RAYLIB_LIBS) $(SYS_LIBS)

.PHONY: editor
editor: medit

# ---------- Editor completo (ImGui): make medit ----------
IMGUI_DIR    ?= third_party/imgui-docking
RLIMGUI_DIR  ?= third_party/rlImGui
IMGUIZMO_DIR ?= third_party/ImGuizmo/src
TEXTEDIT_DIR ?= third_party/TextEditGoossens
MEDIT_DIR    := $(dir $(EDITOR_SRC))
MEDIT_SRC    := $(MEDIT_DIR)editor.cpp \
                $(addprefix $(IMGUI_DIR)/,imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp misc/cpp/imgui_stdlib.cpp) \
                $(RLIMGUI_DIR)/rlImGui.cpp $(IMGUIZMO_DIR)/ImGuizmo.cpp $(TEXTEDIT_DIR)/TextEditor.cpp
MEDIT_INC    := $(addprefix -I,$(IMGUI_DIR) $(RLIMGUI_DIR) $(IMGUIZMO_DIR) $(TEXTEDIT_DIR)) \
                $(addprefix -I,$(dir $(firstword $(call rwildcard,engine,%ObjGuard.h))))

mEditor$(EXE): $(MEDIT_SRC) $(wildcard $(addprefix $(MEDIT_DIR),core.h extra.h retro.h screen.h pixelfont.h)) $(RAYLIB_LIBFILE)
	@echo "  BUILD $@"
	@$(CXX) -std=c++17 -O2 -Wall $(MEDIT_INC) $(RAYLIB_CFLAGS) $(MEDIT_SRC) -o $@ -static-libstdc++ -static-libgcc $(RAYLIB_LIBS) $(SYS_LIBS) -lutil

.PHONY: medit
medit: mEditor$(EXE)
	$(RUN_ENV) ./mEditor$(EXE)

# ---------- Dependencias: make deps (descarga solo lo que falte en third_party/) ----------
# $(call clonar,carpeta,archivo que prueba que ya está,url y opciones)
clonar = @if [ -e "$(2)" ]; then echo "  OK     $(1)"; else echo "  CLONE  $(1)"; git clone --depth 1 $(3) "$(1)"; fi
# Las librerías son submódulos: si faltan, se traen en la versión que fija el repo.
submodulo = @[ -e "$(2)" ] || git submodule update --init --recursive -- "$(1)" 2>/dev/null || true
.PHONY: deps
deps:
	$(call submodulo,third_party/raylib,third_party/raylib/src/raylib.h)
	$(call submodulo,$(JOLT_DIR),$(JOLT_DIR)/Build/CMakeLists.txt)
	$(call submodulo,$(SOLOUD_DIR),$(SOLOUD_DIR)/include/soloud.h)
	$(call submodulo,$(IMGUI_DIR),$(IMGUI_DIR)/imgui.cpp)
	$(call submodulo,$(RLIMGUI_DIR),$(RLIMGUI_DIR)/rlImGui.cpp)
	$(call submodulo,$(patsubst %/src,%,$(IMGUIZMO_DIR)),$(IMGUIZMO_DIR)/ImGuizmo.cpp)
	$(call submodulo,$(TEXTEDIT_DIR),$(TEXTEDIT_DIR)/TextEditor.cpp)
	$(call clonar,third_party/raylib,third_party/raylib/src/raylib.h,https://github.com/raysan5/raylib.git)
	$(call clonar,$(JOLT_DIR),$(JOLT_DIR)/Build/CMakeLists.txt,https://github.com/jrouwe/JoltPhysics.git)
	$(call clonar,$(SOLOUD_DIR),$(SOLOUD_DIR)/include/soloud.h,https://github.com/jarikomppa/soloud.git)
	$(call clonar,$(IMGUI_DIR),$(IMGUI_DIR)/imgui.cpp,-b docking https://github.com/ocornut/imgui.git)
	$(call clonar,$(RLIMGUI_DIR),$(RLIMGUI_DIR)/rlImGui.cpp,https://github.com/raylib-extras/rlImGui.git)
	$(call clonar,$(patsubst %/src,%,$(IMGUIZMO_DIR)),$(IMGUIZMO_DIR)/ImGuizmo.cpp,https://github.com/CedricGuillemet/ImGuizmo.git)
	$(call clonar,$(TEXTEDIT_DIR),$(TEXTEDIT_DIR)/TextEditor.cpp,https://github.com/goossens/ImGuiColorTextEdit.git)
