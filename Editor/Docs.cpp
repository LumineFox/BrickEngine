// Docs.cpp - the documentation (docs/index.html) built into the editor, opened in the web browser.
// The Makefile hands this file the page (BRICK_DOCS_HTML) and it's included byte for byte, like the
// new-project template - so the docs always match the editor that shows them, and need no download.
// OpenDocumentation writes it to the user folder, then opens that file with the default web browser.
#include "Docs.h"
#include "Platform/Platform.h"
#include "Core/Files.h"
#include "Core/Log.h"
#include "Core/Version.h"
#include "Project/Project.h"
#include <filesystem>
#include <fstream>

#if defined(BRICK_DOCS_HTML)
#if defined(_WIN32)
#define BRICK_DOCS_SECTION ".section .rdata,\"dr\"\n"
#define BRICK_DOCS_TYPE(sym) ""
#else
#define BRICK_DOCS_SECTION ".section .rodata\n"
#define BRICK_DOCS_TYPE(sym) ".type " sym ", @object\n"
#endif
__asm__(BRICK_DOCS_SECTION
        ".balign 16\n"
        ".global brick_docs_html_begin\n"
        BRICK_DOCS_TYPE("brick_docs_html_begin")
        "brick_docs_html_begin:\n"
        ".incbin \"" BRICK_DOCS_HTML "\"\n"
        ".global brick_docs_html_end\n"
        BRICK_DOCS_TYPE("brick_docs_html_end")
        "brick_docs_html_end:\n"
        ".byte 0\n"
        ".text\n");
extern "C" const char brick_docs_html_begin[];
extern "C" const char brick_docs_html_end[];
#endif

namespace BE {
namespace fs = std::filesystem;

bool OpenDocumentation(std::string& error)
{
    std::string page;
#if defined(BRICK_DOCS_HTML)
    page.assign(brick_docs_html_begin, (size_t)(brick_docs_html_end - brick_docs_html_begin));
#else
    // built without the page inside (by hand / another build): the engine folder's copy
    if (!Files::ReadAll(Project::EngineDirectory() + "/docs/index.html", page)) {
        error = "the documentation isn't built into this editor and docs/index.html isn't in the engine folder";
        return false;
    }
#endif
    // a new file every time (the page doesn't change while the editor runs, but a newer editor writes its own)
    std::error_code ec;
    fs::path dir = fs::path(Platform::UserConfigDirectory()) / "Docs";
    fs::create_directories(dir, ec);
    fs::path file = dir / ("BrickEngine-Docs-" BRICK_ENGINE_VERSION ".html");
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out.write(page.data(), (std::streamsize)page.size());
        if (!out) { error = "couldn't write " + file.string(); return false; }
    }
    Platform::OpenExternally(file.string());
    Log::Info("Opened the documentation in your web browser (%s)", file.string().c_str());
    return true;
}

} // namespace BE
