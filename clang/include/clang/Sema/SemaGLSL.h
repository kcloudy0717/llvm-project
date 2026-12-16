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
class DeclSpec;
class Scope;
class Expr;
class IdentifierLoc;
class ParsedAttributesView;
class ParsedAttr;
class RecordDecl;
class TypeSourceInfo;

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

  /// `base.length()`: how many components \p Base has, an int. It is a
  /// constant for a vector, a matrix, and an array of a size written.
  ExprResult ActOnLengthCall(Expr *Base, SourceLocation DotLoc,
                             SourceLocation NameLoc, SourceLocation RParenLoc);

  /// `T[n](elements)` at \p LParenLoc: an array of the type of \p TInfo with
  /// one element for each of the elements, which has as many as there are
  /// when no size is written.
  ExprResult ActOnArrayConstructor(TypeSourceInfo *TInfo,
                                   SourceLocation LParenLoc,
                                   MultiExprArg Elements,
                                   SourceLocation RParenLoc);

  /// The identifier of a qualifier of `layout(...)`, which names no variable.
  Expr *ActOnLayoutIdentifier(Scope *S, IdentifierInfo *Name,
                              SourceLocation NameLoc);

  /// `Name = Value` at \p OpLoc in `layout(...)`: the qualifier \p Name with
  /// its value.
  ExprResult ActOnLayoutValue(Expr *Name, SourceLocation OpLoc, Expr *Value);

  /// `precision highp float;` at \p PrecisionLoc: a declaration of nothing,
  /// which carries the precision as an attribute.
  Decl *ActOnPrecisionStatement(Scope *S, SourceLocation PrecisionLoc,
                                const ParsedAttributesView &Qualifiers);

  /// `invariant gl_Position, gl_PointSize;`: the qualifiers are applied to the
  /// variables the names name. A declaration of nothing, which carries the
  /// qualifiers, is what the statement is.
  Decl *ActOnQualifiedIdentifiers(Scope *S, ArrayRef<IdentifierLoc *> Names,
                                  const ParsedAttributesView &Qualifiers);

  /// The two qualifiers that take a list, `layout(...)` and
  /// `subroutine(...)`: the attribute is made here, from the list the parser
  /// gathered.
  void handleListQualifier(Decl *D, const ParsedAttr &Qualifier);

  /// Whether a type qualifier of GLSL is among the attributes of \p DS.
  static bool hasQualifier(const DeclSpec &DS);

  /// A block of GLSL that names no instance, `uniform Camera { ... };`: its
  /// members are reached without one, as the members of an anonymous union
  /// are.
  void ActOnBlockWithoutInstance(Scope *S, RecordDecl *Block,
                                 SourceLocation Loc);
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMAGLSL_H
