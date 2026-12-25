#pragma once

// What our programs compute, by number. Read by C++ and by HLSL.

// The surface of a building with one texture:
//
//   colour = texture * light * 2, in the fog of the setting. The light comes from LightGpu::rule, for each vertex. The tint of
//            ObjectGpu::color multiplies what the surface receives: not what it gives, nor a light made in advance.
//            A shadow then darkens it (LightGpu::shadow), for each pixel.
//   alpha  = texture * vertex colour * the opacity of ObjectGpu::color; below MaterialGpu::alphaTest nothing is drawn.
//
//   MaterialGpu::flags           GXVK_MATERIAL_CUTOUT
//   MaterialGpu::textures[0]     the texture
//   InstanceGpu::parameters      a row: the light the surface gives by itself, added to the one it receives; 0 for none
#define GXVK_FORMULA_BUILDING_DIFFUSE 0

// Particles (Particle.hlsl), without a vertex format: the program makes their quads from a ParticleEmitterGpu.
//
//   colour = texture * what the style says at the age of the particle, * light if they are lit, in their fog.
//   alpha  = texture * what the style says; below ParticleEmitterGpu::alphaTest nothing is drawn.
#define GXVK_FORMULA_PARTICLES 1
// The same, for a draw that has both emitters under GxBlend_Alpha and under GxBlend_Add (GXVK_PARTICLES_ADDS). Its blend is
// GxBlend_Alpha, and the card has to take two sources in it.
#define GXVK_FORMULA_PARTICLES_JOINED 2

// The models (Model.hlsl), which have the vertices of GxVBF_PBNT2: a formula for each combiner of the game that a file asks for. The
// blends that hide nothing below have their own fog. SetModelMaterial finds the formula of a batch, with its flags.
//
//   v      = the light * diffuse + emissive, 0 to 1; what the light gives is 1 with GXVK_MODEL_UNLIT
//   a      = the opacity
//   color  = lit * v in the shadow, + added, in the fog. Nothing is doubled.
//   alpha  = below the limit nothing is drawn.
//
//   ObjectGpu::firstBone       the first bone of the model: they go to the space of the view, or to the world of its toView. The
//                              rest of the record is not read
//   LightGpu                   in the same space. Its rule is not read: it is the material that is lit or not
//   WorldPipeline::unread      what of the vertices is left out. Without the weights they follow the first bone they name, and without
//                              the numbers of bones the first one of the object. The last texture has the second coordinates, if any
//   MaterialGpu::flags         GXVK_MODEL_*
//   MaterialGpu::textures      one or two. 0, or a texture without an image yet, is opaque black as in the programs of the game
//   InstanceGpu::parameters    GXVK_MODEL_ROWS rows, then two for each texture whose coordinates move (GXVK_MODEL_COORDINATES_MOVED), the
//                              first texture first: those of its matrix, whose third column is not read
//       row 0                  diffuse, and the opacity
//       row 1                  emissive, and the alpha a pixel needs, from 0 to 1
//
// t1, t2: the textures, with their alpha.
//
//                                                    lit                             added          alpha
#define GXVK_FORMULA_MODEL_OPAQUE 3                 // t1                              0              a
#define GXVK_FORMULA_MODEL_MOD 4                    // t1                              0              t1.a * a
#define GXVK_FORMULA_MODEL_MOD2X 5                  // t1 * 2                          0              t1.a * a * 2
#define GXVK_FORMULA_MODEL_OPAQUE_OPAQUE 6          // t1 * t2                         0              a
#define GXVK_FORMULA_MODEL_OPAQUE_MOD 7             // t1 * t2                         0              t2.a * a
#define GXVK_FORMULA_MODEL_OPAQUE_MOD2X 8           // t1 * t2 * 2                     0              t2.a * a * 2
#define GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA 9        // t1 * t2 * 2                     0              a
#define GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA_ALPHA 10 // from t1 * t2 * 2 to t1 by t1.a  0              a
#define GXVK_FORMULA_MODEL_OPAQUE_ADD 11            // t1                              t2             a + t2.a
#define GXVK_FORMULA_MODEL_OPAQUE_ADD_NA 12         // t1                              t2             a
#define GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA 13      // t1                              t2 * t2.a      a
#define GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA_ALPHA 14 // t1 + t2 * t2.a * (1 - t1.a)     0              a
#define GXVK_FORMULA_MODEL_MOD_OPAQUE 15            // t1 * t2                         0              t1.a * a
#define GXVK_FORMULA_MODEL_MOD_MOD 16               // t1 * t2                         0              t1.a * t2.a * a
#define GXVK_FORMULA_MODEL_MOD_MOD2X 17             // t1 * t2 * 2                     0              t1.a * t2.a * a * 2
#define GXVK_FORMULA_MODEL_MOD_MOD2X_NA 18          // t1 * t2 * 2                     0              t1.a * a
#define GXVK_FORMULA_MODEL_MOD_ADD 19               // t1                              t2             t1.a * a + t2.a
#define GXVK_FORMULA_MODEL_MOD_ADD_NA 20            // t1                              t2             t1.a * a
#define GXVK_FORMULA_MODEL_MOD2X_MOD2X 21           // t1 * t2 * 4                     0              t1.a * t2.a * a * 4
#define GXVK_FORMULA_MODEL_ADD_MOD 22               // t2                              t1 * t2        (t1.a + a) * t2.a

#define GXVK_FORMULA_MODELS_FIRST 3
#define GXVK_FORMULA_MODELS_TWO_TEXTURES 6 // the first of those that read a second one
#define GXVK_FORMULA_MODELS_LAST 22

// The rows every model has in its parameters.
#define GXVK_MODEL_ROWS 2

// MaterialGpu::flags of a model.
#define GXVK_MODEL_UNLIT 0x1u
#define GXVK_MODEL_SHADOWLESS 0x2u // it receives no shadow, whatever its light has
// The color of its fog. A light has one color, and the same light falls on batches of any blend.
#define GXVK_MODEL_FOG_MASK 0x70u
#define GXVK_MODEL_FOG_LIGHT 0x00u // that of the light setting
#define GXVK_MODEL_FOG_NONE 0x10u
#define GXVK_MODEL_FOG_BLACK 0x20u
#define GXVK_MODEL_FOG_WHITE 0x30u
#define GXVK_MODEL_FOG_GRAY 0x40u
// Where each texture is read: these bits for the first one, then for the second.
#define GXVK_MODEL_COORDINATES_SHIFT 8
#define GXVK_MODEL_COORDINATES_BITS 4
#define GXVK_MODEL_COORDINATES_SPHERE 0x1u // where the eye sees something reflected, not the coordinates of the vertices
#define GXVK_MODEL_COORDINATES_MOVED 0x2u // through a matrix

// The surfaces of the newer buildings: these numbers are theirs up to the end. SetBuildingMaterial finds the one of a material.
//
//   colour = (D * (light + B) * 2 in the shadow, + E), in the fog. The light is as above; a vertex without a colour has no light
//            made in advance. The lamps of the building join it (WithLamps) after the light of the vertex and before what the surface
//            gives by itself: c2.rgb is what they give the vertex, half of it. An unlit surface has none (GXVK_LIGHT_NONE).
//   alpha  = that of the surface * the opacity of ObjectGpu::color. That of the vertex colour never is one: it says how much of
//            the light comes from outside (GXVK_LIGHT_BETWEEN).
//
// t1, t2, t3: the textures, in the order of the file, with their alpha; c2: the second colour; mix: from t2 to t1 by c2.a.
//
//                                                    D            E                    B           alpha     coordinates
#define GXVK_FORMULA_BUILDING_TWO_LAYERS 32         // mix          0                    0           mix.a     two sets
#define GXVK_FORMULA_BUILDING_ONE_LAYER 33          // t1           0                    0           t1.a      one set
#define GXVK_FORMULA_BUILDING_REFLECTION 34         // t1           t2 * t1.a            0           t1.a      one set, reflected
#define GXVK_FORMULA_BUILDING_LAYERS_REFLECTION 35  // mix          mix * mix.a * t3     0           t1.a      two sets, reflected
#define GXVK_FORMULA_BUILDING_BAKED 36              // t1 * 0.875   0                    t2 * 1.38   t1.a      one set
#define GXVK_FORMULA_BUILDING_GLOW 37               // t1           t2 * t2.a * c2.a     0           t1.a      two sets
//
// The ones below have no B, and their alpha is t1.a. "sphere": t2 is read where the eye sees something reflected (FindSphere), and t3
// has the second set.
//
// D = t1, E = t1 * t1.a * t2 + t3 * t3.a * c2.a, sphere.
#define GXVK_FORMULA_BUILDING_GLOW_SPHERE 38
// D = from t2 * (1 - t2.a) to t1 by c2.a, E = t2 * t2.a * (1 - c2.a), two sets.
#define GXVK_FORMULA_BUILDING_LAYERS_GLOW 39
// D = from t1 to t1 * t2 * 2 by c2.a, E = 0, two sets.
#define GXVK_FORMULA_BUILDING_LAYERS_DOUBLED 40
// D = from t1 * t2 * 2 to t3 by t3.a * c2.a, then to t1 by t1.a, E = 0, sphere.
#define GXVK_FORMULA_BUILDING_LAYERS_SPHERE 41
//
// These have more coordinates than the first vertices hold: they read a second stream (BuildingLayersVertex), and are drawn with
// World.hlsl compiled for it (WORLD_TWO_STREAMS).
#define GXVK_FORMULA_BUILDINGS_TWO_STREAMS 44 // the first of them
// D = (from t1 to t2 by t2.a, then back to t1 by c2.a, or by t3.a with GXVK_MATERIAL_BACK_BY_THIRD) * t3 * 2, E = 0, three sets.
#define GXVK_FORMULA_BUILDING_LAYERS_TINTED 44
// Up to four layers, each with a set of its own, and a height that is the alpha of another texture. m, their mix, has the weights of
// the vertices, and more of the layers that are the higher ones there.
// D = from m to the tint by the last weight, E = m * m.a * what is reflected (sphere), alpha = 1.
//   MaterialGpu::textures   the layers, the heights, then what is reflected. A word of 0 for a missing one: a layer that weighs
//                           nothing, a height of 0, nothing reflected
//   MaterialGpu::colors[0]  the tint
#define GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS 45

#define GXVK_FORMULA_BUILDINGS_FIRST 32
#define GXVK_FORMULA_BUILDINGS_LAST 47
#define GXVK_FORMULAS 48

// MaterialGpu::flags: alphaTest follows the opacity of the object, so that the outline of a leaf stays the same while it fades.
// With an opacity of 0 every pixel passes, and one that writes the depth hides what is behind: the caller leaves such an object out.
#define GXVK_MATERIAL_CUTOUT 0x1u
// Of the newer buildings.
#define GXVK_MATERIAL_SOLID 0x2u // the alpha of the surface is 1, whatever its textures hold
#define GXVK_MATERIAL_METAL 0x4u // GXVK_FORMULA_BUILDING_REFLECTION: what is reflected takes the colour of t1
#define GXVK_MATERIAL_BACK_BY_THIRD 0x8u // GXVK_FORMULA_BUILDING_LAYERS_TINTED

// GXVK_FORMULA_BUILDING_LAYERS_HEIGHTS: where each kind of texture starts in the record.
#define GXVK_BUILDING_LAYERS 4
#define GXVK_BUILDING_HEIGHTS 4
#define GXVK_BUILDING_REFLECTED 8

// How much of t1 a vertex without a second colour shows: all of it.
#define GXVK_LAYER_WITHOUT_COLOR 1.0

// LightGpu::rule. The light is half of what it is on screen, so that it can brighten.
#define GXVK_LIGHT_NONE 0 // the vertex colour and the tint alone
#define GXVK_LIGHT_TINTED 1 // what the sun, the ambient and the local lights give, times the vertex colour
#define GXVK_LIGHT_ADDED 2 // half of it, added to the vertex colour: that one is a light too, made in advance
// GXVK_LIGHT_ADDED, between two lights: the alpha of the vertex colour is how much of the sun reaches the vertex, and goes from the
// ambient light, the shadow and the color of the fog of LightGpu::inside to those of this one. All else is that of this one. For the
// newer buildings alone.
#define GXVK_LIGHT_BETWEEN 3

// ShadowGpu::rule. A LightGpu without a ShadowGpu gives no shadow, and a pipeline may leave them all out.
#define GXVK_SHADOW_NEAR 1 // the near map alone, faded out before it ends
#define GXVK_SHADOW_BANDS 2 // it, and the three bands, which are drawn again only now and then
#define GXVK_SHADOW_DYNAMIC_BANDS 3 // the same with bands drawn each frame: they hold what moves too, and nothing has to fade
#define GXVK_SHADOW_FITTED 4 // maps fitted to the view, each whole, read by the distance along the view

// The locations between the vertices and the pixels, four numbers each: with the position, all the weakest card has to take.
#define GXVK_WORLD_LOCATIONS 14

// The specialization constants.
#define GXVK_WORLD_CONSTANT_FORMULA 0
#define GXVK_WORLD_CONSTANT_INPUTS 1 // the inputs the vertices have (GXVK_INPUT_*), a bit each
#define GXVK_WORLD_CONSTANT_SHADOW 2 // whether LightGpu::shadow is looked at
#define GXVK_WORLD_CONSTANT_ALPHA_TEST 3 // whether MaterialGpu::alphaTest is looked at
#define GXVK_WORLD_CONSTANTS 4
