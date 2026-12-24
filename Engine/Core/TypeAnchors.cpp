// TypeAnchors.cpp - the out-of-line destructors of the engine's base classes that game code (Plugins, scripts)
// builds on. A class whose virtual functions are all inline gets its type info copied into every library that
// uses it. On Linux and Windows that's harmless (the editor/player program's copy wins), but on Android the
// engine is a library loaded on its own, so the engine and the game's code would each use their own copy -
// and the engine's dynamic_cast (e.g. "is this component a camera?") would fail for components made by the
// game's code. Defining the destructor here puts the one and only type info in the engine.
#include "Scene/Component.h"
#include "Scene/Scene.h"
#include "Core/Reflect.h"
#include "Core/JsonReflect.h"
#include "Animation/AnimatorController.h"
#include "Graphics/GraphicsDevice.h"
#include "Audio/Audio.h"

namespace BE {

Component::~Component() = default;
SceneSystem::~SceneSystem() = default;
Reflector::~Reflector() = default;
JsonWriter::~JsonWriter() = default;
JsonReader::~JsonReader() = default;
IAnimatorRuntimeSource::~IAnimatorRuntimeSource() = default;
GraphicsDevice::~GraphicsDevice() = default;
AudioStream::~AudioStream() = default;

} // namespace BE
