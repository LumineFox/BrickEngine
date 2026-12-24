# =============================================================================
#  Project.mk  -  Builds a PROJECT's C++ code (the editor runs this for you).
#
#    Plugins/**/*.cpp  ->  tmp/Build/Plugins.so       (Linux)   Plugins.dll     (Windows)
#    Assets/**/*.cpp   ->  tmp/Build/GameScripts.so   (Linux)   GameScripts.dll (Windows)
#
#  Run it by hand from inside a project folder if you like:
#    make -f /path/to/Gameengine/Tools/Project.mk ENGINE_DIR=/path/to/Gameengine
#
#  Only changed files are recompiled (object files live in tmp/Obj).
#  Windows: run from the MSYS2 "MinGW x64" shell (needs g++, mingw32-make, sh).
# =============================================================================

ifndef ENGINE_DIR
$(error ENGINE_DIR is not set - point it at the Gameengine folder)
endif

CXX         ?= g++
CONFIG      ?= Debug
EXTRA_FLAGS ?=
# TARGET=windows: Windows DLLs (from Linux: pass CXX=x86_64-w64-mingw32-g++-posix). TARGET=linux: Linux .so files.
# TARGET=android: libPlugins.so for an APK - the Plugins AND the scripts in one library (see below) - CXX = the NDK's clang++ --target=<abi>30,
# ENGINE_LIBDIR = the folder with that ABI's libBrickEngine.so (build/android/<abi>, made by Tools/Android.mk).
TARGET      ?= native
LIB_PREFIX  :=

BUILD := tmp/Build
OBJ   := tmp/Obj

# ---- Platform differences -----------------------------------------------------
ifeq ($(TARGET),windows)
    WINDOWS := 1
else ifeq ($(TARGET),linux)
    WINDOWS :=
else ifeq ($(TARGET),android)
    WINDOWS :=
    ANDROID := 1
else ifeq ($(OS),Windows_NT)
    WINDOWS := 1
endif
# Plugins/scripts call engine functions that live in the player / editor .exe: they link against an import
# library naming that .exe. The editor's own one by default; the Build window makes one for a game's .exe name.
ENGINE_IMPLIB ?= $(ENGINE_DIR)/build/libBrickEditor.a
ifeq ($(WINDOWS),1)
    LIB_EXT       := .dll
    PIC           :=
    UNIQUE        :=
    ENGINE_LINK   := "$(ENGINE_IMPLIB)"
    PLUGINS_IMPLIB = -Wl,--out-implib,$(BUILD)/libPlugins.dll.a
    SCRIPTS_LINK  := -L$(BUILD) -lPlugins
else ifeq ($(ANDROID),1)
    # Android loads an app's libraries by file name from the APK; libPlugins.so names libBrickEngine.so. 16 KB pages
    # for newer phones. Plugins + scripts are ONE library here: Android's loader lets each library keep its own copy of
    # a class's type info (e.g. DynamicBone's when a script adds one), and then the Plugins wouldn't recognise objects
    # the scripts made (balls added by a script never fell). There's no script hot reload on a phone anyway.
    LIB_EXT       := .so
    LIB_PREFIX    := lib
    PIC           := -fPIC
    UNIQUE        :=
    ENGINE_LINK   := -L"$(ENGINE_LIBDIR)" -lBrickEngine -Wl,-z,max-page-size=16384
    PLUGINS_IMPLIB =
    SCRIPTS_LINK  := -L$(BUILD) -lPlugins
else
    LIB_EXT       := .so
    PIC           := -fPIC
    # lets dlclose() really unload the library during hot reload
    UNIQUE        := -fno-gnu-unique
    # engine symbols are resolved from the running editor when the .so is loaded
    ENGINE_LINK   :=
    PLUGINS_IMPLIB =
    SCRIPTS_LINK  :=
endif

ifeq ($(CONFIG),Release)
    OPT := -O2 -DNDEBUG
else
    OPT := -O0 -g
endif

# Same hardening as the editor (see the engine Makefile): memory bugs in project code crash cleanly
# with a crash report instead of quietly corrupting things. (By hand: make ... HARDEN=0 builds without.)
HARDEN ?= 1
ifeq ($(HARDEN),1)
    HARDEN_FLAGS := -fstack-protector-strong -fstack-clash-protection -D_GLIBCXX_ASSERTIONS
    ifneq ($(filter x86_64% i%86 amd64%,$(shell $(CXX) -dumpmachine)),)
        HARDEN_FLAGS += -fcf-protection
    endif
    ifeq ($(CONFIG),Release)
        HARDEN_FLAGS += -D_FORTIFY_SOURCE=2
    endif
    ifeq ($(WINDOWS),1)
        HARDEN_LDFLAGS := -fstack-protector-strong -Wl,--dynamicbase -Wl,--nxcompat -Wl,--high-entropy-va
    else
        HARDEN_LDFLAGS := -fstack-protector-strong -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack
    endif
endif

CXXFLAGS := -std=c++17 $(OPT) $(PIC) $(UNIQUE) $(HARDEN_FLAGS) -MMD -MP \
            -I"$(ENGINE_DIR)/Engine" -I"$(ENGINE_DIR)/ThirdParty" -I"$(ENGINE_DIR)/ThirdParty/glm" \
            $(if $(filter 1,$(WINDOWS)),-D_WIN32_WINNT=0x0A00) -IPlugins -IAssets $(EXTRA_FLAGS)

# Recursive wildcard (works without the `find` command, so also on Windows)
rwildcard = $(foreach d,$(wildcard $(1:=/*)),$(call rwildcard,$d,$2) $(filter $(subst *,%,$2),$d))

PLUGIN_SRCS := $(call rwildcard,Plugins,*.cpp)
SCRIPT_SRCS := $(call rwildcard,Assets,*.cpp)
PLUGIN_OBJS := $(PLUGIN_SRCS:%.cpp=$(OBJ)/%.o)
SCRIPT_OBJS := $(SCRIPT_SRCS:%.cpp=$(OBJ)/%.o)

PLUGINS_LIB := $(BUILD)/$(LIB_PREFIX)Plugins$(LIB_EXT)
SCRIPTS_LIB := $(BUILD)/$(LIB_PREFIX)GameScripts$(LIB_EXT)

.PHONY: all plugins scripts clean
all: plugins scripts

plugins: $(PLUGINS_LIB)

ifeq ($(ANDROID),1)
scripts:
	@rm -f $(SCRIPTS_LIB)
else ifeq ($(strip $(SCRIPT_SRCS)),)
scripts:
	@rm -f $(SCRIPTS_LIB)
	@echo "No scripts in Assets/ - skipping GameScripts"
else
scripts: $(SCRIPTS_LIB)
endif

ifeq ($(ANDROID),1)
PLUGIN_OBJS += $(SCRIPT_OBJS)
endif

$(PLUGINS_LIB): $(PLUGIN_OBJS)
	@mkdir -p $(BUILD)
	$(CXX) -shared -o $@ $(PLUGIN_OBJS) $(HARDEN_LDFLAGS) $(ENGINE_LINK) $(PLUGINS_IMPLIB)
	@echo "Built $@"

$(SCRIPTS_LIB): $(SCRIPT_OBJS) $(PLUGINS_LIB)
	@mkdir -p $(BUILD)
	$(CXX) -shared -o $@ $(SCRIPT_OBJS) $(HARDEN_LDFLAGS) $(ENGINE_LINK) $(SCRIPTS_LINK)
	@echo "Built $@"

$(OBJ)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf $(OBJ) $(BUILD)

-include $(PLUGIN_OBJS:.o=.d) $(SCRIPT_OBJS:.o=.d)
