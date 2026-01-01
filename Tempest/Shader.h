#pragma once
// Shader.hpp — OpenGL shader loader/linker with recursive #include, #pragma once,
// and #type markers for multi-stage files.
//
// Fixes: use forward slashes in #line paths (avoid "\U" escape warnings on Windows).

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <fstream>
#include <sstream>
#include <iostream>
#include <cctype>
#include <filesystem>

class Shader {
public:
    Shader() = default;
    ~Shader() { destroy(); }
    GLuint ID = 0;

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;
    Shader(Shader&& other) noexcept { *this = std::move(other); }
    Shader& operator=(Shader&& other) noexcept {
        if (this != &other) {
            destroy();
            ID = other.ID;
            other.ID = 0;
        }
        return *this;
    }

    // Load and link from a single .glsl file (with optional #include/#type markers).
    bool loadFile(const std::string& pathStr) {
        std::filesystem::path path(pathStr);
        std::string raw;
        if (!readFile(path, raw)) {
            std::cerr << "Shader: failed to read file: " << path.string() << "\n";
            return false;
        }
        std::unordered_set<std::string> includeStack;
        std::unordered_set<std::string> onceIncluded;
        std::string preprocessed;
        if (!preprocessFile(path, preprocessed, includeStack, onceIncluded)) return false;
        return compileAndLink(preprocessed, path.generic_string());
    }

    void use() const { glUseProgram(ID); }
    GLuint id() const { return ID; }

    // Uniform helpers
    GLint uniformLoc(const char* name) const { return glGetUniformLocation(ID, name); }
    void setInt(const char* name, int v)        const { glUniform1i(uniformLoc(name), v); }
    void setUint(const char* name, unsigned v)   const { glUniform1ui(uniformLoc(name), v); }
    void setFloat(const char* name, float v)      const { glUniform1f(uniformLoc(name), v); }

    void  setVec2(const char* name, const glm::vec2& v) const { glUniform2fv(uniformLoc(name), 1, glm::value_ptr(v)); }
    void setIVec2(const char* name, const glm::ivec2& v) const { glUniform2iv(uniformLoc(name), 1, glm::value_ptr(v)); }

    void  setVec3(const char* name, const glm::vec3& v) const { glUniform3fv(uniformLoc(name), 1, glm::value_ptr(v)); }
    void setIVec3(const char* name, const glm::ivec3& v) const { glUniform3iv(uniformLoc(name), 1, glm::value_ptr(v)); }

    void setVec4(const char* name, const glm::vec4& v) const { glUniform4fv(uniformLoc(name), 1, glm::value_ptr(v)); }
    void setMat3(const char* name, const glm::mat3& m) const { glUniformMatrix3fv(uniformLoc(name), 1, GL_FALSE, glm::value_ptr(m)); }
    void setMat4(const char* name, const glm::mat4& m) const { glUniformMatrix4fv(uniformLoc(name), 1, GL_FALSE, glm::value_ptr(m)); }
    void setBool(const std::string& name, bool value) const {glUniform1i(glGetUniformLocation(ID, name.c_str()), (int)value);}
private:
    

    void destroy() {
        if (ID) { glDeleteProgram(ID); ID = 0; }
    }

    // -------------------- File I/O --------------------
    static bool readFile(const std::filesystem::path& path, std::string& out) {
        std::ifstream ifs(path, std::ios::in | std::ios::binary);
        if (!ifs) return false;
        std::ostringstream oss; oss << ifs.rdbuf();
        out = oss.str();
        // Strip UTF-8 BOM if present
        if (out.size() >= 3 &&
            (unsigned char)out[0] == 0xEF &&
            (unsigned char)out[1] == 0xBB &&
            (unsigned char)out[2] == 0xBF) {
            out.erase(0, 3);
        }
        return true;
    }

    // -------------------- Preprocessor --------------------
    static bool preprocessFile(const std::filesystem::path& file,
        std::string& out,
        std::unordered_set<std::string>& includeStack,
        std::unordered_set<std::string>& onceIncluded)
    {
        std::filesystem::path abs;
        try { abs = std::filesystem::weakly_canonical(file); }
        catch (...) { abs = file; }
        const std::string absStr = abs.generic_string(); // always forward slashes

        if (includeStack.count(absStr)) {
            std::cerr << "Shader: circular include detected at: " << absStr << "\n";
            return false;
        }
        includeStack.insert(absStr);

        std::string src;
        if (!readFile(abs, src)) {
            std::cerr << "Shader: could not read included file: " << absStr << "\n";
            includeStack.erase(absStr);
            return false;
        }

        bool hasPragmaOnce = (src.find("#pragma once") != std::string::npos);
        if (hasPragmaOnce && onceIncluded.count(absStr)) {
            out.clear();
            includeStack.erase(absStr);
            return true;
        }

        std::ostringstream result;
        std::istringstream iss(src);
        std::string line;
        size_t lineNumber = 0;
        while (std::getline(iss, line)) {
            ++lineNumber;
            size_t i = 0; while (i < line.size() && std::isspace((unsigned char)line[i])) ++i;
            if (i < line.size() && line[i] == '#') {
                size_t j = i + 1; while (j < line.size() && std::isspace((unsigned char)line[j])) ++j;
                if (line.compare(j, 7, "include") == 0) {
                    size_t k = j + 7;
                    while (k < line.size() && std::isspace((unsigned char)line[k])) ++k;
                    char quote = (k < line.size() ? line[k] : '\0');
                    if (quote == '"' || quote == '<') {
                        char endQuote = (quote == '"') ? '"' : '>';
                        size_t start = k + 1;
                        size_t end = line.find(endQuote, start);
                        if (end == std::string::npos) {
                            std::cerr << "Shader: malformed #include in " << absStr << ": line " << lineNumber << "\n";
                            includeStack.erase(absStr);
                            return false;
                        }
                        std::string incPathStr = line.substr(start, end - start);
                        std::filesystem::path incPath = abs.parent_path() / incPathStr;
                        try { incPath = std::filesystem::weakly_canonical(incPath); }
                        catch (...) {}

                        std::string expanded;
                        if (!preprocessFile(incPath, expanded, includeStack, onceIncluded)) {
                            includeStack.erase(absStr);
                            return false;
                        }

                        // ✅ forward slashes in #line paths
                        result << "\n#line 1 \"" << incPath.generic_string() << "\"\n";
                        result << expanded << "\n";
                        result << "#line " << (lineNumber + 1) << " \"" << absStr << "\"\n";
                        continue;
                    }
                }
            }
            result << line << '\n';
        }

        if (hasPragmaOnce) onceIncluded.insert(absStr);
        out = result.str();
        includeStack.erase(absStr);
        return true;
    }

    // -------------------- Parsing --------------------
    static std::unordered_map<GLenum, std::string> splitStages(const std::string& src,
        const std::string& originPath)
    {
        std::unordered_map<GLenum, std::string> stages;
        const std::string tag = "#type";
        size_t pos = 0;
        std::vector<size_t> tagPos;
        while (true) {
            size_t p = src.find(tag, pos);
            if (p == std::string::npos) break;
            tagPos.push_back(p);
            pos = p + tag.size();
        }

        auto glEnumFor = [](const std::string& s) -> GLenum {
            if (s == "vertex") return GL_VERTEX_SHADER;
            if (s == "fragment" || s == "pixel") return GL_FRAGMENT_SHADER;
            if (s == "geometry") return GL_GEOMETRY_SHADER;
            if (s == "tess_control" || s == "tcs") return GL_TESS_CONTROL_SHADER;
            if (s == "tess_evaluation" || s == "tes") return GL_TESS_EVALUATION_SHADER;
            if (s == "compute") return GL_COMPUTE_SHADER;
            return 0u;
            };

        if (tagPos.empty()) { stages[GL_COMPUTE_SHADER] = src; return stages; }

        for (size_t i = 0; i < tagPos.size(); ++i) {
            size_t lineStart = src.rfind('\n', tagPos[i]);
            lineStart = (lineStart == std::string::npos) ? 0 : lineStart + 1;
            size_t lineEnd = src.find('\n', tagPos[i]);
            if (lineEnd == std::string::npos) lineEnd = src.size();
            size_t kwStart = tagPos[i] + tag.size();
            while (kwStart < lineEnd && std::isspace((unsigned char)(src[kwStart]))) ++kwStart;
            size_t kwEnd = kwStart;
            while (kwEnd < lineEnd && !std::isspace((unsigned char)(src[kwEnd]))) ++kwEnd;
            std::string stageName = src.substr(kwStart, kwEnd - kwStart);
            for (auto& c : stageName) c = (char)std::tolower((unsigned char)c);
            GLenum st = glEnumFor(stageName);
            if (!st) {
                std::cerr << "Shader: unknown #type '" << stageName << "' in " << originPath << "\n";
                continue;
            }
            size_t codeStart = lineEnd + 1;
            size_t codeEnd = (i + 1 < tagPos.size()) ? tagPos[i + 1] : src.size();
            std::string code = src.substr(codeStart, codeEnd - codeStart);
            stages[st] = code;
        }
        return stages;
    }

    // -------------------- Compile/Link --------------------
    bool compileAndLink(const std::string& preprocessedSrc, const std::string& originPath) {
        destroy();
        auto parts = splitStages(preprocessedSrc, originPath);
        if (parts.empty()) {
            std::cerr << "Shader: no stages found in " << originPath << "\n";
            return false;
        }

        std::vector<GLuint> shaders; shaders.reserve(parts.size());
        for (const auto& kv : parts) {
            GLenum type = kv.first;
            const std::string& code = kv.second;
            GLuint sh = glCreateShader(type);
            const char* csrc = code.c_str();
            glShaderSource(sh, 1, &csrc, nullptr);
            glCompileShader(sh);
            GLint ok = GL_FALSE; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
            if (!ok) {
                GLint len = 0; glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &len);
                std::string log(len > 1 ? len - 1 : 0, '\0');
                if (len > 1) glGetShaderInfoLog(sh, len, nullptr, log.data());
                std::cerr << "\n--- Compile error in " << stageName(type) << " stage of '" << originPath << "' ---\n";
                std::cerr << log << "\n";
                glDeleteShader(sh);
                for (GLuint s : shaders) glDeleteShader(s);
                return false;
            }
            shaders.push_back(sh);
        }

        ID = glCreateProgram();
        for (GLuint s : shaders) glAttachShader(ID, s);
        glLinkProgram(ID);

        GLint linkOk = GL_FALSE; glGetProgramiv(ID, GL_LINK_STATUS, &linkOk);
        if (!linkOk) {
            GLint len = 0; glGetProgramiv(ID, GL_INFO_LOG_LENGTH, &len);
            std::string log(len > 1 ? len - 1 : 0, '\0');
            if (len > 1) glGetProgramInfoLog(ID, len, nullptr, log.data());
            std::cerr << "\n--- Link error for program from '" << originPath << "' ---\n";
            std::cerr << log << "\n";
            for (GLuint s : shaders) glDeleteShader(s);
            glDeleteProgram(ID); ID = 0;
            return false;
        }

        for (GLuint s : shaders) { glDetachShader(ID, s); glDeleteShader(s); }
        return true;
    }

    static const char* stageName(GLenum t) {
        switch (t) {
        case GL_VERTEX_SHADER: return "vertex";
        case GL_FRAGMENT_SHADER: return "fragment";
        case GL_GEOMETRY_SHADER: return "geometry";
        case GL_TESS_CONTROL_SHADER: return "tess_control";
        case GL_TESS_EVALUATION_SHADER: return "tess_evaluation";
        case GL_COMPUTE_SHADER: return "compute";
        default: return "unknown";
        }
    }
};



static inline void bindUBOForProgram(GLuint program, const char* blockName, GLuint bindingPoint, GLuint ubo)
{
    GLuint idx = glGetUniformBlockIndex(program, blockName);
    if (idx != GL_INVALID_INDEX) {
        glUniformBlockBinding(program, idx, bindingPoint);
        glBindBufferBase(GL_UNIFORM_BUFFER, bindingPoint, ubo);
    }
}