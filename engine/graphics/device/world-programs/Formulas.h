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

// The surfaces of the newer buildings: these numbers are theirs up to the end. SetBuildingMaterial finds the one of a material.
//
//   colour = (D * (light + B) * 2 in the shadow, + E), in the fog. The light is as above; a vertex without a colour has no light
//            made in advance.
//   alpha  = that of the surface * the opacity of ObjectGpu::color. That of the vertex colour never is one: it says how much of
//            the light comes from outside (GXVK_LIGHT_BETWEEN).
//
// t1, t2, t3: the textures, in the order of the file, with their alpha; mix: from t2 to t1 by the alpha of the second colour.
//
//                                                    D            E                    B           alpha     coordinates
#define GXVK_FORMULA_BUILDING_TWO_LAYERS 32         // mix          0                    0           mix.a     two sets
#define GXVK_FORMULA_BUILDING_ONE_LAYER 33          // t1           0                    0           t1.a      one set
#define GXVK_FORMULA_BUILDING_REFLECTION 34         // t1           t2 * t1.a            0           t1.a      one set, reflected
#define GXVK_FORMULA_BUILDING_LAYERS_REFLECTION 35  // mix          mix * mix.a * t3     0           t1.a      two sets, reflected
#define GXVK_FORMULA_BUILDING_BAKED 36              // t1 * 0.875   0                    t2 * 1.38   t1.a      one set
#define GXVK_FORMULA_BUILDINGS_FIRST 32
#define GXVK_FORMULA_BUILDINGS_LAST 47
#define GXVK_FORMULAS 48

// MaterialGpu::flags: alphaTest follows the opacity of the object, so that the outline of a leaf stays the same while it fades.
// With an opacity of 0 every pixel passes, and one that writes the depth hides what is behind: the caller leaves such an object out.
#define GXVK_MATERIAL_CUTOUT 0x1u
// Of the newer buildings.
#define GXVK_MATERIAL_SOLID 0x2u // the alpha of the surface is 1, whatever its textures hold
#define GXVK_MATERIAL_METAL 0x4u // GXVK_FORMULA_BUILDING_REFLECTION: what is reflected takes the colour of t1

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

// The locations between the vertices and the pixels, four numbers each: with the position, all the weakest card has to take.
#define GXVK_WORLD_LOCATIONS 14

// The specialization constants.
#define GXVK_WORLD_CONSTANT_FORMULA 0
#define GXVK_WORLD_CONSTANT_INPUTS 1 // the inputs the vertex format has (GXVK_INPUT_*), a bit each
#define GXVK_WORLD_CONSTANT_SHADOW 2 // whether LightGpu::shadow is looked at
#define GXVK_WORLD_CONSTANT_ALPHA_TEST 3 // whether MaterialGpu::alphaTest is looked at
#define GXVK_WORLD_CONSTANTS 4
