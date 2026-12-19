#include <glad/glad.h>
#include "EditorLayer.h"
#include "ContentBrowserPanel.h"
#include "../Graphics/Renderer2D.h"
#include "../Scene/SceneSerializer.h"
#include "../Graphics/Texture.h"
#include "../Scene/SpriteRenderer.h"

#include <imgui.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <system_error>

Scene EditorLayer::scene;

std::filesystem::path EditorLayer::currentScenePath;
char EditorLayer::saveAsBuffer[260] = "";
char EditorLayer::loadPathBuffer[260] = "";
bool EditorLayer::saveAsPopupRequested = false;
bool EditorLayer::loadPopupRequested = false;
int EditorLayer::selectedSceneIndex = -1;
Camera2D EditorLayer::editorCamera;
Framebuffer EditorLayer::sceneFramebuffer;

EntityID EditorLayer::selectedEntity = INVALID_ENTITY;

EntityID EditorLayer::draggingEntity = INVALID_ENTITY;
bool EditorLayer::isDragging = false;

float EditorLayer::dragOffsetX = 0.0f;
float EditorLayer::dragOffsetY = 0.0f;

std::vector<std::string> EditorLayer::consoleMessages;

namespace
{
    namespace fs = std::filesystem;

    char texturePath[260] = "assets/textures/test.png";
    std::string lastLoadError;
    EntityID lastLoadErrorEntity = INVALID_ENTITY;

    std::string PathToUtf8(const fs::path& path)
    {
        const std::u8string u8 = path.u8string();

        return std::string(
            reinterpret_cast<const char*>(u8.data()),
            u8.size()
        );
    }

    fs::path Utf8ToPath(const std::string& text)
    {
        return fs::path(std::u8string(
            reinterpret_cast<const char8_t*>(text.data()),
            text.size()
        ));
    }

    // Сцены и файлы редактора можно сохранять только внутри Assets.
    bool IsPathInsideAssets(const fs::path& path)
    {
        std::error_code ec;

        const fs::path root = fs::weakly_canonical(
            fs::absolute(fs::path("Assets"), ec), ec);
        if (ec)
        {
            return false;
        }

        const fs::path target = fs::weakly_canonical(
            fs::absolute(path, ec), ec);
        if (ec)
        {
            return false;
        }

        auto rootIt = root.begin();
        auto targetIt = target.begin();

        for (; rootIt != root.end(); ++rootIt, ++targetIt)
        {
            if (targetIt == target.end() || *rootIt != *targetIt)
            {
                return false;
            }
        }

        return target != root;
    }

    std::string PathRelativeToProject(const fs::path& path)
    {
        std::error_code ec;
        const fs::path relative = fs::relative(path, fs::current_path(ec), ec);

        if (!ec && !relative.empty())
        {
            return PathToUtf8(relative);
        }

        return PathToUtf8(path);
    }

    std::string MakeUniqueName(const Scene& scene, const std::string& baseName)
    {
        for (int suffix = 0; ; ++suffix)
        {
            std::string candidate =
                (suffix == 0)
                    ? baseName
                    : baseName + " " + std::to_string(suffix);

            bool exists = false;

            for (const auto& entity : scene.GetEntities())
            {
                if (entity->name == candidate)
                {
                    exists = true;
                    break;
                }
            }

            if (!exists)
            {
                return candidate;
            }
        }
    }
}

void EditorLayer::Log(const std::string& message)
{
    consoleMessages.push_back(message);

    constexpr size_t maxMessages = 100;
    if (consoleMessages.size() > maxMessages)
    {
        consoleMessages.erase(consoleMessages.begin());
    }
}

void EditorLayer::Init()
{
    Log("Engine started!");

    EntityID player = scene.CreateEntity("Player");
    EntityID platform = scene.CreateEntity("Platform");
    EntityID wall = scene.CreateEntity("Wall");

    // Размещаем объекты отдельно друг от друга.
    scene.GetEntity(player)->transform.positionX = -150.0f;

    scene.GetEntity(platform)->transform.positionX = 0.0f;

    scene.GetEntity(wall)->transform.positionX = 150.0f;

    // Game Camera: живёт в сцене, редактор её не изменяет.
    EntityID cameraEntity = scene.CreateEntity("Main Camera");

    if (Entity* camera = scene.GetEntity(cameraEntity))
    {
        camera->AddComponent<Camera2D>();
    }

    currentScenePath.clear();
    saveAsPopupRequested = false;
    loadPopupRequested = false;
    selectedSceneIndex = -1;

    ContentBrowserPanel::Init();
}

void EditorLayer::Shutdown()
{
    scene.Clear();
    sceneFramebuffer.Release();
    ContentBrowserPanel::Shutdown();

    currentScenePath.clear();
    saveAsPopupRequested = false;
    loadPopupRequested = false;
    selectedSceneIndex = -1;

    selectedEntity = INVALID_ENTITY;
    draggingEntity = INVALID_ENTITY;
    isDragging = false;
    dragOffsetX = 0.0f;
    dragOffsetY = 0.0f;
}

void EditorLayer::Render()
{
    // Сбрасываем ссылки на сущности, удалённые с прошлого кадра.
    if (!scene.IsValid(selectedEntity))
    {
        selectedEntity = INVALID_ENTITY;
    }

    if (!scene.IsValid(draggingEntity))
    {
        draggingEntity = INVALID_ENTITY;
        isDragging = false;
    }

    if (selectedEntity != lastLoadErrorEntity)
    {
        lastLoadErrorEntity = selectedEntity;
        lastLoadError.clear();
    }

    // =========================================
    // MAIN MENU BAR
    // =========================================

    bool saveSceneRequested = false;
    bool saveSceneAsRequested = false;
    bool loadSceneRequested = false;

    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("File"))
        {
            if (ImGui::MenuItem("Save Scene", "Ctrl+S"))
            {
                saveSceneRequested = true;
            }

            if (ImGui::MenuItem("Save Scene As..."))
            {
                saveSceneAsRequested = true;
            }

            if (ImGui::MenuItem("Load Scene..."))
            {
                loadSceneRequested = true;
            }

            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }

    if (!ImGui::IsAnyItemActive() &&
        ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S))
    {
        saveSceneRequested = true;
    }

    if (saveSceneRequested)
    {
        if (currentScenePath.empty())
        {
            saveSceneAsRequested = true;
        }
        else
        {
            SaveSceneTo(currentScenePath);
        }
    }

    if (saveSceneAsRequested)
    {
        const std::string suggested = currentScenePath.empty()
            ? std::string("Assets/scenes/scene.scene")
            : PathRelativeToProject(currentScenePath);

        std::snprintf(saveAsBuffer, sizeof(saveAsBuffer), "%s", suggested.c_str());
        saveAsPopupRequested = true;
    }

    if (loadSceneRequested)
    {
        loadPopupRequested = true;
    }

    // =========================================
    // DOCKSPACE
    // =========================================

    ImGuiWindowFlags hostFlags =
        ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus |
        ImGuiWindowFlags_NoBackground;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(
        ImGuiStyleVar_WindowPadding,
        ImVec2(0.0f, 0.0f)
    );

    ImGui::Begin("DockSpaceHost", nullptr, hostFlags);

    ImGui::PopStyleVar(3);

    ImGui::DockSpace(
        ImGui::GetID("MyDockSpace"),
        ImVec2(0.0f, 0.0f),
        ImGuiDockNodeFlags_PassthruCentralNode
    );

    ImGui::End();

    // =========================================
    // ПЕРЕМЕННЫЕ ДЛЯ ПРОВЕРКИ ПАНЕЛЕЙ
    // =========================================

    // Удаление выбранной сущности и компонентов откладываем до конца
    // обработки панелей, чтобы не менять их во время работы с данными.
    bool deleteSelectedRequested = false;
    bool removeSpriteRequested = false;
    bool removeCameraRequested = false;

    // Перестановка в иерархии: применяется после обхода списка,
    // чтобы не менять его во время итерации.
    bool moveEntityRequested = false;
    EntityID moveEntityId = INVALID_ENTITY;
    size_t moveInsertIndex = 0;

    // =========================================
    // SCENE VIEW (вьюпорт сцены)
    // =========================================

    bool isViewportVisible = false;
    bool isViewportHovered = false;
    ImVec2 viewportImagePos(0.0f, 0.0f);
    int viewportWidth = 0;
    int viewportHeight = 0;

    if (ImGui::Begin("Scene View"))
    {
        const ImVec2 viewportAvail = ImGui::GetContentRegionAvail();

        viewportWidth = static_cast<int>(viewportAvail.x);
        viewportHeight = static_cast<int>(viewportAvail.y);

        if (viewportWidth > 0 && viewportHeight > 0 &&
            sceneFramebuffer.Resize(viewportWidth, viewportHeight))
        {
            RenderScene(
                editorCamera,
                sceneFramebuffer.GetWidth(),
                sceneFramebuffer.GetHeight()
            );

            viewportImagePos = ImGui::GetCursorScreenPos();

            // GL-текстура хранится снизу вверх, поэтому UV по Y перевёрнуты.
            ImGui::Image(
                static_cast<ImTextureID>(sceneFramebuffer.GetTextureID()),
                ImVec2(
                    static_cast<float>(sceneFramebuffer.GetWidth()),
                    static_cast<float>(sceneFramebuffer.GetHeight())
                ),
                ImVec2(0.0f, 1.0f),
                ImVec2(1.0f, 0.0f)
            );

            isViewportHovered = ImGui::IsItemHovered();
            isViewportVisible = true;
        }
    }

    ImGui::End();

    // =========================================
    // HIERARCHY
    // =========================================

    ImGui::Begin("Hierarchy");

    const auto& entities = scene.GetEntities();

    for (size_t i = 0; i < entities.size(); ++i)
    {
        const auto& entity = entities[i];
        EntityID currentId = entity->GetID();

        bool isSelected = (selectedEntity == currentId);

        if (ImGui::Selectable(
            entity->name.c_str(),
            isSelected,
            0,
            ImVec2(ImGui::GetContentRegionAvail().x, 0.0f)))
        {
            selectedEntity = currentId;

            isDragging = false;
            draggingEntity = INVALID_ENTITY;
        }

        // Источник перетаскивания: сущность.
        if (ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload(
                "HIERARCHY_ENTITY",
                &currentId,
                sizeof(EntityID)
            );

            ImGui::TextUnformatted(entity->name.c_str());
            ImGui::EndDragDropSource();
        }

        // Цель перетаскивания: вставка до или после строки
        // в зависимости от положения курсора в её пределах.
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload =
                    ImGui::AcceptDragDropPayload("HIERARCHY_ENTITY"))
            {
                const EntityID draggedId =
                    *static_cast<const EntityID*>(payload->Data);

                if (draggedId != currentId)
                {
                    const ImVec2 itemMin = ImGui::GetItemRectMin();
                    const ImVec2 itemSize = ImGui::GetItemRectSize();

                    const float mouseY = ImGui::GetIO().MousePos.y;
                    const bool insertAfter =
                        (mouseY - itemMin.y) > itemSize.y * 0.5f;

                    moveEntityRequested = true;
                    moveEntityId = draggedId;
                    moveInsertIndex = insertAfter ? i + 1 : i;
                }
            }

            ImGui::EndDragDropTarget();
        }
    }

    if (ImGui::IsWindowFocused() &&
        ImGui::IsKeyPressed(ImGuiKey_Delete) &&
        selectedEntity != INVALID_ENTITY)
    {
        deleteSelectedRequested = true;
    }

    ImGui::End();

    if (moveEntityRequested)
    {
        const auto& list = scene.GetEntities();

        size_t sourceIndex = list.size();
        for (size_t i = 0; i < list.size(); ++i)
        {
            if (list[i]->GetID() == moveEntityId)
            {
                sourceIndex = i;
                break;
            }
        }

        if (sourceIndex < list.size())
        {
            // moveInsertIndex задан в координатах до удаления источника.
            size_t newIndex = moveInsertIndex;
            if (newIndex > sourceIndex)
            {
                --newIndex;
            }

            scene.MoveEntity(moveEntityId, newIndex);
        }
    }

    // =========================================
    // INSPECTOR
    // =========================================

    ImGui::Begin("Inspector");

    Entity* selected = scene.GetEntity(selectedEntity);

    if (selected != nullptr)
    {
        ImGui::Text(
            "Selected: %s",
            selected->name.c_str()
        );

        // Поле переименования: буфер синхронизируется при смене выделения.
        static char nameBuffer[128] = "";
        static EntityID nameBufferEntity = INVALID_ENTITY;

        if (nameBufferEntity != selectedEntity)
        {
            nameBufferEntity = selectedEntity;
            std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", selected->name.c_str());
        }

        if (ImGui::InputText("Name", nameBuffer, IM_ARRAYSIZE(nameBuffer)))
        {
            selected->name = nameBuffer;
        }

        ImGui::Separator();
        ImGui::Text("Transform");

        ImGui::DragFloat(
            "Position X",
            &selected->transform.positionX,
            1.0f
        );

        ImGui::DragFloat(
            "Position Y",
            &selected->transform.positionY,
            1.0f
        );

        ImGui::DragFloat(
            "Scale X",
            &selected->transform.scaleX,
            0.01f,
            0.01f,
            100.0f
        );

        ImGui::DragFloat(
            "Scale Y",
            &selected->transform.scaleY,
            0.01f,
            0.01f,
            100.0f
        );

        ImGui::DragFloat(
            "Rotation",
            &selected->transform.rotation,
            1.0f
        );

        ImGui::Separator();

        SpriteRenderer* sprite =
            selected->GetComponent<SpriteRenderer>();

        if (sprite != nullptr)
        {
            ImGui::Text("Sprite Renderer");

            if (sprite->texture && sprite->texture->IsValid())
            {
                ImGui::Text(
                    "Texture: %s (%dx%d)",
                    sprite->texture->GetPath().c_str(),
                    sprite->texture->GetWidth(),
                    sprite->texture->GetHeight()
                );
            }
            else
            {
                ImGui::Text("Texture: none");
            }

            ImGui::DragFloat(
                "Width",
                &sprite->width,
                1.0f,
                0.0f,
                10000.0f
            );

            ImGui::DragFloat(
                "Height",
                &sprite->height,
                1.0f,
                0.0f,
                10000.0f
            );

            if (sprite->width <= 0.0f || sprite->height <= 0.0f)
            {
                ImGui::TextDisabled("0 = size from texture");
            }

            ImGui::ColorEdit4("Color", &sprite->color.r);

            ImGui::InputText(
                "Texture path",
                texturePath,
                IM_ARRAYSIZE(texturePath)
            );

            if (ImGui::Button("Load Texture"))
            {
                std::shared_ptr<Texture> loaded =
                    Texture::LoadFromFile(texturePath);

                if (loaded != nullptr)
                {
                    sprite->texture = loaded;
                    lastLoadError.clear();

                    Log(
                        "Loaded texture: " + loaded->GetPath() +
                        " (" + std::to_string(loaded->GetWidth()) +
                        "x" + std::to_string(loaded->GetHeight()) + ")"
                    );
                }
                else
                {
                    lastLoadError = texturePath;

                    Log(
                        std::string("Failed to load texture: ") +
                        texturePath
                    );
                }
            }

            if (!lastLoadError.empty())
            {
                ImGui::TextColored(
                    ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                    "Failed to load: %s",
                    lastLoadError.c_str()
                );
            }

            if (sprite->texture && ImGui::Button("Clear Texture"))
            {
                sprite->texture.reset();
            }

            if (ImGui::Button("Remove SpriteRenderer"))
            {
                removeSpriteRequested = true;
            }
        }
        else
        {
            if (ImGui::Button("Add SpriteRenderer"))
            {
                selected->AddComponent<SpriteRenderer>();
            }
        }

        ImGui::Separator();

        Camera2D* camera = selected->GetComponent<Camera2D>();

        if (camera != nullptr)
        {
            ImGui::Text("Camera 2D");

            ImGui::DragFloat(
                "Camera X",
                &camera->positionX,
                1.0f
            );

            ImGui::DragFloat(
                "Camera Y",
                &camera->positionY,
                1.0f
            );

            ImGui::DragFloat(
                "Zoom",
                &camera->zoom,
                0.01f,
                0.05f,
                100.0f
            );

            ImGui::Checkbox("Primary", &camera->isPrimary);

            if (ImGui::Button("Remove Camera2D"))
            {
                removeCameraRequested = true;
            }
        }
        else
        {
            if (ImGui::Button("Add Camera2D"))
            {
                selected->AddComponent<Camera2D>();
            }
        }

        ImGui::Separator();

        if (ImGui::Button("Delete"))
        {
            deleteSelectedRequested = true;
        }
    }
    else
    {
        ImGui::Text("No object selected");
    }

    ImGui::End();

    if (removeSpriteRequested &&
        selectedEntity != INVALID_ENTITY)
    {
        if (Entity* entity = scene.GetEntity(selectedEntity))
        {
            entity->RemoveComponent<SpriteRenderer>();
        }
    }

    if (removeCameraRequested &&
        selectedEntity != INVALID_ENTITY)
    {
        if (Entity* entity = scene.GetEntity(selectedEntity))
        {
            entity->RemoveComponent<Camera2D>();
        }
    }

    if (deleteSelectedRequested &&
        selectedEntity != INVALID_ENTITY)
    {
        scene.DestroyEntity(selectedEntity);

        if (draggingEntity == selectedEntity)
        {
            draggingEntity = INVALID_ENTITY;
            isDragging = false;
        }

        selectedEntity = INVALID_ENTITY;
    }

    // =========================================
    // CONSOLE
    // =========================================

    ImGui::Begin("Console");

    for (const auto& message : consoleMessages)
    {
        ImGui::TextUnformatted(message.c_str());
    }

    ImGui::End();

    // =========================================
    // CONTENT BROWSER
    // =========================================

    ContentBrowserPanel::Render();

    // =========================================
    // MOUSE INPUT (в координатах вьюпорта)
    // =========================================

    const ImGuiIO& io = ImGui::GetIO();

    const float viewportMouseX = io.MousePos.x - viewportImagePos.x;
    const float viewportMouseY = io.MousePos.y - viewportImagePos.y;

    const bool isMouseOverViewport =
        isViewportVisible && isViewportHovered;

    float worldMouseX = 0.0f;
    float worldMouseY = 0.0f;

    if (isViewportVisible)
    {
        editorCamera.ScreenToWorld(
            viewportMouseX,
            viewportMouseY,
            viewportWidth,
            viewportHeight,
            worldMouseX,
            worldMouseY
        );
    }

    // =========================================
    // CAMERA NAVIGATION (Editor Camera)
    // =========================================

    // Панорамирование: СКМ с зажатой кнопкой (ПКМ занята контекстным меню).
    static bool isPanningCamera = false;

    const bool panButtonDown = io.MouseDown[ImGuiMouseButton_Middle];

    if (!isPanningCamera &&
        isMouseOverViewport &&
        panButtonDown)
    {
        isPanningCamera = true;
    }

    if (isPanningCamera)
    {
        if (panButtonDown)
        {
            // Мир движется за курсором, камера — в противоположную сторону.
            const float zoom = editorCamera.GetSafeZoom();

            editorCamera.positionX -= io.MouseDelta.x / zoom;
            editorCamera.positionY -= io.MouseDelta.y / zoom;
        }
        else
        {
            isPanningCamera = false;
        }
    }

    // Зум колесом вокруг курсора: точка мира под курсором остаётся на месте.
    if (isMouseOverViewport && io.MouseWheel != 0.0f)
    {
        float worldBeforeX = 0.0f;
        float worldBeforeY = 0.0f;
        float worldAfterX = 0.0f;
        float worldAfterY = 0.0f;

        editorCamera.ScreenToWorld(
            viewportMouseX,
            viewportMouseY,
            viewportWidth,
            viewportHeight,
            worldBeforeX,
            worldBeforeY
        );

        editorCamera.zoom = std::clamp(
            editorCamera.zoom * std::pow(1.1f, io.MouseWheel),
            0.05f,
            100.0f
        );

        editorCamera.ScreenToWorld(
            viewportMouseX,
            viewportMouseY,
            viewportWidth,
            viewportHeight,
            worldAfterX,
            worldAfterY
        );

        editorCamera.positionX += worldBeforeX - worldAfterX;
        editorCamera.positionY += worldBeforeY - worldAfterY;
    }

    // =========================================
    // SELECT OBJECT
    // =========================================

    static bool wasMouseDown = false;

    const bool mouseDown = io.MouseDown[ImGuiMouseButton_Left];
    const bool mouseJustPressed = mouseDown && !wasMouseDown;
    const bool mouseJustReleased = !mouseDown && wasMouseDown;

    wasMouseDown = mouseDown;

    if (mouseJustPressed && isMouseOverViewport)
    {
        EntityID clickedEntity = FindEntityAtPosition(
            worldMouseX,
            worldMouseY
        );

        selectedEntity = clickedEntity;

        if (clickedEntity != INVALID_ENTITY)
        {
            Entity* clicked = scene.GetEntity(clickedEntity);

            draggingEntity = clickedEntity;
            isDragging = true;

            // Сохраняем смещение относительно курсора в мировых координатах.
            dragOffsetX = clicked->transform.positionX - worldMouseX;
            dragOffsetY = clicked->transform.positionY - worldMouseY;
        }
        else
        {
            draggingEntity = INVALID_ENTITY;
            isDragging = false;
        }
    }

    // =========================================
    // DRAG OBJECT
    // =========================================

    Entity* dragged = scene.GetEntity(draggingEntity);

    if (isDragging &&
        dragged != nullptr &&
        mouseDown &&
        isViewportVisible)
    {
        dragged->transform.positionX = worldMouseX + dragOffsetX;
        dragged->transform.positionY = worldMouseY + dragOffsetY;
    }

    // =========================================
    // RELEASE MOUSE
    // =========================================

    if (mouseJustReleased)
    {
        isDragging = false;
        draggingEntity = INVALID_ENTITY;
    }

    // =========================================
    // CONTEXT MENU (ПКМ в любой области окна)
    // =========================================

    static ImVec2 contextMenuPos(0.0f, 0.0f);

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) &&
        !ContentBrowserPanel::IsHovered())
    {
        contextMenuPos = io.MousePos;
        ImGui::OpenPopup("ContextMenu");
    }

    if (ImGui::BeginPopup("ContextMenu"))
    {
        if (ImGui::MenuItem("Create Object"))
        {
            const std::string name = MakeUniqueName(scene, "Object");
            EntityID newId = scene.CreateEntity(name);

            if (Entity* created = scene.GetEntity(newId))
            {
                const float localX = contextMenuPos.x - viewportImagePos.x;
                const float localY = contextMenuPos.y - viewportImagePos.y;

                const bool insideViewport =
                    isViewportVisible &&
                    localX >= 0.0f &&
                    localX <= static_cast<float>(viewportWidth) &&
                    localY >= 0.0f &&
                    localY <= static_cast<float>(viewportHeight);

                if (insideViewport)
                {
                    // Объект появляется в точке клика в мире.
                    editorCamera.ScreenToWorld(
                        localX,
                        localY,
                        viewportWidth,
                        viewportHeight,
                        created->transform.positionX,
                        created->transform.positionY
                    );
                }
                else
                {
                    // Клик вне вьюпорта — центр текущего вида.
                    created->transform.positionX = editorCamera.positionX;
                    created->transform.positionY = editorCamera.positionY;
                }
            }

            selectedEntity = newId;
            isDragging = false;
            draggingEntity = INVALID_ENTITY;

            Log("Created object: " + name);
        }

        ImGui::EndPopup();
    }

    // =========================================
    // SAVE SCENE AS
    // =========================================

    if (saveAsPopupRequested)
    {
        saveAsPopupRequested = false;
        ImGui::OpenPopup("Save Scene As");
    }

    if (ImGui::BeginPopupModal(
            "Save Scene As",
            nullptr,
            ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("Path (relative to project root):");

        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }

        const bool enterPressed = ImGui::InputText(
            "##saveAsPath",
            saveAsBuffer,
            IM_ARRAYSIZE(saveAsBuffer),
            ImGuiInputTextFlags_EnterReturnsTrue
        );

        if (ImGui::Button("Save", ImVec2(100.0f, 0.0f)) || enterPressed)
        {
            fs::path path = Utf8ToPath(saveAsBuffer);

            if (path.extension().empty())
            {
                path.replace_extension(".scene");
            }

            if (!IsPathInsideAssets(path))
            {
                Log("Failed to save scene: path is outside Assets");
            }
            else if (SaveSceneTo(path))
            {
                ImGui::CloseCurrentPopup();
            }
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)))
        {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    // =========================================
    // LOAD SCENE
    // =========================================

    static std::vector<fs::path> availableScenes;

    if (loadPopupRequested)
    {
        loadPopupRequested = false;
        selectedSceneIndex = -1;
        availableScenes.clear();

        std::error_code ec;
        const fs::path scenesDir = fs::path("Assets") / "scenes";

        if (fs::is_directory(scenesDir, ec))
        {
            for (const auto& dirEntry : fs::directory_iterator(scenesDir, ec))
            {
                std::error_code entryEc;

                if (dirEntry.is_regular_file(entryEc) &&
                    dirEntry.path().extension() == ".scene")
                {
                    availableScenes.push_back(dirEntry.path());
                }
            }
        }

        std::sort(
            availableScenes.begin(),
            availableScenes.end(),
            [](const fs::path& a, const fs::path& b)
            {
                return PathToUtf8(a.filename()) < PathToUtf8(b.filename());
            }
        );

        std::string initialPath = "Assets/scenes/scene.scene";

        if (!currentScenePath.empty())
        {
            initialPath = PathRelativeToProject(currentScenePath);
        }
        else if (!availableScenes.empty())
        {
            initialPath = PathRelativeToProject(availableScenes.front());
        }

        std::snprintf(
            loadPathBuffer,
            sizeof(loadPathBuffer),
            "%s",
            initialPath.c_str()
        );

        ImGui::OpenPopup("Load Scene");
    }

    if (ImGui::BeginPopupModal(
            "Load Scene",
            nullptr,
            ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("Scenes in Assets/scenes:");

        if (availableScenes.empty())
        {
            ImGui::TextDisabled("No scene files found");
        }

        for (int i = 0; i < static_cast<int>(availableScenes.size()); ++i)
        {
            const std::string label = PathToUtf8(availableScenes[i].filename());

            if (ImGui::Selectable(label.c_str(), selectedSceneIndex == i))
            {
                selectedSceneIndex = i;

                const std::string text = PathRelativeToProject(availableScenes[i]);
                std::snprintf(loadPathBuffer, sizeof(loadPathBuffer), "%s", text.c_str());
            }

            if (ImGui::IsItemHovered() &&
                ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                OpenScene(availableScenes[i]);
                ImGui::CloseCurrentPopup();
            }
        }

        ImGui::InputText("Path", loadPathBuffer, IM_ARRAYSIZE(loadPathBuffer));

        if (ImGui::Button("Load", ImVec2(100.0f, 0.0f)))
        {
            std::error_code ec;
            const fs::path path = Utf8ToPath(loadPathBuffer);

            if (!IsPathInsideAssets(path))
            {
                Log("Failed to load scene: path is outside Assets");
            }
            else if (!fs::is_regular_file(path, ec))
            {
                Log("Failed to load scene: file not found");
            }
            else
            {
                OpenScene(path);
                ImGui::CloseCurrentPopup();
            }
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)))
        {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

// =============================================
// SCENE FILES
// =============================================

void EditorLayer::OpenScene(const fs::path& filePath)
{
    std::string error;
    std::string warnings;

    if (!SceneSerializer::Load(scene, filePath, &error, &warnings))
    {
        Log("Failed to load scene: " + error);
        return;
    }

    currentScenePath = filePath;

    selectedEntity = INVALID_ENTITY;
    draggingEntity = INVALID_ENTITY;
    isDragging = false;
    dragOffsetX = 0.0f;
    dragOffsetY = 0.0f;
    lastLoadError.clear();
    lastLoadErrorEntity = INVALID_ENTITY;

    Log("Loaded scene: " + PathToUtf8(filePath.filename()));

    size_t start = 0;
    while (start < warnings.size())
    {
        const size_t end = warnings.find('\n', start);
        const std::string line = warnings.substr(
            start,
            end == std::string::npos ? std::string::npos : end - start
        );

        if (!line.empty())
        {
            Log("Scene warning: " + line);
        }

        if (end == std::string::npos)
        {
            break;
        }

        start = end + 1;
    }
}

bool EditorLayer::SaveSceneTo(const fs::path& filePath)
{
    std::string error;

    if (!SceneSerializer::Save(scene, filePath, &error))
    {
        Log("Failed to save scene: " + error);
        return false;
    }

    currentScenePath = filePath;
    Log("Saved scene: " + PathToUtf8(filePath.filename()));
    ContentBrowserPanel::RefreshCurrentDirectory();

    return true;
}

void EditorLayer::RequestSaveSceneAs(const fs::path& directory)
{
    const fs::path suggested = directory / "scene.scene";
    const std::string text = PathRelativeToProject(suggested);

    std::snprintf(saveAsBuffer, sizeof(saveAsBuffer), "%s", text.c_str());
    saveAsPopupRequested = true;
}

// =============================================
// RENDER SCENE
// =============================================

void EditorLayer::RenderScene(const Camera2D& camera, int width, int height)
{
    if (!sceneFramebuffer.IsValid() ||
        sceneFramebuffer.GetWidth() != width ||
        sceneFramebuffer.GetHeight() != height)
    {
        return;
    }

    sceneFramebuffer.Bind();

    glClearColor(0.10f, 0.10f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    const auto& entities = scene.GetEntities();

    // Нижние в иерархии рисуются первыми, верхние — последними,
    // то есть поверх остальных.
    for (auto it = entities.rbegin(); it != entities.rend(); ++it)
    {
        Entity* entity = it->get();

        if (const SpriteRenderer* sprite =
                entity->GetComponent<SpriteRenderer>())
        {
            Renderer2D::DrawSprite(
                camera,
                entity->transform,
                *sprite,
                width,
                height
            );
        }
        else if (entity->GetComponent<Camera2D>() == nullptr)
        {
            // Обычные сущности без SpriteRenderer — прямоугольник.
            // Сущности-камеры сами по себе не рисуются.
            Renderer2D::DrawRect(
                camera,
                entity->transform,
                width,
                height
            );
        }
    }

    Framebuffer::Unbind();

    // Возвращаем viewport основного окна.
    GLFWwindow* window = glfwGetCurrentContext();

    if (window != nullptr)
    {
        int framebufferWidth = 0;
        int framebufferHeight = 0;

        glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);

        glViewport(0, 0, framebufferWidth, framebufferHeight);
    }
}

// =============================================
// FIND ENTITY
// =============================================

EntityID EditorLayer::FindEntityAtPosition(float worldX, float worldY)
{
    const auto& entities = scene.GetEntities();

    // Верхние в иерархии рисуются поверх и выбираются первыми.

    for (const auto& entityPtr : entities)
    {
        Entity* entity = entityPtr.get();

        const auto& transform = entity->transform;

        const float centerX = transform.positionX;
        const float centerY = transform.positionY;

        float halfWidth = transform.scaleX * 50.0f;
        float halfHeight = transform.scaleY * 50.0f;

        if (const SpriteRenderer* sprite =
                entity->GetComponent<SpriteRenderer>())
        {
            halfWidth = sprite->GetRenderWidth() * transform.scaleX * 0.5f;
            halfHeight = sprite->GetRenderHeight() * transform.scaleY * 0.5f;
        }
        else if (entity->GetComponent<Camera2D>() != nullptr)
        {
            // Сущность-камера не рисуется как прямоугольник,
            // поэтому и не выбирается кликом по сцене.
            continue;
        }

        if (worldX >= centerX - halfWidth &&
            worldX <= centerX + halfWidth &&
            worldY >= centerY - halfHeight &&
            worldY <= centerY + halfHeight)
        {
            return entity->GetID();
        }
    }

    return INVALID_ENTITY;
}
