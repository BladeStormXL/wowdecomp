#pragma once

/**
 * Gives the world of entities (game/ecs) what it needs to read an object of the object manager: its fields, its place,
 * whether it is complete. Makes the world if it does not exist yet. Needs nothing but the allocator.
 */
void EcsClientInitialize();
