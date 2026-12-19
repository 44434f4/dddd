#pragma once

#include <memory>

#include "../Graphics/Color.h"
#include "../Graphics/Texture.h"
#include "Component.h"

class SpriteRenderer : public Component
{
public:
    std::shared_ptr<Texture> texture;   // nullptr — однотонный квад цвета color

    Color color{ 1.0f, 1.0f, 1.0f, 1.0f };

    // Размер спрайта в пикселях. 0 — взять размер текстуры
    // (или 100 px, если текстуры нет).
    float width = 0.0f;
    float height = 0.0f;

    float GetRenderWidth() const
    {
        if (width > 0.0f)
        {
            return width;
        }

        return (texture && texture->IsValid())
            ? static_cast<float>(texture->GetWidth())
            : 100.0f;
    }

    float GetRenderHeight() const
    {
        if (height > 0.0f)
        {
            return height;
        }

        return (texture && texture->IsValid())
            ? static_cast<float>(texture->GetHeight())
            : 100.0f;
    }
};
