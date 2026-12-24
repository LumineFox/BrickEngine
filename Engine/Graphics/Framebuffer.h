// Framebuffer.h - an off-screen image we render the Scene / Game view into.
#pragma once

namespace BE {

class Framebuffer {
public:
    ~Framebuffer();
    void Resize(int width, int height);   // (re)creates the textures when the size changes
    void Bind() const;
    static void BindDefault(int windowWidth, int windowHeight);

    unsigned int ColorTexture() const { return m_color; }
    unsigned int DepthTexture() const { return m_depth; }   // readable by post-processing (0..1 depth)
    unsigned int Handle() const       { return m_fbo; }
    int Width()  const { return m_width; }
    int Height() const { return m_height; }

private:
    void Release();
    unsigned int m_fbo = 0, m_color = 0, m_depth = 0;
    int m_width = 0, m_height = 0;
};

} // namespace BE
