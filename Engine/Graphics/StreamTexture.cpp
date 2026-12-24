#include "Graphics/StreamTexture.h"
#include "Core/Files.h"
#include "Graphics/GL.h"
#include "Core/JsonReflect.h"
#include "Core/Log.h"
#include <sstream>
#include <fstream>
#include <algorithm>

namespace BE {

bool StreamTexture::ReadFile(const std::string& file)
{
    std::string fText_;   // the game archive first (built games), then the disk
    bool fFound_ = Files::ReadAll(file, fText_);
    std::istringstream f(fText_);
    if (!fFound_) { Log::Error("Stream Texture not found: %s", file.c_str()); return false; }
    try {
        Json j = Json::parse(f);
        width  = std::clamp(j.value("width", 512), 1, 8192);
        height = std::clamp(j.value("height", 512), 1, 8192);
        frameRate = std::clamp(j.value("frameRate", 0.0f), 0.0f, 1000.0f);   // missing in older files = every frame
    } catch (const std::exception& e) {
        Log::Error("%s is not valid JSON: %s", file.c_str(), e.what());
        return false;
    }
    std::error_code ec;
    m_fileTime = std::filesystem::last_write_time(file, ec);
    return true;
}

bool StreamTexture::ReloadSettings()
{
    if (!ReadFile(path)) return false;
    lastStreamTime = -1e9;   // a new frame rate starts right away
    return true;
}

bool StreamTexture::FileChanged() const
{
    std::error_code ec;
    auto t = std::filesystem::last_write_time(path, ec);
    return !ec && t != m_fileTime;
}

bool StreamTexture::Load(const std::string& file)
{
    path = file;
    if (!ReadFile(file)) return false;
    // start with a blank (black) image so materials can use it right away.
    // Often loaded in the middle of drawing (a material asks for it): keep that drawing's target.
    GLint prevFbo = 0, prevViewport[4];
    GLfloat prevClear[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, prevClear);
    for (Framebuffer& fb : m_buffers) {
        fb.Resize(width, height);
        fb.Bind();
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    glClearColor(prevClear[0], prevClear[1], prevClear[2], prevClear[3]);
    return true;
}

void StreamTexture::Bind(int unit) const
{
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, ColorTexture());
}

Framebuffer& StreamTexture::BeginStream(int w, int h)
{
    Framebuffer& back = m_buffers[1 - m_front];
    back.Resize(w > 0 ? w : width, h > 0 ? h : height);
    back.Bind();
    return back;
}

void StreamTexture::EndStream() { m_front = 1 - m_front; }

void StreamTexture::UploadFrame(const unsigned char* rgba, int w, int h)
{
    Framebuffer& back = m_buffers[1 - m_front];
    back.Resize(w, h);
    glBindTexture(GL_TEXTURE_2D, back.ColorTexture());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);
    EndStream();
}

bool StreamTexture::CreateStreamFile(const std::string& file, int w, int h, float fps)
{
    Json j;
    j["format"] = "StreamTexture";
    j["version"] = 1;
    j["width"] = w;
    j["height"] = h;
    j["frameRate"] = (double)fps;   // stored as a decimal number so the Inspector shows a float field
    j["notes"] = "Set a Camera's 'Stream To' to this file, then use it in any Material texture slot. "
                 "frameRate = pictures per second a camera streams at (0 = every frame). "
                 "A video or GIF playing into it always uses its own frame rate.";
    return Files::WriteAtomic(file, j.dump(2) + "\n");
}

} // namespace BE
