#include "Shader.h"

Shader::Shader()
    : m_shaderCode(GetCircleShaderCode())
{
}

Shader::Shader(const std::string& shaderCode)
    : m_shaderCode(shaderCode)
{
}

Shader::~Shader()
{
    m_shaderCode.clear();
}

std::string Shader::GetCircleShaderCode()
{
    return R"(

texture sTexture;

sampler TextureSampler = sampler_state
{
    Texture = <sTexture>;
    MinFilter = Linear;
    MagFilter = Linear;
    MipFilter = Linear;
    AddressU = Clamp;
    AddressV = Clamp;
};

struct VSInput
{
    float3 Position : POSITION0;
    float4 Color : COLOR0;
    float2 TexCoord : TEXCOORD0;
};

struct PSInput
{
    float4 Position : POSITION0;
    float4 Color : COLOR0;
    float2 TexCoord : TEXCOORD0;
};

float4x4 WorldViewProj : WORLDVIEWPROJ;
float Zoom : ZOOM = 1.0;
float2 Offset : OFFSET = float2(0.0, 0.0);
float Rotation : ROTATION = 0.0;
float2 TileOffset : TILEOFFSET = float2(0.0, 0.0);
float2 TileScale : TILESCALE = float2(1.0, 1.0);
float UseTile : USETILE = 0.0;

PSInput VertexShaderFunction(VSInput VS)
{
    PSInput PS = (PSInput)0;
    float4 pos = float4(VS.Position, 1.0);
    PS.Position = mul(pos, WorldViewProj);
    PS.Color = VS.Color;
    PS.TexCoord = VS.TexCoord;
    return PS;
}

float4 PixelShaderFunction(PSInput PS) : COLOR0
{
    float4 texColor = tex2D(TextureSampler, PS.TexCoord);
    float4 result = texColor * PS.Color;
    return saturate(result);
}

float4 PixelShaderFunctionCircle(PSInput PS) : COLOR0
{
    // Используем оригинальные UV для маски круга (без зума)
    float2 uv = PS.TexCoord - 0.5;
    float dist = length(uv);
    
    float edge = 0.4925;
    float smoothness = 0.001;
    
    float t = saturate((dist - (edge - smoothness)) / (smoothness * 2.0));
    float alpha = 1.0 - (t * t * (3.0 - 2.0 * t));
    
    // Применяем вращение текстуры вокруг центра (0.5, 0.5)
    float2 center = float2(0.5, 0.5);
    float2 rotatedUV = PS.TexCoord - center;
    float cosR = cos(Rotation);
    float sinR = sin(Rotation);
    float2 rotated = float2(
        rotatedUV.x * cosR - rotatedUV.y * sinR,
        rotatedUV.x * sinR + rotatedUV.y * cosR
    );
    
    // Применяем зум и смещение к повернутым текстурным координатам
    float2 mapUV = rotated / Zoom + center + Offset;
    
    float4 texColor = float4(0, 0, 0, 0);
    if (UseTile > 0.5)
    {
        float2 tileUV = (mapUV - TileOffset) / TileScale;
        if (tileUV.x < 0.0 || tileUV.x > 1.0 || tileUV.y < 0.0 || tileUV.y > 1.0)
        {
            texColor = float4(0, 0, 0, 0);
        }
        else
        {
            texColor = tex2D(TextureSampler, tileUV);
        }
    }
    else
    {
        texColor = tex2D(TextureSampler, mapUV);
    }
    
    float4 result = texColor * PS.Color;
    result.a *= alpha;
    
    return saturate(result);
}

technique Circle
{
    pass P0
    {
        VertexShader = compile vs_2_0 VertexShaderFunction();
        PixelShader = compile ps_2_0 PixelShaderFunctionCircle();
        ZEnable = true;
        ZWriteEnable = true;
        ZFunc = LessEqual;
        AlphaBlendEnable = true;
        SrcBlend = SrcAlpha;
        DestBlend = InvSrcAlpha;
        CullMode = None;
        Lighting = false;
        FogEnable = false;
    }
}

technique SimpleTexture
{
    pass P0
    {
        VertexShader = compile vs_2_0 VertexShaderFunction();
        PixelShader = compile ps_2_0 PixelShaderFunction();
        ZEnable = false;
        ZWriteEnable = false;
        AlphaBlendEnable = true;
        SrcBlend = SrcAlpha;
        DestBlend = InvSrcAlpha;
        CullMode = None;
        Lighting = false;
        FogEnable = false;
    }
}
)";
}

std::string Shader::GetBorderShaderCode()
{
    return R"(

texture sTexture;

sampler TextureSampler = sampler_state
{
    Texture = <sTexture>;
    MinFilter = Linear;
    MagFilter = Linear;
    MipFilter = Linear;
    AddressU = Clamp;
    AddressV = Clamp;
};

struct VSInput
{
    float3 Position : POSITION0;
    float4 Color : COLOR0;
    float2 TexCoord : TEXCOORD0;
};

struct PSInput
{
    float4 Position : POSITION0;
    float4 Color : COLOR0;
    float2 TexCoord : TEXCOORD0;
};

float4x4 WorldViewProj : WORLDVIEWPROJ;
float Zoom : ZOOM = 1.0;
float2 Offset : OFFSET = float2(0.0, 0.0);
float Rotation : ROTATION = 0.0;

PSInput VertexShaderFunction(VSInput VS)
{
    PSInput PS = (PSInput)0;
    float4 pos = float4(VS.Position, 1.0);
    PS.Position = mul(pos, WorldViewProj);
    PS.Color = VS.Color;
    PS.TexCoord = VS.TexCoord;
    return PS;
}

float4 PixelShaderFunction(PSInput PS) : COLOR0
{
    float2 uv = PS.TexCoord - 0.5;
    float dist = length(uv);
    
    float innerRadius = 0.455;
    float outerRadius = 0.5;
    float smoothness = 0.002;
    
    float t1 = saturate((dist - (innerRadius - smoothness)) / (smoothness * 2.0));
    float smooth1 = t1 * t1 * (3.0 - 2.0 * t1);
    
    float t2 = saturate((dist - (outerRadius - smoothness)) / (smoothness * 2.0));
    float smooth2 = t2 * t2 * (3.0 - 2.0 * t2);
    
    float border = smooth1 * (1.0 - smooth2);
    
    float4 borderColor = float4(1.0, 1.0, 1.0, 1.0);
    
    float4 result = borderColor * PS.Color;
    result.a *= border;
    
    return saturate(result);
}

technique Border
{
    pass P0
    {
        VertexShader = compile vs_2_0 VertexShaderFunction();
        PixelShader = compile ps_2_0 PixelShaderFunction();
        ZEnable = true;
        ZWriteEnable = true;
        ZFunc = LessEqual;
        AlphaBlendEnable = true;
        SrcBlend = SrcAlpha;
        DestBlend = InvSrcAlpha;
        CullMode = None;
        Lighting = false;
        FogEnable = false;
    }
}
)";
}
