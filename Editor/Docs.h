// Docs.h - the engine's documentation, built into the editor and shown in the web browser.
#pragma once
#include <string>

namespace BE {

// Writes the documentation page to the user folder (BrickEngine/Docs/BrickEngine-Docs-<version>.html)
// and opens it with the default web browser. False (+ error) if it couldn't.
bool OpenDocumentation(std::string& error);

} // namespace BE
