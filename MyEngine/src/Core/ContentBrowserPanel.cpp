#include "ContentBrowserPanel.h"
#include "EditorLayer.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <system_error>

namespace fs = std::filesystem;

namespace
{
    std::string ToLowerCopy(std::string text)
    {
        std::transform(
            text.begin(),
            text.end(),
            text.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); }
        );

        return text;
    }
}

fs::path ContentBrowserPanel::assetsRoot;
fs::path ContentBrowserPanel::currentDirectory;
std::vector<fs::path> ContentBrowserPanel::history;
std::vector<ContentBrowserPanel::Entry> ContentBrowserPanel::entries;

fs::path ContentBrowserPanel::selectedPath;
fs::path ContentBrowserPanel::pendingNavigatePath;

fs::path ContentBrowserPanel::renameTarget;
char ContentBrowserPanel::renameBuffer[260] = "";
bool ContentBrowserPanel::renamePopupRequested = false;

fs::path ContentBrowserPanel::deleteTarget;
bool ContentBrowserPanel::deletePopupRequested = false;

std::unordered_map<std::string, ContentBrowserPanel::Thumbnail> ContentBrowserPanel::thumbnails;

bool ContentBrowserPanel::isHovered = false;

// =============================================
// UTILS
// =============================================

std::string ContentBrowserPanel::PathToUtf8(const fs::path& path)
{
    const std::u8string u8 = path.u8string();

    return std::string(
        reinterpret_cast<const char*>(u8.data()),
        u8.size()
    );
}

fs::path ContentBrowserPanel::Utf8ToPath(const std::string& text)
{
    return fs::path(std::u8string(
        reinterpret_cast<const char8_t*>(text.data()),
        text.size()
    ));
}

bool ContentBrowserPanel::IsImageExtension(const std::string& extension)
{
    return extension == ".png" ||
           extension == ".jpg" ||
           extension == ".jpeg";
}

// Путь лежит внутри Assets (или равен ему). Сравнение по нормализованным
// компонентам, поэтому выход через ".." или другой диск невозможен.
bool ContentBrowserPanel::IsInsideAssets(const fs::path& path)
{
    if (assetsRoot.empty())
    {
        return false;
    }

    std::error_code ec;

    const fs::path root = fs::weakly_canonical(assetsRoot, ec);
    if (ec)
    {
        return false;
    }

    const fs::path target = fs::weakly_canonical(path, ec);
    if (ec)
    {
        return false;
    }

    auto rootIt = root.begin();
    auto targetIt = target.begin();

    for (; rootIt != root.end(); ++rootIt, ++targetIt)
    {
        if (targetIt == target.end())
        {
            return false;
        }

        if (*rootIt != *targetIt)
        {
            return false;
        }
    }

    return true;
}

// =============================================
// LIFECYCLE
// =============================================

void ContentBrowserPanel::Init()
{
    std::error_code ec;

    const fs::path absoluteRoot = fs::absolute(fs::path("Assets"), ec);
    assetsRoot = fs::weakly_canonical(absoluteRoot, ec);

    if (ec)
    {
        assetsRoot = fs::path("Assets");
    }

    fs::create_directories(assetsRoot, ec);

    if (ec)
    {
        EditorLayer::Log("Content Browser: failed to create Assets directory");
    }

    currentDirectory = assetsRoot;
    history.clear();
    selectedPath.clear();
    pendingNavigatePath.clear();
    thumbnails.clear();
    entries.clear();

    Refresh();
}

void ContentBrowserPanel::Shutdown()
{
    // Освобождаем GL-текстуры миниатюр, пока GL-контекст ещё жив.
    thumbnails.clear();
    entries.clear();
    history.clear();
    selectedPath.clear();
    pendingNavigatePath.clear();
    renameTarget.clear();
    deleteTarget.clear();
    renamePopupRequested = false;
    deletePopupRequested = false;
    isHovered = false;
}

// =============================================
// FILE SYSTEM
// =============================================

void ContentBrowserPanel::Refresh()
{
    entries.clear();

    std::error_code ec;

    // Если текущая папка исчезла — возвращаемся в корень Assets.
    if (!fs::is_directory(currentDirectory, ec))
    {
        currentDirectory = assetsRoot;
    }

    fs::directory_iterator it(
        currentDirectory,
        fs::directory_options::skip_permission_denied,
        ec
    );

    if (ec)
    {
        EditorLayer::Log("Content Browser: failed to open directory");
        return;
    }

    for (const fs::directory_entry& dirEntry : it)
    {
        Entry entry;
        entry.path = dirEntry.path();
        entry.name = PathToUtf8(entry.path.filename());

        std::error_code typeEc;
        entry.isDirectory = dirEntry.is_directory(typeEc);

        if (!entry.isDirectory)
        {
            entry.extension = ToLowerCopy(PathToUtf8(entry.path.extension()));
        }

        entries.push_back(std::move(entry));
    }

    // Сначала папки, затем файлы, по алфавиту без учёта регистра.
    std::sort(
        entries.begin(),
        entries.end(),
        [](const Entry& a, const Entry& b)
        {
            if (a.isDirectory != b.isDirectory)
            {
                return a.isDirectory;
            }

            return ToLowerCopy(a.name) < ToLowerCopy(b.name);
        }
    );

    // Миниатюры файлов, которых нет в текущей папке, больше не нужны.
    for (auto it = thumbnails.begin(); it != thumbnails.end(); )
    {
        bool present = false;

        for (const Entry& entry : entries)
        {
            if (!entry.isDirectory && PathToUtf8(entry.path) == it->first)
            {
                present = true;
                break;
            }
        }

        if (!present)
        {
            it = thumbnails.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void ContentBrowserPanel::NavigateTo(const fs::path& directory)
{
    std::error_code ec;

    if (!IsInsideAssets(directory) || !fs::is_directory(directory, ec))
    {
        return;
    }

    if (currentDirectory != directory)
    {
        history.push_back(currentDirectory);
    }

    currentDirectory = directory;
    selectedPath.clear();
    Refresh();
}

void ContentBrowserPanel::NavigateBack()
{
    if (history.empty())
    {
        return;
    }

    const fs::path previous = history.back();
    history.pop_back();

    std::error_code ec;
    if (IsInsideAssets(previous) && fs::is_directory(previous, ec))
    {
        currentDirectory = previous;
    }
    else
    {
        currentDirectory = assetsRoot;
    }

    selectedPath.clear();
    Refresh();
}

// =============================================
// OPERATIONS
// =============================================

void ContentBrowserPanel::CreateFolder()
{
    std::string name = "New Folder";

    for (int suffix = 1; ; ++suffix)
    {
        std::error_code ec;
        if (!fs::exists(currentDirectory / Utf8ToPath(name), ec))
        {
            break;
        }

        name = "New Folder " + std::to_string(suffix);
    }

    const fs::path newFolder = currentDirectory / Utf8ToPath(name);

    std::error_code ec;
    if (!fs::create_directory(newFolder, ec))
    {
        EditorLayer::Log("Content Browser: failed to create folder");
        return;
    }

    EditorLayer::Log("Created folder: " + name);

    Refresh();
    selectedPath = newFolder;
    OpenRenamePopup(newFolder);
}

void ContentBrowserPanel::OpenRenamePopup(const fs::path& target)
{
    renameTarget = target;

    const std::string name = PathToUtf8(target.filename());
    std::snprintf(renameBuffer, sizeof(renameBuffer), "%s", name.c_str());

    renamePopupRequested = true;
}

void ContentBrowserPanel::CommitRename()
{
    if (renameTarget.empty())
    {
        return;
    }

    const std::string newName = renameBuffer;

    if (newName.empty() || newName == "." || newName == "..")
    {
        EditorLayer::Log("Rename failed: invalid name");
        return;
    }

    if (newName.find_first_of("/\\:*?\"<>|") != std::string::npos)
    {
        EditorLayer::Log("Rename failed: invalid characters in name");
        return;
    }

    std::error_code ec;

    if (!IsInsideAssets(renameTarget) ||
        fs::weakly_canonical(renameTarget, ec) == fs::weakly_canonical(assetsRoot, ec))
    {
        EditorLayer::Log("Rename failed: target is outside Assets");
        return;
    }

    const fs::path newPath = renameTarget.parent_path() / Utf8ToPath(newName);

    if (newPath == renameTarget)
    {
        return;
    }

    if (fs::exists(newPath, ec))
    {
        EditorLayer::Log("Rename failed: '" + newName + "' already exists");
        return;
    }

    fs::rename(renameTarget, newPath, ec);

    if (ec)
    {
        EditorLayer::Log("Rename failed: " + ec.message());
        return;
    }

    if (selectedPath == renameTarget)
    {
        selectedPath = newPath;
    }

    renameTarget.clear();
    Refresh();

    EditorLayer::Log("Renamed to: " + newName);
}

void ContentBrowserPanel::ConfirmDelete()
{
    if (deleteTarget.empty())
    {
        return;
    }

    std::error_code ec;

    if (!IsInsideAssets(deleteTarget) ||
        fs::weakly_canonical(deleteTarget, ec) == fs::weakly_canonical(assetsRoot, ec))
    {
        EditorLayer::Log("Delete failed: target is outside Assets");
        deleteTarget.clear();
        return;
    }

    const std::string name = PathToUtf8(deleteTarget.filename());

    bool removed = false;

    if (fs::is_directory(deleteTarget, ec))
    {
        removed = fs::remove_all(deleteTarget, ec) > 0;
    }
    else
    {
        removed = fs::remove(deleteTarget, ec);
    }

    if (ec || !removed)
    {
        EditorLayer::Log("Failed to delete: " + name);
    }
    else
    {
        EditorLayer::Log("Deleted: " + name);
    }

    if (selectedPath == deleteTarget)
    {
        selectedPath.clear();
    }

    deleteTarget.clear();
    Refresh();
}

// =============================================
// THUMBNAILS
// =============================================

const ContentBrowserPanel::Thumbnail* ContentBrowserPanel::GetThumbnail(const Entry& entry)
{
    const std::string key = PathToUtf8(entry.path);

    std::error_code ec;
    const fs::file_time_type modifiedTime = fs::last_write_time(entry.path, ec);

    auto existing = thumbnails.find(key);
    if (existing != thumbnails.end() &&
        !ec &&
        existing->second.modifiedTime == modifiedTime)
    {
        return &existing->second;
    }

    Thumbnail thumbnail;
    thumbnail.modifiedTime = modifiedTime;
    thumbnail.texture = Texture::LoadThumbnail(key, 64);

    thumbnails.insert_or_assign(key, std::move(thumbnail));

    // Ограничиваем кэш миниатюр (вытесняем произвольные чужие записи).
    constexpr size_t maxCachedThumbnails = 128;
    while (thumbnails.size() > maxCachedThumbnails)
    {
        auto victim = thumbnails.begin();
        if (victim->first == key)
        {
            ++victim;
        }

        if (victim == thumbnails.end())
        {
            break;
        }

        thumbnails.erase(victim);
    }

    return &thumbnails.at(key);
}

// =============================================
// UI
// =============================================

void ContentBrowserPanel::DrawToolbar()
{
    ImGui::BeginDisabled(history.empty());
    if (ImGui::Button("Back"))
    {
        NavigateBack();
    }
    ImGui::EndDisabled();

    ImGui::SameLine();

    // Хлебные крошки относительно корня Assets.
    if (ImGui::Button("Assets"))
    {
        if (currentDirectory != assetsRoot)
        {
            NavigateTo(assetsRoot);
        }
    }

    std::error_code ec;
    const fs::path relative = fs::relative(currentDirectory, assetsRoot, ec);

    if (!ec && !relative.empty() && relative != ".")
    {
        fs::path accumulated = assetsRoot;

        for (const fs::path& part : relative)
        {
            accumulated /= part;

            ImGui::SameLine();
            ImGui::TextUnformatted("/");
            ImGui::SameLine();

            const std::string label = PathToUtf8(part);

            ImGui::PushID(label.c_str());
            if (ImGui::SmallButton(label.c_str()))
            {
                NavigateTo(accumulated);
            }
            ImGui::PopID();
        }
    }

    ImGui::SameLine();
    if (ImGui::Button("Refresh"))
    {
        Refresh();
    }

    ImGui::SameLine();
    if (ImGui::Button("New Folder"))
    {
        CreateFolder();
    }

    ImGui::Separator();
}

void ContentBrowserPanel::DrawFolderIcon(
    ImDrawList* drawList,
    const ImVec2& min,
    const ImVec2& max
)
{
    const float width = max.x - min.x;
    const float height = max.y - min.y;

    const ImU32 backColor = IM_COL32(196, 152, 52, 255);
    const ImU32 frontColor = IM_COL32(236, 190, 70, 255);

    // Язычок папки.
    drawList->AddRectFilled(
        ImVec2(min.x + width * 0.08f, min.y + height * 0.10f),
        ImVec2(min.x + width * 0.48f, min.y + height * 0.36f),
        backColor,
        3.0f
    );

    // Задняя стенка.
    drawList->AddRectFilled(
        ImVec2(min.x + width * 0.08f, min.y + height * 0.24f),
        ImVec2(max.x - width * 0.08f, max.y - height * 0.10f),
        backColor,
        3.0f
    );

    // Передняя створка.
    drawList->AddRectFilled(
        ImVec2(min.x + width * 0.08f, min.y + height * 0.36f),
        ImVec2(max.x - width * 0.08f, max.y - height * 0.10f),
        frontColor,
        3.0f
    );
}

void ContentBrowserPanel::DrawFileIcon(
    ImDrawList* drawList,
    const ImVec2& min,
    const ImVec2& max,
    const std::string& extension
)
{
    ImU32 badgeColor = IM_COL32(90, 110, 140, 255);

    if (extension == ".cpp" || extension == ".h" ||
        extension == ".hpp" || extension == ".c")
    {
        badgeColor = IM_COL32(70, 110, 190, 255);
    }
    else if (extension == ".txt" || extension == ".md" ||
             extension == ".json" || extension == ".ini")
    {
        badgeColor = IM_COL32(110, 130, 120, 255);
    }
    else if (IsImageExtension(extension))
    {
        badgeColor = IM_COL32(60, 150, 150, 255);
    }
    else if (extension == ".scene")
    {
        badgeColor = IM_COL32(190, 120, 50, 255);
    }

    const float width = max.x - min.x;
    const float height = max.y - min.y;

    const ImVec2 boxMin(min.x + width * 0.18f, min.y + height * 0.10f);
    const ImVec2 boxMax(max.x - width * 0.18f, max.y - height * 0.10f);

    drawList->AddRectFilled(boxMin, boxMax, badgeColor, 6.0f);

    std::string label;
    for (char c : extension)
    {
        if (c != '.')
        {
            label.push_back(
                static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        }
    }

    if (label.empty())
    {
        label = "FILE";
    }

    if (label.size() > 4)
    {
        label.resize(4);
    }

    const ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
    const ImVec2 textPos(
        boxMin.x + (boxMax.x - boxMin.x - textSize.x) * 0.5f,
        boxMin.y + (boxMax.y - boxMin.y - textSize.y) * 0.5f
    );

    drawList->AddText(textPos, IM_COL32(255, 255, 255, 255), label.c_str());
}

void ContentBrowserPanel::DrawEntryTile(const Entry& entry, int index)
{
    constexpr float tileWidth = 96.0f;
    constexpr float tileHeight = 112.0f;
    constexpr float iconSize = 64.0f;

    ImGui::PushID(index);
    ImGui::BeginGroup();

    const ImVec2 tilePos = ImGui::GetCursorScreenPos();
    const ImVec2 tileMax(tilePos.x + tileWidth, tilePos.y + tileHeight);

    ImGui::InvisibleButton("##tile", ImVec2(tileWidth, tileHeight));

    const bool hovered = ImGui::IsItemHovered();
    const bool isSelected = (selectedPath == entry.path);

    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
        if (entry.isDirectory)
        {
            // Навигация изменит список entries — откладываем до конца обхода.
            pendingNavigatePath = entry.path;
        }
        else if (entry.extension == ".scene")
        {
            EditorLayer::OpenScene(entry.path);
        }
    }

    // Источник Drag & Drop для изображений (для будущего приёма в Scene View).
    if (!entry.isDirectory && IsImageExtension(entry.extension))
    {
        if (ImGui::BeginDragDropSource())
        {
            const std::string utf8Path = PathToUtf8(entry.path);

            ImGui::SetDragDropPayload(
                ImageDragDropPayload,
                utf8Path.c_str(),
                utf8Path.size() + 1
            );

            ImGui::TextUnformatted(entry.name.c_str());
            ImGui::EndDragDropSource();
        }
    }

    // Контекстное меню плитки.
    if (ImGui::BeginPopupContextItem("##itemContext"))
    {
        if (entry.isDirectory && ImGui::MenuItem("Open"))
        {
            pendingNavigatePath = entry.path;
        }

        if (entry.isDirectory && ImGui::MenuItem("Save Scene Here..."))
        {
            EditorLayer::RequestSaveSceneAs(entry.path);
        }

        if (!entry.isDirectory &&
            entry.extension == ".scene" &&
            ImGui::MenuItem("Open Scene"))
        {
            EditorLayer::OpenScene(entry.path);
        }

        if (ImGui::MenuItem("Rename"))
        {
            OpenRenamePopup(entry.path);
        }

        if (ImGui::MenuItem("Delete"))
        {
            deleteTarget = entry.path;
            deletePopupRequested = true;
        }

        ImGui::EndPopup();
    }

    ImDrawList* drawList = ImGui::GetWindowDrawList();

    if (isSelected)
    {
        drawList->AddRectFilled(tilePos, tileMax, IM_COL32(60, 100, 160, 130), 4.0f);
    }
    else if (hovered)
    {
        drawList->AddRectFilled(tilePos, tileMax, IM_COL32(255, 255, 255, 25), 4.0f);
    }

    const ImVec2 iconMin(
        tilePos.x + (tileWidth - iconSize) * 0.5f,
        tilePos.y + 8.0f
    );
    const ImVec2 iconMax(iconMin.x + iconSize, iconMin.y + iconSize);

    if (entry.isDirectory)
    {
        DrawFolderIcon(drawList, iconMin, iconMax);
    }
    else
    {
        const Thumbnail* thumbnail = nullptr;

        // Миниатюра загружается только для реально видимых плиток.
        if (IsImageExtension(entry.extension) &&
            ImGui::IsRectVisible(tilePos, tileMax))
        {
            thumbnail = GetThumbnail(entry);
        }

        if (thumbnail != nullptr &&
            thumbnail->texture &&
            thumbnail->texture->IsValid())
        {
            const Texture& texture = *thumbnail->texture;

            const float scale = std::min(
                iconSize / static_cast<float>(texture.GetWidth()),
                iconSize / static_cast<float>(texture.GetHeight())
            );

            const float drawWidth = texture.GetWidth() * scale;
            const float drawHeight = texture.GetHeight() * scale;

            const ImVec2 imageMin(
                iconMin.x + (iconSize - drawWidth) * 0.5f,
                iconMin.y + (iconSize - drawHeight) * 0.5f
            );
            const ImVec2 imageMax(imageMin.x + drawWidth, imageMin.y + drawHeight);

            drawList->AddRectFilled(iconMin, iconMax, IM_COL32(0, 0, 0, 60), 3.0f);
            drawList->AddImage(
                static_cast<ImTextureID>(texture.GetRendererID()),
                imageMin,
                imageMax
            );
        }
        else
        {
            DrawFileIcon(drawList, iconMin, iconMax, entry.extension);
        }
    }

    // Имя под иконкой, обрезается по ширине плитки.
    drawList->PushClipRect(
        ImVec2(tilePos.x + 2.0f, iconMax.y + 4.0f),
        ImVec2(tileMax.x - 2.0f, tileMax.y),
        true
    );
    drawList->AddText(
        ImVec2(tilePos.x + 4.0f, iconMax.y + 6.0f),
        IM_COL32(235, 235, 235, 255),
        entry.name.c_str()
    );
    drawList->PopClipRect();

    ImGui::EndGroup();
    ImGui::PopID();
}

void ContentBrowserPanel::Render()
{
    isHovered = false;

    if (ImGui::Begin("Content Browser"))
    {
        isHovered = ImGui::IsWindowHovered(
            ImGuiHoveredFlags_AllowWhenBlockedByActiveItem
        );

        DrawToolbar();

        if (ImGui::BeginChild("##content", ImVec2(0.0f, 0.0f)))
        {
            if (entries.empty())
            {
                ImGui::TextDisabled("Folder is empty");
            }
            else
            {
                constexpr float tileWidth = 96.0f;
                constexpr float spacing = 8.0f;

                const float availWidth = ImGui::GetContentRegionAvail().x;
                const int columns = std::max(
                    1,
                    static_cast<int>((availWidth + spacing) / (tileWidth + spacing))
                );

                int column = 0;

                for (size_t i = 0; i < entries.size(); ++i)
                {
                    if (column > 0)
                    {
                        ImGui::SameLine(0.0f, spacing);
                    }

                    DrawEntryTile(entries[i], static_cast<int>(i));

                    ++column;
                    if (column >= columns)
                    {
                        column = 0;
                    }
                }
            }

            // Навигация откладывается до конца обхода entries.
            if (!pendingNavigatePath.empty())
            {
                const fs::path target = pendingNavigatePath;
                pendingNavigatePath.clear();
                NavigateTo(target);
            }

            // Клик по пустому месту снимает выделение.
            if (ImGui::IsWindowHovered() &&
                !ImGui::IsAnyItemHovered() &&
                ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                selectedPath.clear();
            }

            // Контекстное меню фона (не открывается поверх плиток).
            if (ImGui::BeginPopupContextWindow(
                    "ContentBrowserBackground",
                    ImGuiPopupFlags_MouseButtonRight |
                        ImGuiPopupFlags_NoOpenOverItems))
            {
                if (ImGui::MenuItem("New Folder"))
                {
                    CreateFolder();
                }

                if (ImGui::MenuItem("Save Scene Here..."))
                {
                    EditorLayer::RequestSaveSceneAs(currentDirectory);
                }

                if (ImGui::MenuItem("Refresh"))
                {
                    Refresh();
                }

                ImGui::EndPopup();
            }
        }

        ImGui::EndChild();
    }

    ImGui::End();

    // =========================================
    // RENAME POPUP
    // =========================================

    if (renamePopupRequested)
    {
        renamePopupRequested = false;
        ImGui::OpenPopup("Rename");
    }

    if (ImGui::BeginPopupModal(
            "Rename",
            nullptr,
            ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("New name:");

        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }

        const bool enterPressed = ImGui::InputText(
            "##renameInput",
            renameBuffer,
            IM_ARRAYSIZE(renameBuffer),
            ImGuiInputTextFlags_EnterReturnsTrue
        );

        if (ImGui::Button("OK", ImVec2(100.0f, 0.0f)) || enterPressed)
        {
            CommitRename();
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)))
        {
            renameTarget.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    // =========================================
    // DELETE CONFIRMATION
    // =========================================

    if (deletePopupRequested)
    {
        deletePopupRequested = false;
        ImGui::OpenPopup("Delete");
    }

    if (ImGui::BeginPopupModal(
            "Delete",
            nullptr,
            ImGuiWindowFlags_AlwaysAutoResize))
    {
        const std::string name = PathToUtf8(deleteTarget.filename());

        ImGui::Text("Delete '%s'?", name.c_str());

        std::error_code ec;
        if (fs::is_directory(deleteTarget, ec))
        {
            ImGui::TextColored(
                ImVec4(1.0f, 0.6f, 0.3f, 1.0f),
                "Folder and all its contents will be deleted."
            );
        }

        if (ImGui::Button("Delete", ImVec2(100.0f, 0.0f)))
        {
            ConfirmDelete();
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f)))
        {
            deleteTarget.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}
