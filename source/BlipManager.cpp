#include "BlipManager.h"
#include "Renderer.h"
#include <game_sa/common.h>
#include <game_sa/CCamera.h>
#include <cmath>

BlipManager::BlipManager(Renderer* renderer)
    : m_renderer(renderer)
    , m_initialized(false)
    , m_radarCenterX(0.0f)
    , m_radarCenterY(0.0f)
    , m_radarSize(0.0f)
{
    if (m_renderer)
        m_initialized = true;
}

BlipManager::~BlipManager()
{
    m_renderer = nullptr;
    m_initialized = false;
}

void BlipManager::UpdateRadarBounds()
{
    if (!m_renderer)
        return;

    // Получаем размеры радара из Renderer
    m_radarSize = m_renderer->GetRadarSize();
    m_radarCenterX = m_renderer->GetRadarX() + m_radarSize * 0.5f;
    m_radarCenterY = m_renderer->GetRadarY() + m_radarSize * 0.5f;
}

bool BlipManager::IsBlipVisible(const CVector2D& screenPos) const
{
    float screenDist = sqrtf((screenPos.x - m_radarCenterX) * (screenPos.x - m_radarCenterX) + 
                             (screenPos.y - m_radarCenterY) * (screenPos.y - m_radarCenterY));
    return screenDist <= m_radarSize * 0.55f;
}

CRGBA BlipManager::GetBlipColor(const tRadarTrace& trace) const
{
    unsigned int colourIndex = trace.m_nColour;

    // Исправление цвета для меток заданий
    if (trace.m_nBlipType == BLIP_COORD || trace.m_nBlipType == BLIP_CONTACTPOINT || 
        trace.m_nBlipType == 4 || trace.m_nBlipType == 5 ||
        trace.m_nRadarSprite == RADAR_SPRITE_WAYPOINT)
    {
        colourIndex = BLIP_COLOUR_DESTINATION;
    }
    else if (colourIndex == BLIP_COLOUR_REDCOPY || colourIndex == 5)
    {
        if (trace.m_nBlipType == BLIP_COORD || trace.m_nBlipType == BLIP_CONTACTPOINT || 
            trace.m_nBlipType == 4 || trace.m_nBlipType == 5)
        {
            colourIndex = BLIP_COLOUR_DESTINATION;
        }
    }
    else
    {
        if (colourIndex > BLIP_COLOUR_DESTINATION)
            colourIndex = BLIP_COLOUR_DESTINATION;
    }

    unsigned int colorValue = CRadar::GetRadarTraceColour(
        colourIndex, 
        trace.m_bBright ? 1 : 0, 
        trace.m_bFriendly ? 1 : 0
    );

    return CRGBA(
        (colorValue >> 16) & 0xFF,
        (colorValue >> 8) & 0xFF,
        colorValue & 0xFF,
        (colorValue >> 24) & 0xFF
    );
}

void BlipManager::DrawBlipSprite(const tRadarTrace& trace, const CVector2D& screenPos)
{
    if (trace.m_nRadarSprite == RADAR_SPRITE_NONE || trace.m_nRadarSprite >= MAX_RADAR_SPRITES)
        return;

    CSprite2d* sprite = &CRadar::RadarBlipSprites[trace.m_nRadarSprite];
    if (!sprite || !sprite->m_pTexture)
        return;

    float iconSize = 32.0f + (trace.m_nBlipSize - 1) * 4.0f;
    CRect rect(
        screenPos.x - iconSize * 0.5f,
        screenPos.y - iconSize * 0.5f,
        screenPos.x + iconSize * 0.5f,
        screenPos.y + iconSize * 0.5f
    );

    // Определяем, какие спрайты НЕ должны тонироваться цветом
    bool skipColorTint = (
        trace.m_nRadarSprite == RADAR_SPRITE_PROPERTYG ||
        trace.m_nRadarSprite == RADAR_SPRITE_PROPERTYR ||
        trace.m_nRadarSprite == RADAR_SPRITE_NORTH ||
        trace.m_nRadarSprite == RADAR_SPRITE_CENTRE ||
        trace.m_nRadarSprite == RADAR_SPRITE_MAP_HERE ||
        trace.m_nRadarSprite == RADAR_SPRITE_WHITE
    );

    if (skipColorTint)
    {
        CRGBA whiteColor(255, 255, 255, 255);
        sprite->Draw(rect, whiteColor);
    }
    else
    {
        CRGBA spriteColor = GetBlipColor(trace);
        sprite->Draw(rect, spriteColor);
    }
}

void BlipManager::DrawBlipTrace(const tRadarTrace& trace, const CVector2D& screenPos, const CVector& worldPos)
{
    CVector playerPos = FindPlayerCoors();
    float zDiff = worldPos.z - playerPos.z;
    eRadarTraceHeight height = RADAR_TRACE_NORMAL;

    if (zDiff > 2.0f)
        height = RADAR_TRACE_LOW;
    else if (zDiff < -4.0f)
        height = RADAR_TRACE_HIGH;

    unsigned int size = trace.m_nBlipSize;
    CRGBA traceColor = GetBlipColor(trace);

    CRadar::ShowRadarTraceWithHeight(
        screenPos.x, screenPos.y,
        size,
        traceColor.r, traceColor.g, traceColor.b, traceColor.a,
        height
    );
}

void BlipManager::DrawBlips()
{
    if (!m_initialized || !m_renderer || !CRadar::ms_RadarTrace)
        return;

    UpdateRadarBounds();

    CVector playerPos = FindPlayerCoors();
    float centerX = m_radarCenterX;
    float centerY = m_radarCenterY;

    // Проходим по всем blips с приоритетами
    for (int priority = 1; priority < 4; priority++)
    {
        for (int i = 0; i < MAX_RADAR_TRACES; i++)
        {
            tRadarTrace& trace = CRadar::ms_RadarTrace[i];

            // Пропускаем неактивные blips
            if (trace.m_nBlipType == BLIP_NONE)
                continue;

            // Проверяем отображение
            if (trace.m_nBlipDisplay == BLIP_DISPLAY_NEITHER || trace.m_nBlipDisplay == BLIP_DISPLAY_MARKER_ONLY)
                continue;

            // Проверяем приоритет отображения
            bool hasSprite = (trace.m_nRadarSprite != RADAR_SPRITE_NONE && trace.m_nRadarSprite < MAX_RADAR_SPRITES);
            bool isWaypoint = (trace.m_nRadarSprite == RADAR_SPRITE_WAYPOINT);
            if (hasSprite && !isWaypoint && !CRadar::DisplayThisBlip(trace.m_nRadarSprite, priority))
                continue;

            // Получаем мировую позицию
            CVector worldPos = trace.m_vecPos;
            if (trace.m_pEntryExit)
            {
                worldPos = trace.m_vecPos;
            }

            // Преобразуем в координаты радара
            CVector2D radarPos = m_renderer->TransformWorldToRadarSpace(worldPos);

            // Ограничиваем до единичного круга
            float dist = radarPos.Magnitude();
            if (dist > 1.0f)
            {
                radarPos.Normalize();
            }

            // Преобразуем в экранные координаты
            CVector2D screenPos = m_renderer->TransformRadarToScreenSpace(radarPos);

            // Проверяем видимость
            if (!IsBlipVisible(screenPos))
                continue;

            // Рендерим в зависимости от типа
            if (hasSprite)
            {
                DrawBlipSprite(trace, screenPos);
            }
            else
            {
                DrawBlipTrace(trace, screenPos, worldPos);
            }
        }
    }
}

void BlipManager::OnDrawRadarSprite(unsigned short spriteId, float gameScreenX, float gameScreenY, unsigned char alpha)
{
    if (!m_initialized || spriteId >= MAX_RADAR_SPRITES)
        return;

    // Проверяем, находятся ли координаты в области оригинального радара
    CRect originalRadarRect = CRadar::m_radarRect;

    if (gameScreenX < originalRadarRect.left || gameScreenX > originalRadarRect.right ||
        gameScreenY < originalRadarRect.top || gameScreenY > originalRadarRect.bottom)
    {
        return;
    }

    // Преобразуем экранные координаты игры в координаты нашего радара
    float normalizedX = (gameScreenX - originalRadarRect.left) / (originalRadarRect.right - originalRadarRect.left);
    float normalizedY = (gameScreenY - originalRadarRect.top) / (originalRadarRect.bottom - originalRadarRect.top);

    float radarX = normalizedX * 2.0f - 1.0f;
    float radarY = 1.0f - normalizedY * 2.0f;

    CVector2D radarPos(radarX, radarY);
    CVector2D screenPos = m_renderer->TransformRadarToScreenSpace(radarPos);

    float iconSize = 32.0f;
    CSprite2d* sprite = &CRadar::RadarBlipSprites[spriteId];
    if (sprite && sprite->m_pTexture)
    {
        CRect rect(
            screenPos.x - iconSize * 0.5f,
            screenPos.y - iconSize * 0.5f,
            screenPos.x + iconSize * 0.5f,
            screenPos.y + iconSize * 0.5f
        );

        CRGBA color(255, 255, 255, alpha);
        sprite->Draw(rect, color);
    }
}

void BlipManager::OnDrawCoordBlip(int blipArrId, unsigned char isSprite)
{
    if (!m_initialized || blipArrId < 0 || blipArrId >= MAX_RADAR_TRACES)
        return;

    tRadarTrace& trace = CRadar::ms_RadarTrace[blipArrId];

    if (trace.m_nBlipType == BLIP_NONE)
        return;

    CVector playerPos = FindPlayerCoors();
    CVector worldPos = trace.m_vecPos;

    if (trace.m_pEntryExit)
    {
        worldPos = trace.m_vecPos;
    }

    CVector2D radarPos = m_renderer->TransformWorldToRadarSpace(worldPos);

    float dist = radarPos.Magnitude();
    if (dist > 1.0f)
    {
        radarPos.Normalize();
    }

    CVector2D screenPos = m_renderer->TransformRadarToScreenSpace(radarPos);

    UpdateRadarBounds();
    if (!IsBlipVisible(screenPos))
        return;

    if (trace.m_nRadarSprite != RADAR_SPRITE_NONE && trace.m_nRadarSprite < MAX_RADAR_SPRITES && isSprite)
    {
        DrawBlipSprite(trace, screenPos);
    }
    else if (!isSprite)
    {
        DrawBlipTrace(trace, screenPos, worldPos);
    }
}
