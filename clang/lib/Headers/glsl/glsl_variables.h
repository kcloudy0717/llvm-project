//===-- glsl_variables.h  --------------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// glsl_variables.h - The built-in variables of GLSL
//
// The variables a shader has without declaring them, those of its stage alone,
// as Vulkan has them: gl_VertexIndex and gl_InstanceIndex, gl_FragDepth to be
// redeclared with its layout, and the block gl_PerVertex.
//
// Generated from what glslang 16.6 has for Vulkan; do not edit.
//===----------------------------------------------------------------------===//

#pragma clang system_header

#if defined(GL_VERTEX_SHADER) && (1)
in highp int gl_DeviceIndex __attribute__((annotate("glsl-extension:GL_EXT_device_group")));
in highp int gl_ViewIndex __attribute__((annotate("glsl-extension:GL_EXT_multiview")));
in highp uvec4 gl_SubgroupEqMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in mediump uint gl_SubgroupInvocationID __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
in mediump uint gl_SubgroupSize __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
#endif

#if defined(GL_FRAGMENT_SHADER) && (1)
flat in highp int gl_DeviceIndex __attribute__((annotate("glsl-extension:GL_EXT_device_group")));
flat in highp int gl_ViewIndex __attribute__((annotate("glsl-extension:GL_EXT_multiview")));
flat in highp uvec4 gl_SubgroupEqMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
flat in highp uvec4 gl_SubgroupGeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
flat in highp uvec4 gl_SubgroupGtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
flat in highp uvec4 gl_SubgroupLeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
flat in highp uvec4 gl_SubgroupLtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
flat in mediump uint gl_SubgroupInvocationID __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
flat in mediump uint gl_SubgroupSize __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
in bool gl_FrontFacing;
#endif

#if defined(GL_GEOMETRY_SHADER) && (1)
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[]; float gl_CullDistance[]; } gl_in[];
in highp int gl_DeviceIndex __attribute__((annotate("glsl-extension:GL_EXT_device_group")));
in highp int gl_ViewIndex __attribute__((annotate("glsl-extension:GL_EXT_multiview")));
in highp uvec4 gl_SubgroupEqMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in mediump uint gl_SubgroupInvocationID __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
in mediump uint gl_SubgroupSize __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[]; float gl_CullDistance[]; };
#endif

#if defined(GL_TESSELLATION_CONTROL_SHADER) && (1)
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[]; float gl_CullDistance[]; } gl_in[];
in highp int gl_DeviceIndex __attribute__((annotate("glsl-extension:GL_EXT_device_group")));
in highp int gl_ViewIndex __attribute__((annotate("glsl-extension:GL_EXT_multiview")));
in highp uvec4 gl_SubgroupEqMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in mediump uint gl_SubgroupInvocationID __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
in mediump uint gl_SubgroupSize __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[]; float gl_CullDistance[]; } gl_out[];
patch out float[2] gl_TessLevelInner;
patch out float[4] gl_TessLevelOuter;
#endif

#if defined(GL_TESSELLATION_EVALUATION_SHADER) && (1)
in gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[]; float gl_CullDistance[]; } gl_in[];
in highp int gl_DeviceIndex __attribute__((annotate("glsl-extension:GL_EXT_device_group")));
in highp int gl_ViewIndex __attribute__((annotate("glsl-extension:GL_EXT_multiview")));
in highp uvec4 gl_SubgroupEqMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in mediump uint gl_SubgroupInvocationID __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
in mediump uint gl_SubgroupSize __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[]; float gl_CullDistance[]; };
patch in float[2] gl_TessLevelInner;
patch in float[4] gl_TessLevelOuter;
#endif

#if defined(GL_VERTEX_SHADER) && (defined(GL_es_profile))
in highp int gl_InstanceIndex;
in highp int gl_VertexIndex;
#endif

#if defined(GL_VERTEX_SHADER) && (!defined(GL_es_profile))
in int gl_InstanceIndex;
in int gl_VertexIndex;
#endif

#if defined(GL_FRAGMENT_SHADER) && (defined(GL_es_profile))
flat in highp int gl_ShadingRateEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shading_rate")));
in highp vec4 gl_FragCoord;
in mediump vec2 gl_PointCoord;
out highp float gl_FragDepth;
#endif

#if defined(GL_GEOMETRY_SHADER) && (defined(GL_es_profile))
in highp int gl_InvocationID;
in highp int gl_PrimitiveIDIn;
out highp int gl_Layer;
out highp int gl_PrimitiveID;
#endif

#if defined(GL_FRAGMENT_SHADER) && (!defined(GL_es_profile))
in vec2 gl_PointCoord;
in vec4 gl_FragCoord;
out float gl_FragDepth;
out int gl_FragStencilRefARB __attribute__((annotate("glsl-extension:GL_ARB_shader_stencil_export")));
smooth in float[] gl_ClipDistance;
#endif

#if defined(GL_GEOMETRY_SHADER) && (!defined(GL_es_profile))
in int gl_PrimitiveIDIn;
out int gl_Layer;
out int gl_PrimitiveID;
#endif

#if defined(GL_TESSELLATION_CONTROL_SHADER) && (defined(GL_es_profile))
in highp int gl_InvocationID;
in highp int gl_PatchVerticesIn;
in highp int gl_PrimitiveID;
#endif

#if defined(GL_TESSELLATION_CONTROL_SHADER) && (!defined(GL_es_profile))
in int gl_InvocationID;
in int gl_PatchVerticesIn;
in int gl_PrimitiveID;
#endif

#if defined(GL_TESSELLATION_EVALUATION_SHADER) && (defined(GL_es_profile))
in highp int gl_PatchVerticesIn;
in highp int gl_PrimitiveID;
in highp vec3 gl_TessCoord;
#endif

#if defined(GL_TESSELLATION_EVALUATION_SHADER) && (!defined(GL_es_profile))
in int gl_PatchVerticesIn;
in int gl_PrimitiveID;
in vec3 gl_TessCoord;
#endif

#if defined(GL_VERTEX_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ <= 140))
out float gl_PointSize;
out vec4 gl_Position;
smooth out float[] gl_ClipDistance;
#endif

#if defined(GL_VERTEX_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 410))
smooth out int gl_Layer __attribute__((annotate("glsl-extension:GL_ARB_shader_viewport_layer_array"))) __attribute__((annotate("glsl-extension:GL_NV_viewport_array2")));
smooth out int gl_ViewportIndex __attribute__((annotate("glsl-extension:GL_ARB_shader_viewport_layer_array"))) __attribute__((annotate("glsl-extension:GL_NV_viewport_array2")));
#endif

#if defined(GL_VERTEX_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 440))
in int gl_BaseInstanceARB __attribute__((annotate("glsl-extension:GL_ARB_shader_draw_parameters")));
in int gl_BaseVertexARB __attribute__((annotate("glsl-extension:GL_ARB_shader_draw_parameters")));
in int gl_DrawIDARB __attribute__((annotate("glsl-extension:GL_ARB_shader_draw_parameters")));
#endif

#if defined(GL_VERTEX_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 460))
in int gl_BaseInstance;
in int gl_BaseVertex;
in int gl_DrawID;
#endif

#if defined(GL_COMPUTE_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ == 420))
in highp uint gl_LocalInvocationIndex __attribute__((annotate("glsl-extension:GL_ARB_compute_shader")));
in highp uvec3 gl_GlobalInvocationID __attribute__((annotate("glsl-extension:GL_ARB_compute_shader")));
in highp uvec3 gl_LocalInvocationID __attribute__((annotate("glsl-extension:GL_ARB_compute_shader")));
in highp uvec3 gl_NumWorkGroups __attribute__((annotate("glsl-extension:GL_ARB_compute_shader")));
in highp uvec3 gl_WorkGroupID __attribute__((annotate("glsl-extension:GL_ARB_compute_shader")));
in highp uvec3 gl_WorkGroupSize __attribute__((annotate("glsl-extension:GL_ARB_compute_shader")));
#endif

#if defined(GL_FRAGMENT_SHADER) && ((defined(GL_es_profile)) && (__VERSION__ >= 320))
flat in highp int gl_Layer;
flat in highp int gl_PrimitiveID;
flat in lowp int gl_SampleID;
smooth in mediump vec2 gl_SamplePosition;
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ <= 330))
flat in int gl_SampleID __attribute__((annotate("glsl-extension:GL_ARB_sample_shading")));
out int[] gl_SampleMask __attribute__((annotate("glsl-extension:GL_ARB_sample_shading")));
smooth in vec2 gl_SamplePosition __attribute__((annotate("glsl-extension:GL_ARB_sample_shading")));
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ <= 410))
layout(location=0) out vec4 gl_FragColor;
layout(location = 0) out vec4 gl_FragData[gl_MaxDrawBuffers];
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 150))
flat in int gl_PrimitiveID;
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 400))
flat in int gl_SampleID;
smooth in vec2 gl_SamplePosition;
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 430))
flat in int gl_Layer;
flat in int gl_ViewportIndex;
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 450))
flat in int gl_ShadingRateEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shading_rate")));
smooth in float[] gl_CullDistance;
#endif

#if defined(GL_GEOMETRY_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ <= 330))
in int gl_InvocationID __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader5"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
#endif

#if defined(GL_GEOMETRY_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ <= 400))
out int gl_ViewportIndex __attribute__((annotate("glsl-extension:GL_ARB_viewport_array")));
#endif

#if defined(GL_GEOMETRY_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 400))
in int gl_InvocationID;
#endif

#if defined(GL_GEOMETRY_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 410))
out int gl_ViewportIndex;
#endif

#if defined(GL_GEOMETRY_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 450))
in uint gl_SubGroupInvocationARB;
in uint gl_SubGroupSizeARB;
in uint64_t gl_SubGroupEqMaskARB;
in uint64_t gl_SubGroupGeMaskARB;
in uint64_t gl_SubGroupGtMaskARB;
in uint64_t gl_SubGroupLeMaskARB;
in uint64_t gl_SubGroupLtMaskARB;
#endif

#if defined(GL_TESSELLATION_CONTROL_SHADER) && ((defined(GL_es_profile)) && (__VERSION__ >= 320))
patch out vec4[2] gl_BoundingBox;
#endif

#if defined(GL_TESSELLATION_CONTROL_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 410))
out int gl_Layer __attribute__((annotate("glsl-extension:GL_ARB_shader_viewport_layer_array"))) __attribute__((annotate("glsl-extension:GL_NV_viewport_array2")));
out int gl_ViewportIndex __attribute__((annotate("glsl-extension:GL_ARB_shader_viewport_layer_array"))) __attribute__((annotate("glsl-extension:GL_NV_viewport_array2")));
#endif

#if defined(GL_TESSELLATION_CONTROL_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 450))
in uint gl_SubGroupInvocationARB;
in uint gl_SubGroupSizeARB;
in uint64_t gl_SubGroupEqMaskARB;
in uint64_t gl_SubGroupGeMaskARB;
in uint64_t gl_SubGroupGtMaskARB;
in uint64_t gl_SubGroupLeMaskARB;
in uint64_t gl_SubGroupLtMaskARB;
#endif

#if defined(GL_TESSELLATION_EVALUATION_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 410))
out int gl_Layer __attribute__((annotate("glsl-extension:GL_ARB_shader_viewport_layer_array"))) __attribute__((annotate("glsl-extension:GL_NV_viewport_array2")));
out int gl_ViewportIndex __attribute__((annotate("glsl-extension:GL_ARB_shader_viewport_layer_array"))) __attribute__((annotate("glsl-extension:GL_NV_viewport_array2")));
#endif

#if defined(GL_TESSELLATION_EVALUATION_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 450))
in uint gl_SubGroupInvocationARB;
in uint gl_SubGroupSizeARB;
in uint64_t gl_SubGroupEqMaskARB;
in uint64_t gl_SubGroupGeMaskARB;
in uint64_t gl_SubGroupGtMaskARB;
in uint64_t gl_SubGroupLeMaskARB;
in uint64_t gl_SubGroupLtMaskARB;
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ == 150 || __VERSION__ == 330))
flat in int[] gl_SampleMaskIn __attribute__((annotate("glsl-extension:GL_ARB_gpu_shader5"))) __attribute__((annotate("glsl-extension:GL_NV_gpu_shader5")));
#endif

#if defined(GL_VERTEX_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 150) || defined(GL_es_profile))
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[]; float gl_CullDistance[]; };
#endif

#if defined(GL_VERTEX_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 330) || defined(GL_es_profile))
in highp uint gl_ViewID_OVR __attribute__((annotate("glsl-extension:GL_OVR_multiview"))) __attribute__((annotate("glsl-extension:GL_OVR_multiview2")));
#endif

#if defined(GL_VERTEX_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 450) || defined(GL_es_profile))
smooth out highp int gl_PrimitiveShadingRateEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shading_rate")));
#endif

#if defined(GL_COMPUTE_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 420) || defined(GL_es_profile))
in highp int gl_DeviceIndex __attribute__((annotate("glsl-extension:GL_EXT_device_group")));
in highp uint gl_NumSubgroups __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
in highp uint gl_SubgroupID __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
in highp uvec4 gl_SubgroupEqMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupGtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLeMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in highp uvec4 gl_SubgroupLtMask __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_ballot")));
in mediump uint gl_SubgroupInvocationID __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
in mediump uint gl_SubgroupSize __attribute__((annotate("glsl-extension:GL_KHR_shader_subgroup_basic")));
#endif

#if defined(GL_COMPUTE_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 430) || defined(GL_es_profile))
in highp uint gl_LocalInvocationIndex;
in highp uvec3 gl_GlobalInvocationID;
in highp uvec3 gl_LocalInvocationID;
in highp uvec3 gl_NumWorkGroups;
in highp uvec3 gl_WorkGroupID;
in highp uvec3 gl_WorkGroupSize;
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 330) || defined(GL_es_profile))
flat in highp uint gl_ViewID_OVR __attribute__((annotate("glsl-extension:GL_OVR_multiview"))) __attribute__((annotate("glsl-extension:GL_OVR_multiview2")));
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 450) || defined(GL_es_profile))
in bool gl_HelperInvocation;
#endif

#if defined(GL_GEOMETRY_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 450) || defined(GL_es_profile))
out highp int gl_PrimitiveShadingRateEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shading_rate")));
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 400) || (defined(GL_es_profile)) && (__VERSION__ >= 320))
flat in int[] gl_SampleMaskIn;
out int[] gl_SampleMask;
#endif

#if defined(GL_FRAGMENT_SHADER) && ((!defined(GL_es_profile)) && (__VERSION__ >= 450) || (defined(GL_es_profile)) && (__VERSION__ >= 320))
smooth in vec3 gl_BaryCoordEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shader_barycentric")));
smooth in vec3 gl_BaryCoordNoPerspEXT __attribute__((annotate("glsl-extension:GL_EXT_fragment_shader_barycentric")));
#endif
