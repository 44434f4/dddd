#include "Renderer2D.h"

#include "../Scene/SpriteRenderer.h"

#include <glad/glad.h>
#include <cmath>
#include <iostream>

unsigned int Renderer2D::VAO = 0;
unsigned int Renderer2D::VBO = 0;
unsigned int Renderer2D::shaderProgram = 0;
unsigned int Renderer2D::whiteTexture = 0;

namespace
{
    GLint uPositionLocation = -1;
    GLint uSizeLocation = -1;
    GLint uViewportSizeLocation = -1;
    GLint uRotationLocation = -1;
    GLint uUVRectLocation = -1;
    GLint uTextureLocation = -1;
    GLint uColorLocation = -1;
}

void Renderer2D::Init()
{
    const char* vertexSource = R"(
        #version 330 core

        layout(location = 0) in vec2 aPos;
        layout(location = 1) in vec2 aUV;

        uniform vec2 uPosition;
        uniform vec2 uSize;
        uniform vec2 uViewportSize;
        uniform float uRotation;
        uniform vec4 uUVRect;

        out vec2 vUV;

        void main()
        {
            float c = cos(uRotation);
            float s = sin(uRotation);

            vec2 offset = aPos * uSize;

            vec2 rotated = vec2(
                offset.x * c - offset.y * s,
                offset.x * s + offset.y * c
            );

            vec2 ndcOffset = rotated / uViewportSize * 2.0;

            gl_Position = vec4(
                uPosition + ndcOffset,
                0.0,
                1.0
            );

            vUV = uUVRect.xy + aUV * (uUVRect.zw - uUVRect.xy);
        }
    )";

    const char* fragmentSource = R"(
        #version 330 core

        in vec2 vUV;

        out vec4 FragColor;

        uniform sampler2D uTexture;
        uniform vec4 uColor;

        void main()
        {
            FragColor = texture(uTexture, vUV) * uColor;
        }
    )";

    unsigned int vertexShader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertexShader, 1, &vertexSource, nullptr);
    glCompileShader(vertexShader);

    int success = 0;
    glGetShaderiv(vertexShader, GL_COMPILE_STATUS, &success);

    if (!success)
    {
        char infoLog[512];
        glGetShaderInfoLog(vertexShader, 512, nullptr, infoLog);
        std::cout << "Vertex shader error:\n" << infoLog << '\n';
        glDeleteShader(vertexShader);
        return;
    }

    unsigned int fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragmentShader, 1, &fragmentSource, nullptr);
    glCompileShader(fragmentShader);

    glGetShaderiv(fragmentShader, GL_COMPILE_STATUS, &success);

    if (!success)
    {
        char infoLog[512];
        glGetShaderInfoLog(fragmentShader, 512, nullptr, infoLog);
        std::cout << "Fragment shader error:\n" << infoLog << '\n';
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        return;
    }

    shaderProgram = glCreateProgram();

    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);

    glGetProgramiv(shaderProgram, GL_LINK_STATUS, &success);

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    if (!success)
    {
        char infoLog[512];
        glGetProgramInfoLog(shaderProgram, 512, nullptr, infoLog);
        std::cout << "Shader linking error:\n" << infoLog << '\n';

        glDeleteProgram(shaderProgram);
        shaderProgram = 0;
        return;
    }

    uPositionLocation = glGetUniformLocation(shaderProgram, "uPosition");
    uSizeLocation = glGetUniformLocation(shaderProgram, "uSize");
    uViewportSizeLocation = glGetUniformLocation(shaderProgram, "uViewportSize");
    uRotationLocation = glGetUniformLocation(shaderProgram, "uRotation");
    uUVRectLocation = glGetUniformLocation(shaderProgram, "uUVRect");
    uTextureLocation = glGetUniformLocation(shaderProgram, "uTexture");
    uColorLocation = glGetUniformLocation(shaderProgram, "uColor");

    // Квад: позиция (x, y) + UV (u, v) для каждой вершины.
    const float vertices[] = {
        -0.5f, -0.5f, 0.0f, 0.0f,
         0.5f, -0.5f, 1.0f, 0.0f,
         0.5f,  0.5f, 1.0f, 1.0f,

        -0.5f, -0.5f, 0.0f, 0.0f,
         0.5f,  0.5f, 1.0f, 1.0f,
        -0.5f,  0.5f, 0.0f, 1.0f
    };

    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);

    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);

    glBufferData(
        GL_ARRAY_BUFFER,
        sizeof(vertices),
        vertices,
        GL_STATIC_DRAW
    );

    const GLsizei stride = 4 * sizeof(float);

    glVertexAttribPointer(
        0, 2, GL_FLOAT, GL_FALSE, stride, (void*)0
    );
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(
        1, 2, GL_FLOAT, GL_FALSE, stride,
        (void*)(2 * sizeof(float))
    );
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    // Белая текстура 1x1 для отрисовки без текстуры.
    const unsigned char whitePixel[4] = { 255, 255, 255, 255 };

    glGenTextures(1, &whiteTexture);
    glBindTexture(GL_TEXTURE_2D, whiteTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA8,
        1, 1,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        whitePixel
    );
    glBindTexture(GL_TEXTURE_2D, 0);

    glUseProgram(shaderProgram);
    glUniform1i(uTextureLocation, 0);
    glUseProgram(0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer2D::Shutdown()
{
    if (shaderProgram != 0)
    {
        glDeleteProgram(shaderProgram);
        shaderProgram = 0;
    }

    if (VAO != 0)
    {
        glDeleteVertexArrays(1, &VAO);
        VAO = 0;
    }

    if (VBO != 0)
    {
        glDeleteBuffers(1, &VBO);
        VBO = 0;
    }

    if (whiteTexture != 0)
    {
        glDeleteTextures(1, &whiteTexture);
        whiteTexture = 0;
    }

    uPositionLocation = -1;
    uSizeLocation = -1;
    uViewportSizeLocation = -1;
    uRotationLocation = -1;
    uUVRectLocation = -1;
    uTextureLocation = -1;
    uColorLocation = -1;
}

void Renderer2D::DrawQuad(
    const Camera2D& camera,
    const Transform& transform,
    float widthPx,
    float heightPx,
    const Texture* texture,
    const Color& color,
    int viewportWidth,
    int viewportHeight
)
{
    if (shaderProgram == 0 ||
        viewportWidth <= 0 ||
        viewportHeight <= 0)
    {
        return;
    }

    const float zoom = camera.GetSafeZoom();

    // Камера: мировые координаты относительно позиции камеры,
    // масштабированные зумом. Y инвертируется для NDC.
    float positionX =
        (transform.positionX - camera.positionX) * zoom * 2.0f / viewportWidth;

    float positionY =
        -(transform.positionY - camera.positionY) * zoom * 2.0f / viewportHeight;

    float sizeX = widthPx * transform.scaleX * zoom;
    float sizeY = heightPx * transform.scaleY * zoom;

    float rotationRadians =
        transform.rotation * 3.14159265358979323846f / 180.0f;

    glUseProgram(shaderProgram);

    glUniform2f(uPositionLocation, positionX, positionY);
    glUniform2f(uSizeLocation, sizeX, sizeY);
    glUniform2f(
        uViewportSizeLocation,
        static_cast<float>(viewportWidth),
        static_cast<float>(viewportHeight)
    );
    glUniform1f(uRotationLocation, rotationRadians);
    glUniform4f(uUVRectLocation, 0.0f, 0.0f, 1.0f, 1.0f);
    glUniform4f(uColorLocation, color.r, color.g, color.b, color.a);

    glActiveTexture(GL_TEXTURE0);

    if (texture != nullptr && texture->IsValid())
    {
        glBindTexture(GL_TEXTURE_2D, texture->GetRendererID());
    }
    else
    {
        glBindTexture(GL_TEXTURE_2D, whiteTexture);
    }

    glBindVertexArray(VAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);

    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
}

void Renderer2D::DrawSprite(
    const Camera2D& camera,
    const Transform& transform,
    const SpriteRenderer& sprite,
    int viewportWidth,
    int viewportHeight
)
{
    DrawQuad(
        camera,
        transform,
        sprite.GetRenderWidth(),
        sprite.GetRenderHeight(),
        sprite.texture.get(),
        sprite.color,
        viewportWidth,
        viewportHeight
    );
}

void Renderer2D::DrawRect(
    const Camera2D& camera,
    const Transform& transform,
    int viewportWidth,
    int viewportHeight
)
{
    DrawQuad(
        camera,
        transform,
        100.0f,
        100.0f,
        nullptr,
        Color{ 0.2f, 0.7f, 1.0f, 1.0f },
        viewportWidth,
        viewportHeight
    );
}
