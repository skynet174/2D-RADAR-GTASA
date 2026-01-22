#include "Renderer.h"
#include <extensions/Screen.h>
#include <game_sa/common.h>
#include <game_sa/CCamera.h>
#include <game_sa/CRect.h>
#include <set>
#include <cmath>
#include <game_sa/CTimer.h>

Renderer::Renderer()
    : m_device(nullptr)
    , images(nullptr)
    , shader(nullptr)
    , borderShader(nullptr)
    , radarMapTexture(nullptr)
    , playerIconTexture(nullptr)
    , northIconTexture(nullptr)
    , zoom(10.0f) // Дефолтный зум
    , m_initialized(false)
    , m_cachedPlayer(nullptr)
    , m_squareSize(0.0f)
    , m_radarX(0.0f)
    , m_radarY(0.0f)
    , m_lastPlayerX(0.0f)
    , m_lastPlayerY(0.0f)
    , m_lastZoom(0.0f)
    , m_lastTileX(-1)
    , m_lastTileY(-1)
    , m_buildingTexture(false)
{
    memset(m_tileLoaded, 0, sizeof(m_tileLoaded));
    memset(m_tileLastNeeded, 0, sizeof(m_tileLastNeeded));
    m_lastTileCopyTime = 0;
    m_tileCopyIntervalMs = 33; // Копируем тайл не чаще чем раз в ~33мс
    m_lastMoveTime = 0;
}

Renderer::~Renderer()
{
    if (shader)
    {
        shader->Release();
        shader = nullptr;
    }
    if (borderShader)
    {
        borderShader->Release();
        borderShader = nullptr;
    }
    if (radarMapTexture)
    {
        radarMapTexture->Release();
        radarMapTexture = nullptr;
    }
    delete images;
    images = nullptr;
    // Не освобождаем playerIconTexture и northIconTexture здесь, так как они управляются ImageManager
    playerIconTexture = nullptr;
    northIconTexture = nullptr;
    m_device = nullptr;
    m_cachedPlayer = nullptr;
}

bool Renderer::Initialize()
{
    if (m_initialized && m_device)
        return true;

    // Получаем устройство Direct3D
    m_device = reinterpret_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
    if (!m_device)
        return false;

    // Вычисляем размеры радара один раз
    const float baseWidth = 1920.0f;
    const float baseHeight = 1080.0f;
    const float baseSize = 265.0f;
    
    const float baseOffsetY = 55.0f;
    
#ifdef _DEBUG
    const float baseOffsetX = (85.0f) + baseSize;
#else
    const float baseOffsetX = 85.0f;
#endif

    float screenWidth = SCREEN_WIDTH;
    float screenHeight = SCREEN_HEIGHT;
    
    float scaleX = screenWidth / baseWidth;
    float scaleY = screenHeight / baseHeight;
    
    m_squareSize = baseSize * scaleX;
    float offsetX = baseOffsetX * scaleX;
    float offsetY = baseOffsetY * scaleY;
    
    m_radarX = offsetX;
    m_radarY = screenHeight - offsetY - m_squareSize;

    m_initialized = true;
    return true;
}

void Renderer::InitImages()
{
    if (!Initialize())
        return;
    
    images = new ImageManager(m_device);

    // Не загружаем все тайлы сразу — будем стримить 5x5 вокруг игрока
    
    // Загружаем иконки игрока и севера при инициализации
    playerIconTexture = images->Load("radar/blip/2.png");
    northIconTexture = images->Load("radar/blip/4.png");
    
    // Большая текстура карты будет создана лениво при первом вызове Draw()
}

void Renderer::UpdateVisibleTiles(float playerX, float playerY)
{
    if (!images)
        return;

    unsigned int currentTime = CTimer::m_snTimeInMilliseconds;
    const unsigned int TILE_UNLOAD_DELAY = 1500;

    // Определяем текущий тайл (как в gta-sa-radar-trilogy StreamRadarSections)
    const int tilesPerRow = 12;
    int tileX = static_cast<int>(floorf((playerX + 3000.0f) / 500.0f));
    int tileY = static_cast<int>(ceilf(11.0f - (playerY + 3000.0f) / 500.0f));

    tileX = std::max(0, std::min(tilesPerRow - 1, tileX));
    tileY = std::max(0, std::min(tilesPerRow - 1, tileY));

    // Если тайл и зум не изменились, не обновляем
    if (tileX == m_lastTileX && tileY == m_lastTileY && fabsf(zoom - m_lastZoom) < 0.1f && !m_buildingTexture)
        return;

    m_lastTileX = tileX;
    m_lastTileY = tileY;
    m_lastZoom = zoom;
    m_lastMoveTime = currentTime;

    // Формируем 5x5 вокруг текущего тайла
    std::set<int> newVisibleTiles;
    for (int dy = -2; dy <= 2; ++dy)
    {
        for (int dx = -2; dx <= 2; ++dx)
        {
            int nx = tileX + dx;
            int ny = tileY + dy;
            if (nx < 0 || nx >= tilesPerRow || ny < 0 || ny >= tilesPerRow)
                continue;
            newVisibleTiles.insert(ny * tilesPerRow + nx);
        }
    }

    bool tilesChanged = false;

    // Ставим нужные тайлы в очередь загрузки
    for (int index : newVisibleTiles)
    {
        m_tileLastNeeded[index] = currentTime;
        if (!m_tileLoaded[index])
        {
            m_pendingLoadTiles.insert(index);
            tilesChanged = true;
        }
    }

    // Ставим ненужные тайлы в очередь выгрузки, но только если игрок стоит/двигается медленно
    CVector speed = FindPlayerSpeed();
    float speedMag = sqrtf(speed.x * speed.x + speed.y * speed.y + speed.z * speed.z);
    bool canUnload = (speedMag < 0.4f) && (currentTime - m_lastMoveTime > 1000);
    if (canUnload)
    {
        for (int index = 0; index < 144; ++index)
        {
            if (!m_tileLoaded[index])
                continue;
            if (newVisibleTiles.find(index) != newVisibleTiles.end())
                continue;
            if (currentTime - m_tileLastNeeded[index] > TILE_UNLOAD_DELAY)
            {
                m_pendingUnloadTiles.insert(index);
                tilesChanged = true;
            }
        }
    }

    // Обновляем кеш только если есть изменения
    if (!tilesChanged && !m_buildingTexture)
        return;

    // Обновляем кеш
    m_lastPlayerX = playerX;
    m_lastPlayerY = playerY;
    m_lastZoom = zoom;

    // Обновляем список загруженных тайлов
    m_loadedTiles = newVisibleTiles;

    // Если список тайлов изменился, ставим их в очередь на копирование
    if (tilesChanged)
    {
        m_pendingTiles = m_loadedTiles;
        m_buildingTexture = true;
    }
}

void Renderer::BuildRadarMapTexture()
{
    if (!m_device || !images)
        return;
    
    // Ограничиваем частоту копирования тайлов, чтобы убрать микрофризы
    unsigned int currentTime = CTimer::m_snTimeInMilliseconds;
    if (currentTime - m_lastTileCopyTime < m_tileCopyIntervalMs)
        return;

    // Если текстура уже создана и нет очередей — ничего не делаем
    if (radarMapTexture && !m_buildingTexture && m_pendingTiles.empty() && m_pendingLoadTiles.empty() && m_pendingUnloadTiles.empty())
        return;
    
    try
    {
        // Проверяем, что устройство готово
        HRESULT hr = m_device->TestCooperativeLevel();
        if (FAILED(hr) && hr != D3DERR_DEVICENOTRESET)
            return;
        
        // Размер сцены игры (масштабированный размер)
        const int sceneSize = 3000;
        // Размер каждого тайла
        const int tileSize = 512;
        // Количество тайлов в строке (12x12 = 144)
        const int tilesPerRow = 12;
        // Общий размер всех тайлов без масштабирования
        const int totalTileSize = tilesPerRow * tileSize; // 12 * 512 = 6144
        
        // Если текстура еще не создана, создаем её
        if (!radarMapTexture)
        {
            hr = D3DXCreateTexture(m_device, sceneSize, sceneSize, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &radarMapTexture);
            if (FAILED(hr))
            {
                m_buildingTexture = false;
                return;
            }
        }
        
        // Получаем поверхность текстуры
        IDirect3DSurface9* destSurface = nullptr;
        hr = radarMapTexture->GetSurfaceLevel(0, &destSurface);
        if (FAILED(hr))
        {
            if (radarMapTexture)
            {
                radarMapTexture->Release();
                radarMapTexture = nullptr;
            }
            m_buildingTexture = false;
            return;
        }
        
        // Если есть тайлы на выгрузку — выгружаем по одному, но не в этот кадр копирования
        if (!m_pendingUnloadTiles.empty())
        {
            int idx = *m_pendingUnloadTiles.begin();
            m_pendingUnloadTiles.erase(m_pendingUnloadTiles.begin());

            char path[256];
            sprintf_s(path, "radar/map/radar%02d.png", idx);
            images->Unload(path);
            m_tileLoaded[idx] = false;
            m_pendingTiles.erase(idx);

            destSurface->Release();
            m_lastTileCopyTime = currentTime;
            return;
        }

        // Берем тайл на загрузку/копирование
        int i = -1;
        if (!m_pendingLoadTiles.empty())
        {
            i = *m_pendingLoadTiles.begin();
            m_pendingLoadTiles.erase(m_pendingLoadTiles.begin());
        }
        else if (!m_pendingTiles.empty())
        {
            i = *m_pendingTiles.begin();
        }

        if (i < 0)
        {
            destSurface->Release();
            m_buildingTexture = false;
            return;
        }

        m_pendingTiles.erase(i);

        char path[256];
        sprintf_s(path, "radar/map/radar%02d.png", i);

        // Загружаем тайл (IO по одному за кадр)
        IDirect3DTexture9* tileTexture = images->Load(path);
        if (tileTexture)
        {
            m_tileLoaded[i] = true;
            // Получаем поверхность тайла
            IDirect3DSurface9* tileSurface = nullptr;
            hr = tileTexture->GetSurfaceLevel(0, &tileSurface);
            if (SUCCEEDED(hr))
            {
                int tileX = i % tilesPerRow;
                int tileY = i / tilesPerRow;

                RECT srcRect = { 0, 0, tileSize, tileSize };
                int scaledTileSize = (tileSize * sceneSize) / totalTileSize;
                int destX = (tileX * tileSize * sceneSize) / totalTileSize;
                int destY = (tileY * tileSize * sceneSize) / totalTileSize;
                RECT destRect = { destX, destY, destX + scaledTileSize, destY + scaledTileSize };

                hr = m_device->StretchRect(tileSurface, &srcRect, destSurface, &destRect, D3DTEXF_LINEAR);
                if (FAILED(hr))
                {
                    hr = D3DXLoadSurfaceFromSurface(
                        destSurface, nullptr, &destRect,
                        tileSurface, nullptr, &srcRect,
                        D3DX_FILTER_LINEAR, 0
                    );
                }

                tileSurface->Release();
            }
        }
        
        destSurface->Release();
        m_lastTileCopyTime = currentTime;

        if (m_pendingTiles.empty() && m_pendingLoadTiles.empty() && m_pendingUnloadTiles.empty())
        {
            m_buildingTexture = false;
        }
    }
    catch (...)
    {
        // Очищаем в случае ошибки
        if (radarMapTexture)
        {
            radarMapTexture->Release();
            radarMapTexture = nullptr;
        }
        m_buildingTexture = false;
    }
}

void Renderer::InitShader(const std::string& shaderCode, const char* techniqueName)
{
    if (!Initialize())
        return;
    
    if (shader)
    {
        shader->Release();
        shader = nullptr;
    }
    
    ID3DXBuffer* errors = nullptr;
    HRESULT hr = D3DXCreateEffect(m_device,shaderCode.c_str(),static_cast<UINT>(shaderCode.length()),nullptr,nullptr,0,nullptr,&shader,&errors);
    
    if (errors)
        errors->Release();
    
    // Устанавливаем дефолтный цвет #7BC4F9
    if (shader && SUCCEEDED(hr))
    {
        dxSetShaderValue(shader, "color", tohex("#7BC4F9"));
    }
}

void Renderer::InitBorderShader()
{
    if (!Initialize())
        return;
    
    if (borderShader)
    {
        borderShader->Release();
        borderShader = nullptr;
    }
    
    ID3DXBuffer* errors = nullptr;
    std::string borderShaderCode = Shader::GetBorderShaderCode();
    HRESULT hr = D3DXCreateEffect(m_device, borderShaderCode.c_str(), static_cast<UINT>(borderShaderCode.length()), nullptr, nullptr, 0, nullptr, &borderShader, &errors);
    
    if (errors)
        errors->Release();
}

void Renderer::Draw()
{
    if (!Initialize())
        return;

    // Обновляем кеш указателя на игрока (обновляется каждый кадр)
    m_cachedPlayer = FindPlayerPed();

    // Получаем координаты локального игрока
    CVector playerPos = FindPlayerCoors();
    float playerX = playerPos.x;
    float playerY = playerPos.y;
    float playerZ = playerPos.z;
    
    // Обновляем список видимых тайлов и загружаем только необходимые
    UpdateVisibleTiles(playerX, playerY);
    

    const float WORLD_MIN = -3000.0f;
    const float WORLD_MAX = 3000.0f;
    const float WORLD_SIZE = WORLD_MAX - WORLD_MIN; // 6000.0f

    float playerU = 1.0f - (playerX - WORLD_MIN) / WORLD_SIZE;
    float playerV = (playerY - WORLD_MIN) / WORLD_SIZE;
    
    // Вычисляем смещение так, чтобы игрок был в центре радара (0.5, 0.5)
    float offsetX = 0.5f - playerU;
    float offsetY = 0.5f - playerV;

    float cameraRotation = TheCamera.GetHeading();
    
    // Рисуем тайлы карты по одному (без сборки общей текстуры)
    if (images && shader)
    {
        const int tilesPerRow = 12;
        const float tileScale = 1.0f / tilesPerRow;
        
        dxSetShaderValue(shader, "UseTile", 1.0f);
        for (int index : m_loadedTiles)
        {
            char path[256];
            sprintf_s(path, "radar/map/radar%02d.png", index);
            IDirect3DTexture9* tileTexture = images->Load(path);
            if (!tileTexture)
                continue;
            
            int tileX = index % tilesPerRow;
            int tileY = index / tilesPerRow;
            
            D3DXVECTOR4 tileOffset(tileX * tileScale, tileY * tileScale, 0.0f, 0.0f);
            D3DXVECTOR4 tileScaleVec(tileScale, tileScale, 0.0f, 0.0f);
            dxSetShaderValue(shader, "TileOffset", tileOffset);
            dxSetShaderValue(shader, "TileScale", tileScaleVec);
            
            dxDrawShader(shader, m_radarX, m_radarY, m_squareSize, m_squareSize, -cameraRotation, tocolor(255,255,255,255), offsetX, offsetY, tileTexture);
        }
    }
    
    // Обводка радара
    if (borderShader)
    {
        dxSetShaderValue(borderShader, "UseTile", 0.0f);
        dxDrawShader(borderShader, m_radarX, m_radarY, m_squareSize + 5, m_squareSize + 5, 0.0f, tocolor(0,0,0,255), offsetX, offsetY, nullptr);
    }
    
    // Рисуем иконку игрока в центре радара с поворотом
    if (playerIconTexture)
    {
        // Размер иконки игрока
        float iconSize = 32.0f;
        // Центр радара
        float centerX = m_radarX + m_squareSize * 0.5f;
        float centerY = m_radarY + m_squareSize * 0.5f;
        // Позиция иконки (центрируем)
        float iconX = centerX - iconSize * 0.5f;
        float iconY = centerY - iconSize * 0.5f;
        
        // Получаем угол поворота персонажа в радианах (с проверкой на существование)
        float playerRotation = 0.0f;
        if (m_cachedPlayer)
        {
            playerRotation = m_cachedPlayer->GetHeading();
            // В экранных координатах нужно инвертировать угол для правильного направления вращения
            playerRotation = -playerRotation + cameraRotation;
        }
        
        // Рисуем иконку с вращением
        dxDrawImage(playerIconTexture, iconX, iconY, iconSize, iconSize, tocolor(255, 255, 255, 255), playerRotation);
    }

    // Рисуем иконку севера на внешнем радиусе
    if (northIconTexture)
    {
        // Размер иконки (масштабируем относительно базового размера радара)
        const float baseSize = 265.0f;
        float scaleFactor = m_squareSize / baseSize;
        float northSize = 28.0f * scaleFactor;

        // Центр радара
        float centerX = m_radarX + m_squareSize * 0.5f;
        float centerY = m_radarY + m_squareSize * 0.5f;

        // Радиус размещения иконки по внешнему краю
        float radius = (m_squareSize * 0.5f) - northSize * 0.25f;

        // Угол для позиции (используем cameraRotation, смещаем на -90 градусов)
        float northAngle = cameraRotation - D3DX_PI * 0.5f;

        float northX = centerX + cosf(northAngle) * radius - northSize * 0.5f;
        float northY = centerY + sinf(northAngle) * radius - northSize * 0.5f;

        dxDrawImage(northIconTexture, northX, northY, northSize, northSize, tocolor(255, 255, 255, 255), 0);
    }
}

CVector2D Renderer::TransformWorldToRadarSpace(const CVector& worldPos)
{

    CVector playerPos = FindPlayerCoors();
    CVector2D playerPos2D(playerPos.x, playerPos.y);
    CVector2D worldPos2D(worldPos.x, worldPos.y);
    
    CVector2D delta = worldPos2D - playerPos2D;

    const float BASE_RADAR_RANGE = 3000.0f;
    float ourRadarRange = BASE_RADAR_RANGE / zoom;

    CVector2D normalized = delta / ourRadarRange;

    float rotatedX = CRadar::cachedSin * normalized.y + CRadar::cachedCos * normalized.x;
    float rotatedY = CRadar::cachedCos * normalized.y - CRadar::cachedSin * normalized.x;
    
    return CVector2D(rotatedX, rotatedY);
}

CVector2D Renderer::TransformRadarToScreenSpace(const CVector2D& radarPos)
{

    float centerX = m_radarX + m_squareSize * 0.5f;
    float centerY = m_radarY + m_squareSize * 0.5f;

    float screenX = centerX + radarPos.x * (m_squareSize * 0.5f);
    float screenY = centerY - radarPos.y * (m_squareSize * 0.5f); // Инвертируем Y
    
    return CVector2D(screenX, screenY);
}

IDirect3DTexture9* Renderer::GetSpriteTexture(CSprite2d* sprite)
{
    if (!sprite || !sprite->m_pTexture)
        return nullptr;
    
    // Получаем RwTexture из CSprite2d
    RwTexture* rwTexture = sprite->m_pTexture;
    
    // Получаем RwRaster из текстуры
    RwRaster* raster = RwTextureGetRaster(rwTexture);
    if (!raster)
        return nullptr;
    return nullptr;
}




void Renderer::dxDrawShader(ID3DXEffect* shaderEffect, float x, float y, float sx, float sy, float rotation, DWORD color, float offsetX, float offsetY, IDirect3DTexture9* textureOverride)
{
    if (!Initialize() || !m_device || !shaderEffect)
        return;

    // Создаем квадрат (зум применяется в шейдере)
    Vertex quad[4];
    CreateQuad(quad, x, y, sx, sy, color);
    
    // Сохраняем состояния рендеринга
    RenderStates savedStates = SaveRenderStates();
    
    // Устанавливаем вершинную декларацию
    IDirect3DVertexDeclaration9* vertDecl = SetupVertexDeclaration();
    
    // Создаем матрицу трансформации без вращения (вращение применяется в шейдере)
    float centerX = x + sx * 0.5f;
    float centerY = y + sy * 0.5f;
    D3DXMATRIX transform = CreateTransformMatrix(centerX, centerY, 0.0f);
    
    // Рисуем с шейдером (передаем смещение и вращение)
    DrawWithShader(shaderEffect, transform, quad, offsetX, offsetY, rotation, textureOverride);
    
    // Освобождаем вершинную декларацию
    if (vertDecl)
        vertDecl->Release();
    
    // Восстанавливаем состояния
    RestoreRenderStates(savedStates);
}

void Renderer::CreateQuad(Vertex* quad, float x, float y, float sx, float sy, DWORD color)
{
    float screenWidth = SCREEN_WIDTH;
    float screenHeight = SCREEN_HEIGHT;
    
    float left = x;
    float right = x + sx;
    float top = y;
    float bottom = y + sy;
    
    // Преобразуем координаты экрана в нормализованные (-1 до 1)
    quad[0].x = (left / screenWidth) * 2.0f - 1.0f;
    quad[0].y = 1.0f - (top / screenHeight) * 2.0f;
    quad[0].z = 0.0f;
    quad[0].color = color;
    
    quad[1].x = (right / screenWidth) * 2.0f - 1.0f;
    quad[1].y = 1.0f - (top / screenHeight) * 2.0f;
    quad[1].z = 0.0f;
    quad[1].color = color;
    
    quad[2].x = (left / screenWidth) * 2.0f - 1.0f;
    quad[2].y = 1.0f - (bottom / screenHeight) * 2.0f;
    quad[2].z = 0.0f;
    quad[2].color = color;
    
    quad[3].x = (right / screenWidth) * 2.0f - 1.0f;
    quad[3].y = 1.0f - (bottom / screenHeight) * 2.0f;
    quad[3].z = 0.0f;
    quad[3].color = color;
    
    // UV координаты без зума (зум применяется в шейдере)
    // Верх-лево
    quad[0].u = 0.0f;
    quad[0].v = 0.0f;
    
    // Верх-право
    quad[1].u = 1.0f;
    quad[1].v = 0.0f;
    
    // Низ-лево
    quad[2].u = 0.0f;
    quad[2].v = 1.0f;
    
    // Низ-право
    quad[3].u = 1.0f;
    quad[3].v = 1.0f;
}

Renderer::RenderStates Renderer::SaveRenderStates()
{
    RenderStates states;
    m_device->GetFVF(&states.fvf);
    m_device->GetTexture(0, &states.texture);
    m_device->GetVertexDeclaration(&states.vertexDecl);
    m_device->GetSamplerState(0, D3DSAMP_ADDRESSU, &states.samplerStateU);
    m_device->GetSamplerState(0, D3DSAMP_ADDRESSV, &states.samplerStateV);
    m_device->GetSamplerState(0, D3DSAMP_MINFILTER, &states.samplerMinFilter);
    m_device->GetSamplerState(0, D3DSAMP_MAGFILTER, &states.samplerMagFilter);
    m_device->GetVertexShader(&states.vertexShader);
    m_device->GetPixelShader(&states.pixelShader);
    m_device->GetRenderState(D3DRS_ALPHABLENDENABLE, &states.alphaBlendEnable);
    m_device->GetRenderState(D3DRS_SRCBLEND, &states.srcBlend);
    m_device->GetRenderState(D3DRS_DESTBLEND, &states.destBlend);
    m_device->GetRenderState(D3DRS_ZENABLE, &states.zEnable);
    m_device->GetRenderState(D3DRS_ZWRITEENABLE, &states.zWriteEnable);
    m_device->GetTransform(D3DTS_WORLD, &states.worldMatrix);
    m_device->GetTransform(D3DTS_VIEW, &states.viewMatrix);
    m_device->GetTransform(D3DTS_PROJECTION, &states.projMatrix);
    return states;
}

void Renderer::RestoreRenderStates(const RenderStates& states)
{
    m_device->SetVertexDeclaration(states.vertexDecl);
    m_device->SetFVF(states.fvf);
    m_device->SetTexture(0, states.texture);
    m_device->SetSamplerState(0, D3DSAMP_ADDRESSU, states.samplerStateU);
    m_device->SetSamplerState(0, D3DSAMP_ADDRESSV, states.samplerStateV);
    m_device->SetSamplerState(0, D3DSAMP_MINFILTER, states.samplerMinFilter);
    m_device->SetSamplerState(0, D3DSAMP_MAGFILTER, states.samplerMagFilter);
    m_device->SetVertexShader(states.vertexShader);
    m_device->SetPixelShader(states.pixelShader);
    m_device->SetRenderState(D3DRS_ALPHABLENDENABLE, states.alphaBlendEnable);
    m_device->SetRenderState(D3DRS_SRCBLEND, states.srcBlend);
    m_device->SetRenderState(D3DRS_DESTBLEND, states.destBlend);
    m_device->SetRenderState(D3DRS_ZENABLE, states.zEnable);
    m_device->SetRenderState(D3DRS_ZWRITEENABLE, states.zWriteEnable);
    m_device->SetTransform(D3DTS_WORLD, &states.worldMatrix);
    m_device->SetTransform(D3DTS_VIEW, &states.viewMatrix);
    m_device->SetTransform(D3DTS_PROJECTION, &states.projMatrix);
    if (states.texture)
        states.texture->Release();
    if (states.vertexShader)
        states.vertexShader->Release();
    if (states.pixelShader)
        states.pixelShader->Release();
}

IDirect3DVertexDeclaration9* Renderer::SetupVertexDeclaration()
{
    D3DVERTEXELEMENT9 decl[] =
    {
        { 0, 0,  D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
        { 0, 12, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0 },
        { 0, 16, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
        D3DDECL_END()
    };
    
    IDirect3DVertexDeclaration9* vertDecl = nullptr;
    m_device->CreateVertexDeclaration(decl, &vertDecl);
    m_device->SetVertexDeclaration(vertDecl);
    m_device->SetFVF(0);
    
    return vertDecl;
}

D3DXMATRIX Renderer::CreateTransformMatrix(float centerX, float centerY, float rotation)
{
    float screenWidth = SCREEN_WIDTH;
    float screenHeight = SCREEN_HEIGHT;
    
    // Преобразуем центр в нормализованные координаты
    float nCenterX = (centerX / screenWidth) * 2.0f - 1.0f;
    float nCenterY = 1.0f - (centerY / screenHeight) * 2.0f;
    
    D3DXMATRIX matTranslateToCenter, matRotate, matTranslateBack, matFinal;
    D3DXMatrixTranslation(&matTranslateToCenter, -nCenterX, -nCenterY, 0.0f);
    D3DXMatrixRotationZ(&matRotate, D3DXToRadian(rotation));
    D3DXMatrixTranslation(&matTranslateBack, nCenterX, nCenterY, 0.0f);
    
    D3DXMatrixMultiply(&matFinal, &matTranslateToCenter, &matRotate);
    D3DXMatrixMultiply(&matFinal, &matFinal, &matTranslateBack);
    
    return matFinal;
}

void Renderer::DrawWithShader(ID3DXEffect* shaderEffect, const D3DXMATRIX& transform, Vertex* quad, float offsetX, float offsetY, float rotation, IDirect3DTexture9* textureOverride)
{
    // Ищем технику шейдера
    D3DXHANDLE technique = shaderEffect->GetTechniqueByName("Circle");
    if (!technique)
        technique = shaderEffect->GetTechniqueByName("Border");
    if (!technique)
        technique = shaderEffect->GetTechniqueByName("SimpleTexture");
    
    if (!technique)
        return;
    
    // Устанавливаем технику и матрицу
    shaderEffect->SetTechnique(technique);
    shaderEffect->SetMatrix("WorldViewProj", &transform);
    
    // Устанавливаем параметр зума в шейдер
    D3DXHANDLE zoomHandle = shaderEffect->GetParameterByName(nullptr, "Zoom");
    if (zoomHandle)
    {
        shaderEffect->SetFloat(zoomHandle, zoom);
    }
    
    // Устанавливаем смещение текстуры в шейдер
    D3DXHANDLE offsetHandle = shaderEffect->GetParameterByName(nullptr, "Offset");
    if (offsetHandle)
    {
        D3DXVECTOR2 offset(offsetX, offsetY);
        shaderEffect->SetValue(offsetHandle, &offset, sizeof(D3DXVECTOR2));
    }
    
    // Устанавливаем угол вращения текстуры в шейдер (rotation уже в радианах)
    D3DXHANDLE rotationHandle = shaderEffect->GetParameterByName(nullptr, "Rotation");
    if (rotationHandle)
    {
        shaderEffect->SetFloat(rotationHandle, rotation);
    }
    
    // Устанавливаем текстуру (тайл или общая)
    IDirect3DTexture9* textureToUse = textureOverride ? textureOverride : radarMapTexture;
    if (textureToUse)
    {
        // Устанавливаем текстуру через effect параметр
        D3DXHANDLE textureHandle = shaderEffect->GetParameterByName(nullptr, "sTexture");
        if (textureHandle)
        {
            shaderEffect->SetTexture(textureHandle, textureToUse);
        }
        
        // Также устанавливаем текстуру на уровне устройства (stage 0)
        m_device->SetTexture(0, textureToUse);
        m_device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        m_device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        m_device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        m_device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    }
    
    // Рисуем
    UINT numPasses = 0;
    shaderEffect->Begin(&numPasses, 0);
    
    for (UINT pass = 0; pass < numPasses; pass++)
    {
        shaderEffect->BeginPass(pass);
        shaderEffect->CommitChanges();
        
        m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
        
        shaderEffect->EndPass();
    }
    
    shaderEffect->End();
}

void Renderer::dxSetShaderValue(ID3DXEffect* shaderEffect, const char* parameterName, float value)
{
    if (!shaderEffect || !parameterName)
        return;
    
    D3DXHANDLE handle = shaderEffect->GetParameterByName(nullptr, parameterName);
    if (handle)
        shaderEffect->SetFloat(handle, value);
}

void Renderer::dxSetShaderValue(ID3DXEffect* shaderEffect, const char* parameterName, DWORD color)
{
    if (!shaderEffect || !parameterName)
        return;
    
    D3DXHANDLE handle = shaderEffect->GetParameterByName(nullptr, parameterName);
    if (handle)
    {
        // Преобразуем DWORD цвет в float4 вектор для шейдера
        // ARGB -> RGBA float4
        float r = ((color >> 16) & 0xFF) / 255.0f;
        float g = ((color >> 8) & 0xFF) / 255.0f;
        float b = (color & 0xFF) / 255.0f;
        float a = ((color >> 24) & 0xFF) / 255.0f;
        
        D3DXVECTOR4 colorVector(r, g, b, a);
        shaderEffect->SetVector(handle, &colorVector);
    }
}

void Renderer::dxDrawImage(IDirect3DTexture9* texture, float x, float y, float sx, float sy, DWORD color, float rotation)
{
    if (!Initialize() || !m_device || !texture)
        return;
    
    // Сохраняем состояния рендеринга
    RenderStates savedStates = SaveRenderStates();
    
    // Создаем квадрат в экранных координатах (RHW = 1.0 для 2D)
    struct SpriteVertex
    {
        float x, y, z, rhw;
        DWORD color;
        float u, v;
    };
    
    // Центр спрайта
    float centerX = x + sx * 0.5f;
    float centerY = y + sy * 0.5f;
    
    // Половины размеров
    float halfSx = sx * 0.5f;
    float halfSy = sy * 0.5f;
    
    // Локальные координаты вершин относительно центра
    float localX[4] = { -halfSx, halfSx, -halfSx, halfSx };
    float localY[4] = { -halfSy, -halfSy, halfSy, halfSy };
    
    // Применяем вращение если нужно
    float cosR = cosf(rotation);
    float sinR = sinf(rotation);
    
    SpriteVertex quad[4];
    
    // Применяем вращение к каждой вершине
    // В экранных координатах Y направлен вниз, поэтому инвертируем угол для правильного направления
    for (int i = 0; i < 4; i++)
    {
        float rotatedX = localX[i] * cosR - localY[i] * sinR;
        float rotatedY = localX[i] * sinR + localY[i] * cosR;
        
        quad[i].x = centerX + rotatedX;
        quad[i].y = centerY + rotatedY;
        quad[i].z = 0.0f;
        quad[i].rhw = 1.0f;
        quad[i].color = color;
    }
    
    // UV координаты
    quad[0].u = 0.0f; quad[0].v = 0.0f; // Верх-лево
    quad[1].u = 1.0f; quad[1].v = 0.0f; // Верх-право
    quad[2].u = 0.0f; quad[2].v = 1.0f; // Низ-лево
    quad[3].u = 1.0f; quad[3].v = 1.0f; // Низ-право
    
    // Настраиваем устройство для отрисовки без шейдера (FVF)
    m_device->SetVertexShader(nullptr);
    m_device->SetPixelShader(nullptr);
    m_device->SetVertexDeclaration(nullptr);
    m_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    
    // Устанавливаем матрицы трансформации для 2D рендеринга (ортографическая проекция)
    // Хотя с RHW матрицы не применяются, но нужно установить их для совместимости
    D3DXMATRIX matWorld, matView, matProj;
    D3DXMatrixIdentity(&matWorld);
    D3DXMatrixIdentity(&matView);
    D3DXMatrixOrthoOffCenterLH(&matProj, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 0.0f, 0.0f, 1.0f);
    m_device->SetTransform(D3DTS_WORLD, &matWorld);
    m_device->SetTransform(D3DTS_VIEW, &matView);
    m_device->SetTransform(D3DTS_PROJECTION, &matProj);
    
    // Устанавливаем текстуру и состояние сэмплера
    m_device->SetTexture(0, texture);
    m_device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    m_device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    m_device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    m_device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    
    // Устанавливаем TextureStageState (важно для правильной работы с цветом текстуры)
    m_device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    m_device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    m_device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    m_device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    m_device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    m_device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    
    // Включаем альфа-блендинг и отключаем Z-буфер
    m_device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    m_device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    m_device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    m_device->SetRenderState(D3DRS_ZENABLE, FALSE);
    m_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    m_device->SetRenderState(D3DRS_LIGHTING, FALSE);
    m_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    
    // Отрисовываем примитив
    m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(SpriteVertex));
    
    // Сбрасываем текстуру перед восстановлением состояний
    m_device->SetTexture(0, nullptr);
    
    // Восстанавливаем состояния
    RestoreRenderStates(savedStates);
}

void Renderer::dxSetShaderValue(ID3DXEffect* shaderEffect, const char* parameterName, const D3DXVECTOR4& vector)
{
    if (!shaderEffect || !parameterName)
        return;
    
    D3DXHANDLE handle = shaderEffect->GetParameterByName(nullptr, parameterName);
    if (handle)
        shaderEffect->SetVector(handle, &vector);
}

void Renderer::dxSetShaderValue(ID3DXEffect* shaderEffect, const char* parameterName, const D3DXMATRIX& matrix)
{
    if (!shaderEffect || !parameterName)
        return;
    
    D3DXHANDLE handle = shaderEffect->GetParameterByName(nullptr, parameterName);
    if (handle)
        shaderEffect->SetMatrix(handle, &matrix);
}
