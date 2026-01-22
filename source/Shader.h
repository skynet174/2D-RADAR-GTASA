#pragma once

#include <string>

class Shader
{
private:
    std::string m_shaderCode;

public:
    Shader();
    Shader(const std::string& shaderCode);
    ~Shader();
    
    const std::string& GetShaderCode() const { return m_shaderCode; }
    void SetShaderCode(const std::string& shaderCode) { m_shaderCode = shaderCode; }
    
    static std::string GetCircleShaderCode();
    static std::string GetBorderShaderCode();
};
