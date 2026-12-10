#include "gfx/gl_util.h"
#include "core/log.h"

#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <sys/stat.h>
#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned long __stdcall GetModuleFileNameA(void*, char*, unsigned long);
#else
#include <unistd.h>
#endif
#include <vector>

namespace gfx::glu {

namespace {
bool fileExists(const std::string& p) {
    struct stat st{};
    return stat(p.c_str(), &st) == 0;
}
bool readFile(const std::string& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool preprocess(const std::string& file, std::string& out, std::vector<std::string>& files, std::set<std::string>& included,
                std::string& err, int depth) {
    if (depth > 16) {
        err += "zbyt gleboki #include: " + file + "\n";
        return false;
    }
    std::string src;
    if (!readFile(shaderDir() + "/" + file, src)) {
        err += "brak pliku shadera: " + shaderDir() + "/" + file + "\n";
        return false;
    }
    int idx = static_cast<int>(files.size());
    files.push_back(file);
    out += "#line 1 " + std::to_string(idx) + "\n";
    std::istringstream is(src);
    std::string line;
    int ln = 0;
    while (std::getline(is, line)) {
        ++ln;
        size_t p = line.find_first_not_of(" \t");
        if (p != std::string::npos && line.compare(p, 8, "#include") == 0) {
            size_t a = line.find('"', p), b = line.find('"', a + 1);
            if (a == std::string::npos || b == std::string::npos) {
                err += file + ":" + std::to_string(ln) + ": zly #include\n";
                return false;
            }
            std::string inc = line.substr(a + 1, b - a - 1);
            if (!included.count(inc)) {
                included.insert(inc);
                if (!preprocess(inc, out, files, included, err, depth + 1)) return false;
            }
            out += "#line " + std::to_string(ln + 1) + " " + std::to_string(idx) + "\n";
            continue;
        }
        out += line;
        out += '\n';
    }
    return true;
}

std::string header(const std::string& defines) {
    std::string h = "#version 460 core\n";
    std::istringstream is(defines);
    std::string d;
    while (is >> d) {
        auto eq = d.find('=');
        if (eq == std::string::npos) h += "#define " + d + " 1\n";
        else h += "#define " + d.substr(0, eq) + " " + d.substr(eq + 1) + "\n";
    }
    return h;
}

GLuint compileStage(GLenum type, const std::string& file, const std::string& defines, std::string& err) {
    std::string body;
    std::vector<std::string> files;
    std::set<std::string> included;
    if (!preprocess(file, body, files, included, err, 0)) return 0;
    std::string src = header(defines) + body;
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::string log(size_t(std::max(len, 1)), '\0');
        glGetShaderInfoLog(s, len, nullptr, log.data());
        err += "Shader " + file + " [" + defines + "]:\n" + log;
        err += "Pliki: ";
        for (size_t i = 0; i < files.size(); ++i) err += std::to_string(i) + "=" + files[i] + " ";
        err += "\n";
        glDeleteShader(s);
        return 0;
    }
    return s;
}
}  // namespace

const std::string& shaderDir() {
    static std::string dir;
    if (!dir.empty()) return dir;
    std::vector<std::string> cands = {"shaders", "../shaders"};
    char exe[4096] = {};
#ifdef _WIN32
    long n = long(GetModuleFileNameA(nullptr, exe, sizeof(exe) - 1));
#else
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
#endif
    if (n > 0) {
        std::string e(exe, size_t(n));
        auto sl = e.find_last_of("/\\");
        if (sl != std::string::npos) {
            std::string d = e.substr(0, sl);
            cands.push_back(d + "/../shaders");
            cands.push_back(d + "/shaders");
        }
    }
    for (auto& c : cands)
        if (fileExists(c + "/common.glsl")) {
            dir = c;
            break;
        }
    if (dir.empty()) {
        LOGE("Nie znaleziono katalogu shaders/ (szukano w ./shaders, ../shaders, obok pliku wykonywalnego)");
        dir = "shaders";
    } else {
        LOGI("Shadery: %s", dir.c_str());
    }
    return dir;
}

GLuint buildProgram(const std::string& vs, const std::string& fs, const std::string& defines, std::string& err) {
    GLuint a = compileStage(GL_VERTEX_SHADER, vs, defines, err);
    if (!a) return 0;
    GLuint b = compileStage(GL_FRAGMENT_SHADER, fs, defines, err);
    if (!b) {
        glDeleteShader(a);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, a);
    glAttachShader(p, b);
    glLinkProgram(p);
    glDeleteShader(a);
    glDeleteShader(b);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[8192];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        err += "Link " + vs + " + " + fs + " [" + defines + "]:\n" + log;
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

GLint Program::loc(const char* name) const {
    auto it = locs.find(name);
    if (it != locs.end()) return it->second;
    GLint l = glGetUniformLocation(id, name);
    locs.emplace(name, l);
    return l;
}

int mipCount(int w, int h) { return 1 + static_cast<int>(std::floor(std::log2(static_cast<float>(std::max(std::max(w, h), 1))))); }

GLuint createTex2D(int w, int h, GLenum fmt, int levels, GLenum minF, GLenum magF, GLenum wrap) {
    GLuint t = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &t);
    glTextureStorage2D(t, levels, fmt, std::max(w, 1), std::max(h, 1));
    glTextureParameteri(t, GL_TEXTURE_MIN_FILTER, minF);
    glTextureParameteri(t, GL_TEXTURE_MAG_FILTER, magF);
    glTextureParameteri(t, GL_TEXTURE_WRAP_S, wrap);
    glTextureParameteri(t, GL_TEXTURE_WRAP_T, wrap);
    return t;
}

GLuint createCube(int size, GLenum fmt, int levels) {
    GLuint t = 0;
    glCreateTextures(GL_TEXTURE_CUBE_MAP, 1, &t);
    glTextureStorage2D(t, levels, fmt, size, size);
    glTextureParameteri(t, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTextureParameteri(t, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(t, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(t, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(t, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    return t;
}

GLuint createFbo(GLuint color0, GLuint color1, GLuint depth, GLint level) {
    GLuint f = 0;
    glCreateFramebuffers(1, &f);
    GLenum bufs[2] = {GL_NONE, GL_NONE};
    int n = 0;
    if (color0) {
        glNamedFramebufferTexture(f, GL_COLOR_ATTACHMENT0, color0, level);
        bufs[n++] = GL_COLOR_ATTACHMENT0;
    }
    if (color1) {
        glNamedFramebufferTexture(f, GL_COLOR_ATTACHMENT1, color1, level);
        bufs[n++] = GL_COLOR_ATTACHMENT1;
    }
    if (depth) glNamedFramebufferTexture(f, GL_DEPTH_ATTACHMENT, depth, 0);
    if (n) glNamedFramebufferDrawBuffers(f, n, bufs);
    else glNamedFramebufferDrawBuffer(f, GL_NONE);
    GLenum st = glCheckNamedFramebufferStatus(f, GL_FRAMEBUFFER);
    if (st != GL_FRAMEBUFFER_COMPLETE) LOGE("FBO niekompletny: 0x%x", st);
    return f;
}

void destroyTex(GLuint& t) {
    if (t) glDeleteTextures(1, &t);
    t = 0;
}
void destroyFbo(GLuint& f) {
    if (f) glDeleteFramebuffers(1, &f);
    f = 0;
}

}  // namespace gfx::glu
