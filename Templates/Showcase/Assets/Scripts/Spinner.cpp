// =============================================================================
//  Spinner.cpp  -  Example script: rotates its brick and bobs it up and down.
//
//  A script is a Component written in C++.  Save the file and the editor
//  recompiles it automatically; then use Add Component > Scripts > Spinner.
//  This file is self-contained: it only needs Engine.h.
// =============================================================================
#include "Engine.h"
#include <cmath>
using namespace BE;

class Spinner : public Component {
    BRICK_COMPONENT(Spinner)
public:
    // Fields listed in Reflect() appear in the Inspector and are saved in the scene.
    vec3  degreesPerSecond { 0.0f, 90.0f, 0.0f };
    float bobHeight = 0.25f;
    float bobSpeed = 2.0f;

    void Reflect(Reflector& r) override {
        r.Field("Degrees Per Second", degreesPerSecond);
        r.Field("Bob Height", bobHeight, Range(0.0f, 2.0f));
        r.Field("Bob Speed", bobSpeed);
    }

    void Start() override {
        m_startY = transform().position.y;
        Log::Info("Spinner started on '%s'", GetBrick()->name.c_str());
        // printf / std::cout work too: they show up in the Logs panel as Info,
        // std::cerr as Error.
    }

    void Update(float dt) override {
        transform().rotation += degreesPerSecond * dt;
        m_time += dt;
        transform().position.y = m_startY + std::sin(m_time * bobSpeed) * bobHeight;
    }

private:
    float m_startY = 0.0f;   // not in Reflect(), so not shown or saved
    float m_time = 0.0f;
};

REGISTER_COMPONENT(Spinner, "Scripts/Spinner")
