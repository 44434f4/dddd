#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../Graphics/Texture.h"

struct ImDrawList;
struct ImVec2;

// Панель Content Browser: просмотр и управление файлами в директории Assets.
// Вся работа с файловой системой изолирована здесь и не смешивается с EditorLayer.
class ContentBrowserPanel
{
public:
    static void Init();
    static void Shutdown();
    static void Render();

    // Наведён ли курсор на окно панели в текущем кадре
    // (EditorLayer использует это, чтобы не открывать своё меню по ПКМ).
    static bool IsHovered() { return isHovered; }

    // Перечитать содержимое текущей папки (например, после сохранения сцены).
    static void RefreshCurrentDirectory() { Refresh(); }

    // Payload-тип для будущего Drag & Drop изображений в Scene View.
    // Данные — UTF-8 путь к файлу с завершающим нулём.
    static constexpr const char* ImageDragDropPayload = "MYENGINE_IMAGE_PATH";

private:
    struct Entry
    {
        std::filesystem::path path;
        std::string name;
        std::string extension; // в нижнем регистре, с точкой
        bool isDirectory = false;
    };

    struct Thumbnail
    {
        std::shared_ptr<Texture> texture; // nullptr, если загрузка не удалась
        std::filesystem::file_time_type modifiedTime{};
    };

    // Файловая система
    static void Refresh();
    static void NavigateTo(const std::filesystem::path& directory);
    static void NavigateBack();
    static bool IsInsideAssets(const std::filesystem::path& path);

    // Операции
    static void CreateFolder();
    static void OpenRenamePopup(const std::filesystem::path& target);
    static void CommitRename();
    static void ConfirmDelete();

    // UI
    static void DrawToolbar();
    static void DrawEntryTile(const Entry& entry, int index);
    static void DrawFolderIcon(ImDrawList* drawList, const ImVec2& min, const ImVec2& max);
    static void DrawFileIcon(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, const std::string& extension);
    static const Thumbnail* GetThumbnail(const Entry& entry);
    static bool IsImageExtension(const std::string& extension);

    static std::string PathToUtf8(const std::filesystem::path& path);
    static std::filesystem::path Utf8ToPath(const std::string& text);

    static std::filesystem::path assetsRoot;
    static std::filesystem::path currentDirectory;
    static std::vector<std::filesystem::path> history;
    static std::vector<Entry> entries;

    static std::filesystem::path selectedPath;
    static std::filesystem::path pendingNavigatePath;

    static std::filesystem::path renameTarget;
    static char renameBuffer[260];
    static bool renamePopupRequested;

    static std::filesystem::path deleteTarget;
    static bool deletePopupRequested;

    static std::unordered_map<std::string, Thumbnail> thumbnails;

    static bool isHovered;
};
