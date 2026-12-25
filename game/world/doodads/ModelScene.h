#pragma once

/**
 * Tells the models of the world what the programs of the player's files draw them in: the frame the newer buildings of the view have,
 * with its light, its fogs, its lamps and the maps of the sun, so that a tree and the wall behind it are lit alike.
 */
namespace ModelScene {

/// Has the models of the world ask here: once, when the world is made.
void Register();

} // namespace ModelScene
