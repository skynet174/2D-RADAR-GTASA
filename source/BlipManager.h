#pragma once

#include <game_sa/CRadar.h>

class Renderer;

class BlipManager
{
public:
    BlipManager(Renderer* renderer);
    ~BlipManager();

    // Отрисовывает все блипы из массива игры
    void DrawBlips();

    // Обрабатывает перехваченный вызов DrawRadarSprite от модов
    void OnDrawRadarSprite(unsigned short spriteId, float gameScreenX, float gameScreenY, unsigned char alpha);

    // Обрабатывает перехваченный вызов DrawCoordBlip от модов
    void OnDrawCoordBlip(int blipArrId, unsigned char isSprite);

private:
    Renderer* m_renderer;
    bool m_initialized;

    // Центр радара на экране
    float m_radarCenterX;
    float m_radarCenterY;
    float m_radarSize;

    // Вспомогательные методы
    void UpdateRadarBounds();
    bool IsBlipVisible(const CVector2D& screenPos) const;
    void DrawBlipSprite(const tRadarTrace& trace, const CVector2D& screenPos);
    void DrawBlipTrace(const tRadarTrace& trace, const CVector2D& screenPos, const CVector& worldPos);
    CRGBA GetBlipColor(const tRadarTrace& trace) const;
};
