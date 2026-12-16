//===-- glsl.h - The built-ins of GLSL -------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Every shader of GLSL is compiled with this file included before it, which is
// what makes the types of the language known without an #include. It is found
// in the resource directory, which -nostdinc leaves alone.
//
//===----------------------------------------------------------------------===//

#ifndef __GLSL_H
#define __GLSL_H

// The scalar type of GLSL that C++ does not have.
typedef unsigned int uint;

// The vectors, the matrices and the opaque types.
#include "glsl/glsl_basic_types.h"

#endif // __GLSL_H
