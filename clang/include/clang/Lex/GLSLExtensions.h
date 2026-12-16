//===-- GLSLExtensions.h - The extensions of GLSL ----------------*- C++
//-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// The extensions of GLSL and their names, from GLSLExtensions.def.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LEX_GLSLEXTENSIONS_H
#define LLVM_CLANG_LEX_GLSLEXTENSIONS_H

#include "clang/Basic/LLVM.h"
#include "llvm/ADT/StringRef.h"
#include <optional>

namespace clang {

/// An extension of GLSL, as GLSLExtensions.def lists them.
enum class GLSLExtension : unsigned {
#define GLSL_EXTENSION(Suffix, Desktop, ES) Suffix,
#include "clang/Basic/GLSLExtensions.def"
#undef GLSL_EXTENSION
};

/// How many GLSLExtensions.def lists.
inline constexpr unsigned NumGLSLExtensions =
#define GLSL_EXTENSION(Suffix, Desktop, ES) 1 +
#include "clang/Basic/GLSLExtensions.def"
#undef GLSL_EXTENSION
    0;

/// The name of \p Extension as `#extension` spells it, `GL_` included.
inline StringRef getGLSLExtensionName(GLSLExtension Extension) {
  static constexpr const char *const Names[] = {
#define GLSL_EXTENSION(Suffix, Desktop, ES) "GL_" #Suffix,
#include "clang/Basic/GLSLExtensions.def"
#undef GLSL_EXTENSION
  };
  return Names[static_cast<unsigned>(Extension)];
}

/// The least #version that has \p Extension: of OpenGL for a shader of it, of
/// OpenGL ES for one of that.
inline unsigned getGLSLExtensionVersion(GLSLExtension Extension, bool ES) {
  static constexpr unsigned Desktop[] = {
#define GLSL_EXTENSION(Suffix, Desktop, ES) Desktop,
#include "clang/Basic/GLSLExtensions.def"
#undef GLSL_EXTENSION
  };
  static constexpr unsigned OnES[] = {
#define GLSL_EXTENSION(Suffix, Desktop, ES) ES,
#include "clang/Basic/GLSLExtensions.def"
#undef GLSL_EXTENSION
  };
  return ES ? OnES[static_cast<unsigned>(Extension)]
            : Desktop[static_cast<unsigned>(Extension)];
}

/// The extension \p Name names, as `#extension` spells it. None when it is not
/// one of GLSLExtensions.def.
inline std::optional<GLSLExtension> findGLSLExtension(StringRef Name) {
  for (unsigned I = 0; I != NumGLSLExtensions; ++I) {
    if (getGLSLExtensionName(static_cast<GLSLExtension>(I)) == Name)
      return static_cast<GLSLExtension>(I);
  }
  return std::nullopt;
}

} // namespace clang

#endif // LLVM_CLANG_LEX_GLSLEXTENSIONS_H
