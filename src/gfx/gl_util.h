#pragma once
// Narzedzia GL renderera G1: ladowanie shaderow z plikow (z #include i #define), programy, tekstury, FBO.
#include "gfx/gl.h"
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

namespace gfx::glu {

// Katalog shaderow: ./shaders, ../shaders, <exe>/../shaders, <exe>/shaders
const std::string& shaderDir();

// Program z plikow VS/FS (wzgledem shaderDir) i definicji "A B=1 C". Zwraca 0 przy bledzie (log w errLog).
GLuint buildProgram(const std::string& vs, const std::string& fs, const std::string& defines, std::string& errLog);

struct Program {
    GLuint id = 0;
    std::string vs, fs, defines;
    mutable std::unordered_map<std::string, GLint> locs;
    GLint loc(const char* name) const;
    void set1f(const char* n, float v) const { glProgramUniform1f(id, loc(n), v); }
    void set1i(const char* n, int v) const { glProgramUniform1i(id, loc(n), v); }
    void set2f(const char* n, float a, float b) const { glProgramUniform2f(id, loc(n), a, b); }
    void set4f(const char* n, const glm::vec4& v) const { glProgramUniform4f(id, loc(n), v.x, v.y, v.z, v.w); }
    void setMat4(const char* n, const glm::mat4& m) const { glProgramUniformMatrix4fv(id, loc(n), 1, GL_FALSE, &m[0][0]); }
};

int mipCount(int w, int h);
GLuint createTex2D(int w, int h, GLenum fmt, int levels = 1, GLenum minF = GL_LINEAR, GLenum magF = GL_LINEAR,
                   GLenum wrap = GL_CLAMP_TO_EDGE);
GLuint createCube(int size, GLenum fmt, int levels);
GLuint createFbo(GLuint color0, GLuint color1, GLuint depth, GLint level = 0);
void destroyTex(GLuint& t);
void destroyFbo(GLuint& f);

}  // namespace gfx::glu
