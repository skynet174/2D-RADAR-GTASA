#pragma once

#include <RenderWare.h>
#include <d3d9.h>
#include <d3dx9.h>
#include <cstring>
#include <set>
#include "ImageManager.h"
#include "Shader.h"
#include <game_sa/CRadar.h>

// Forward declaration
class CPlayerPed;

class Renderer
{
public:
    ImageManager* images;
    ID3DXEffect* shader;
    ID3DXEffect* borderShader; // Шейдер обводки радара
    IDirect3DTexture9* radarMapTexture; // Большая текстура карты 6144x6144
    IDirect3DTexture9* playerIconTexture; // Иконка игрока (2.png)
    IDirect3DTexture9* northIconTexture; // Иконка севера (4.png)
    float zoom; // Зум радара (1.0 = без зума, >1.0 = приближение, <1.0 = отдаление)

private:
    IDirect3DDevice9* m_device;
    bool m_initialized;
    CPlayerPed* m_cachedPlayer; // Кешированный указатель на игрока
    
    // Кешированные значения для рендеринга
    float m_squareSize;
    float m_radarX;
    float m_radarY;
    
    // Кеш для отслеживания загруженных тайлов
    float m_lastPlayerX;
    float m_lastPlayerY;
    float m_lastZoom;
    int m_lastTileX;
    int m_lastTileY;
    std::set<int> m_loadedTiles; // Множество загруженных тайлов
    bool m_buildingTexture; // Флаг что текстура в процессе создания
    std::set<int> m_pendingTiles; // Тайлы которые нужно скопировать в текстуру
    bool m_tileLoaded[144];
    unsigned int m_tileLastNeeded[144];
    unsigned int m_lastTileCopyTime; // Время последнего копирования тайла
    unsigned int m_tileCopyIntervalMs; // Интервал копирования тайлов
    std::set<int> m_pendingLoadTiles;   // Очередь загрузки тайлов
    std::set<int> m_pendingUnloadTiles; // Очередь выгрузки тайлов
    unsigned int m_lastMoveTime; // Время последнего сменившегося тайла

    // Структура вершины
    struct Vertex
    {
        float x, y, z;
        DWORD color;
        float u, v;
    };

    // Структура для сохранения состояний рендеринга
    struct RenderStates
    {
        DWORD fvf;
        IDirect3DBaseTexture9* texture;
        IDirect3DVertexDeclaration9* vertexDecl;
        DWORD samplerStateU;
        DWORD samplerStateV;
        DWORD samplerMinFilter;
        DWORD samplerMagFilter;
        IDirect3DVertexShader9* vertexShader;
        IDirect3DPixelShader9* pixelShader;
        DWORD alphaBlendEnable;
        DWORD srcBlend;
        DWORD destBlend;
        DWORD zEnable;
        DWORD zWriteEnable;
        D3DXMATRIX worldMatrix;
        D3DXMATRIX viewMatrix;
        D3DXMATRIX projMatrix;
    };

    bool Initialize();
    
    // Создает квадрат из 4 вершин
    void CreateQuad(Vertex* quad, float x, float y, float sx, float sy, DWORD color);
    
    // Сохраняет состояния рендеринга
    RenderStates SaveRenderStates();
    
    // Восстанавливает состояния рендеринга
    void RestoreRenderStates(const RenderStates& states);
    
    // Устанавливает вершинную декларацию
    IDirect3DVertexDeclaration9* SetupVertexDeclaration();
    
    // Создает матрицу трансформации с поворотом
    D3DXMATRIX CreateTransformMatrix(float centerX, float centerY, float rotation);
    
    // Применяет шейдер и рисует примитив
    // offsetX, offsetY - смещение текстуры в UV пространстве
    // rotation - угол вращения текстуры в радианах
    void DrawWithShader(ID3DXEffect* shaderEffect, const D3DXMATRIX& transform, Vertex* quad, float offsetX = 0.0f, float offsetY = 0.0f, float rotation = 0.0f, IDirect3DTexture9* textureOverride = nullptr);

public:
    Renderer();
    ~Renderer();
    void Draw();
    
    // Инициализация картинок (в одну строчку)
    void InitImages();
    
    // Создает большую текстуру карты из видимых тайлов
    void BuildRadarMapTexture();
    
    // Определяет какие тайлы видны на основе позиции игрока и зума
    void UpdateVisibleTiles(float playerX, float playerY);
    
    // Инициализация шейдера из строки (в одну строчку)
    void InitShader(const std::string& shaderCode, const char* techniqueName = "Circle");
    
    // Инициализация шейдера обводки (в одну строчку)
    void InitBorderShader();
    
    // Рисует изображение с шейдером (синтаксис похож на Lua)
    // shader - указатель на эффект шейдера (nullptr = без шейдера)
    // x, y - позиция
    // sx, sy - размер
    // rotation - поворот в радианах
    // color - цвет (используй макрос tocolor(r, g, b, a))
    // offsetX, offsetY - смещение текстуры в UV пространстве (для следования за игроком)
    void dxDrawShader(ID3DXEffect* shaderEffect, float x, float y, float sx, float sy, float rotation = 0.0f, DWORD color = 0xFFFFFFFF, float offsetX = 0.0f, float offsetY = 0.0f, IDirect3DTexture9* textureOverride = nullptr);
    
    // Устанавливает значение параметра шейдера
    // shader - указатель на эффект шейдера
    // parameterName - имя параметра в шейдере (например, "color")
    // value - значение (float, DWORD для цвета, D3DXVECTOR4, D3DXMATRIX)
    void dxSetShaderValue(ID3DXEffect* shaderEffect, const char* parameterName, float value);
    void dxSetShaderValue(ID3DXEffect* shaderEffect, const char* parameterName, DWORD color);
    void dxSetShaderValue(ID3DXEffect* shaderEffect, const char* parameterName, const D3DXVECTOR4& vector);
    void dxSetShaderValue(ID3DXEffect* shaderEffect, const char* parameterName, const D3DXMATRIX& matrix);
    
    // Рисует простую текстуру без шейдера (для спрайтов)
    // rotation - угол вращения в радианах (по умолчанию 0.0)
    void dxDrawImage(IDirect3DTexture9* texture, float x, float y, float sx, float sy, DWORD color = 0xFFFFFFFF, float rotation = 0.0f);
    
    // Преобразует мировые координаты в координаты радара (относительно центра радара)
    CVector2D TransformWorldToRadarSpace(const CVector& worldPos);
    
    // Преобразует координаты радара в экранные координаты для кастомного радара
    CVector2D TransformRadarToScreenSpace(const CVector2D& radarPos);
    
    // Преобразует координаты из нашей системы в систему игры (для использования оригинальных функций)
    CVector2D TransformCustomToGameScreenSpace(const CVector2D& customScreenPos);
    
    // Получает текстуру из CSprite2d
    IDirect3DTexture9* GetSpriteTexture(CSprite2d* sprite);
    
    IDirect3DDevice9* GetDevice() const { return m_device; }
    
    // Методы для получения размеров радара (для BlipManager)
    float GetRadarX() const { return m_radarX; }
    float GetRadarY() const { return m_radarY; }
    float GetRadarSize() const { return m_squareSize; }
};

// Макрос для создания цвета (как toColor в Lua)
#define tocolor(r, g, b, a) D3DCOLOR_ARGB(a, r, g, b)

// Функция для конвертации hex строки в цвет
inline DWORD tohex(const char* hexString)
{
    // Пропускаем '#' если есть
    const char* str = hexString;
    if (*str == '#')
        str++;
    
    // Парсим hex строку
    unsigned int hexValue = 0;
    sscanf_s(str, "%x", &hexValue);
    
    // Если строка 6 символов (RGB), добавляем альфа канал (FF)
    if (strlen(str) == 6)
    {
        return D3DCOLOR_ARGB(0xFF, 
            (hexValue >> 16) & 0xFF,
            (hexValue >> 8) & 0xFF,
            hexValue & 0xFF);
    }
    // Если строка 8 символов (ARGB), используем как есть
    else if (strlen(str) == 8)
    {
        return D3DCOLOR_ARGB(
            (hexValue >> 24) & 0xFF,
            (hexValue >> 16) & 0xFF,
            (hexValue >> 8) & 0xFF,
            hexValue & 0xFF);
    }
    
    return 0xFFFFFFFF; // Белый по умолчанию
}
