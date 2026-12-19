#include "Scene.h"

EntityID Scene::CreateEntity(const std::string& name)
{
    EntityID id = nextId++;

    entities.push_back(std::make_unique<Entity>(id, name));

    return id;
}

EntityID Scene::CreateEntityWithId(EntityID id, const std::string& name)
{
    if (id == INVALID_ENTITY || GetEntity(id) != nullptr)
    {
        return INVALID_ENTITY;
    }

    entities.push_back(std::make_unique<Entity>(id, name));

    if (id >= nextId)
    {
        nextId = id + 1;
    }

    return id;
}

bool Scene::DestroyEntity(EntityID id)
{
    for (auto it = entities.begin(); it != entities.end(); ++it)
    {
        if ((*it)->GetID() == id)
        {
            entities.erase(it);
            return true;
        }
    }

    return false;
}

bool Scene::MoveEntity(EntityID id, size_t newIndex)
{
    size_t currentIndex = entities.size();

    for (size_t i = 0; i < entities.size(); ++i)
    {
        if (entities[i]->GetID() == id)
        {
            currentIndex = i;
            break;
        }
    }

    if (currentIndex >= entities.size())
    {
        return false;
    }

    if (newIndex >= entities.size())
    {
        newIndex = entities.size() - 1;
    }

    if (newIndex == currentIndex)
    {
        return true;
    }

    std::unique_ptr<Entity> moved = std::move(entities[currentIndex]);
    entities.erase(entities.begin() + currentIndex);
    entities.insert(entities.begin() + newIndex, std::move(moved));

    return true;
}

bool Scene::IsValid(EntityID id) const
{
    return GetEntity(id) != nullptr;
}

Entity* Scene::GetEntity(EntityID id)
{
    if (id == INVALID_ENTITY)
    {
        return nullptr;
    }

    for (const auto& entity : entities)
    {
        if (entity->GetID() == id)
        {
            return entity.get();
        }
    }

    return nullptr;
}

const Entity* Scene::GetEntity(EntityID id) const
{
    if (id == INVALID_ENTITY)
    {
        return nullptr;
    }

    for (const auto& entity : entities)
    {
        if (entity->GetID() == id)
        {
            return entity.get();
        }
    }

    return nullptr;
}

const std::vector<std::unique_ptr<Entity>>& Scene::GetEntities() const
{
    return entities;
}

void Scene::Clear()
{
    entities.clear();
    nextId = 1;
}
