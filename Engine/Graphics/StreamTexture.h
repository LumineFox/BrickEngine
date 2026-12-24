// =============================================================================
//  StreamTexture.h  -  ".stex" files: a texture that a Camera streams into.
//
//  1. Project window > Create > Stream Texture  ->  Assets/Monitor.stex
//  2. On a Camera: set "Stream To" = Monitor.stex  (that camera now renders
//     into the file instead of the Game view, at its own Resolution / FPS)
//  3. In any Material texture slot: pick Monitor.stex -> it shows live video.
//
//  The file itself is tiny JSON with the default size and frame rate:
//      { "format": "StreamTexture", "version": 1, "width": 512, "height": 512, "frameRate": 0 }
//
//  frameRate = pictures per second a camera streams into it (0 = every frame).
//  A camera's own Frame Rate, when it isn't 0, wins over the file's.
//  An Animated Texture (video / GIF) ignores it: it always plays at the
//  video's / GIF's own frame rate.
//
//  Two images are kept and swapped each update, so a screen can even show the
//  camera that is looking at it without glitches (you see the previous frame).
// =============================================================================
#pragma once
#include "Graphics/Framebuffer.h"
#include <string>
#include <filesystem>

namespace BE {

class StreamTexture {
public:
    bool Load(const std::string& path);
    bool ReloadSettings();                      // re-read width / height / frameRate (keeps the current image)
    bool FileChanged() const;                   // the .stex was edited since it was read
    void Bind(int unit) const;                  // the latest finished image
    unsigned int ColorTexture() const { return m_buffers[m_front].ColorTexture(); }

    Framebuffer& BeginStream(int width, int height);   // render target for the camera
    void EndStream();                                  // makes the new image visible
    // Animated Texture (videos, GIFs): put an RGBA image (bottom row first) in, and show it
    void UploadFrame(const unsigned char* rgba, int width, int height);

    std::string path;
    int    width = 512, height = 512;           // default size from the file
    float  frameRate = 0.0f;                    // camera streaming: pictures per second, 0 = every frame
    double lastStreamTime = -1e9;               // for the FPS limit

    static bool CreateStreamFile(const std::string& path, int width = 512, int height = 512, float frameRate = 0.0f);

private:
    bool ReadFile(const std::string& file);    // fills width / height / frameRate
    Framebuffer m_buffers[2];
    int m_front = 0;
    std::filesystem::file_time_type m_fileTime {};
};

} // namespace BE
