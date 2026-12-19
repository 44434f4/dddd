#pragma once

#include <filesystem>
#include <string>

class Scene;

// Сохранение и загрузка сцены в JSON-файл (*.scene).
// Не зависит от редактора: EditorLayer только вызывает Save/Load и логирует результат.
class SceneSerializer
{
public:
    static constexpr int CurrentVersion = 1;

    // Атомарная запись: сначала во временный файл, затем rename.
    static bool Save(
        const Scene& scene,
        const std::filesystem::path& filePath,
        std::string* error = nullptr
    );

    // Сначала читает и валидирует весь файл, и только потом заменяет содержимое
    // сцены. Неизвестные компоненты, повторяющиеся ID и отсутствующие текстуры
    // попадают в warnings и не считаются ошибкой.
    static bool Load(
        Scene& scene,
        const std::filesystem::path& filePath,
        std::string* error = nullptr,
        std::string* warnings = nullptr
    );

    // Пути к ресурсам хранятся относительно корня проекта (рабочей директории).
    // Для пути вне корня возвращается пустая строка.
    static std::string ToRelativeAssetPath(const std::string& path);
    static std::string ToAbsoluteAssetPath(const std::string& relativePath);
};
