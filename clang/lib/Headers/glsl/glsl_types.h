//===-- glsl_types.h  ------------------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// glsl_types.h - The types of GLSL
//
// The types GLSL is made of, as the compiler's own: a vector is an extended vector
// type of clang, a matrix a matrix type of clang, and an opaque type (a sampler, an
// image, a subpass input) a structure with nothing in it.
//
// A matrix matCxR has C columns and R rows. The matrix type of clang counts rows
// before columns, and its rows are the columns of GLSL: the first row of the clang
// matrix is the first column of the GLSL one. Everything then lines up: m[c] is the
// c-th clang row, m[c][r] is the element of both, and the rule for multiplying is
// the same in both.
//
// What an extension provides is marked with it, and is of the versions the
// extension is of.
//
// Generated from what glslang 16.6 has for Vulkan; do not edit.
//===----------------------------------------------------------------------===//

#pragma clang system_header

struct itexture1D;
struct itexture1DArray;
struct itexture2D;
struct itexture2DArray;
struct itexture2DMS;
struct itexture2DMSArray;
struct itexture2DRect;
struct itexture3D;
struct itextureBuffer;
struct itextureCube;
struct itextureCubeArray;
struct sampler;
struct samplerShadow;
struct texture1D;
struct texture1DArray;
struct texture2D;
struct texture2DArray;
struct texture2DMS;
struct texture2DMSArray;
struct texture2DRect;
struct texture3D;
struct textureBuffer;
struct textureCube;
struct textureCubeArray;
struct utexture1D;
struct utexture1DArray;
struct utexture2D;
struct utexture2DArray;
struct utexture2DMS;
struct utexture2DMSArray;
struct utexture2DRect;
struct utexture3D;
struct utextureBuffer;
struct utextureCube;
struct utextureCubeArray;

#if 1
typedef unsigned int uint;
typedef __attribute__((ext_vector_type(2))) bool bvec2;
typedef __attribute__((ext_vector_type(2))) float vec2;
typedef __attribute__((ext_vector_type(2))) int ivec2;
typedef __attribute__((ext_vector_type(2))) uint uvec2;
typedef __attribute__((ext_vector_type(3))) bool bvec3;
typedef __attribute__((ext_vector_type(3))) float vec3;
typedef __attribute__((ext_vector_type(3))) int ivec3;
typedef __attribute__((ext_vector_type(3))) uint uvec3;
typedef __attribute__((ext_vector_type(4))) bool bvec4;
typedef __attribute__((ext_vector_type(4))) float vec4;
typedef __attribute__((ext_vector_type(4))) int ivec4;
typedef __attribute__((ext_vector_type(4))) uint uvec4;
typedef __attribute__((matrix_type(2, 2))) float mat2;
typedef __attribute__((matrix_type(2, 2))) float mat2x2;
typedef __attribute__((matrix_type(2, 3))) float mat2x3;
typedef __attribute__((matrix_type(2, 4))) float mat2x4;
typedef __attribute__((matrix_type(3, 2))) float mat3x2;
typedef __attribute__((matrix_type(3, 3))) float mat3;
typedef __attribute__((matrix_type(3, 3))) float mat3x3;
typedef __attribute__((matrix_type(3, 4))) float mat3x4;
typedef __attribute__((matrix_type(4, 2))) float mat4x2;
typedef __attribute__((matrix_type(4, 3))) float mat4x3;
typedef __attribute__((matrix_type(4, 4))) float mat4;
typedef __attribute__((matrix_type(4, 4))) float mat4x4;
struct isampler2D { isampler2D(); isampler2D(itexture2D, sampler); };
struct isampler2DArray { isampler2DArray(); isampler2DArray(itexture2DArray, sampler); };
struct isampler3D { isampler3D(); isampler3D(itexture3D, sampler); };
struct isamplerCube { isamplerCube(); isamplerCube(itextureCube, sampler); };
struct itexture1D {};
struct itexture1DArray {};
struct itexture2D {};
struct itexture2DArray {};
struct itexture2DMS {};
struct itexture2DMSArray {};
struct itexture2DRect {};
struct itexture3D {};
struct itextureBuffer {};
struct itextureCube {};
struct itextureCubeArray {};
struct sampler {};
struct sampler1DArray { sampler1DArray(); sampler1DArray(texture1DArray, sampler); };
struct sampler2D { sampler2D(); sampler2D(texture2D, sampler); };
struct sampler2DArray { sampler2DArray(); sampler2DArray(texture2DArray, sampler); };
struct sampler2DArrayShadow { sampler2DArrayShadow(); sampler2DArrayShadow(texture2DArray, samplerShadow); };
struct sampler2DShadow { sampler2DShadow(); sampler2DShadow(texture2D, samplerShadow); };
struct sampler3D { sampler3D(); sampler3D(texture3D, sampler); };
struct samplerCube { samplerCube(); samplerCube(textureCube, sampler); };
struct samplerCubeShadow { samplerCubeShadow(); samplerCubeShadow(textureCube, samplerShadow); };
struct samplerShadow {};
struct subpassInput {};
struct subpassInputMS {};
struct texture1D {};
struct texture1DArray {};
struct texture2D {};
struct texture2DArray {};
struct texture2DMS {};
struct texture2DMSArray {};
struct texture2DRect {};
struct texture3D {};
struct textureBuffer {};
struct textureCube {};
struct textureCubeArray {};
struct usampler2D { usampler2D(); usampler2D(utexture2D, sampler); };
struct usampler2DArray { usampler2DArray(); usampler2DArray(utexture2DArray, sampler); };
struct usampler3D { usampler3D(); usampler3D(utexture3D, sampler); };
struct usamplerCube { usamplerCube(); usamplerCube(utextureCube, sampler); };
struct utexture1D {};
struct utexture1DArray {};
struct utexture2D {};
struct utexture2DArray {};
struct utexture2DMS {};
struct utexture2DMSArray {};
struct utexture2DRect {};
struct utexture3D {};
struct utextureBuffer {};
struct utextureCube {};
struct utextureCubeArray {};
#endif

#if defined(GL_EXT_shader_explicit_arithmetic_types) || defined(GL_EXT_shader_explicit_arithmetic_types_int8)
typedef signed char int8_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int8")));
typedef unsigned char uint8_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int8")));
typedef __attribute__((ext_vector_type(2))) int8_t i8vec2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int8")));
typedef __attribute__((ext_vector_type(2))) uint8_t u8vec2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int8")));
typedef __attribute__((ext_vector_type(3))) int8_t i8vec3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int8")));
typedef __attribute__((ext_vector_type(3))) uint8_t u8vec3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int8")));
typedef __attribute__((ext_vector_type(4))) int8_t i8vec4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int8")));
typedef __attribute__((ext_vector_type(4))) uint8_t u8vec4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int8")));
#endif

#if defined(GL_EXT_shader_explicit_arithmetic_types) || defined(GL_EXT_shader_explicit_arithmetic_types_int16)
typedef short int16_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int16")));
typedef unsigned short uint16_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int16")));
typedef __attribute__((ext_vector_type(2))) int16_t i16vec2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int16")));
typedef __attribute__((ext_vector_type(2))) uint16_t u16vec2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int16")));
typedef __attribute__((ext_vector_type(3))) int16_t i16vec3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int16")));
typedef __attribute__((ext_vector_type(3))) uint16_t u16vec3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int16")));
typedef __attribute__((ext_vector_type(4))) int16_t i16vec4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int16")));
typedef __attribute__((ext_vector_type(4))) uint16_t u16vec4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int16")));
#endif

#if defined(GL_EXT_shader_explicit_arithmetic_types) || defined(GL_EXT_shader_explicit_arithmetic_types_int32)
typedef int int32_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int32")));
typedef unsigned int uint32_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int32")));
#endif

#if defined(GL_EXT_shader_explicit_arithmetic_types) || defined(GL_EXT_shader_explicit_arithmetic_types_float32)
typedef float float32_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float32")));
typedef __attribute__((ext_vector_type(2))) float32_t f32vec2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float32")));
typedef __attribute__((ext_vector_type(3))) float32_t f32vec3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float32")));
typedef __attribute__((ext_vector_type(4))) float32_t f32vec4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float32")));
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ >= 400)) && (defined(GL_EXT_shader_explicit_arithmetic_types) || defined(GL_EXT_shader_explicit_arithmetic_types_float64))
typedef double float64_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((ext_vector_type(2))) float64_t f64vec2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((ext_vector_type(3))) float64_t f64vec3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((ext_vector_type(4))) float64_t f64vec4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(2, 2))) float64_t f64mat2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(2, 2))) float64_t f64mat2x2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(2, 3))) float64_t f64mat2x3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(2, 4))) float64_t f64mat2x4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(3, 2))) float64_t f64mat3x2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(3, 3))) float64_t f64mat3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(3, 3))) float64_t f64mat3x3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(3, 4))) float64_t f64mat3x4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(4, 2))) float64_t f64mat4x2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(4, 3))) float64_t f64mat4x3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(4, 4))) float64_t f64mat4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
typedef __attribute__((matrix_type(4, 4))) float64_t f64mat4x4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float64")));
#endif

#if defined(GL_AMD_gpu_shader_half_float) || defined(GL_EXT_shader_explicit_arithmetic_types) || defined(GL_EXT_shader_explicit_arithmetic_types_float16) || defined(GL_NV_gpu_shader5)
typedef _Float16 float16_t __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef __attribute__((ext_vector_type(2))) float16_t f16vec2 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef __attribute__((ext_vector_type(3))) float16_t f16vec3 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef __attribute__((ext_vector_type(4))) float16_t f16vec4 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ >= 150)) && (defined(GL_EXT_shader_explicit_arithmetic_types) || defined(GL_EXT_shader_explicit_arithmetic_types_int64) || defined(GL_NV_gpu_shader5))
typedef long long int64_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int64"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef unsigned long long uint64_t __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int64"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef __attribute__((ext_vector_type(2))) int64_t i64vec2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int64"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef __attribute__((ext_vector_type(2))) uint64_t u64vec2 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int64"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef __attribute__((ext_vector_type(3))) int64_t i64vec3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int64"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef __attribute__((ext_vector_type(3))) uint64_t u64vec3 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int64"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef __attribute__((ext_vector_type(4))) int64_t i64vec4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int64"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
typedef __attribute__((ext_vector_type(4))) uint64_t u64vec4 __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_int64"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 400)
typedef __attribute__((ext_vector_type(2))) double dvec2;
typedef __attribute__((ext_vector_type(3))) double dvec3;
typedef __attribute__((ext_vector_type(4))) double dvec4;
typedef __attribute__((matrix_type(2, 2))) double dmat2;
typedef __attribute__((matrix_type(2, 2))) double dmat2x2;
typedef __attribute__((matrix_type(2, 3))) double dmat2x3;
typedef __attribute__((matrix_type(2, 4))) double dmat2x4;
typedef __attribute__((matrix_type(3, 2))) double dmat3x2;
typedef __attribute__((matrix_type(3, 3))) double dmat3;
typedef __attribute__((matrix_type(3, 3))) double dmat3x3;
typedef __attribute__((matrix_type(3, 4))) double dmat3x4;
typedef __attribute__((matrix_type(4, 2))) double dmat4x2;
typedef __attribute__((matrix_type(4, 3))) double dmat4x3;
typedef __attribute__((matrix_type(4, 4))) double dmat4;
typedef __attribute__((matrix_type(4, 4))) double dmat4x4;
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ == 150 || __VERSION__ == 330)) && (defined(GL_ARB_gpu_shader_fp64))
typedef __attribute__((ext_vector_type(2))) double dvec2 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((ext_vector_type(3))) double dvec3 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((ext_vector_type(4))) double dvec4 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(2, 2))) double dmat2 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(2, 2))) double dmat2x2 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(2, 3))) double dmat2x3 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(2, 4))) double dmat2x4 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(3, 2))) double dmat3x2 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(3, 3))) double dmat3 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(3, 3))) double dmat3x3 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(3, 4))) double dmat3x4 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(4, 2))) double dmat4x2 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(4, 3))) double dmat4x3 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(4, 4))) double dmat4 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
typedef __attribute__((matrix_type(4, 4))) double dmat4x4 __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader_fp64")));
#endif

#if defined(GL_AMD_gpu_shader_half_float) || defined(GL_EXT_shader_explicit_arithmetic_types) || defined(GL_EXT_shader_explicit_arithmetic_types_float16)
typedef __attribute__((matrix_type(2, 2))) float16_t f16mat2 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(2, 2))) float16_t f16mat2x2 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(2, 3))) float16_t f16mat2x3 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(2, 4))) float16_t f16mat2x4 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(3, 2))) float16_t f16mat3x2 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(3, 3))) float16_t f16mat3 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(3, 3))) float16_t f16mat3x3 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(3, 4))) float16_t f16mat3x4 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(4, 2))) float16_t f16mat4x2 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(4, 3))) float16_t f16mat4x3 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(4, 4))) float16_t f16mat4 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
typedef __attribute__((matrix_type(4, 4))) float16_t f16mat4x4 __attribute__((annotate("glsl-extension:GL_AMD_gpu_shader_half_float"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types"))) __attribute__((annotate("glsl-extension:GL_EXT_shader_explicit_arithmetic_types_float16")));
#endif

#if !defined(GL_es_profile)
struct isampler1D { isampler1D(); isampler1D(itexture1D, sampler); };
struct isampler1DArray { isampler1DArray(); isampler1DArray(itexture1DArray, sampler); };
struct isampler2DRect { isampler2DRect(); isampler2DRect(itexture2DRect, sampler); };
struct sampler1D { sampler1D(); sampler1D(texture1D, sampler); };
struct sampler1DArrayShadow { sampler1DArrayShadow(); sampler1DArrayShadow(texture1DArray, samplerShadow); };
struct sampler1DShadow { sampler1DShadow(); sampler1DShadow(texture1D, samplerShadow); };
struct sampler2DRect { sampler2DRect(); sampler2DRect(texture2DRect, sampler); };
struct sampler2DRectShadow { sampler2DRectShadow(); sampler2DRectShadow(texture2DRect, samplerShadow); };
struct usampler1D { usampler1D(); usampler1D(utexture1D, sampler); };
struct usampler1DArray { usampler1DArray(); usampler1DArray(utexture1DArray, sampler); };
struct usampler2DRect { usampler2DRect(); usampler2DRect(utexture2DRect, sampler); };
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 420)
struct iimage1D {};
struct iimage1DArray {};
struct iimage2DMS {};
struct iimage2DMSArray {};
struct iimage2DRect {};
struct image1D {};
struct image1DArray {};
struct image2DMS {};
struct image2DMSArray {};
struct image2DRect {};
struct uimage1D {};
struct uimage1DArray {};
struct uimage2DMS {};
struct uimage2DMSArray {};
struct uimage2DRect {};
#endif

#if !defined(GL_es_profile) || (defined(GL_es_profile)) && (__VERSION__ >= 320)
struct isamplerBuffer { isamplerBuffer(); isamplerBuffer(itextureBuffer, sampler); };
struct samplerBuffer { samplerBuffer(); samplerBuffer(textureBuffer, sampler); };
struct usamplerBuffer { usamplerBuffer(); usamplerBuffer(utextureBuffer, sampler); };
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 150) || defined(GL_es_profile)
struct isampler2DMS { isampler2DMS(); isampler2DMS(itexture2DMS, sampler); };
struct sampler2DMS { sampler2DMS(); sampler2DMS(texture2DMS, sampler); };
struct usampler2DMS { usampler2DMS(); usampler2DMS(utexture2DMS, sampler); };
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 420) || defined(GL_es_profile)
struct iimage2D {};
struct iimage2DArray {};
struct iimage3D {};
struct iimageCube {};
struct image2D {};
struct image2DArray {};
struct image3D {};
struct imageCube {};
struct uimage2D {};
struct uimage2DArray {};
struct uimage3D {};
struct uimageCube {};
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ >= 420)) && (defined(GL_EXT_shader_image_int64))
struct i64image1D {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct i64image1DArray {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct i64image2DMS {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct i64image2DMSArray {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct i64image2DRect {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64image1D {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64image1DArray {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64image2DMS {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64image2DMSArray {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64image2DRect {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ <= 140)) && (defined(GL_ARB_texture_multisample))
struct isampler2DMS { isampler2DMS(); isampler2DMS(itexture2DMS, sampler); } __attribute__((annotate("glsl-extension:GL_ARB_texture_multisample")));
struct isampler2DMSArray { isampler2DMSArray(); isampler2DMSArray(itexture2DMSArray, sampler); } __attribute__((annotate("glsl-extension:GL_ARB_texture_multisample")));
struct sampler2DMS { sampler2DMS(); sampler2DMS(texture2DMS, sampler); } __attribute__((annotate("glsl-extension:GL_ARB_texture_multisample")));
struct sampler2DMSArray { sampler2DMSArray(); sampler2DMSArray(texture2DMSArray, sampler); } __attribute__((annotate("glsl-extension:GL_ARB_texture_multisample")));
struct usampler2DMS { usampler2DMS(); usampler2DMS(utexture2DMS, sampler); } __attribute__((annotate("glsl-extension:GL_ARB_texture_multisample")));
struct usampler2DMSArray { usampler2DMSArray(); usampler2DMSArray(utexture2DMSArray, sampler); } __attribute__((annotate("glsl-extension:GL_ARB_texture_multisample")));
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ <= 330)) && (defined(GL_ARB_texture_cube_map_array))
struct isamplerCubeArray { isamplerCubeArray(); isamplerCubeArray(itextureCubeArray, sampler); } __attribute__((annotate("glsl-extension:GL_ARB_texture_cube_map_array")));
struct samplerCubeArray { samplerCubeArray(); samplerCubeArray(textureCubeArray, sampler); } __attribute__((annotate("glsl-extension:GL_ARB_texture_cube_map_array")));
struct samplerCubeArrayShadow { samplerCubeArrayShadow(); samplerCubeArrayShadow(textureCubeArray, samplerShadow); } __attribute__((annotate("glsl-extension:GL_ARB_texture_cube_map_array")));
struct usamplerCubeArray { usamplerCubeArray(); usamplerCubeArray(utextureCubeArray, sampler); } __attribute__((annotate("glsl-extension:GL_ARB_texture_cube_map_array")));
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ <= 410)) && (defined(GL_ARB_shader_image_load_store))
struct iimage1D {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimage1DArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimage2D {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimage2DArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimage2DMS {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimage2DMSArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimage2DRect {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimage3D {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimageBuffer {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimageCube {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct iimageCubeArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct image1D {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct image1DArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct image2D {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct image2DArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct image2DMS {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct image2DMSArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct image2DRect {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct image3D {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct imageBuffer {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct imageCube {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct imageCubeArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimage1D {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimage1DArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimage2D {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimage2DArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimage2DMS {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimage2DMSArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimage2DRect {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimage3D {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimageBuffer {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimageCube {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
struct uimageCubeArray {} __attribute__((annotate("glsl-extension:GL_ARB_shader_image_load_store")));
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 150) || (defined(GL_es_profile)) && (__VERSION__ >= 320)
struct isampler2DMSArray { isampler2DMSArray(); isampler2DMSArray(itexture2DMSArray, sampler); };
struct sampler2DMSArray { sampler2DMSArray(); sampler2DMSArray(texture2DMSArray, sampler); };
struct usampler2DMSArray { usampler2DMSArray(); usampler2DMSArray(utexture2DMSArray, sampler); };
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 400) || (defined(GL_es_profile)) && (__VERSION__ >= 320)
struct isamplerCubeArray { isamplerCubeArray(); isamplerCubeArray(itextureCubeArray, sampler); };
struct samplerCubeArray { samplerCubeArray(); samplerCubeArray(textureCubeArray, sampler); };
struct samplerCubeArrayShadow { samplerCubeArrayShadow(); samplerCubeArrayShadow(textureCubeArray, samplerShadow); };
struct usamplerCubeArray { usamplerCubeArray(); usamplerCubeArray(utextureCubeArray, sampler); };
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 420) || (defined(GL_es_profile)) && (__VERSION__ >= 320)
struct iimageBuffer {};
struct iimageCubeArray {};
struct imageBuffer {};
struct imageCubeArray {};
struct uimageBuffer {};
struct uimageCubeArray {};
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ >= 420) || defined(GL_es_profile)) && (defined(GL_EXT_shader_image_int64))
struct i64image2D {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct i64image2DArray {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct i64image3D {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct i64imageCube {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64image2D {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64image2DArray {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64image3D {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64imageCube {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ >= 420) || (defined(GL_es_profile)) && (__VERSION__ >= 320)) && (defined(GL_EXT_shader_image_int64))
struct i64imageBuffer {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct i64imageCubeArray {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64imageBuffer {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
struct u64imageCubeArray {} __attribute__((annotate("glsl-extension:GL_EXT_shader_image_int64")));
#endif

// The atomic counter of OpenGL: Vulkan has none, and where one is declared the
// compiler says so, as its reference compiler does.
struct atomic_uint { atomic_uint(); };
