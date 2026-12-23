#ifndef WOW_SOURCE_WORLDCLIENT_SHADOWMAPS_H
#define WOW_SOURCE_WORLDCLIENT_SHADOWMAPS_H

#include <cstdint>
#include <windows.h>

class C3Vector;
class CAaBox;
class CMapDoodadDef;
class CMapObjDef;

/**
 * The shadow maps of the highest quality, drawn in two parts.
 *
 * What does not move (buildings, still doodads) is kept in a static map for each shadow map, larger than it by a margin.
 * Each frame, the shadow map is a window of the static map, copied when the window moves, and what moves is drawn over it.
 * The window moves by whole texels, so the shadows of what stands still do not crawl with the camera.
 *
 * A static map is drawn again when the window leaves it, when the light has turned, and when its casters are no longer
 * the ones it was drawn with: they are gathered again several times a second, each map at its turn, and at once when one
 * of them is placed, moved or freed. The two far maps have thousands of casters: both are done in small steps over
 * several frames, into a spare map that takes the place of the old one once it is complete. The steps go to the map the
 * window leaves first, and they grow when it would leave it before the spare is complete. A jump or another light draws
 * every map at once.
 *
 * A map object that starts to move is drawn each frame from then on, but only over the static maps that do not have it:
 * until one is drawn again without it, its shadow stays there where it was. The near maps take a frame or two, the far
 * ones as long as their steps.
 */
class CShadowMaps {
    public:
    /// ShadowUpdateCallback.
    static void Update(const C3Vector& pos, BOOL useCullFrustum);

    /// A caster drawn each frame was gathered: what its shadow covers has to be restored on the next one.
    static void OnMovingCaster(int32_t band, const CAaBox& box);
    /// Another map takes the place of the one before: nothing drawn is of use.
    static void OnMapLoad();
    /// Called when the object is where it stays, its box known: its shadow is drawn from the next frame on.
    static void OnDoodadDefPlace(CMapDoodadDef* doodadDef);
    static void OnMapObjDefPlace(CMapObjDef* mapObjDef);
    /// Called before the object is freed: the lists of casters hold pointers.
    static void OnDoodadDefFree(CMapDoodadDef* doodadDef);
    /// And before it leaves the list of the map objects, that a gathering goes through over several frames.
    static void OnMapObjDefFree(CMapObjDef* mapObjDef);
    /// Called before a map object is placed elsewhere.
    static void OnMapObjDefMove(CMapObjDef* mapObjDef);
};

#endif
