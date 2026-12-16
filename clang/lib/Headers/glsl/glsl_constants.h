//===-- glsl_constants.h  --------------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// glsl_constants.h - The built-in constants of GLSL
//
// The constants a shader can ask the implementation for, with the values glslang
// compiles against: a Vulkan driver has its own, which it reports as limits.
//
// Generated from what glslang 16.6 has for Vulkan; do not edit.
//===----------------------------------------------------------------------===//

#pragma clang system_header

#if 1
const highp int gl_MaxCombinedImageUniforms = 8;
const highp int gl_MaxCombinedShaderOutputResources = 8;
const highp int gl_MaxCombinedTextureImageUnits = 80;
const highp int gl_MaxDrawBuffers = 32;
const highp int gl_MaxFragmentImageUniforms = 8;
const highp int gl_MaxGeometryImageUniforms = 0;
const highp int gl_MaxGeometryInputComponents = 64;
const highp int gl_MaxGeometryOutputComponents = 128;
const highp int gl_MaxGeometryOutputVertices = 256;
const highp int gl_MaxGeometryTextureImageUnits = 16;
const highp int gl_MaxGeometryTotalOutputComponents = 1024;
const highp int gl_MaxGeometryUniformComponents = 1024;
const highp int gl_MaxImageUnits = 8;
const highp int gl_MaxPatchVertices = 32;
const highp int gl_MaxProgramTexelOffset = 7;
const highp int gl_MaxTessControlInputComponents = 128;
const highp int gl_MaxTessControlOutputComponents = 128;
const highp int gl_MaxTessControlTextureImageUnits = 16;
const highp int gl_MaxTessControlTotalOutputComponents = 4096;
const highp int gl_MaxTessControlUniformComponents = 1024;
const highp int gl_MaxTessEvaluationInputComponents = 128;
const highp int gl_MaxTessEvaluationOutputComponents = 128;
const highp int gl_MaxTessEvaluationTextureImageUnits = 16;
const highp int gl_MaxTessEvaluationUniformComponents = 1024;
const highp int gl_MaxTessGenLevel = 64;
const highp int gl_MaxTessPatchComponents = 120;
const highp int gl_MaxTextureImageUnits = 32;
const highp int gl_MaxVertexAttribs = 64;
const highp int gl_MaxVertexImageUniforms = 0;
const highp int gl_MaxVertexTextureImageUnits = 32;
const highp int gl_MinProgramTexelOffset = (-8);
#endif

#if defined(GL_es_profile)
const highp int gl_MaxFragmentInputVectors = 15;
const highp int gl_MaxVertexOutputVectors = 16;
#endif

#if !defined(GL_es_profile)
const highp int gl_MaxClipDistances = 8;
const highp int gl_MaxClipPlanes = 6;
const highp int gl_MaxCombinedImageUnitsAndFragmentOutputs = 8;
const highp int gl_MaxFragmentInputComponents = 128;
const highp int gl_MaxFragmentUniformComponents = 4096;
const highp int gl_MaxGeometryVaryingComponents = 64;
const highp int gl_MaxImageSamples = 0;
const highp int gl_MaxLights = 32;
const highp int gl_MaxTextureCoords = 32;
const highp int gl_MaxTextureUnits = 32;
const highp int gl_MaxVaryingComponents = 60;
const highp int gl_MaxVertexOutputComponents = 64;
const highp int gl_MaxVertexUniformComponents = 4096;
const highp int gl_MaxViewports = 16;
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 410)
const highp int gl_MaxVaryingVectors = 8;
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 430)
const highp int gl_MaxTransformFeedbackBuffers = 4;
const highp int gl_MaxTransformFeedbackInterleavedComponents = 64;
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 450)
const highp int gl_MaxCombinedClipAndCullDistances = 8;
const highp int gl_MaxCullDistances = 8;
#endif

#if !defined(GL_es_profile) || (defined(GL_es_profile)) && (__VERSION__ >= 320)
const highp int gl_MaxTessControlImageUniforms = 0;
const highp int gl_MaxTessEvaluationImageUniforms = 0;
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 410) || defined(GL_es_profile)
const highp int gl_MaxFragmentUniformVectors = 16;
const highp int gl_MaxVertexUniformVectors = 128;
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 420) || defined(GL_es_profile)
const highp int gl_MaxAtomicCounterBindings = 1;
const highp int gl_MaxAtomicCounterBufferSize = 16384;
const highp int gl_MaxCombinedAtomicCounterBuffers = 1;
const highp int gl_MaxCombinedAtomicCounters = 8;
const highp int gl_MaxComputeAtomicCounterBuffers = 1;
const highp int gl_MaxComputeAtomicCounters = 8;
const highp int gl_MaxComputeImageUniforms = 8;
const highp int gl_MaxComputeTextureImageUnits = 16;
const highp int gl_MaxComputeUniformComponents = 1024;
const highp int gl_MaxFragmentAtomicCounterBuffers = 1;
const highp int gl_MaxFragmentAtomicCounters = 8;
const highp int gl_MaxGeometryAtomicCounterBuffers = 0;
const highp int gl_MaxGeometryAtomicCounters = 0;
const highp int gl_MaxVertexAtomicCounterBuffers = 0;
const highp int gl_MaxVertexAtomicCounters = 0;
const highp int gl_ScopeDevice = 1;
const highp int gl_ScopeInvocation = 4;
const highp int gl_ScopeQueueFamily = 5;
const highp int gl_ScopeShaderCallEXT = 6;
const highp int gl_ScopeSubgroup = 3;
const highp int gl_ScopeWorkgroup = 2;
const highp int gl_SemanticsAcquire = 256;
const highp int gl_SemanticsAcquireRelease = 768;
const highp int gl_SemanticsMakeAvailable = 4096;
const highp int gl_SemanticsMakeVisible = 8192;
const highp int gl_SemanticsRelaxed = 0;
const highp int gl_SemanticsRelease = 512;
const highp int gl_SemanticsVolatile = 65536;
const highp int gl_StorageSemanticsBuffer = 1;
const highp int gl_StorageSemanticsImage = 4;
const highp int gl_StorageSemanticsNone = 0;
const highp int gl_StorageSemanticsOutput = 8;
const highp int gl_StorageSemanticsShared = 2;
const highp ivec3 gl_MaxComputeWorkGroupCount = ivec3(65535, 65535, 65535);
const highp ivec3 gl_MaxComputeWorkGroupSize = ivec3(1024, 1024, 64);
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 450) || defined(GL_es_profile)
const highp int gl_MaxSamples = 4;
const highp int gl_ShadingRateFlag2HorizontalPixelsEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shading_rate"))) = 1;
const highp int gl_ShadingRateFlag2VerticalPixelsEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shading_rate"))) = 2;
const highp int gl_ShadingRateFlag4HorizontalPixelsEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shading_rate"))) = 4;
const highp int gl_ShadingRateFlag4VerticalPixelsEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shading_rate"))) = 8;
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 420) || (defined(GL_es_profile)) && (__VERSION__ >= 320)
const highp int gl_MaxTessControlAtomicCounterBuffers = 0;
const highp int gl_MaxTessControlAtomicCounters = 0;
const highp int gl_MaxTessEvaluationAtomicCounterBuffers = 0;
const highp int gl_MaxTessEvaluationAtomicCounters = 0;
#endif

#if (!defined(GL_es_profile)) && (__VERSION__ >= 450) || (defined(GL_es_profile)) && (__VERSION__ >= 320)
const highp int gl_MaxMeshOutputPrimitivesNV = 512;
const highp int gl_MaxMeshOutputVerticesNV = 256;
const highp int gl_MaxMeshViewCountNV = 4;
const highp ivec3 gl_MaxMeshWorkGroupSizeNV = ivec3(32, 1, 1);
const highp ivec3 gl_MaxTaskWorkGroupSizeNV = ivec3(32, 1, 1);
#endif

#if ((!defined(GL_es_profile)) && (__VERSION__ <= 410)) && (defined(GL_FRAGMENT_SHADER) || defined(GL_GEOMETRY_SHADER) || defined(GL_TESSELLATION_CONTROL_SHADER) || defined(GL_TESSELLATION_EVALUATION_SHADER) || defined(GL_VERTEX_SHADER))
const highp int gl_MaxVaryingFloats = 64;
#endif
