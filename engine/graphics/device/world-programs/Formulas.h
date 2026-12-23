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
#define GXVK_FORMULAS 3

// MaterialGpu::flags: alphaTest follows the opacity of the object, so that the outline of a leaf stays the same while it fades.
// With an opacity of 0 every pixel passes, and one that writes the depth hides what is behind: the caller leaves such an object out.
#define GXVK_MATERIAL_CUTOUT 0x1u

// LightGpu::rule. The light is half of what it is on screen, so that it can brighten.
#define GXVK_LIGHT_NONE 0 // the vertex colour and the tint alone
#define GXVK_LIGHT_TINTED 1 // what the sun, the ambient and the local lights give, times the vertex colour
#define GXVK_LIGHT_ADDED 2 // half of it, added to the vertex colour: that one is a light too, made in advance

// ShadowGpu::rule. A LightGpu without a ShadowGpu gives no shadow, and a pipeline may leave them all out.
#define GXVK_SHADOW_NEAR 1 // the near map alone, faded out before it ends
#define GXVK_SHADOW_BANDS 2 // it, and the three bands, which are drawn again only now and then
#define GXVK_SHADOW_DYNAMIC_BANDS 3 // the same with bands drawn each frame: they hold what moves too, and nothing has to fade

// The specialization constants.
#define GXVK_WORLD_CONSTANT_FORMULA 0
#define GXVK_WORLD_CONSTANT_INPUTS 1 // the inputs the vertex format has (GXVK_INPUT_*), a bit each
#define GXVK_WORLD_CONSTANT_SHADOW 2 // whether LightGpu::shadow is looked at
#define GXVK_WORLD_CONSTANT_ALPHA_TEST 3 // whether MaterialGpu::alphaTest is looked at
#define GXVK_WORLD_CONSTANTS 4
