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
#include "clang/Sema/Overload.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/SemaBase.h"
#include "llvm/ADT/ArrayRef.h"
#include <optional>

namespace clang {
class DeclSpec;
class Scope;
class Expr;
class IdentifierLoc;
class ParsedAttr;
class ParsedAttributesView;
class ParmVarDecl;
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

  /// `T(args)`: a scalar, a vector, a matrix, a structure or an array built
  /// from what is in the parentheses, at \p LParenLoc; or nothing when \p T
  /// is none of them.
  ExprResult BuildConstructor(TypeSourceInfo *TInfo, SourceLocation LParenLoc,
                              MultiExprArg Arguments, SourceLocation RParenLoc);

  /// Whether a value of \p From is converted to \p To where nothing is
  /// written (4.1.10): int to uint, int and uint to float and to double,
  /// float to double, of a scalar and of every element of a vector or a
  /// matrix, and nothing else. \p Conversion is the conversion of an element
  /// then.
  bool isImplicitConversion(QualType From, QualType To,
                            ImplicitConversionKind &Conversion);

  /// The operands of `LHS Opc RHS` at \p Loc brought to the types the
  /// operation takes them in, and the type of the result, or no type when
  /// it takes them in none. An assignment gives the type of its left
  /// operand, and the value kind \p VK and the object kind \p OK of it; a
  /// compound assignment computes in \p CompLHSTy and \p CompResultTy.
  QualType CheckBinaryOperands(BinaryOperatorKind Opc, ExprResult &LHS,
                               ExprResult &RHS, SourceLocation Loc,
                               ExprValueKind &VK, ExprObjectKind &OK,
                               QualType &CompLHSTy, QualType &CompResultTy);

  /// `Opc Input` at \p OpLoc as GLSL has it, or nothing when the stock rule
  /// is the right one.
  ExprResult CreateUnaryOp(SourceLocation OpLoc, UnaryOperatorKind Opc,
                           Expr *Input);

  /// `Cond ? LHS : RHS`: the operands brought to one type, and that type, or
  /// no type when they have none in common.
  QualType CheckConditionalOperands(ExprResult &Cond, ExprResult &LHS,
                                    ExprResult &RHS,
                                    SourceLocation QuestionLoc);

  /// Whether the argument \p Arg cannot be passed to the `out` or `inout`
  /// parameter \p Param: it has to be an l-value that can be written. Says
  /// so then.
  bool checkInOutArgument(Expr *Arg, ParmVarDecl *Param);

  /// The swizzle \p Member of a vector \p Base at \p OpLoc (5.5): `v.x` is an
  /// element and `v.xy` a vector; of a scalar, `s.x` is the scalar and
  /// `s.xxxx` a vector of it. Or no result when the base is a structure; a
  /// member that does not apply is said so.
  ExprResult ActOnNonRecordMember(Expr *Base, SourceLocation OpLoc,
                                  const DeclarationNameInfo &Member);

  /// `Base[Index]` at \p LLoc: an element of an array or of a vector, or a
  /// column of a matrix, an l-value when the base is one. A constant index is
  /// checked, as an index that is no integer, or a base that has none. Or
  /// nothing when the base is of a dependent type.
  ExprResult ActOnSubscript(Expr *Base, SourceLocation LLoc, Expr *Index,
                            SourceLocation RLoc);

  /// Whether \p D is of an extension the shader did not ask for with
  /// #extension, which is said at \p Loc then.
  bool checkExtension(Sema &S, NamedDecl *D, SourceLocation Loc);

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

  /// Whether \p Attribute is a type qualifier of GLSL, and whether one is
  /// among \p Attributes.
  static bool isQualifier(const ParsedAttr &Attribute);
  static bool hasQualifier(const ParsedAttributesView &Attributes);

  /// A block of GLSL that names no instance, `uniform Camera { ... };`: its
  /// members are reached without one, as the members of an anonymous union
  /// are.
  void ActOnBlockWithoutInstance(Scope *S, RecordDecl *Block,
                                 SourceLocation Loc);

private:
  ExprResult ActOnArrayConstructor(TypeSourceInfo *TInfo,
                                   SourceLocation LParenLoc,
                                   MultiExprArg Elements,
                                   SourceLocation RParenLoc);
  // A vector, a matrix or a structure built from what is in the parentheses.
  ExprResult buildVectorConstructor(TypeSourceInfo *TInfo,
                                    ArrayRef<Expr *> Args,
                                    SourceLocation LParenLoc,
                                    SourceLocation RParenLoc);
  ExprResult buildMatrixConstructor(TypeSourceInfo *TInfo,
                                    ArrayRef<Expr *> Args,
                                    SourceLocation LParenLoc,
                                    SourceLocation RParenLoc);
  ExprResult buildStructConstructor(TypeSourceInfo *TInfo,
                                    const RecordDecl *Record,
                                    ArrayRef<Expr *> Args,
                                    SourceLocation LParenLoc,
                                    SourceLocation RParenLoc);

  // A value of the type \p TInfo names from \p Value, which is one: the cast
  // a functional cast is. A list of components alone would be taken for an
  // initializer list wherever the stock rules see one.
  ExprResult castTo(TypeSourceInfo *TInfo, Expr *Value,
                    SourceLocation LParenLoc, SourceLocation RParenLoc);
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMAGLSL_H
