//===-- GLSLShaderStage.h - The stages of a GLSL shader -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// The shader stages of GLSL: their names, and how a file says its own.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_GLSLSHADERSTAGE_H
#define LLVM_CLANG_BASIC_GLSLSHADERSTAGE_H

#include "clang/Basic/LangOptions.h"
#include "llvm/ADT/StringRef.h"
#include <optional>

namespace clang {

/// The shader stage \p Name names: a name of -fshader-stage, the full one
/// (`vertex`) or its abbreviation (`vert`). None when it names none.
std::optional<LangOptions::GLSLShaderStage> getGLSLShaderStage(StringRef Name);

/// The full name of \p Stage, as -fshader-stage spells it.
StringRef getGLSLShaderStageName(LangOptions::GLSLShaderStage Stage);

/// The stage the name of the file \p Path gives it: `fragment` for
/// `shader.frag`, and for `shader.frag.glsl`, whose stage is the suffix before
/// the last one. GLSL_StageUnset when it gives none.
LangOptions::GLSLShaderStage getGLSLShaderStageOfFile(StringRef Path);

/// \p Text without the white space and comments it starts with.
StringRef glslSkipWhiteSpaceAndComments(StringRef Text);

/// Whether nothing is written in \p Text but what comes before a shader
/// starts: white space, comments, and directives.
bool glslIsOnlyPreprocessing(StringRef Text);

/// The stage of the first `#pragma shader_stage(<stage>)` of \p Text that is
/// written before any code. GLSL_StageUnset when there is none.
LangOptions::GLSLShaderStage readGLSLShaderStagePragma(StringRef Text);

} // namespace clang

#endif // LLVM_CLANG_BASIC_GLSLSHADERSTAGE_H
