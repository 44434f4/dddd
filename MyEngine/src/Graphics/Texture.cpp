#include "Texture.h"

#include <cstdio>
#include <algorithm>
#include <iostream>
#include <unordered_map>
#include <vector>

// windows.h должен идти до glad: иначе glad и windows.h
// по-разному определяют APIENTRY (предупреждение C4005).
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <glad/glad.h>

#define STB_IMAGE_IMPLEMENTATION
#include "../../third_party/stb/stb_image.h"

namespace
{
#ifdef _WIN32
    // stbi_load открывает файл через fopen, который на Windows не понимает
    // UTF-8 пути (например, кириллицу). Открываем файл сами через _wfopen.
    FILE* OpenFileUtf8(const std::string& path)
    {
        if (path.empty())
        {
            return nullptr;
        }

        const int wideLength = MultiByteToWideChar(
            CP_UTF8, 0, path.c_str(), -1, nullptr, 0);

        if (wideLength <= 0)
        {
            return nullptr;
        }

        std::wstring widePath(static_cast<size_t>(wideLength), L'\0');

        if (MultiByteToWideChar(
                CP_UTF8, 0, path.c_str(), -1,
                widePath.data(), wideLength) <= 0)
        {
            return nullptr;
        }

        FILE* file = nullptr;

        if (_wfopen_s(&file, widePath.c_str(), L"rb") != 0)
        {
            return nullptr;
        }

        return file;
    }
#endif
}

Texture::~Texture()
{
    Release();
}

Texture::Texture(Texture&& other) noexcept
    : textureID(other.textureID),
      width(other.width),
      height(other.height),
      path(std::move(other.path))
{
    other.textureID = 0;
    other.width = 0;
    other.height = 0;
}

Texture& Texture::operator=(Texture&& other) noexcept
{
    if (this == &other)
    {
        return *this;
    }

    Release();

    textureID = other.textureID;
    width = other.width;
    height = other.height;
    path = std::move(other.path);

    other.textureID = 0;
    other.width = 0;
    other.height = 0;

    return *this;
}

void Texture::Release()
{
    if (textureID != 0)
    {
        glDeleteTextures(1, &textureID);
        textureID = 0;
    }

    width = 0;
    height = 0;
}

std::shared_ptr<Texture> Texture::LoadFromFile(const std::string& path)
{
    static std::unordered_map<std::string, std::weak_ptr<Texture>> cache;

    auto cached = cache.find(path);
    if (cached != cache.end())
    {
        if (auto existing = cached->second.lock())
        {
            return existing;
        }
    }

    // Декодируем строки изображения снизу вверх, чтобы UV (0, 0)
    // соответствовали нижнему левому углу изображения, как в OpenGL.
    stbi_set_flip_vertically_on_load(true);

    int loadedWidth = 0;
    int loadedHeight = 0;
    int channels = 0;

    unsigned char* pixels = nullptr;
    std::string loadError;

#ifdef _WIN32
    if (FILE* file = OpenFileUtf8(path))
    {
        pixels = stbi_load_from_file(
            file, &loadedWidth, &loadedHeight, &channels, 4);

        if (pixels == nullptr)
        {
            const char* reason = stbi_failure_reason();
            loadError = reason ? reason : "unknown error";
        }

        fclose(file);
    }
    else
    {
        loadError = "can't open file";
    }
#else
    pixels = stbi_load(
        path.c_str(), &loadedWidth, &loadedHeight, &channels, 4);

    if (pixels == nullptr)
    {
        const char* reason = stbi_failure_reason();
        loadError = reason ? reason : "unknown error";
    }
#endif

    if (pixels == nullptr)
    {
        std::cout << "Failed to load texture '" << path << "': "
                  << loadError << '\n';
        return nullptr;
    }

    if (loadedWidth <= 0 || loadedHeight <= 0)
    {
        std::cout << "Failed to load texture '" << path
                  << "': invalid image size\n";
        stbi_image_free(pixels);
        return nullptr;
    }

    auto texture = std::shared_ptr<Texture>(new Texture());

    glGenTextures(1, &texture->textureID);
    glBindTexture(GL_TEXTURE_2D, texture->textureID);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA8,
        loadedWidth,
        loadedHeight,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        pixels
    );

    glBindTexture(GL_TEXTURE_2D, 0);

    stbi_image_free(pixels);

    texture->width = loadedWidth;
    texture->height = loadedHeight;
    texture->path = path;

    cache[path] = texture;

    return texture;
}

std::shared_ptr<Texture> Texture::LoadThumbnail(const std::string& path, int maxSize)
{
    if (maxSize <= 0)
    {
        maxSize = 64;
    }

    stbi_set_flip_vertically_on_load(true);

    int loadedWidth = 0;
    int loadedHeight = 0;
    int channels = 0;

    unsigned char* pixels = nullptr;

#ifdef _WIN32
    if (FILE* file = OpenFileUtf8(path))
    {
        pixels = stbi_load_from_file(
            file, &loadedWidth, &loadedHeight, &channels, 4);
        fclose(file);
    }
#else
    pixels = stbi_load(
        path.c_str(), &loadedWidth, &loadedHeight, &channels, 4);
#endif

    if (pixels == nullptr || loadedWidth <= 0 || loadedHeight <= 0)
    {
        if (pixels != nullptr)
        {
            stbi_image_free(pixels);
        }

        return nullptr;
    }

    // Размер миниатюры с сохранением пропорций.
    int thumbWidth = loadedWidth;
    int thumbHeight = loadedHeight;

    if (loadedWidth > maxSize || loadedHeight > maxSize)
    {
        if (loadedWidth >= loadedHeight)
        {
            thumbWidth = maxSize;
            thumbHeight = std::max(1, loadedHeight * maxSize / loadedWidth);
        }
        else
        {
            thumbHeight = maxSize;
            thumbWidth = std::max(1, loadedWidth * maxSize / loadedHeight);
        }
    }

    std::vector<unsigned char> thumbnailData;
    const unsigned char* uploadPixels = pixels;

    if (thumbWidth != loadedWidth || thumbHeight != loadedHeight)
    {
        thumbnailData.resize(
            static_cast<size_t>(thumbWidth) *
            static_cast<size_t>(thumbHeight) * 4);

        // Box-фильтр с учётом альфы, чтобы края прозрачных PNG не темнели.
        for (int y = 0; y < thumbHeight; ++y)
        {
            const int srcY0 = y * loadedHeight / thumbHeight;
            const int srcY1 = std::max(srcY0 + 1, (y + 1) * loadedHeight / thumbHeight);

            for (int x = 0; x < thumbWidth; ++x)
            {
                const int srcX0 = x * loadedWidth / thumbWidth;
                const int srcX1 = std::max(srcX0 + 1, (x + 1) * loadedWidth / thumbWidth);

                unsigned long long sumR = 0;
                unsigned long long sumG = 0;
                unsigned long long sumB = 0;
                unsigned long long sumA = 0;
                unsigned long long count = 0;

                for (int sy = srcY0; sy < srcY1; ++sy)
                {
                    const unsigned char* row =
                        pixels + static_cast<size_t>(sy) * loadedWidth * 4;

                    for (int sx = srcX0; sx < srcX1; ++sx)
                    {
                        const unsigned char* p = row + sx * 4;
                        const unsigned long long a = p[3];

                        sumR += static_cast<unsigned long long>(p[0]) * a;
                        sumG += static_cast<unsigned long long>(p[1]) * a;
                        sumB += static_cast<unsigned long long>(p[2]) * a;
                        sumA += a;
                        ++count;
                    }
                }

                unsigned char* dst = thumbnailData.data() +
                    (static_cast<size_t>(y) * thumbWidth + x) * 4;

                if (sumA > 0 && count > 0)
                {
                    dst[0] = static_cast<unsigned char>(sumR / sumA);
                    dst[1] = static_cast<unsigned char>(sumG / sumA);
                    dst[2] = static_cast<unsigned char>(sumB / sumA);
                    dst[3] = static_cast<unsigned char>(sumA / count);
                }
                else
                {
                    dst[0] = 0;
                    dst[1] = 0;
                    dst[2] = 0;
                    dst[3] = 0;
                }
            }
        }

        uploadPixels = thumbnailData.data();
    }

    auto texture = std::shared_ptr<Texture>(new Texture());

    glGenTextures(1, &texture->textureID);
    glBindTexture(GL_TEXTURE_2D, texture->textureID);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA8,
        thumbWidth,
        thumbHeight,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        uploadPixels
    );

    glBindTexture(GL_TEXTURE_2D, 0);

    stbi_image_free(pixels);

    texture->width = thumbWidth;
    texture->height = thumbHeight;
    texture->path = path;

    return texture;
}
