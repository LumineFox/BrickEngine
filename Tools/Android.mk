# =============================================================================
#  Android.mk  -  Builds the engine for Android: build/android/<abi>/libBrickEngine.so (+ libc++_shared.so),
#  the game player an Android game's APK carries. The Build window runs it the first time you build an
#  Android game; by hand:
#
#      make -f Tools/Android.mk NDK=/path/to/android-ndk ABI=arm64-v8a      (phones)
#      make -f Tools/Android.mk NDK=/path/to/android-ndk ABI=x86_64         (the emulator, some tablets)
#
#  NDK: Google's Android NDK - the Build window downloads it for you after you've accepted its license.
#  Needs Android 11 (API 30) or newer and Vulkan; GLFW's part is played by Engine/Platform/Android/AndroidGlfw.cpp.
#  Also builds the shader compiler (glslang 15.4.0, from ThirdParty/glslang/src) as build/android/<abi>/libbrick_glslang.so.
#  Kept apart from the main Makefile so the Linux / Windows builds stay exactly as they are.
# =============================================================================
ifndef NDK
$(error NDK is not set - point it at the Android NDK folder)
endif
ABI    ?= arm64-v8a
API    ?= 30
CONFIG ?= Release

ifeq ($(ABI),arm64-v8a)
    TRIPLE := aarch64-linux-android
else ifeq ($(ABI),x86_64)
    TRIPLE := x86_64-linux-android
else
    $(error ABI must be arm64-v8a or x86_64)
endif
ifeq ($(OS),Windows_NT)
    HOST := windows-x86_64
    EXE  := .exe
else
    HOST := linux-x86_64
    EXE  :=
endif
TC  := $(NDK)/toolchains/llvm/prebuilt/$(HOST)
CXX := "$(TC)/bin/clang++$(EXE)" --target=$(TRIPLE)$(API)
CC  := "$(TC)/bin/clang$(EXE)" --target=$(TRIPLE)$(API)
GLUE := $(NDK)/sources/android/native_app_glue

OUT := build/android/$(ABI)
OBJ := $(OUT)/obj/$(CONFIG)
LIB := $(OUT)/libBrickEngine.so

# ---- sources: the engine and the player (the editor program in game mode), with the Android platform ----
SRCS := $(filter-out Engine/Project/EmbeddedTemplate.cpp, \
          $(wildcard Engine/Core/*.cpp Engine/Scene/*.cpp Engine/Graphics/*.cpp Engine/Rendering/*.cpp \
                     Engine/Project/*.cpp Engine/Platform/*.cpp Engine/Scripting/*.cpp Engine/Audio/*.cpp \
                     Engine/Media/*.cpp Engine/Animation/*.cpp Engine/XR/*.cpp Engine/Platform/Android/*.cpp \
                     Editor/*.cpp Editor/Panels/*.cpp Editor/Android/*.cpp)) \
        ThirdParty/imgui/imgui.cpp ThirdParty/imgui/imgui_draw.cpp ThirdParty/imgui/imgui_tables.cpp \
        ThirdParty/imgui/imgui_widgets.cpp ThirdParty/imgui/imgui_demo.cpp ThirdParty/imgui/misc/cpp/imgui_stdlib.cpp \
        ThirdParty/imgui/backends/imgui_impl_glfw.cpp ThirdParty/imgui/backends/imgui_impl_opengl3.cpp \
        ThirdParty/ImGuizmo/ImGuizmo.cpp
C_SRCS := ThirdParty/ufbx/ufbx.c $(filter-out ThirdParty/lua/src/lua.c ThirdParty/lua/src/luac.c,$(wildcard ThirdParty/lua/src/*.c))
OBJS := $(SRCS:%.cpp=$(OBJ)/%.o) $(C_SRCS:%.c=$(OBJ)/%.o) $(OBJ)/glue/android_native_app_glue.o

ifeq ($(CONFIG),Release)
    OPT := -O2 -DNDEBUG
else
    OPT := -O0 -g
endif
DEFS  := -DLUA_USE_LINUX -DIMGUI_IMPL_GLFW_DISABLE_X11 -DIMGUI_IMPL_GLFW_DISABLE_WAYLAND -DGLFW_INCLUDE_NONE
INCS  := -IEngine -IEditor -IThirdParty -IThirdParty/glm -IThirdParty/imgui -IThirdParty/imgui/backends \
         -IThirdParty/ImGuizmo -IThirdParty/glfw/include -I"$(GLUE)"
CXXFLAGS := -std=c++17 $(OPT) -fPIC -Wall -Wformat -Werror=format-security -fstack-protector-strong -MMD -MP $(DEFS) $(INCS)
CFLAGS   := $(OPT) -fPIC -MMD -MP $(DEFS) $(INCS)
# 16 KB pages: Android 15+ phones may use them (Google Play requires it)
LDFLAGS  := -shared -Wl,-soname,libBrickEngine.so -Wl,-z,max-page-size=16384 -Wl,-z,relro -Wl,-z,now \
            -u ANativeActivity_onCreate -fstack-protector-strong
LDLIBS   := -landroid -llog -laaudio -lmediandk -lm -ldl

STL := $(TC)/sysroot/usr/lib/$(TRIPLE)/libc++_shared.so

# ---- the shader compiler: glslang's C API (GLSL -> SPIR-V), as on the PC; compiled once per phone type ----
GL     := ThirdParty/glslang/src
GL_OBJ := $(OUT)/obj/glslang
GL_SRCS := $(wildcard $(GL)/glslang/CInterface/*.cpp $(GL)/glslang/GenericCodeGen/*.cpp \
             $(GL)/glslang/MachineIndependent/*.cpp $(GL)/glslang/MachineIndependent/preprocessor/*.cpp \
             $(GL)/glslang/ResourceLimits/*.cpp $(GL)/SPIRV/*.cpp $(GL)/SPIRV/CInterface/*.cpp) \
           $(GL)/glslang/OSDependent/Unix/ossource.cpp
GL_OBJS := $(GL_SRCS:$(GL)/%.cpp=$(GL_OBJ)/%.o)
GL_FLAGS := -std=c++17 -O2 -DNDEBUG -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -fno-rtti -fno-exceptions -w -MMD -MP \
            -DENABLE_OPT=0 -DENABLE_SPIRV -DGLSLANG_OSINCLUDE_UNIX -DGLSLANG_IS_SHARED_LIBRARY -DGLSLANG_EXPORTING \
            -I$(GL) -I$(GL)/include

# ---- the OpenXR loader (VR games with Include VR Libraries): make -f Tools/Android.mk ... openxr ----
#      Khronos' loader from ThirdParty/openxr/src (as on the PC: ThirdParty/openxr/build.sh); it finds the
#      headset's runtime (Meta Quest: the system runtime) through Android's runtime broker.
XR     := ThirdParty/openxr/src
XR_OBJ := $(OUT)/obj/openxr
XR_SRCS := $(addprefix $(XR)/,loader/api_layer_interface.cpp loader/loader_core.cpp loader/loader_init_data.cpp \
             loader/loader_instance.cpp loader/loader_logger.cpp loader/loader_logger_recorders.cpp loader/loader_properties.cpp \
             loader/manifest_file.cpp loader/runtime_interface.cpp loader/xr_generated_loader.cpp loader/android_utilities.cpp \
             common/filesystem_utils.cpp common/object_info.cpp external/jnipp/jnipp.cpp \
             external/jsoncpp/src/lib_json/json_reader.cpp external/jsoncpp/src/lib_json/json_value.cpp \
             external/jsoncpp/src/lib_json/json_writer.cpp) $(wildcard $(XR)/external/android-jni-wrappers/wrap/*.cpp)
XR_OBJS := $(XR_SRCS:$(XR)/%.cpp=$(XR_OBJ)/%.o) $(XR_OBJ)/dispatch.o
XR_FLAGS := -O2 -DNDEBUG -fPIC -fvisibility=hidden -w -MMD -MP -DXR_OS_ANDROID -DXR_USE_PLATFORM_ANDROID \
            -IThirdParty/openxr/include -I$(XR) -I$(XR)/common -I$(XR)/loader -I$(XR)/external/jsoncpp/include \
            -I$(XR)/external/jnipp -I$(XR)/external/android-jni-wrappers

.PHONY: openxr
openxr: $(OUT)/libopenxr_loader.so

$(OUT)/libopenxr_loader.so: $(XR_OBJS)
	@mkdir -p $(OUT)
	$(CXX) -shared -o $@ $(XR_OBJS) -Wl,--version-script=$(XR)/loader/openxr-loader.map -Wl,-soname,libopenxr_loader.so \
	    -Wl,-z,max-page-size=16384 -Wl,-z,relro -Wl,-z,now -s -landroid -llog -ldl

$(XR_OBJ)/%.o: $(XR)/%.cpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 $(XR_FLAGS) -c $< -o $@

$(XR_OBJ)/dispatch.o: $(XR)/xr_generated_dispatch_table_core.c
	@mkdir -p $(@D)
	$(CC) $(XR_FLAGS) -c $< -o $@

.PHONY: all clean
all: $(LIB) $(OUT)/libc++_shared.so $(OUT)/libbrick_glslang.so
	@echo "Built $(LIB) ($(ABI))"

$(LIB): $(OBJS)
	@mkdir -p $(OUT)
	$(CXX) -o $@ $(OBJS) $(LDFLAGS) $(LDLIBS)

# (files from the NDK aren't listed as prerequisites: its folder may have spaces in it, which make can't take)
$(OUT)/libc++_shared.so:
	@mkdir -p $(OUT)
	cp "$(STL)" $@

$(OUT)/libbrick_glslang.so: $(GL_OBJS)
	@mkdir -p $(OUT)
	@echo '{ global: glslang_*; local: *; };' > $(OUT)/glslang.map
	$(CXX) -shared -o $@ $(GL_OBJS) -Wl,--version-script=$(OUT)/glslang.map -Wl,-soname,libbrick_glslang.so \
	    -Wl,-z,max-page-size=16384 -Wl,-z,relro -Wl,-z,now -s -lm

$(GL_OBJ)/%.o: $(GL)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(GL_FLAGS) -c $< -o $@

# the player's main() becomes BrickEngineMain(), started by android_main (Engine/Platform/Android/AndroidMain.cpp)
$(OBJ)/Editor/main.o: CXXFLAGS += -Dmain=BrickEngineMain

# ImGui's OpenGL backend would pick OpenGL ES on Android: the editor UI is drawn through the engine's
# Vulkan-backed OpenGL table instead (as with Vulkan on the PC), so it's compiled as on the desktop
$(OBJ)/ThirdParty/imgui/backends/imgui_impl_opengl3.o: TPFLAGS := -U__ANDROID__

$(OBJ)/ThirdParty/%.o: ThirdParty/%.cpp
	@mkdir -p $(@D)
	$(CXX) -std=c++17 $(OPT) -fPIC -MMD -MP $(DEFS) $(INCS) $(TPFLAGS) -c $< -o $@

$(OBJ)/ThirdParty/%.o: ThirdParty/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -O2 -w -c $< -o $@

$(OBJ)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ)/glue/android_native_app_glue.o:
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -w -c "$(GLUE)/android_native_app_glue.c" -o $@

clean:
	rm -rf $(OUT)

-include $(OBJS:.o=.d) $(GL_OBJS:.o=.d)
