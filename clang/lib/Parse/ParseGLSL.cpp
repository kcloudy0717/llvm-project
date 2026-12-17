//===--- ParseGLSL.cpp - GLSL-specific parsing support --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the parsing logic for the GLSL language features C++
// has not: the type qualifiers, each an attribute of the declaration it is
// written on; layout qualifiers; interface blocks, which are structures
// defined where they are declared; the array constructor; and the two
// statements that are not declarations of anything, the default precision and
// the qualifiers of variables named.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/Decl.h"
#include "clang/Basic/AttributeCommonInfo.h"
#include "clang/Basic/DiagnosticParse.h"
#include "clang/Parse/Parser.h"
#include "clang/Parse/RAIIObjectsForParser.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaGLSL.h"
#include "llvm/ADT/SmallVector.h"

using namespace clang;

bool Parser::isGLSLReservedWord(const Token &Tok) {
  if (!getLangOpts().GLSL || Tok.isAnnotation() || !Tok.getIdentifierInfo() ||
      Tok.is(tok::identifier) || tok::isGLSLKeyword(Tok.getKind()))
    return false;
  // The built-in header is written as the compiler has it.
  return !PP.getSourceManager().isInSystemHeader(Tok.getLocation());
}

Parser::DeclGroupPtrTy Parser::SkipGLSLReservedDeclaration() {
  Actions.GLSL().diagnoseKeyword(Tok.getLocation(), Tok.getIdentifierInfo()->getName());
  SkipUntil(tok::semi, StopBeforeMatch);
  TryConsumeToken(tok::semi);
  return DeclGroupPtrTy();
}

bool Parser::isGLSLQualifier(tok::TokenKind Kind) {
  switch (Kind) {
  case tok::kw_uniform:
  case tok::kw_buffer:
  case tok::kw_shared:
  case tok::kw_in:
  case tok::kw_out:
  case tok::kw_inout:
  case tok::kw_smooth:
  case tok::kw_flat:
  case tok::kw_noperspective:
  case tok::kw_centroid:
  case tok::kw_sample:
  case tok::kw_patch:
  case tok::kw_coherent:
  case tok::kw_readonly:
  case tok::kw_writeonly:
  case tok::kw_nontemporal:
  case tok::kw_nonuniformEXT:
  case tok::kw_nonuniformNV:
  case tok::kw_subgroupuniformEXT:
  case tok::kw_highp:
  case tok::kw_mediump:
  case tok::kw_lowp:
  case tok::kw_invariant:
  case tok::kw_precise:
  case tok::kw_subroutine:
  case tok::kw_layout:
    return true;
  default:
    return false;
  }
}

void Parser::ParseGLSLQualifiers(ParsedAttributes &Attrs) {
  assert(isGLSLQualifier(Tok.getKind()) && "Not a type qualifier of GLSL");

  // `subroutine` names its types in parentheses: subroutine(type1, type2).
  if (Tok.is(tok::kw_subroutine) && NextToken().is(tok::l_paren)) {
    SourceLocation KwLoc = ConsumeToken();
    BalancedDelimiterTracker T(*this, tok::l_paren);
    T.consumeOpen();
    SmallVector<ArgsUnion, 4> Types;
    while (Tok.is(tok::identifier)) {
      Types.emplace_back(ParseIdentifierLoc());
      if (!TryConsumeToken(tok::comma))
        break;
    }
    T.consumeClose();
    Attrs.addNew(PP.getIdentifierInfo("subroutine"),
                 SourceRange(KwLoc, T.getCloseLocation()), AttributeScopeInfo(),
                 Types.data(), Types.size(),
                 ParsedAttr::Form::GLSLAnnotation());
    return;
  }

  // Any other qualifier is the keyword alone.
  IdentifierInfo *AttrName = Tok.getIdentifierInfo();
  SourceLocation AttrNameLoc = ConsumeToken();
  Attrs.addNew(AttrName, SourceRange(AttrNameLoc, AttrNameLoc),
               AttributeScopeInfo(), nullptr, 0,
               ParsedAttr::Form::GLSLAnnotation());
}

void Parser::ParseGLSLLayoutQualifier(ParsedAttributes &Attrs) {
  assert(Tok.is(tok::kw_layout) && "Not a layout qualifier");
  SourceLocation LayoutLoc = ConsumeToken();

  BalancedDelimiterTracker T(*this, tok::l_paren);
  if (T.consumeOpen()) {
    Diag(Tok, diag::err_expected) << tok::l_paren;
    return;
  }

  // layout(id, id = constant, ...): each qualifier is one expression, the
  // identifier of one that has no value, and an assignment of the constant to
  // the identifier of one that has.
  SmallVector<ArgsUnion, 8> Qualifiers;
  if (Tok.isNot(tok::r_paren)) {
    do {
      ExprResult Qualifier = ParseGLSLLayoutQualifier();
      if (Qualifier.isInvalid()) {
        T.skipToEnd();
        return;
      }
      Qualifiers.emplace_back(Qualifier.get());
    } while (TryConsumeToken(tok::comma));
  }
  T.consumeClose();
  Attrs.addNew(PP.getIdentifierInfo("layout"),
               SourceRange(LayoutLoc, T.getCloseLocation()),
               AttributeScopeInfo(), Qualifiers.data(), Qualifiers.size(),
               ParsedAttr::Form::GLSLAnnotation());
}

ExprResult Parser::ParseGLSLLayoutQualifier() {
  if (Tok.isNot(tok::identifier)) {
    Diag(Tok, diag::err_expected) << tok::identifier;
    return ExprError();
  }
  IdentifierInfo *Name = Tok.getIdentifierInfo();
  SourceLocation NameLoc = ConsumeToken();
  ExprResult Qualifier =
      Actions.GLSL().ActOnLayoutIdentifier(getCurScope(), Name, NameLoc);
  SourceLocation EqLoc = Tok.getLocation();
  if (!TryConsumeToken(tok::equal))
    return Qualifier;

  ExprResult Value = ParseAssignmentExpression();
  if (Qualifier.isInvalid() || Value.isInvalid())
    return ExprError();
  return Actions.GLSL().ActOnLayoutValue(Qualifier.get(), EqLoc, Value.get());
}

void Parser::ParseGLSLBlock(DeclSpec &DS, ParsedAttributes &Attrs) {
  assert(getLangOpts().GLSL && Tok.is(tok::identifier) &&
         NextToken().is(tok::l_brace) && "Not an interface block");

  // A block is a structure that is defined where it is declared, as
  // `struct Name { ... }` is, only without the keyword; the instance of it is
  // the declarator that follows. The type of the declaration specifiers is the
  // structure.
  SourceLocation StartLoc = Tok.getLocation();
  IdentifierInfo *Name = Tok.getIdentifierInfo();
  SourceLocation NameLoc = ConsumeToken();

  bool Owned = false;
  bool IsDependent = false;
  CXXScopeSpec SS;
  MultiTemplateParamsArg TemplateParams;
  SkipBodyInfo SkipBody;
  DeclResult Block = Actions.ActOnTag(
      getCurScope(), DeclSpec::TST_struct, TagUseKind::Definition, StartLoc, SS,
      Name, NameLoc, Attrs, AS_none, SourceLocation(), TemplateParams, Owned,
      IsDependent, SourceLocation(), false, TypeResult(),
      /*IsTypeSpecifier=*/false, /*IsTemplateParamOrArg=*/false,
      OffsetOfKind::Outside, &SkipBody);
  if (Block.isInvalid()) {
    DS.SetTypeSpecError();
    SkipUntil(tok::r_brace, StopAtSemi);
    TryConsumeToken(tok::r_brace);
    return;
  }
  RecordDecl *Record = cast<RecordDecl>(Block.get());
  // A block defined again, as a shader does with gl_PerVertex, keeps the
  // definition it has.
  if (SkipBody.ShouldSkip)
    SkipCXXMemberSpecification(StartLoc, SourceLocation(), DeclSpec::TST_struct,
                               Record);
  else
    ParseCXXMemberSpecification(StartLoc, SourceLocation(), Attrs,
                                DeclSpec::TST_struct, Record);
  Actions.ProcessDeclAttributeDelayed(Record, Attrs);

  const char *PrevSpec = nullptr;
  unsigned DiagID = 0;
  if (DS.SetTypeSpecType(DeclSpec::TST_struct, StartLoc, NameLoc, PrevSpec,
                         DiagID, Record, Owned,
                         Actions.getASTContext().getPrintingPolicy()))
    Diag(StartLoc, DiagID) << PrevSpec;
}

Decl *Parser::ParseGLSLPrecisionStatement() {
  assert(Tok.is(tok::kw_precision) && "Not a precision statement");
  SourceLocation PrecisionLoc = ConsumeToken();

  ParsedAttributes Attrs(AttrFactory);
  switch (Tok.getKind()) {
  case tok::kw_highp:
  case tok::kw_mediump:
  case tok::kw_lowp:
    ParseGLSLQualifiers(Attrs);
    break;
  default:
    Diag(Tok, diag::err_expected) << "a precision qualifier";
    break;
  }

  // The type whose default precision is set.
  DeclSpec PrecisionType(AttrFactory);
  CXXScopeSpec SS;
  ParsedTemplateInfo TemplateInfo;
  ParseDeclarationSpecifiers(PrecisionType, TemplateInfo, AS_none,
                             DeclSpecContext::DSC_type_specifier);
  Actions.GLSL().checkPrecisionType(PrecisionType, PrecisionLoc, Attrs);

  ExpectAndConsumeSemi(diag::err_expected_semi_declaration);
  return Actions.GLSL().ActOnPrecisionStatement(getCurScope(), PrecisionLoc,
                                                Attrs);
}

bool Parser::isGLSLQualifiedIdentifiers() {
  if (!getLangOpts().GLSL || !isGLSLQualifier(Tok.getKind()))
    return false;

  // Qualifiers, then names separated by commas: invariant a, b;. A `layout`
  // brings a parenthesis of its own, and `subroutine` may.
  unsigned I = 0;
  for (;;) {
    Token T = I == 0 ? Tok : PP.LookAhead(I - 1);
    if (!isGLSLQualifier(T.getKind()))
      break;
    ++I;
    if (T.is(tok::kw_layout) || T.is(tok::kw_subroutine)) {
      Token Open = PP.LookAhead(I - 1);
      if (!Open.is(tok::l_paren))
        continue;
      for (unsigned Depth = 1; Depth != 0;) {
        Token In = PP.LookAhead(I++);
        if (In.isOneOf(tok::eof, tok::eod))
          return false;
        if (In.is(tok::l_paren))
          ++Depth;
        else if (In.is(tok::r_paren))
          --Depth;
      }
    }
  }

  Token Name = I == 0 ? Tok : PP.LookAhead(I - 1);
  if (!Name.is(tok::identifier))
    return false;
  return PP.LookAhead(I).isOneOf(tok::comma, tok::semi);
}

Decl *Parser::ParseGLSLQualifiedIdentifiers() {
  assert(isGLSLQualifiedIdentifiers() && "Not qualifiers of names");

  // The qualifiers written before the names, then the names: the qualifiers
  // are applied to the variables the names name.
  ParsedAttributes Attrs(AttrFactory);
  while (isGLSLQualifier(Tok.getKind())) {
    if (Tok.is(tok::kw_layout))
      ParseGLSLLayoutQualifier(Attrs);
    else
      ParseGLSLQualifiers(Attrs);
  }
  SmallVector<IdentifierLoc *, 4> Names;
  do {
    Names.push_back(ParseIdentifierLoc());
  } while (TryConsumeToken(tok::comma));

  ExpectAndConsumeSemi(diag::err_expected_semi_declaration);
  return Actions.GLSL().ActOnQualifiedIdentifiers(getCurScope(), Names, Attrs);
}

ExprResult Parser::ParseGLSLArrayConstructor(const DeclSpec &DS) {
  assert(getLangOpts().GLSL && Tok.is(tok::l_square) && "Not an array type");

  // The brackets of the array are read as they are in a declaration, so that
  // the type is `T[n]`, or `T[]` with its size left to the elements.
  Declarator DeclaratorInfo(DS, ParsedAttributesView::none(),
                            DeclaratorContext::FunctionalCast);
  while (Tok.is(tok::l_square))
    ParseBracketDeclarator(DeclaratorInfo);
  TypeResult Ty = Actions.ActOnTypeName(DeclaratorInfo);
  if (Ty.isInvalid())
    return ExprError();

  BalancedDelimiterTracker T(*this, tok::l_paren);
  if (Tok.isNot(tok::l_paren))
    return ExprError(Diag(Tok, diag::err_expected_lparen_after_type)
                     << DeclaratorInfo.getSourceRange());
  T.consumeOpen();

  ExprVector Elements;
  if (Tok.isNot(tok::r_paren)) {
    if (ParseExpressionList(Elements)) {
      SkipUntil(tok::r_paren, StopAtSemi);
      return ExprError();
    }
  }
  T.consumeClose();

  return Actions.ActOnCXXTypeConstructExpr(
      Ty.get(), T.getOpenLocation(), Elements, T.getCloseLocation(), false);
}
