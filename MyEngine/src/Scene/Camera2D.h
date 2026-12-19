#pragma once

#include "Component.h"

// 2D-камера. Один и тот же класс используется и для Game Camera
// (компонент на сущности сцены), и для Editor Camera (экземпляр в EditorLayer).
//
// Экранные координаты локальны для вьюпорта: (0, 0) — левый верхний угол,
// X вправо, Y вниз — как в Renderer2D.
class Camera2D : public Component
{
public:
    float positionX = 0.0f;
    float positionY = 0.0f;
    float zoom = 1.0f;

    // Основная игровая камера сцены (для будущего Runtime).
    bool isPrimary = true;

    void WorldToScreen(
        float worldX,
        float worldY,
        int viewportWidth,
        int viewportHeight,
        float& screenX,
        float& screenY
    ) const
    {
        const float safeZoom = GetSafeZoom();

        screenX = viewportWidth * 0.5f + (worldX - positionX) * safeZoom;
        screenY = viewportHeight * 0.5f + (worldY - positionY) * safeZoom;
    }

    void ScreenToWorld(
        float screenX,
        float screenY,
        int viewportWidth,
        int viewportHeight,
        float& worldX,
        float& worldY
    ) const
    {
        const float safeZoom = GetSafeZoom();

        worldX = positionX + (screenX - viewportWidth * 0.5f) / safeZoom;
        worldY = positionY + (screenY - viewportHeight * 0.5f) / safeZoom;
    }

    // Защита от деления на ноль и обращения масштаба,
    // если zoom задали некорректно (например, через Inspector).
    float GetSafeZoom() const
    {
        return zoom > 0.0001f ? zoom : 0.0001f;
    }
};
