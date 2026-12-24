#include "Graphics/JointTexture.h"
#include "Graphics/Shader.h"
#include "Graphics/GL.h"
#include <algorithm>

namespace BE {

JointTexture::~JointTexture() { if (m_texture) glDeleteTextures(1, &m_texture); }

void JointTexture::Upload(const std::vector<mat4>& matrices)
{
    int rows = std::max(1, (int)matrices.size());
    if (!m_texture) glGenTextures(1, &m_texture);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    if (rows != m_rows) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, rows, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_rows = rows;
    }
    if (!matrices.empty())   // glm stores matrices column by column = exactly one texture row
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 4, (GLsizei)matrices.size(), GL_RGBA, GL_FLOAT, matrices.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

void JointTexture::Bind(Shader* shader) const
{
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    shader->SetInt("be_JointTexture", 0);
    shader->SetInt("be_JointCount", m_rows);
}

} // namespace BE
