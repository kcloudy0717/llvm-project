//===----- SemaGLSL.h ----- Semantic Analysis for GLSL constructs ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// This file declares semantic analysis for GLSL constructs.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMAGLSL_H
#define LLVM_CLANG_SEMA_SEMAGLSL_H

#include "clang/AST/Stmt.h"
#include "clang/AST/Type.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/SemaBase.h"
#include "llvm/ADT/ArrayRef.h"

namespace clang {

/// The semantic analysis of GLSL: the rules of the language that C++ does not
/// have, each from the OpenGL Shading Language Specification. The shader is
/// compiled for Vulkan.
class SemaGLSL : public SemaBase {
public:
  SemaGLSL(Sema &S);

  /// `discard`, `demote` or `terminateInvocation` written at \p DiscardLoc:
  /// the statement that ends what the invocation of a fragment shader writes,
  /// the invocation, or only its being one that writes.
  StmtResult ActOnDiscardStmt(DiscardStmt::Kind Kind,
                              SourceLocation DiscardLoc);

  /// `LHS ^^ RHS` at \p OpLoc: the logical exclusive or of GLSL. Its operands
  /// are bool, as those of `&&` are, and both are evaluated, as the language
  /// has it: it is what `!=` says of two bools.
  ExprResult BuildLogicalXor(SourceLocation OpLoc, ExprResult LHS,
                             ExprResult RHS);
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMAGLSL_H
