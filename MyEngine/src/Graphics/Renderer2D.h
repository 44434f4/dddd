#pragma once

#include "../Scene/Camera2D.h"
#include "../Scene/Transform.h"
#include "Color.h"

class SpriteRenderer;
class Texture;

class Renderer2D
{
public:
    static void Init();
    static void Shutdown();

    static void DrawQuad(
        const Camera2D& camera,
        const Transform& transform,
        float widthPx,
        float heightPx,
        const Texture* texture,
        const Color& color,
        int viewportWidth,
        int viewportHeight
    );

    static void DrawSprite(
        const Camera2D& camera,
        const Transform& transform,
        const SpriteRenderer& sprite,
        int viewportWidth,
        int viewportHeight
    );

    // Отрисовка однотонного квадрата 100x100 (с учётом масштаба Transform).
    static void DrawRect(
        const Camera2D& camera,
        const Transform& transform,
        int viewportWidth,
        int viewportHeight
    );

private:
    static unsigned int VAO;
    static unsigned int VBO;
    static unsigned int shaderProgram;
    static unsigned int whiteTexture;
};
