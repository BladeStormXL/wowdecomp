#pragma once

/**
 * Tells the models of the world what the programs of the player's files draw them in: the frame the newer buildings of the view have
 * (ViewFrame), with its light, its fogs, its lamps and the maps of the sun, so that a tree and the wall behind it are lit alike. On a
 * stock map the frame holds the light, the fog and the shadows the client has there. Only the models of the newer files take it, unless the
 * setting modernStockMaps has these programs draw the map (CMap::DrawsNewer).
 */
namespace ModelScene {

/// Has the models of the world ask here: once, when the world is made.
void Register();

} // namespace ModelScene
