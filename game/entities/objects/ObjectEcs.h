#ifndef GAME_ENTITIES_OBJECTS_OBJECT_ECS_H
#define GAME_ENTITIES_OBJECTS_OBJECT_ECS_H

/**
 * Gives the world of entities (game/ecs) what it needs to read an object of the object manager: its fields, its place,
 * whether it is complete. Makes the world if it does not exist yet. Needs nothing but the allocator.
 */
void EcsClientInitialize();

#endif
