#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "../Graphics/Framebuffer.h"
#include "../Scene/Camera2D.h"
#include "../Scene/Scene.h"

class EditorLayer
{
public:
    static void Init();
    static void Shutdown();
    static void Render();

    // Рисует сцену в привязанный Framebuffer (вьюпорт Scene View).
    static void RenderScene(const Camera2D& camera, int width, int height);

    static void Log(const std::string& message);

    // Открыть сцену из файла (меню File и Content Browser).
    static void OpenScene(const std::filesystem::path& filePath);

    // Открыть диалог Save As с предзаполненной папкой (Content Browser).
    static void RequestSaveSceneAs(const std::filesystem::path& directory);

private:
    static bool SaveSceneTo(const std::filesystem::path& filePath);

    static Scene scene;

    static std::filesystem::path currentScenePath;
    static char saveAsBuffer[260];
    static char loadPathBuffer[260];
    static bool saveAsPopupRequested;
    static bool loadPopupRequested;
    static int selectedSceneIndex;

    // Камера редактора. Навигация меняет только её и не трогает
    // Game Camera (компонент Camera2D на сущности сцены).
    static Camera2D editorCamera;

    // Offscreen-таргет вьюпорта Scene View.
    static Framebuffer sceneFramebuffer;

    static EntityID selectedEntity;
    static EntityID draggingEntity;
    static bool isDragging;
    static float dragOffsetX;
    static float dragOffsetY;
    static std::vector<std::string> consoleMessages;

    // Координаты в мировом пространстве.
    static EntityID FindEntityAtPosition(float worldX, float worldY);
};
