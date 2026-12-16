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
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/ParsedAttr.h"
#include "clang/Sema/Sema.h"
#include "llvm/ADT/APInt.h"
#include "llvm/ADT/SmallVector.h"

using namespace clang;

namespace {

// A declaration that declares nothing, at \p Loc, carrying the qualifiers
// written on it.
Decl *declarationOfNothing(Sema &S, Scope *Scope, SourceLocation Loc,
                           const ParsedAttributesView &Qualifiers) {
  Decl *D = EmptyDecl::Create(S.Context, S.CurContext, Loc);
  S.ProcessDeclAttributeList(Scope, D, Qualifiers);
  S.CurContext->addDecl(D);
  return D;
}

} // namespace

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

ExprResult SemaGLSL::ActOnLengthCall(Expr *Base, SourceLocation DotLoc,
                                     SourceLocation NameLoc,
                                     SourceLocation RParenLoc) {
  QualType Type = Base->getType();
  SourceRange Range(Base->getBeginLoc(), RParenLoc);
  if (Type->isDependentType())
    return ExprError();

  // How many components there are: an array has its size, a vector its
  // elements, and a matrix its columns, which are the rows of clang's.
  llvm::APSInt Length(32);
  if (const auto *Array = SemaRef.Context.getAsConstantArrayType(Type)) {
    Length = Array->getSize();
  } else if (const auto *Matrix = Type->getAs<ConstantMatrixType>()) {
    Length = Matrix->getNumRows();
  } else if (const auto *Vector = Type->getAs<VectorType>()) {
    Length = Vector->getNumElements();
  } else if (SemaRef.Context.getAsIncompleteArrayType(Type)) {
    Diag(NameLoc, diag::err_glsl_length_unsized) << Range;
    return ExprError();
  } else {
    Diag(NameLoc, diag::err_glsl_length_type) << Type << Range;
    return ExprError();
  }

  return IntegerLiteral::Create(SemaRef.Context, Length, SemaRef.Context.IntTy,
                                DotLoc);
}

ExprResult SemaGLSL::ActOnArrayConstructor(TypeSourceInfo *TInfo,
                                           SourceLocation LParenLoc,
                                           MultiExprArg Elements,
                                           SourceLocation RParenLoc) {
  ASTContext &Context = SemaRef.Context;
  QualType Ty = TInfo->getType();

  // Without a size written, the array has as many elements as there are
  // arguments.
  if (Context.getAsIncompleteArrayType(Ty)) {
    if (Elements.empty()) {
      Diag(LParenLoc, diag::err_glsl_array_constructor_unsized_empty);
      return ExprError();
    }
    Ty = Context.getConstantArrayType(
        Context.getBaseElementType(Ty),
        llvm::APInt(Context.getIntWidth(Context.getSizeType()),
                    Elements.size()),
        /*SizeExpr=*/nullptr, ArraySizeModifier::Normal, 0);
    TInfo = Context.getTrivialTypeSourceInfo(Ty, LParenLoc);
  }

  // One argument per element of the array.
  unsigned Size = Context.getAsConstantArrayType(Ty)->getSize().getZExtValue();
  if (Elements.size() != Size) {
    Diag(LParenLoc, diag::err_glsl_array_constructor_count)
        << Size << (Size != 1) << (unsigned)Elements.size()
        << (Elements.size() != 1);
    return ExprError();
  }

  // The elements initialize the array as a braced list would.
  ExprResult List = SemaRef.ActOnInitList(LParenLoc, Elements, RParenLoc);
  if (List.isInvalid())
    return List;
  Expr *Args[] = {List.get()};
  InitializedEntity Entity =
      InitializedEntity::InitializeTemporary(Context, TInfo);
  InitializationKind Kind = InitializationKind::CreateDirectList(
      TInfo->getTypeLoc().getBeginLoc(), LParenLoc, RParenLoc);
  InitializationSequence Seq(SemaRef, Entity, Kind, Args);
  ExprResult Result = Seq.Perform(SemaRef, Entity, Kind, Args);
  if (Result.isInvalid())
    return Result;
  return SemaRef.ActOnFinishFullExpr(Result.get(), /*DiscardedValue=*/false);
}

Expr *SemaGLSL::ActOnLayoutIdentifier(Scope *S, IdentifierInfo *Name,
                                      SourceLocation NameLoc) {
  // A name that resolves to nothing: what it names is a qualifier, not a
  // variable, and it is looked up by no one.
  UnresolvedSet<1> Nothing;
  return UnresolvedLookupExpr::Create(
      SemaRef.Context, nullptr, NestedNameSpecifierLoc(),
      DeclarationNameInfo(DeclarationName(Name), NameLoc),
      /*RequiresADL=*/false, Nothing.begin(), Nothing.end(),
      /*KnownDependent=*/true, /*KnownInstantiationDependent=*/false);
}

ExprResult SemaGLSL::ActOnLayoutValue(Expr *Name, SourceLocation OpLoc,
                                      Expr *Value) {
  // The record of `name = value`: the assignment, typed as its value is.
  return BinaryOperator::Create(SemaRef.Context, Name, Value, BO_Assign,
                                Value->getType(), VK_PRValue, OK_Ordinary,
                                OpLoc, FPOptionsOverride());
}

Decl *
SemaGLSL::ActOnPrecisionStatement(Scope *S, SourceLocation PrecisionLoc,
                                  const ParsedAttributesView &Qualifiers) {
  return declarationOfNothing(SemaRef, S, PrecisionLoc, Qualifiers);
}

Decl *
SemaGLSL::ActOnQualifiedIdentifiers(Scope *S, ArrayRef<IdentifierLoc *> Names,
                                    const ParsedAttributesView &Qualifiers) {
  for (const IdentifierLoc *Name : Names) {
    LookupResult Found(SemaRef, DeclarationName(Name->getIdentifierInfo()),
                       Name->getLoc(), Sema::LookupOrdinaryName);
    SemaRef.LookupName(Found, S);
    if (VarDecl *Variable = Found.getAsSingle<VarDecl>()) {
      SemaRef.ProcessDeclAttributeList(S, Variable, Qualifiers);
    } else {
      Diag(Name->getLoc(), diag::err_glsl_qualified_undeclared)
          << Name->getIdentifierInfo();
    }
  }
  return declarationOfNothing(SemaRef, S, Names.front()->getLoc(), Qualifiers);
}

void SemaGLSL::handleListQualifier(Decl *D, const ParsedAttr &Qualifier) {
  ASTContext &Context = SemaRef.Context;
  if (Qualifier.getKind() == ParsedAttr::AT_GLSLLayout) {
    SmallVector<Expr *, 8> Qualifiers;
    for (unsigned I = 0, E = Qualifier.getNumArgs(); I != E; ++I)
      Qualifiers.push_back(Qualifier.getArgAsExpr(I));
    D->addAttr(::new (Context) GLSLLayoutAttr(
        Context, Qualifier, Qualifiers.data(), Qualifiers.size()));
    return;
  }
  SmallVector<const IdentifierInfo *, 4> Types;
  for (unsigned I = 0, E = Qualifier.getNumArgs(); I != E; ++I)
    if (Qualifier.isArgIdent(I))
      Types.push_back(Qualifier.getArgAsIdent(I)->getIdentifierInfo());
  D->addAttr(::new (Context) GLSLSubroutineAttr(Context, Qualifier,
                                                Types.data(), Types.size()));
}

bool SemaGLSL::hasQualifier(const DeclSpec &DS) {
  for (const ParsedAttr &Attribute : DS.getAttributes()) {
    switch (Attribute.getKind()) {
    case ParsedAttr::AT_GLSLStorage:
    case ParsedAttr::AT_GLSLInterpolation:
    case ParsedAttr::AT_GLSLAuxiliary:
    case ParsedAttr::AT_GLSLMemory:
    case ParsedAttr::AT_GLSLPrecision:
    case ParsedAttr::AT_GLSLInvariant:
    case ParsedAttr::AT_GLSLPrecise:
    case ParsedAttr::AT_GLSLSubroutine:
    case ParsedAttr::AT_GLSLLayout:
      return true;
    default:
      break;
    }
  }
  return false;
}

void SemaGLSL::ActOnBlockWithoutInstance(Scope *S, RecordDecl *Block,
                                         SourceLocation Loc) {
  ASTContext &Context = SemaRef.Context;
  DeclContext *Where = SemaRef.CurContext;

  // The instance every member of the block is reached through. It has no
  // name, so that it is found by none.
  VarDecl *Instance = VarDecl::Create(Context, Where, Loc, Loc, nullptr,
                                      Context.getCanonicalTagType(Block),
                                      nullptr, StorageClass::SC_None);
  Instance->setImplicit();
  // What is written on the block is written on its instance.
  for (Attr *A : Block->attrs())
    Instance->addAttr(A);
  Where->addDecl(Instance);

  // A member is then an indirect field: `view` is `Instance.view`. The chain
  // is kept by the context: the declaration only points at it.
  for (FieldDecl *Field : Block->fields()) {
    if (!Field->getIdentifier())
      continue;
    NamedDecl **Chain = new (Context) NamedDecl *[2]{Instance, Field};
    IndirectFieldDecl *Member = IndirectFieldDecl::Create(
        Context, Where, Field->getLocation(), Field->getIdentifier(),
        Field->getType(), llvm::MutableArrayRef<NamedDecl *>(Chain, 2));
    Where->addDecl(Member);
  }
}
