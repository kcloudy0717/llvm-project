//===-- glsl_basic_types.h - The types of GLSL -------------------*- C++
//-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The types GLSL is made of, as the compiler's own: a vector is an extended
// vector type of clang, a matrix a matrix type of clang, and an opaque type
// (a sampler, an image, a subpass input) a structure with nothing in it.
//
// A matrix matCxR has C columns and R rows. The matrix type of clang counts
// rows before columns, and its rows are the columns of GLSL: the first row of
// the clang matrix is the first column of the GLSL one. Everything then lines
// up: m[c] is the c-th clang row, m[c][r] is the element of both, and the
// rule for multiplying is the same in both.
//
//===----------------------------------------------------------------------===//

#ifndef __GLSL_BASIC_TYPES_H
#define __GLSL_BASIC_TYPES_H

// Vectors.
#define __GLSL_VECTORS(prefix, element)                                        \
  typedef __attribute__((ext_vector_type(2))) element prefix##2;               \
  typedef __attribute__((ext_vector_type(3))) element prefix##3;               \
  typedef __attribute__((ext_vector_type(4))) element prefix##4;
__GLSL_VECTORS(vec, float)
__GLSL_VECTORS(ivec, int)
__GLSL_VECTORS(uvec, unsigned int)
__GLSL_VECTORS(bvec, bool)
#if __VERSION__ >= 400
__GLSL_VECTORS(dvec, double)
#endif
#undef __GLSL_VECTORS

// Matrices. matCxR: C columns, R rows.
#define __GLSL_MATRIX(name, columns, rows)                                     \
  typedef __attribute__((matrix_type(columns, rows))) float name;
__GLSL_MATRIX(mat2, 2, 2)
__GLSL_MATRIX(mat3, 3, 3)
__GLSL_MATRIX(mat4, 4, 4)
__GLSL_MATRIX(mat2x2, 2, 2)
__GLSL_MATRIX(mat2x3, 2, 3)
__GLSL_MATRIX(mat2x4, 2, 4)
__GLSL_MATRIX(mat3x2, 3, 2)
__GLSL_MATRIX(mat3x3, 3, 3)
__GLSL_MATRIX(mat3x4, 3, 4)
__GLSL_MATRIX(mat4x2, 4, 2)
__GLSL_MATRIX(mat4x3, 4, 3)
__GLSL_MATRIX(mat4x4, 4, 4)
#if __VERSION__ >= 400
#define __GLSL_DMAT(name, columns, rows)                                       \
  typedef __attribute__((matrix_type(columns, rows))) double name;
__GLSL_DMAT(dmat2, 2, 2)
__GLSL_DMAT(dmat3, 3, 3)
__GLSL_DMAT(dmat4, 4, 4)
__GLSL_DMAT(dmat2x2, 2, 2)
__GLSL_DMAT(dmat2x3, 2, 3)
__GLSL_DMAT(dmat2x4, 2, 4)
__GLSL_DMAT(dmat3x2, 3, 2)
__GLSL_DMAT(dmat3x3, 3, 3)
__GLSL_DMAT(dmat3x4, 3, 4)
__GLSL_DMAT(dmat4x2, 4, 2)
__GLSL_DMAT(dmat4x3, 4, 3)
__GLSL_DMAT(dmat4x4, 4, 4)
#undef __GLSL_DMAT
#endif
#undef __GLSL_MATRIX

// The opaque types: samplers, images, subpass inputs, and the textures and
// samplers Vulkan splits the combined ones in. Nothing is in them: the
// language lets nothing be done with one but pass it along.
#define __GLSL_OPAQUE(name)                                                    \
  struct name {};
__GLSL_OPAQUE(sampler1D)
__GLSL_OPAQUE(sampler2D)
__GLSL_OPAQUE(sampler3D)
__GLSL_OPAQUE(samplerCube)
__GLSL_OPAQUE(sampler2DShadow)
__GLSL_OPAQUE(samplerCubeShadow)
__GLSL_OPAQUE(sampler2DArray)
__GLSL_OPAQUE(sampler2DArrayShadow)
__GLSL_OPAQUE(samplerCubeArray)
__GLSL_OPAQUE(samplerCubeArrayShadow)
__GLSL_OPAQUE(samplerBuffer)
__GLSL_OPAQUE(sampler2DMS)
__GLSL_OPAQUE(sampler2DMSArray)
__GLSL_OPAQUE(isampler1D)
__GLSL_OPAQUE(isampler2D)
__GLSL_OPAQUE(isampler3D)
__GLSL_OPAQUE(isamplerCube)
__GLSL_OPAQUE(isampler2DArray)
__GLSL_OPAQUE(isamplerCubeArray)
__GLSL_OPAQUE(isamplerBuffer)
__GLSL_OPAQUE(isampler2DMS)
__GLSL_OPAQUE(isampler2DMSArray)
__GLSL_OPAQUE(usampler1D)
__GLSL_OPAQUE(usampler2D)
__GLSL_OPAQUE(usampler3D)
__GLSL_OPAQUE(usamplerCube)
__GLSL_OPAQUE(usampler2DArray)
__GLSL_OPAQUE(usamplerCubeArray)
__GLSL_OPAQUE(usamplerBuffer)
__GLSL_OPAQUE(usampler2DMS)
__GLSL_OPAQUE(usampler2DMSArray)
__GLSL_OPAQUE(image1D)
__GLSL_OPAQUE(image2D)
__GLSL_OPAQUE(image3D)
__GLSL_OPAQUE(imageCube)
__GLSL_OPAQUE(image2DArray)
__GLSL_OPAQUE(imageBuffer)
__GLSL_OPAQUE(image2DMS)
__GLSL_OPAQUE(image2DMSArray)
__GLSL_OPAQUE(iimage1D)
__GLSL_OPAQUE(iimage2D)
__GLSL_OPAQUE(iimage3D)
__GLSL_OPAQUE(iimageCube)
__GLSL_OPAQUE(iimage2DArray)
__GLSL_OPAQUE(iimageBuffer)
__GLSL_OPAQUE(iimage2DMS)
__GLSL_OPAQUE(iimage2DMSArray)
__GLSL_OPAQUE(uimage1D)
__GLSL_OPAQUE(uimage2D)
__GLSL_OPAQUE(uimage3D)
__GLSL_OPAQUE(uimageCube)
__GLSL_OPAQUE(uimage2DArray)
__GLSL_OPAQUE(uimageBuffer)
__GLSL_OPAQUE(uimage2DMS)
__GLSL_OPAQUE(uimage2DMSArray)
__GLSL_OPAQUE(subpassInput)
__GLSL_OPAQUE(isubpassInput)
__GLSL_OPAQUE(usubpassInput)
__GLSL_OPAQUE(subpassInputMS)
__GLSL_OPAQUE(isubpassInputMS)
__GLSL_OPAQUE(usubpassInputMS)
__GLSL_OPAQUE(atomic_uint)
// The ones Vulkan adds: a texture without a sampler, and a sampler without.
__GLSL_OPAQUE(sampler)
__GLSL_OPAQUE(samplerShadow)
__GLSL_OPAQUE(texture1D)
__GLSL_OPAQUE(texture2D)
__GLSL_OPAQUE(texture3D)
__GLSL_OPAQUE(textureCube)
__GLSL_OPAQUE(texture2DArray)
__GLSL_OPAQUE(textureBuffer)
__GLSL_OPAQUE(texture2DMS)
__GLSL_OPAQUE(itexture1D)
__GLSL_OPAQUE(itexture2D)
__GLSL_OPAQUE(itexture3D)
__GLSL_OPAQUE(itextureCube)
__GLSL_OPAQUE(itexture2DArray)
__GLSL_OPAQUE(itextureBuffer)
__GLSL_OPAQUE(itexture2DMS)
__GLSL_OPAQUE(utexture1D)
__GLSL_OPAQUE(utexture2D)
__GLSL_OPAQUE(utexture3D)
__GLSL_OPAQUE(utextureCube)
__GLSL_OPAQUE(utexture2DArray)
__GLSL_OPAQUE(utextureBuffer)
__GLSL_OPAQUE(utexture2DMS)
#undef __GLSL_OPAQUE

#endif // __GLSL_BASIC_TYPES_H
