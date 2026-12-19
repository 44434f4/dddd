#pragma once

#include <memory>
#include <string>

class Texture
{
public:
    Texture() = default;
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;

    // Загружает изображение с диска (PNG, JPG, BMP, TGA, ...).
    // При ошибке пишет сообщение в лог и возвращает nullptr.
    // Повторный вызов с тем же путём возвращает уже загруженную текстуру,
    // пока она кем-то используется.
    static std::shared_ptr<Texture> LoadFromFile(const std::string& path);

    // Загружает уменьшенную копию изображения (не больше maxSize пикселей
    // по большей стороне) для превью в редакторе. Не использует кэш LoadFromFile.
    // При ошибке возвращает nullptr.
    static std::shared_ptr<Texture> LoadThumbnail(const std::string& path, int maxSize);

    unsigned int GetRendererID() const { return textureID; }
    int GetWidth() const { return width; }
    int GetHeight() const { return height; }
    const std::string& GetPath() const { return path; }
    bool IsValid() const { return textureID != 0; }

private:
    void Release();

    unsigned int textureID = 0;
    int width = 0;
    int height = 0;
    std::string path;
};
