#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Entity.h"

class Scene
{
public:
    EntityID CreateEntity(const std::string& name);

    // Создаёт сущность с заданным ID (для загрузки сцены).
    // Возвращает INVALID_ENTITY, если ID равен 0 или уже занят.
    EntityID CreateEntityWithId(EntityID id, const std::string& name);

    bool DestroyEntity(EntityID id);

    // Перемещает сущность на новую позицию в списке (0 — самая верхняя).
    bool MoveEntity(EntityID id, size_t newIndex);

    bool IsValid(EntityID id) const;
    Entity* GetEntity(EntityID id);
    const Entity* GetEntity(EntityID id) const;

    const std::vector<std::unique_ptr<Entity>>& GetEntities() const;

    void Clear();

private:
    EntityID nextId = 1;
    std::vector<std::unique_ptr<Entity>> entities;
};
