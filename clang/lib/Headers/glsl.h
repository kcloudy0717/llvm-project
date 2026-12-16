//===-- glsl.h - The built-ins of GLSL -------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
//
//===----------------------------------------------------------------------===//
//
// Every shader of GLSL is compiled with this file included before it, which
// is what makes the built-ins of the language known without an #include: the
// types, the constants, the variables of the stage, and the functions. It is
// found in the resource directory, which -nostdinc leaves alone.
//
// What is there at a version is declared under that version, and what an
// extension provides is marked with it, which Sema asks for at a use.
//
//===----------------------------------------------------------------------===//

#ifndef __GLSL_H
#define __GLSL_H

// The types first, which all the others name.
// clang-format off
#include "glsl/glsl_types.h"
#include "glsl/glsl_constants.h"
#include "glsl/glsl_variables.h"
#include "glsl/glsl_functions.h"
// clang-format on

#endif // __GLSL_H
