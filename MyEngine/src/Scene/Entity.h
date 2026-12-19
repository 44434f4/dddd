#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <typeindex>
#include <unordered_map>
#include <utility>

#include "Transform.h"
#include "Component.h"

using EntityID = uint32_t;

constexpr EntityID INVALID_ENTITY = 0;

class Entity
{
public:
    Entity(EntityID id, const std::string& name);

    EntityID GetID() const { return id; }

    // Создаёт компонент T. Если компонент этого типа уже есть,
    // старый уничтожается и заменяется новым.
    template<typename T, typename... Args>
    T& AddComponent(Args&&... args)
    {
        static_assert(std::is_base_of_v<Component, T>,
            "T must inherit from Component");

        const std::type_index type = std::type_index(typeid(T));

        auto existing = components.find(type);
        if (existing != components.end())
        {
            components.erase(existing);
        }

        auto component = std::make_unique<T>(std::forward<Args>(args)...);

        T& result = *component;
        component->owner = this;

        components[type] = std::move(component);

        return result;
    }

    template<typename T>
    bool HasComponent() const
    {
        static_assert(std::is_base_of_v<Component, T>,
            "T must inherit from Component");

        return components.find(std::type_index(typeid(T))) != components.end();
    }

    template<typename T>
    T* GetComponent()
    {
        static_assert(std::is_base_of_v<Component, T>,
            "T must inherit from Component");

        auto it = components.find(std::type_index(typeid(T)));
        if (it == components.end())
        {
            return nullptr;
        }

        return static_cast<T*>(it->second.get());
    }

    template<typename T>
    const T* GetComponent() const
    {
        static_assert(std::is_base_of_v<Component, T>,
            "T must inherit from Component");

        auto it = components.find(std::type_index(typeid(T)));
        if (it == components.end())
        {
            return nullptr;
        }

        return static_cast<const T*>(it->second.get());
    }

    template<typename T>
    bool RemoveComponent()
    {
        static_assert(std::is_base_of_v<Component, T>,
            "T must inherit from Component");

        auto it = components.find(std::type_index(typeid(T)));
        if (it == components.end())
        {
            return false;
        }

        if (it->second)
        {
            it->second->owner = nullptr;
        }

        components.erase(it);
        return true;
    }

    std::string name;
    Transform transform;

private:
    EntityID id;

    std::unordered_map<std::type_index, std::unique_ptr<Component>> components;
};
