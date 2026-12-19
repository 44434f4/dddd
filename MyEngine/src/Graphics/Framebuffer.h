#pragma once

// Offscreen render target (цветовая текстура + FBO) для Scene View.
// Размер совпадает с размером области вьюпорта, поэтому изображение
// не растягивается при изменении окна.
class Framebuffer
{
public:
    Framebuffer() = default;
    ~Framebuffer();

    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    // Создаёт/пересоздаёт текстуру под указанный размер.
    // Если размер не изменился и FBO уже создан — ничего не делает.
    // Возвращает false при некорректном размере или неполном FBO.
    bool Resize(int newWidth, int newHeight);

    void Bind() const;
    static void Unbind();

    void Release();

    unsigned int GetTextureID() const { return colorTexture; }
    int GetWidth() const { return width; }
    int GetHeight() const { return height; }
    bool IsValid() const { return fbo != 0 && colorTexture != 0; }

private:
    unsigned int fbo = 0;
    unsigned int colorTexture = 0;
    int width = 0;
    int height = 0;
};
