#pragma once

class Entity;

class Component
{
public:
    virtual ~Component() = default;

    Entity* GetOwner() const { return owner; }

private:
    friend class Entity;

    Entity* owner = nullptr;
};
