//===----- SemaMetal.h ----- Semantic Analysis for Metal constructs -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// This file declares semantic analysis for Metal constructs.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMETAL_H
#define LLVM_CLANG_SEMA_SEMETAL_H

#include "clang/AST/Type.h"
#include "clang/Basic/TypeTraits.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/SemaBase.h"
#include "llvm/ADT/ArrayRef.h"

namespace clang {
class CallExpr;
class TypeSourceInfo;

/// The semantic analysis of what the headers of Metal need from the compiler:
/// its builtin functions, whose type is a rule over the types of the arguments
/// of a call, and its type traits.
class SemaMetal : public SemaBase {
public:
  SemaMetal(Sema &S);

  /// Whether \p BuiltinID is a builtin function of Metal: one whose type a
  /// call gets from the types of its arguments.
  bool isBuiltin(unsigned BuiltinID) const;

  /// Gives a call of a builtin function of Metal its type, and checks that it
  /// has the number of arguments the builtin takes.
  ExprResult CheckBuiltinCall(unsigned BuiltinID, CallExpr *TheCall);

  /// The value of a type trait of Metal over \p Args, none of which depends on
  /// a template parameter.
  bool EvaluateTypeTrait(TypeTrait Kind, ArrayRef<QualType> Args);

  /// The type a rule names: a scalar type, `float2`, a pointer to void, or the
  /// name of one of the types the predefines make for the handles of the
  /// runtime. Null when there is none of that name.
  QualType namedType(llvm::StringRef Name);

  /// How many vector literals are being initialized. One is written as a
  /// constructor call, `float4(a, b)`, and its elements convert as an
  /// assignment does: with none of the narrowing a braced initializer refuses.
  unsigned VectorLiteralDepth = 0;
};
} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMETAL_H
