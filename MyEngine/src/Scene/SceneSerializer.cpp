#include "SceneSerializer.h"

#include "Camera2D.h"
#include "Scene.h"
#include "SpriteRenderer.h"

#include "../Graphics/Texture.h"

#include "../../third_party/nlohmann/json.hpp"

#include <cstdint>
#include <fstream>
#include <limits>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace
{
    void SetError(std::string* error, const std::string& message)
    {
        if (error != nullptr)
        {
            *error = message;
        }
    }

    void AppendWarning(std::string& warnings, const std::string& message)
    {
        if (!warnings.empty())
        {
            warnings += '\n';
        }

        warnings += message;
    }

    fs::path GetProjectRoot()
    {
        std::error_code ec;
        const fs::path root = fs::current_path(ec);

        return ec ? fs::path(".") : root;
    }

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

    // Безопасное чтение полей: неверный тип не бросает исключение,
    // а даёт значение по умолчанию.
    float GetFloat(const json& object, const char* key, float defaultValue)
    {
        const auto it = object.find(key);

        if (it == object.end() || !it->is_number())
        {
            return defaultValue;
        }

        return it->get<float>();
    }

    bool GetBool(const json& object, const char* key, bool defaultValue)
    {
        const auto it = object.find(key);

        if (it == object.end() || !it->is_boolean())
        {
            return defaultValue;
        }

        return it->get<bool>();
    }

    std::string GetString(const json& object, const char* key, const std::string& defaultValue)
    {
        const auto it = object.find(key);

        if (it == object.end() || !it->is_string())
        {
            return defaultValue;
        }

        return it->get<std::string>();
    }

    EntityID GetEntityId(const json& object, const char* key)
    {
        const auto it = object.find(key);

        if (it == object.end() || !it->is_number_integer())
        {
            return INVALID_ENTITY;
        }

        if (it->is_number_unsigned())
        {
            const auto value = it->get<unsigned long long>();

            if (value <= std::numeric_limits<EntityID>::max())
            {
                return static_cast<EntityID>(value);
            }

            return INVALID_ENTITY;
        }

        const auto value = it->get<long long>();

        if (value > 0 && value <= std::numeric_limits<EntityID>::max())
        {
            return static_cast<EntityID>(value);
        }

        return INVALID_ENTITY;
    }

    // Точка расширения для будущих версий формата: приводит JSON старой
    // версии к структуре текущей.
    void Migrate(json& root, int fromVersion)
    {
        (void)root;
        (void)fromVersion;
    }
}

// =============================================
// PATHS
// =============================================

std::string SceneSerializer::ToRelativeAssetPath(const std::string& path)
{
    if (path.empty())
    {
        return {};
    }

    std::error_code ec;

    const fs::path projectRoot = fs::weakly_canonical(GetProjectRoot(), ec);
    if (ec)
    {
        return {};
    }

    const fs::path absolute = fs::weakly_canonical(
        fs::absolute(Utf8ToPath(path), ec), ec);

    if (ec)
    {
        return {};
    }

    const fs::path relative = fs::relative(absolute, projectRoot, ec);
    if (ec || relative.empty())
    {
        return {};
    }

    // Путь вне корня проекта не сохраняем как абсолютный.
    const auto first = relative.begin();
    if (first != relative.end() && *first == fs::path(".."))
    {
        return {};
    }

    const std::u8string u8 = relative.generic_u8string();

    return std::string(
        reinterpret_cast<const char*>(u8.data()),
        u8.size()
    );
}

std::string SceneSerializer::ToAbsoluteAssetPath(const std::string& relativePath)
{
    if (relativePath.empty())
    {
        return {};
    }

    const fs::path relative = Utf8ToPath(relativePath);

    if (relative.is_absolute())
    {
        return PathToUtf8(relative);
    }

    return PathToUtf8(GetProjectRoot() / relative);
}

// =============================================
// SAVE
// =============================================

bool SceneSerializer::Save(
    const Scene& scene,
    const fs::path& filePath,
    std::string* error
)
{
    if (filePath.empty())
    {
        SetError(error, "Empty scene file path");
        return false;
    }

    json root;
    root["version"] = CurrentVersion;
    root["entities"] = json::array();

    for (const auto& entityPtr : scene.GetEntities())
    {
        const Entity* entity = entityPtr.get();
        if (entity == nullptr)
        {
            continue;
        }

        json entityJson;
        entityJson["id"] = entity->GetID();
        entityJson["name"] = entity->name;

        const Transform& transform = entity->transform;

        entityJson["transform"] = {
            { "positionX", transform.positionX },
            { "positionY", transform.positionY },
            { "scaleX", transform.scaleX },
            { "scaleY", transform.scaleY },
            { "rotation", transform.rotation }
        };

        json components = json::object();

        if (const SpriteRenderer* sprite = entity->GetComponent<SpriteRenderer>())
        {
            json spriteJson;
            spriteJson["width"] = sprite->width;
            spriteJson["height"] = sprite->height;
            spriteJson["color"] = {
                { "r", sprite->color.r },
                { "g", sprite->color.g },
                { "b", sprite->color.b },
                { "a", sprite->color.a }
            };

            std::string texturePath;

            if (sprite->texture &&
                sprite->texture->IsValid() &&
                !sprite->texture->GetPath().empty())
            {
                texturePath = ToRelativeAssetPath(sprite->texture->GetPath());
            }

            if (!texturePath.empty())
            {
                spriteJson["texture"] = texturePath;
            }
            else
            {
                spriteJson["texture"] = nullptr;
            }

            components["SpriteRenderer"] = spriteJson;
        }

        if (const Camera2D* camera = entity->GetComponent<Camera2D>())
        {
            components["Camera2D"] = {
                { "positionX", camera->positionX },
                { "positionY", camera->positionY },
                { "zoom", camera->zoom },
                { "isPrimary", camera->isPrimary }
            };
        }

        entityJson["components"] = components;

        root["entities"].push_back(std::move(entityJson));
    }

    std::error_code ec;

    const fs::path parent = filePath.parent_path();
    if (!parent.empty())
    {
        fs::create_directories(parent, ec);

        if (ec)
        {
            SetError(error, "Failed to create directory: " + ec.message());
            return false;
        }
    }

    const std::string text = root.dump(2);

    fs::path tempPath = filePath;
    tempPath += ".tmp";

    {
        std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);

        if (!out)
        {
            SetError(error, "Failed to open file for writing");
            return false;
        }

        out << text;
        out.flush();

        if (!out)
        {
            out.close();
            fs::remove(tempPath, ec);
            SetError(error, "Failed to write scene file");
            return false;
        }
    }

    fs::rename(tempPath, filePath, ec);

    if (ec)
    {
        std::error_code removeEc;
        fs::remove(tempPath, removeEc);
        SetError(error, "Failed to save scene file: " + ec.message());
        return false;
    }

    return true;
}

// =============================================
// LOAD
// =============================================

bool SceneSerializer::Load(
    Scene& scene,
    const fs::path& filePath,
    std::string* error,
    std::string* warnings
)
{
    std::ifstream in(filePath, std::ios::binary);

    if (!in)
    {
        SetError(error, "Failed to open scene file");
        return false;
    }

    json root;

    try
    {
        in >> root;
    }
    catch (const std::exception& exception)
    {
        SetError(error, std::string("Invalid scene file: ") + exception.what());
        return false;
    }

    if (!root.is_object())
    {
        SetError(error, "Invalid scene file: root must be an object");
        return false;
    }

    if (!root.contains("version") || !root["version"].is_number_integer())
    {
        SetError(error, "Invalid scene file: missing version");
        return false;
    }

    const int version = root["version"].get<int>();

    if (version <= 0 || version > CurrentVersion)
    {
        SetError(
            error,
            "Unsupported scene version: " + std::to_string(version)
        );
        return false;
    }

    if (version < CurrentVersion)
    {
        Migrate(root, version);
    }

    if (!root.contains("entities") || !root["entities"].is_array())
    {
        SetError(error, "Invalid scene file: entities must be an array");
        return false;
    }

    struct ParsedSprite
    {
        bool present = false;
        float width = 0.0f;
        float height = 0.0f;
        Color color{ 1.0f, 1.0f, 1.0f, 1.0f };
        std::string texture;
    };

    struct ParsedCamera
    {
        bool present = false;
        float positionX = 0.0f;
        float positionY = 0.0f;
        float zoom = 1.0f;
        bool isPrimary = true;
    };

    struct ParsedEntity
    {
        EntityID id = INVALID_ENTITY;
        std::string name;
        Transform transform;
        ParsedSprite sprite;
        ParsedCamera camera;
    };

    std::vector<ParsedEntity> parsed;
    parsed.reserve(root["entities"].size());

    std::string warningText;

    // 1. Разбор и валидация без изменения сцены.
    for (const json& entityJson : root["entities"])
    {
        if (!entityJson.is_object())
        {
            AppendWarning(warningText, "Skipped invalid entity entry");
            continue;
        }

        ParsedEntity parsedEntity;
        parsedEntity.id = GetEntityId(entityJson, "id");
        parsedEntity.name = GetString(entityJson, "name", "Entity");

        const json transformJson =
            entityJson.contains("transform") && entityJson["transform"].is_object()
                ? entityJson["transform"]
                : json::object();

        parsedEntity.transform.positionX = GetFloat(transformJson, "positionX", 0.0f);
        parsedEntity.transform.positionY = GetFloat(transformJson, "positionY", 0.0f);
        parsedEntity.transform.scaleX = GetFloat(transformJson, "scaleX", 1.0f);
        parsedEntity.transform.scaleY = GetFloat(transformJson, "scaleY", 1.0f);
        parsedEntity.transform.rotation = GetFloat(transformJson, "rotation", 0.0f);

        const json componentsJson =
            entityJson.contains("components") && entityJson["components"].is_object()
                ? entityJson["components"]
                : json::object();

        const auto spriteIt = componentsJson.find("SpriteRenderer");
        if (spriteIt != componentsJson.end() && spriteIt->is_object())
        {
            parsedEntity.sprite.present = true;
            parsedEntity.sprite.width = GetFloat(*spriteIt, "width", 0.0f);
            parsedEntity.sprite.height = GetFloat(*spriteIt, "height", 0.0f);
            parsedEntity.sprite.texture = GetString(*spriteIt, "texture", "");

            const auto colorIt = spriteIt->find("color");
            if (colorIt != spriteIt->end() && colorIt->is_object())
            {
                parsedEntity.sprite.color.r = GetFloat(*colorIt, "r", 1.0f);
                parsedEntity.sprite.color.g = GetFloat(*colorIt, "g", 1.0f);
                parsedEntity.sprite.color.b = GetFloat(*colorIt, "b", 1.0f);
                parsedEntity.sprite.color.a = GetFloat(*colorIt, "a", 1.0f);
            }
        }

        const auto cameraIt = componentsJson.find("Camera2D");
        if (cameraIt != componentsJson.end() && cameraIt->is_object())
        {
            parsedEntity.camera.present = true;
            parsedEntity.camera.positionX = GetFloat(*cameraIt, "positionX", 0.0f);
            parsedEntity.camera.positionY = GetFloat(*cameraIt, "positionY", 0.0f);
            parsedEntity.camera.zoom = GetFloat(*cameraIt, "zoom", 1.0f);
            parsedEntity.camera.isPrimary = GetBool(*cameraIt, "isPrimary", true);
        }

        // Неизвестные типы компонентов (из более новых версий) игнорируем.
        for (auto it = componentsJson.begin(); it != componentsJson.end(); ++it)
        {
            const std::string typeName = it.key();

            if (typeName != "SpriteRenderer" && typeName != "Camera2D")
            {
                AppendWarning(
                    warningText,
                    "Unknown component type ignored: " + typeName
                );
            }
        }

        parsed.push_back(std::move(parsedEntity));
    }

    // 2. Применение к сцене: старые объекты заменяются целиком.
    scene.Clear();

    for (const ParsedEntity& parsedEntity : parsed)
    {
        EntityID id = scene.CreateEntityWithId(parsedEntity.id, parsedEntity.name);

        if (id == INVALID_ENTITY)
        {
            AppendWarning(
                warningText,
                "Invalid or duplicate entity id " +
                    std::to_string(parsedEntity.id) +
                    ", assigned a new id"
            );
            id = scene.CreateEntity(parsedEntity.name);
        }

        Entity* entity = scene.GetEntity(id);
        if (entity == nullptr)
        {
            continue;
        }

        entity->transform = parsedEntity.transform;

        if (parsedEntity.sprite.present)
        {
            SpriteRenderer& sprite = entity->AddComponent<SpriteRenderer>();
            sprite.width = parsedEntity.sprite.width;
            sprite.height = parsedEntity.sprite.height;
            sprite.color = parsedEntity.sprite.color;

            if (!parsedEntity.sprite.texture.empty())
            {
                const std::string absolutePath =
                    ToAbsoluteAssetPath(parsedEntity.sprite.texture);

                std::shared_ptr<Texture> texture =
                    Texture::LoadFromFile(absolutePath);

                if (texture != nullptr)
                {
                    sprite.texture = texture;
                }
                else
                {
                    AppendWarning(
                        warningText,
                        "Texture not found: " + parsedEntity.sprite.texture
                    );
                }
            }
        }

        if (parsedEntity.camera.present)
        {
            Camera2D& camera = entity->AddComponent<Camera2D>();
            camera.positionX = parsedEntity.camera.positionX;
            camera.positionY = parsedEntity.camera.positionY;
            camera.zoom = parsedEntity.camera.zoom;
            camera.isPrimary = parsedEntity.camera.isPrimary;
        }
    }

    if (warnings != nullptr)
    {
        *warnings = warningText;
    }

    return true;
}
