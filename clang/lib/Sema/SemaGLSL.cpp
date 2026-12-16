//===----- SemaGLSL.cpp ----- Semantic Analysis for GLSL constructs -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// This file defines semantic analysis for GLSL constructs.
///
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaGLSL.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/Type.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Sema/Sema.h"

using namespace clang;

SemaGLSL::SemaGLSL(Sema &S) : SemaBase(S) {}

StmtResult SemaGLSL::ActOnDiscardStmt(DiscardStmt::Kind Kind,
                                      SourceLocation DiscardLoc) {
  return new (SemaRef.Context) DiscardStmt(Kind, DiscardLoc);
}

ExprResult SemaGLSL::BuildLogicalXor(SourceLocation OpLoc, ExprResult LHS,
                                     ExprResult RHS) {
  assert(LHS.get() && RHS.get() && "an operand of `^^` is missing");

  QualType LHSType = LHS.get()->getType();
  QualType RHSType = RHS.get()->getType();
  if (!LHSType->isBooleanType() || !RHSType->isBooleanType()) {
    Diag(OpLoc, diag::err_glsl_logical_xor_operands)
        << LHSType << RHSType << LHS.get()->getSourceRange()
        << RHS.get()->getSourceRange();
    return ExprError();
  }
  // Both operands are evaluated, so this is `!=` on the two bools.
  return SemaRef.CreateBuiltinBinOp(OpLoc, BO_NE, LHS.get(), RHS.get());
}
