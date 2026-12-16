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
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/GLSLExtensions.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/ParsedAttr.h"
#include "clang/Sema/Sema.h"
#include "llvm/ADT/APInt.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringExtras.h"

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

// Where a scalar of GLSL stands in the order of its conversions (4.1.10):
// int to uint, int and uint to float and to double, float to double. A bool
// takes part in none of them. The types of the explicit arithmetic extensions
// convert to the types above them and to nothing below, as the reference
// compiler has it: int8_t to every other, uint8_t to every other but int8_t,
// int16_t and uint16_t to the types of 32 and 64 bits and to float16_t, int64_t
// to uint64_t, int64_t and uint64_t to double, float16_t to float and to
// double. The int32_t, uint32_t, float32_t and float64_t of those extensions
// are the int, uint, float and double of the core.
enum ScalarRank {
  NoRank,
  Bool,
  Int,
  UInt,
  Float,
  Double,
  Int8,
  Int16,
  Int64,
  UInt8,
  UInt16,
  UInt64,
  Float16
};

ScalarRank rankOf(QualType T) {
  if (const auto *B = T.isNull() ? nullptr : T->getAs<BuiltinType>()) {
    switch (B->getKind()) {
    case BuiltinType::Bool:
      return Bool;
    case BuiltinType::Int:
      return Int;
    case BuiltinType::UInt:
      return UInt;
    case BuiltinType::Float:
      return Float;
    case BuiltinType::Double:
      return Double;
    case BuiltinType::SChar:
      return Int8;
    case BuiltinType::Short:
      return Int16;
    case BuiltinType::LongLong:
      return Int64;
    case BuiltinType::UChar:
      return UInt8;
    case BuiltinType::UShort:
      return UInt16;
    case BuiltinType::ULongLong:
      return UInt64;
    case BuiltinType::Float16:
      return Float16;
    default:
      return NoRank;
    }
  }
  return NoRank;
}

QualType scalarOfRank(ASTContext &C, ScalarRank R) {
  switch (R) {
  case Bool:
    return C.BoolTy;
  case Int:
    return C.IntTy;
  case UInt:
    return C.UnsignedIntTy;
  case Float:
    return C.FloatTy;
  case Double:
    return C.DoubleTy;
  case Int8:
    return C.SignedCharTy;
  case Int16:
    return C.ShortTy;
  case Int64:
    return C.LongLongTy;
  case UInt8:
    return C.UnsignedCharTy;
  case UInt16:
    return C.UnsignedShortTy;
  case UInt64:
    return C.UnsignedLongLongTy;
  case Float16:
    return C.Float16Ty;
  default:
    return QualType();
  }
}

// Whether a rank is of an integer, of a floating-point number.
bool isIntegerRank(ScalarRank R) {
  switch (R) {
  case Int:
  case UInt:
  case Int8:
  case Int16:
  case Int64:
  case UInt8:
  case UInt16:
  case UInt64:
    return true;
  default:
    return false;
  }
}

bool isArithmeticRank(ScalarRank R) {
  return isIntegerRank(R) || R == Float || R == Double || R == Float16;
}

bool isVectorOrMatrix(QualType T) {
  return T->isVectorType() || T->isConstantMatrixType();
}

// The scalar every component of \p T is: of a vector or a matrix its element,
// of anything else the type.
QualType elementsAre(QualType T) {
  if (T.isNull())
    return T;
  if (const auto *V = T->getAs<VectorType>())
    return V->getElementType();
  if (const auto *M = T->getAs<ConstantMatrixType>())
    return M->getElementType();
  return T;
}

// Whether \p A and \p B have as many components, each in the same place.
bool sameShape(QualType A, QualType B) {
  if (const auto *V = A->getAs<VectorType>()) {
    const auto *W = B->getAs<VectorType>();
    return W && V->getNumElements() == W->getNumElements();
  }
  if (const auto *M = A->getAs<ConstantMatrixType>()) {
    const auto *N = B->getAs<ConstantMatrixType>();
    return N && M->getNumRows() == N->getNumRows() &&
           M->getNumColumns() == N->getNumColumns();
  }
  return !isVectorOrMatrix(B);
}

// The shape of \p Shape, with every component of the scalar \p Element.
QualType withElements(ASTContext &C, QualType Shape, QualType Element) {
  if (const auto *V = Shape->getAs<VectorType>())
    return C.getExtVectorType(Element, V->getNumElements());
  if (const auto *M = Shape->getAs<ConstantMatrixType>())
    return C.getConstantMatrixType(Element, M->getNumRows(),
                                   M->getNumColumns());
  return Element;
}

// The cast that takes a value of the scalar \p From to the scalar \p To, as a
// conversion writes it.
CastKind scalarCast(QualType From, QualType To) {
  if (To->isBooleanType())
    return From->isRealFloatingType() ? CK_FloatingToBoolean
                                      : CK_IntegralToBoolean;
  if (From->isBooleanType())
    return CK_IntegralCast;
  if (From->isIntegerType() && To->isRealFloatingType())
    return CK_IntegralToFloating;
  if (From->isRealFloatingType() && To->isIntegerType())
    return CK_FloatingToIntegral;
  if (From->isIntegerType() && To->isIntegerType())
    return CK_IntegralCast;
  return CK_FloatingCast;
}

// \p E, read already, converted to \p To, a type of the same shape whose
// components the components of \p E convert to.
Expr *convertTo(Sema &S, Expr *E, QualType To) {
  QualType From = E->getType();
  if (S.Context.hasSameUnqualifiedType(From, To))
    return E;
  return S
      .ImpCastExprToType(E, To, scalarCast(elementsAre(From), elementsAre(To)))
      .get();
}

// \p E, read already, converted to take part with \p To in an operation: a
// scalar has the element type of the other, and is spread over a vector.
Expr *spreadTo(Sema &S, Expr *E, QualType To) {
  if (isVectorOrMatrix(E->getType()))
    return convertTo(S, E, To);
  Expr *Scalar = convertTo(S, E, elementsAre(To));
  if (const auto *V = To->getAs<VectorType>())
    return S.ImpCastExprToType(Scalar, To, CK_VectorSplat).get();
  return Scalar;
}

// Whether a value of the scalar rank \p From converts implicitly to \p To.
bool convertsTo(ScalarRank From, ScalarRank To) {
  if (To == Bool || From == Bool)
    return false;
  switch (From) {
  case Int:
    return To == UInt || To == Float || To == Double || To == Int64 ||
           To == UInt64;
  case UInt:
    return To == Float || To == Double || To == Int64 || To == UInt64;
  case Float:
    return To == Double;
  case Int8:
    return true;
  case UInt8:
    return To != Int8;
  case Int16:
  case UInt16:
    return To == Int || To == UInt || To == Float || To == Double ||
           To == UInt16 || To == Int64 || To == UInt64 || To == Float16;
  case Int64:
    return To == UInt64 || To == Double;
  case UInt64:
    return To == Double;
  case Float16:
    return To == Float || To == Double;
  default:
    return false;
  }
}

// The one type two operands are brought to, or none when the language has
// none for them: the shape of the one that is a vector or a matrix, and of
// the one the other converts to. A bool goes with a bool alone, and two
// shapes do not meet.
QualType commonType(ASTContext &C, QualType A, QualType B) {
  A = A.getUnqualifiedType();
  B = B.getUnqualifiedType();
  if (C.hasSameUnqualifiedType(A, B))
    return A;
  ScalarRank RA = rankOf(elementsAre(A)), RB = rankOf(elementsAre(B));
  if (RA == NoRank || RB == NoRank || RA == Bool || RB == Bool)
    return QualType();
  if (isVectorOrMatrix(A) && isVectorOrMatrix(B) && !sameShape(A, B))
    return QualType();
  ScalarRank Common;
  if (RA == RB || convertsTo(RA, RB))
    Common = RB;
  else if (convertsTo(RB, RA))
    Common = RA;
  else
    return QualType();
  return withElements(C, isVectorOrMatrix(A) ? A : B, scalarOfRank(C, Common));
}

// Whether a value of \p T can be compared with another for equality: a
// scalar, a vector, a matrix, an array or a structure of what can be. An
// opaque type is an empty structure, and cannot.
bool canCompare(QualType T) {
  if (rankOf(T) != NoRank)
    return true;
  if (isVectorOrMatrix(T))
    return rankOf(elementsAre(T)) != NoRank;
  if (const auto *A = T->getAsArrayTypeUnsafe())
    return canCompare(A->getElementType());
  if (const auto *R = T->getAsRecordDecl()) {
    if (R->field_empty())
      return false;
    for (const FieldDecl *F : R->fields())
      if (!canCompare(F->getType()))
        return false;
    return true;
  }
  return false;
}

// The \p I-th component of the vector \p V, read through a subscript.
Expr *component(Sema &S, Expr *V, unsigned I, SourceLocation Loc) {
  llvm::APSInt Index(32);
  Index = I;
  ExprResult Element = S.CreateBuiltinArraySubscriptExpr(
      V, Loc, IntegerLiteral::Create(S.Context, Index, S.Context.IntTy, Loc),
      Loc);
  return Element.isInvalid() ? nullptr
                             : S.DefaultLvalueConversion(Element.get()).get();
}

// The element at clang's row \p R and column \p C of the matrix \p M, read
// through a subscript.
Expr *matrixComponent(Sema &S, Expr *M, unsigned R, unsigned C,
                      SourceLocation Loc) {
  llvm::APSInt RI(32), CI(32);
  RI = R;
  CI = C;
  ExprResult Element = S.CreateBuiltinMatrixSubscriptExpr(
      M, IntegerLiteral::Create(S.Context, RI, S.Context.IntTy, Loc),
      IntegerLiteral::Create(S.Context, CI, S.Context.IntTy, Loc), Loc);
  return Element.isInvalid() ? nullptr
                             : S.DefaultLvalueConversion(Element.get()).get();
}

// A literal of the scalar type \p T whose value is 0 or 1.
Expr *scalarLiteral(ASTContext &C, QualType T, unsigned Value,
                    SourceLocation Loc) {
  llvm::APInt I(C.getIntWidth(C.IntTy), Value, true);
  Expr *Number = IntegerLiteral::Create(C, I, C.IntTy, Loc);
  if (T->isIntegerType() || T->isBooleanType())
    return C.hasSameUnqualifiedType(T, C.IntTy)
               ? Number
               : ImplicitCastExpr::Create(
                     C, T.getUnqualifiedType(), scalarCast(C.IntTy, T), Number,
                     nullptr, VK_PRValue, FPOptionsOverride());
  // A floating literal has the semantics of its type.
  QualType F = T.getUnqualifiedType();
  const llvm::fltSemantics &Semantics =
      F->isSpecificBuiltinType(BuiltinType::Float16) ? llvm::APFloat::IEEEhalf()
      : F->isSpecificBuiltinType(BuiltinType::Double)
          ? llvm::APFloat::IEEEdouble()
          : llvm::APFloat::IEEEsingle();
  return FloatingLiteral::Create(
      C, llvm::APFloat(Semantics, static_cast<uint64_t>(Value)), true, F, Loc);
}

// A value of the vector type \p Ty from its components, each read and of its
// element type.
Expr *vectorFrom(ASTContext &C, QualType Ty, ArrayRef<Expr *> Components,
                 SourceLocation LParenLoc, SourceLocation RParenLoc) {
  InitListExpr *List = new (C)
      InitListExpr(C, LParenLoc, Components, RParenLoc, /*isExplicit=*/false);
  List->setType(Ty);
  return List;
}

// The components the arguments of a constructor give, each read: a scalar is
// one, a vector as many as it has, and a matrix all of its elements, a column
// of GLSL after a column. What gives none makes it fail.
bool componentsOf(Sema &S, ArrayRef<Expr *> Args, SourceLocation Loc,
                  SmallVectorImpl<Expr *> &Out) {
  for (Expr *A : Args) {
    if (const auto *V = A->getType()->getAs<VectorType>()) {
      for (unsigned I = 0, N = V->getNumElements(); I != N; ++I) {
        Expr *C = component(S, A, I, Loc);
        if (!C)
          return false;
        Out.push_back(C);
      }
    } else if (const auto *M = A->getType()->getAs<ConstantMatrixType>()) {
      for (unsigned R = 0, N = M->getNumRows(); R != N; ++R)
        for (unsigned C = 0, K = M->getNumColumns(); C != K; ++C) {
          Expr *E = matrixComponent(S, A, R, C, Loc);
          if (!E)
            return false;
          Out.push_back(E);
        }
    } else if (rankOf(A->getType()) == NoRank) {
      return false;
    } else {
      Out.push_back(A);
    }
  }
  return true;
}

// Say of the argument \p I of a constructor of \p Constructed that no component
// comes from it: an array is refused as one, anything else converts to none.
void cannotConvert(SemaGLSL &GLSL, SourceLocation Loc, QualType Constructed,
                   ArrayRef<Expr *> Args, unsigned I) {
  Expr *Arg = Args[I];
  if (Arg->getType()->isArrayType()) {
    GLSL.Diag(Arg->getBeginLoc(), diag::err_glsl_ctor_array_argument)
        << Arg->getSourceRange();
    return;
  }
  GLSL.Diag(Loc, diag::err_glsl_ctor_cant_convert);
  GLSL.Diag(Loc, diag::err_glsl_ctor_cannot_construct) << Constructed;
}

// Whether the layout written on \p D has the identifier \p Name, plain or
// with a value: `layout(buffer_reference)`.
bool hasLayoutIdentifier(const Decl *D, StringRef Name) {
  for (const auto *Layout : D->specific_attrs<GLSLLayoutAttr>())
    for (Expr *Qualifier : llvm::make_range(Layout->qualifiers_begin(),
                                            Layout->qualifiers_end())) {
      const auto *Identifier = dyn_cast<UnresolvedLookupExpr>(Qualifier);
      if (!Identifier)
        if (const auto *Assignment = dyn_cast<BinaryOperator>(Qualifier))
          Identifier = dyn_cast<UnresolvedLookupExpr>(Assignment->getLHS());
      if (Identifier && Identifier->getName().isIdentifier() &&
          Identifier->getName().getAsIdentifierInfo()->isStr(Name))
        return true;
    }
  return false;
}

// The component count of a vector or a matrix, of its element type otherwise.
unsigned componentCount(QualType T) {
  if (const auto *V = T->getAs<VectorType>())
    return V->getNumElements();
  if (const auto *M = T->getAs<ConstantMatrixType>())
    return M->getNumRows() * M->getNumColumns();
  return 1;
}

// The operands of `LHS Opc RHS`, both read, brought to the types the
// operation takes them in, and the type of its result; or no type when the
// operation takes them in none.
QualType checkOperation(Sema &S, SemaGLSL &GLSL, BinaryOperatorKind Opc,
                        ExprResult &LHS, ExprResult &RHS, SourceLocation Loc) {
  ASTContext &Context = S.Context;
  QualType A = LHS.get()->getType(), B = RHS.get()->getType();
  QualType Common = commonType(Context, A, B);
  ScalarRank R = rankOf(elementsAre(Common));
  auto fail = [&]() {
    S.Diag(Loc, diag::err_glsl_binary_operands)
        << BinaryOperator::getOpcodeStr(Opc) << A << B
        << LHS.get()->getSourceRange() << RHS.get()->getSourceRange();
    return QualType();
  };
  auto bring = [&]() {
    LHS = spreadTo(S, LHS.get(), Common);
    RHS = spreadTo(S, RHS.get(), Common);
  };

  switch (Opc) {
  case BO_Add:
  case BO_Sub:
  case BO_Div:
    // Component-wise: a scalar beside a vector or a matrix.
    if (Common.isNull() || !isArithmeticRank(R))
      return fail();
    bring();
    return Common;

  case BO_Mul: {
    // A scalar beside anything, two of a shape, or a product with a matrix.
    QualType Element = commonType(Context, elementsAre(A), elementsAre(B));
    if (Element.isNull())
      return fail();
    bool AM = A->isConstantMatrixType(), BM = B->isConstantMatrixType();
    if (AM || BM) {
      // The columns of GLSL are the rows of clang. `M * v` takes as many
      // components as the matrix has columns and gives as many as it has
      // rows, and `v * M` the other way round.
      QualType M = withElements(Context, AM ? A : B, Element);
      QualType Other = withElements(Context, AM ? B : A, Element);
      const auto *Matrix = M->getAs<ConstantMatrixType>();
      unsigned Columns = Matrix->getNumRows(), Rows = Matrix->getNumColumns();
      if (AM && BM) {
        // The product `m * n`: n has as many rows as m has columns, and the
        // result has the rows of n and the columns of m.
        const auto *N = Other->getAs<ConstantMatrixType>();
        if (N->getNumColumns() != Columns)
          return fail();
        LHS = convertTo(S, LHS.get(), M);
        RHS = convertTo(S, RHS.get(), Other);
        return Context.getConstantMatrixType(Element, N->getNumRows(), Rows);
      }
      bool AV = A->isVectorType(), BV = B->isVectorType();
      if (!AV && !BV) {
        // A scalar beside a matrix.
        LHS = spreadTo(S, LHS.get(), AM ? M : Element);
        RHS = spreadTo(S, RHS.get(), BM ? M : Element);
        return M;
      }
      if (!(AM ? BV : AV) ||
          Other->getAs<VectorType>()->getNumElements() != (AM ? Columns : Rows))
        return fail();
      LHS = spreadTo(S, LHS.get(), AM ? M : Other);
      RHS = spreadTo(S, RHS.get(), AM ? Other : M);
      return Context.getExtVectorType(Element, AM ? Rows : Columns);
    }
    if (Common.isNull())
      return fail();
    bring();
    return Common;
  }

  case BO_Rem:
  case BO_And:
  case BO_Or:
  case BO_Xor:
    // Integers only.
    if (Common.isNull() || !isIntegerRank(R))
      return fail();
    bring();
    return Common;

  case BO_Shl:
  case BO_Shr: {
    // The type of the left operand, an integer; the right one an integer too.
    ScalarRank RA = rankOf(elementsAre(A)), RB = rankOf(elementsAre(B));
    if (!isIntegerRank(RA) || !isIntegerRank(RB) || A->isConstantMatrixType() ||
        B->isConstantMatrixType())
      return fail();
    if (B->isVectorType() && !sameShape(A, B))
      return fail();
    RHS = spreadTo(S, RHS.get(), A.getUnqualifiedType());
    return A.getUnqualifiedType();
  }

  case BO_LT:
  case BO_GT:
  case BO_LE:
  case BO_GE:
    // Scalars only, and of arithmetic.
    if (Common.isNull() || isVectorOrMatrix(Common) || !isArithmeticRank(R))
      return fail();
    bring();
    return Context.BoolTy;

  case BO_EQ:
  case BO_NE:
    if (Context.hasSameUnqualifiedType(A, B)) {
      if (!canCompare(A))
        return fail();
      return Context.BoolTy;
    }
    if (Common.isNull())
      return fail();
    bring();
    return Context.BoolTy;

  case BO_LAnd:
  case BO_LOr:
    if (!A->isBooleanType() || !B->isBooleanType())
      return fail();
    return Context.BoolTy;

  default:
    (void)GLSL;
    return fail();
  }
}

} // namespace

SemaGLSL::SemaGLSL(Sema &S) : SemaBase(S) {}

bool SemaGLSL::checkExtension(Sema &S, NamedDecl *D, SourceLocation Loc) {
  // The built-in header declares what an extension provides whatever be asked
  // for: a use inside it is no use of the shader.
  if (S.getSourceManager().isInSystemHeader(Loc))
    return false;
  SmallVector<StringRef, 2> Extensions;
  for (const auto *A : D->specific_attrs<AnnotateAttr>()) {
    StringRef Name = A->getAnnotation();
    if (Name.consume_front("glsl-extension:"))
      Extensions.push_back(Name);
  }
  if (Extensions.empty())
    return false;
  bool Asked = false;
  for (StringRef E : Extensions)
    if (auto Extension = findGLSLExtension(E))
      Asked = Asked || S.getPreprocessor().isGLSLExtensionEnabled(*Extension);
  if (Asked)
    return false;
  Diag(Loc, diag::err_glsl_extension_not_requested)
      << D->getNameAsString() << llvm::join(Extensions, " or ")
      << SourceRange(Loc);
  return true;
}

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
    Diag(OpLoc, diag::err_glsl_binary_operands)
        << "^^" << LHSType << RHSType << LHS.get()->getSourceRange()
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
  // elements, and a matrix its columns, which are the rows of clang's. The
  // last two are 4.20 on the desktop profile alone.
  llvm::APSInt Length(32);
  const LangOptions &LangOpts = SemaRef.getLangOpts();
  if (const auto *Array = SemaRef.Context.getAsConstantArrayType(Type)) {
    Length = Array->getSize();
  } else if (Type->isVectorType() || Type->isConstantMatrixType()) {
    if (LangOpts.GLSLES) {
      Diag(NameLoc, diag::err_glsl_profile_feature)
          << ".length() on vectors and matrices" << Range;
      return ExprError();
    }
    if (LangOpts.getGLSLVersion() < LangOptions::GLSL_420) {
      Diag(NameLoc, diag::err_glsl_version_feature)
          << ".length() on vectors and matrices" << Range;
      return ExprError();
    }
    Length = Type->isVectorType()
                 ? Type->getAs<VectorType>()->getNumElements()
                 : Type->getAs<ConstantMatrixType>()->getNumRows();
  } else if (SemaRef.Context.getAsIncompleteArrayType(Type)) {
    // An array without a size has its length when the run time knows it: one
    // of a storage buffer, or an input of the stage, which the built-in
    // header declares (gl_in, gl_SampleMask). Any other has none.
    const Expr *E = Base->IgnoreParenCasts();
    while (const auto *Member = dyn_cast<MemberExpr>(E))
      E = Member->getBase()->IgnoreParenCasts();
    const auto *Ref = dyn_cast<DeclRefExpr>(E);
    const auto *D = Ref ? dyn_cast<VarDecl>(Ref->getDecl()) : nullptr;
    const auto *Storage = D ? D->getAttr<GLSLStorageAttr>() : nullptr;
    if (!D || !(SemaRef.getSourceManager().isInSystemHeader(D->getLocation()) ||
                (Storage && Storage->isBuffer()))) {
      Diag(NameLoc, diag::err_glsl_length_unsized) << Range;
      return ExprError();
    }
    return new (SemaRef.Context)
        OpaqueValueExpr(DotLoc, SemaRef.Context.IntTy, VK_PRValue, OK_Ordinary);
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

  // The elements initialize the array as a braced list would. An element
  // that is an array built by a constructor brings its own list.
  QualType ElementType = Context.getAsArrayType(Ty)->getElementType();
  SmallVector<Expr *, 8> Inits;
  for (Expr *Element : Elements) {
    const InitListExpr *Nested = nullptr;
    if (ElementType->isArrayType())
      if (const auto *Cast = dyn_cast<CXXFunctionalCastExpr>(Element))
        Nested = dyn_cast<InitListExpr>(Cast->getSubExpr());
    Inits.push_back(
        Nested && Context.hasSameUnqualifiedType(Nested->getType(), ElementType)
            ? const_cast<InitListExpr *>(Nested)
            : Element);
  }
  ExprResult List = SemaRef.ActOnInitList(LParenLoc, Inits, RParenLoc);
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
  // The cast makes it a value of the array type, where a braced list could
  // not go.
  return castTo(TInfo, Result.get(), LParenLoc, RParenLoc);
}

bool SemaGLSL::isImplicitConversion(QualType From, QualType To,
                                    ImplicitConversionKind &Conversion) {
  From = From.getUnqualifiedType();
  To = To.getUnqualifiedType();
  ScalarRank F = rankOf(elementsAre(From)), T = rankOf(elementsAre(To));
  if (F < Int || T < Int || !convertsTo(F, T) || !sameShape(From, To))
    return false;
  Conversion = isIntegerRank(T)   ? ICK_Integral_Conversion
               : isIntegerRank(F) ? ICK_Floating_Integral
                                  : ICK_Floating_Promotion;
  return true;
}

ExprResult SemaGLSL::BuildConstructor(TypeSourceInfo *TInfo,
                                      SourceLocation LParenLoc,
                                      MultiExprArg Arguments,
                                      SourceLocation RParenLoc) {
  ASTContext &Context = SemaRef.Context;
  QualType Ty = TInfo->getType();

  if (Ty->isArrayType())
    return ActOnArrayConstructor(TInfo, LParenLoc, Arguments, RParenLoc);

  // The arguments are read.
  SmallVector<Expr *, 8> Args;
  for (Expr *A : Arguments) {
    ExprResult R = SemaRef.DefaultLvalueConversion(A);
    if (R.isInvalid())
      return ExprError();
    Args.push_back(R.get());
  }

  QualType Elements = elementsAre(Ty);
  if (rankOf(Elements) == NoRank) {
    if (const auto *Record = Ty->getAsRecordDecl()) {
      // An opaque type is made by its constructor, as the stock rule builds
      // it: a sampler of Vulkan from a texture and a sampler.
      if (Record->field_empty())
        return ExprResult();
      // A reference to a buffer is made from its address, an integer
      // (GL_EXT_buffer_reference).
      if (Args.size() == 1 && hasLayoutIdentifier(Record, "buffer_reference"))
        return castTo(TInfo, Args[0], LParenLoc, RParenLoc);
      return buildStructConstructor(TInfo, Record, Args, LParenLoc, RParenLoc);
    }
    return ExprResult();
  }

  if (Ty->isVectorType())
    return buildVectorConstructor(TInfo, Args, LParenLoc, RParenLoc);

  if (Ty->isConstantMatrixType())
    return buildMatrixConstructor(TInfo, Args, LParenLoc, RParenLoc);

  // A scalar: one argument, converted as a conversion writes it.
  if (Args.empty()) {
    Diag(LParenLoc, diag::err_glsl_ctor_not_enough);
    return ExprError();
  }
  if (Args.size() > 1) {
    Diag(LParenLoc, diag::err_glsl_ctor_too_many);
    return ExprError();
  }
  Expr *Arg = Args[0];
  if (rankOf(elementsAre(Arg->getType())) == NoRank) {
    cannotConvert(*this, LParenLoc, Ty, Args, 0);
    return ExprError();
  }
  // The first component of a vector or of a matrix is what is taken.
  if (Arg->getType()->isConstantMatrixType()) {
    llvm::APSInt Zero(32);
    Zero = 0;
    Expr *ZeroLiteral =
        IntegerLiteral::Create(Context, Zero, Context.IntTy, LParenLoc);
    ExprResult Element = SemaRef.CreateBuiltinMatrixSubscriptExpr(
        Arg, ZeroLiteral, ZeroLiteral, LParenLoc);
    if (Element.isInvalid())
      return ExprError();
    Arg = SemaRef.DefaultLvalueConversion(Element.get()).get();
  } else if (Arg->getType()->isVectorType()) {
    Arg = component(SemaRef, Arg, 0, LParenLoc);
    if (!Arg)
      return ExprError();
  }
  // A scalar is built from a scalar as a conversion writes it.
  Expr *Value =
      Context.hasSameUnqualifiedType(Arg->getType(), Ty)
          ? Arg
          : SemaRef
                .ImpCastExprToType(
                    Arg, Ty.getUnqualifiedType(),
                    scalarCast(Arg->getType(), Ty.getUnqualifiedType()))
                .get();
  return castTo(TInfo, Value, LParenLoc, RParenLoc);
}

ExprResult SemaGLSL::castTo(TypeSourceInfo *TInfo, Expr *Value,
                            SourceLocation LParenLoc,
                            SourceLocation RParenLoc) {
  ASTContext &Context = SemaRef.Context;
  return SemaRef.ActOnFinishFullExpr(
      CXXFunctionalCastExpr::Create(
          Context, TInfo->getType().getUnqualifiedType(), VK_PRValue, TInfo,
          CK_NoOp, Value, nullptr, SemaRef.CurFPFeatureOverrides(), LParenLoc,
          RParenLoc),
      false);
}

ExprResult SemaGLSL::buildVectorConstructor(TypeSourceInfo *TInfo,
                                            ArrayRef<Expr *> Args,
                                            SourceLocation LParenLoc,
                                            SourceLocation RParenLoc) {
  ASTContext &Context = SemaRef.Context;
  QualType Ty = TInfo->getType();
  const VectorType *V = Ty->getAs<VectorType>();
  QualType Elements = V->getElementType();
  unsigned N = V->getNumElements();
  if (Args.empty()) {
    Diag(LParenLoc, diag::err_glsl_ctor_not_enough);
    return ExprError();
  }

  // One vector: the first N of its components, which it must have.
  if (Args.size() == 1 && Args[0]->getType()->isVectorType()) {
    Expr *Arg = Args[0];
    unsigned M = Arg->getType()->getAs<VectorType>()->getNumElements();
    if (M < N) {
      Diag(LParenLoc, diag::err_glsl_ctor_not_enough);
      return ExprError();
    }
    if (M == N)
      return SemaRef.ActOnFinishFullExpr(convertTo(SemaRef, Arg, Ty), false);
    SmallVector<Expr *, 4> Components;
    for (unsigned I = 0; I != N; ++I)
      Components.push_back(
          convertTo(SemaRef, component(SemaRef, Arg, I, LParenLoc), Elements));
    return castTo(TInfo,
                  vectorFrom(Context, Ty, Components, LParenLoc, RParenLoc),
                  LParenLoc, RParenLoc);
  }

  // A scalar alone fills the vector.
  if (Args.size() == 1 && !isVectorOrMatrix(Args[0]->getType())) {
    if (rankOf(Args[0]->getType()) == NoRank) {
      cannotConvert(*this, LParenLoc, Ty, Args, 0);
      return ExprError();
    }
    Expr *Scalar = convertTo(SemaRef, Args[0], Elements);
    return SemaRef.ImpCastExprToType(Scalar, Ty, CK_VectorSplat);
  }

  SmallVector<Expr *, 16> Components;
  if (!componentsOf(SemaRef, Args, LParenLoc, Components)) {
    for (unsigned I = 0; I != Args.size(); ++I)
      if (rankOf(Args[I]->getType()) == NoRank &&
          !Args[I]->getType()->isVectorType()) {
        cannotConvert(*this, LParenLoc, Ty, Args, I);
        break;
      }
    return ExprError();
  }
  if (Components.size() < N) {
    Diag(LParenLoc, diag::err_glsl_ctor_not_enough);
    return ExprError();
  }
  // The argument that fills the vector may have more components than are left
  // of it, which are dropped; an argument after that one is one too many.
  unsigned Used = 0, Fills = Args.size();
  for (unsigned I = 0; I != Args.size(); ++I) {
    Used += componentCount(Args[I]->getType());
    if (Used >= N) {
      Fills = I;
      break;
    }
  }
  if (Fills + 1 < Args.size()) {
    Diag(LParenLoc, diag::err_glsl_ctor_too_many);
    return ExprError();
  }
  Components.resize(N);
  for (Expr *&C : Components)
    C = convertTo(SemaRef, C, Elements);
  return castTo(TInfo,
                vectorFrom(Context, Ty, Components, LParenLoc, RParenLoc),
                LParenLoc, RParenLoc);
}

ExprResult SemaGLSL::buildMatrixConstructor(TypeSourceInfo *TInfo,
                                            ArrayRef<Expr *> Args,
                                            SourceLocation LParenLoc,
                                            SourceLocation RParenLoc) {
  ASTContext &Context = SemaRef.Context;
  QualType Ty = TInfo->getType();
  const ConstantMatrixType *M = Ty->getAs<ConstantMatrixType>();
  QualType Elements = M->getElementType();
  // The rows of clang's matrix are the columns of GLSL's: a matrix is filled
  // with all its elements, a row of clang after a row.
  unsigned Columns = M->getNumRows();
  unsigned Rows = M->getNumColumns();
  auto fromElements = [&](ArrayRef<Expr *> Flat) -> ExprResult {
    InitListExpr *List = new (Context)
        InitListExpr(Context, LParenLoc, Flat, RParenLoc, /*isExplicit=*/false);
    List->setType(Ty);
    return castTo(TInfo, List, LParenLoc, RParenLoc);
  };
  if (Args.empty()) {
    Diag(LParenLoc, diag::err_glsl_ctor_not_enough);
    return ExprError();
  }
  // From a matrix there can be one argument only.
  if (Args.size() > 1 && llvm::any_of(Args, [](Expr *A) {
        return A->getType()->isConstantMatrixType();
      })) {
    Diag(LParenLoc, diag::err_glsl_matrix_ctor_from_matrix);
    return ExprError();
  }

  SmallVector<Expr *, 16> Flat;

  // From a matrix of another shape: the upper left of it is copied, and the
  // rest is the identity.
  if (Args.size() == 1 && Args[0]->getType()->isConstantMatrixType()) {
    Expr *Arg = Args[0];
    const auto *S = Arg->getType()->getAs<ConstantMatrixType>();
    for (unsigned R = 0; R != Columns; ++R) {
      for (unsigned C = 0; C != Rows; ++C) {
        Expr *E;
        if (R < S->getNumRows() && C < S->getNumColumns()) {
          E = matrixComponent(SemaRef, Arg, R, C, LParenLoc);
          if (!E)
            return ExprError();
        } else {
          E = scalarLiteral(Context, Elements, R == C ? 1 : 0, LParenLoc);
        }
        Flat.push_back(convertTo(SemaRef, E, Elements));
      }
    }
    return fromElements(Flat);
  }

  // A scalar alone is the diagonal.
  if (Args.size() == 1 && !isVectorOrMatrix(Args[0]->getType())) {
    if (rankOf(Args[0]->getType()) == NoRank) {
      cannotConvert(*this, LParenLoc, Ty, Args, 0);
      return ExprError();
    }
    Expr *Diagonal = convertTo(SemaRef, Args[0], Elements);
    for (unsigned R = 0; R != Columns; ++R)
      for (unsigned C = 0; C != Rows; ++C)
        Flat.push_back(R == C ? Diagonal
                              : scalarLiteral(Context, Elements, 0, LParenLoc));
    return fromElements(Flat);
  }

  SmallVector<Expr *, 16> Components;
  if (!componentsOf(SemaRef, Args, LParenLoc, Components)) {
    for (unsigned I = 0; I != Args.size(); ++I)
      if (rankOf(Args[I]->getType()) == NoRank &&
          !Args[I]->getType()->isVectorType()) {
        cannotConvert(*this, LParenLoc, Ty, Args, I);
        break;
      }
    return ExprError();
  }
  unsigned Size = Rows * Columns;
  if (Components.size() < Size) {
    Diag(LParenLoc, diag::err_glsl_ctor_not_enough);
    return ExprError();
  }
  if (Components.size() > Size) {
    Diag(LParenLoc, diag::err_glsl_ctor_too_many);
    return ExprError();
  }
  for (Expr *Component : Components)
    Flat.push_back(convertTo(SemaRef, Component, Elements));
  return fromElements(Flat);
}

ExprResult SemaGLSL::buildStructConstructor(TypeSourceInfo *TInfo,
                                            const RecordDecl *Record,
                                            ArrayRef<Expr *> Args,
                                            SourceLocation LParenLoc,
                                            SourceLocation RParenLoc) {
  ASTContext &Context = SemaRef.Context;
  QualType Ty = TInfo->getType();
  SmallVector<const FieldDecl *, 8> Fields(Record->field_begin(),
                                           Record->field_end());
  if (Args.size() != Fields.size()) {
    Diag(LParenLoc, diag::err_glsl_ctor_struct_count);
    return ExprError();
  }
  SmallVector<Expr *, 8> Elements;
  for (unsigned I = 0; I != Fields.size(); ++I) {
    QualType F = Fields[I]->getType().getUnqualifiedType();
    Expr *Arg = Args[I];
    QualType A = Arg->getType();

    // A vector or a matrix takes no scalar, and no smaller vector or matrix.
    if (isVectorOrMatrix(F) &&
        (!isVectorOrMatrix(A) || componentCount(A) < componentCount(F))) {
      Diag(LParenLoc, diag::err_glsl_ctor_not_enough) << Arg->getSourceRange();
      return ExprError();
    }
    // A structure or an array is taken as it is, a scalar, a vector and a
    // matrix as a conversion writes them.
    ExprResult Converted = ExprResult();
    if (F->isRecordType() || F->isArrayType()) {
      if (Context.hasSameUnqualifiedType(F, A))
        Converted = Arg;
    } else {
      ImplicitConversionKind Conversion;
      if (Context.hasSameUnqualifiedType(F, A) ||
          isImplicitConversion(A, F, Conversion))
        Converted = SemaRef.PerformImplicitConversion(
            Arg, F, AssignmentAction::Converting);
    }
    if (Converted.isUnset() || Converted.isInvalid()) {
      Diag(Arg->getBeginLoc(), diag::err_glsl_ctor_argument)
          << (I + 1) << A << F << Arg->getSourceRange();
      Diag(LParenLoc, diag::err_glsl_ctor_struct) << Ty;
      return ExprError();
    }
    Elements.push_back(Converted.get());
  }
  InitListExpr *List = new (Context) InitListExpr(
      Context, LParenLoc, Elements, RParenLoc, /*isExplicit=*/false);
  List->setType(Ty);
  return castTo(TInfo, List, LParenLoc, RParenLoc);
}

QualType SemaGLSL::CheckBinaryOperands(BinaryOperatorKind Opc, ExprResult &LHS,
                                       ExprResult &RHS, SourceLocation Loc,
                                       ExprValueKind &VK, ExprObjectKind &OK,
                                       QualType &CompLHSTy,
                                       QualType &CompResultTy) {
  ASTContext &Context = SemaRef.Context;
  QualType A = LHS.get()->getType();

  if (Opc == BO_Assign) {
    // An array is assigned as a whole, when of the same type.
    if (A->isArrayType() || RHS.get()->getType()->isArrayType()) {
      RHS = SemaRef.DefaultLvalueConversion(RHS.get());
      if (RHS.isInvalid())
        return QualType();
      QualType B = RHS.get()->getType();
      if (!A->isArrayType() || !B->isArrayType() ||
          !Context.hasSameUnqualifiedType(A, B)) {
        Diag(Loc, diag::err_glsl_convert)
            << "=" << B << A << LHS.get()->getSourceRange()
            << RHS.get()->getSourceRange();
        return QualType();
      }
      VK = LHS.get()->getValueKind();
      OK = LHS.get()->getObjectKind();
      return A.getUnqualifiedType();
    }
    // A right operand that converts to the type of the left one.
    RHS = SemaRef.DefaultLvalueConversion(RHS.get());
    if (RHS.isInvalid())
      return QualType();
    QualType B = RHS.get()->getType(), To = A.getUnqualifiedType();
    ImplicitConversionKind Conversion;
    if (!Context.hasSameUnqualifiedType(A, B) &&
        !isImplicitConversion(B.getUnqualifiedType(), To, Conversion)) {
      Diag(Loc, diag::err_glsl_convert)
          << "=" << B << A << LHS.get()->getSourceRange()
          << RHS.get()->getSourceRange();
      return QualType();
    }
    RHS = SemaRef.PerformImplicitConversion(RHS.get(), To,
                                            AssignmentAction::Assigning);
    if (RHS.isInvalid())
      return QualType();
    VK = LHS.get()->getValueKind();
    OK = LHS.get()->getObjectKind();
    return To;
  }

  bool Compound = BinaryOperator::isCompoundAssignmentOp(Opc);
  BinaryOperatorKind Op =
      Compound ? BinaryOperator::getOpForCompoundAssignment(Opc) : Opc;

  ExprResult Left = SemaRef.DefaultLvalueConversion(LHS.get());
  ExprResult Right = SemaRef.DefaultLvalueConversion(RHS.get());
  if (Left.isInvalid() || Right.isInvalid())
    return QualType();
  QualType R = checkOperation(SemaRef, *this, Op, Left, Right, Loc);
  if (R.isNull())
    return QualType();

  if (Compound) {
    // What the operation gives goes back into the left operand.
    QualType Back = A.getUnqualifiedType();
    ImplicitConversionKind Conversion;
    if (!Context.hasSameUnqualifiedType(R, Back) &&
        !isImplicitConversion(R, Back, Conversion)) {
      Diag(Loc, diag::err_glsl_convert)
          << "=" << R << Back << LHS.get()->getSourceRange()
          << RHS.get()->getSourceRange();
      return QualType();
    }
    RHS = Right;
    CompLHSTy = R;
    CompResultTy = R;
    VK = VK_LValue;
    OK = LHS.get()->getObjectKind();
    return Back;
  }

  LHS = Left;
  RHS = Right;
  return R;
}

ExprResult SemaGLSL::CreateUnaryOp(SourceLocation OpLoc, UnaryOperatorKind Opc,
                                   Expr *Input) {
  ASTContext &Context = SemaRef.Context;
  QualType T = Input->getType();
  ScalarRank R = rankOf(elementsAre(T));
  auto refuse = [&]() {
    Diag(OpLoc, diag::err_glsl_unary_operand)
        << UnaryOperator::getOpcodeStr(Opc) << T << Input->getSourceRange();
    return ExprError();
  };

  switch (Opc) {
  case UO_Plus:
    // Of anything: the operand itself.
    break;

  case UO_Minus:
    // A scalar, a vector or a matrix, of no bool.
    if (R <= Bool || T->isRecordType() || T->isArrayType())
      return refuse();
    break;

  case UO_Not:
    // The bitwise not: an integer, a scalar or a vector.
    if (!isIntegerRank(R) || T->isConstantMatrixType())
      return refuse();
    break;

  case UO_LNot:
    // The logical not: a bool.
    if (!T->isBooleanType())
      return refuse();
    break;

  default:
    // The increment and the decrement, the address of and the indirection
    // are the stock ones.
    return ExprResult();
  }

  ExprResult O = SemaRef.DefaultLvalueConversion(Input);
  if (O.isInvalid())
    return ExprError();
  if (Opc == UO_Plus)
    return O;
  QualType Result = Opc == UO_LNot ? Context.BoolTy : T.getUnqualifiedType();
  return UnaryOperator::Create(Context, O.get(), Opc, Result, VK_PRValue,
                               OK_Ordinary, OpLoc, false, FPOptionsOverride());
}

QualType SemaGLSL::CheckConditionalOperands(ExprResult &Cond, ExprResult &LHS,
                                            ExprResult &RHS,
                                            SourceLocation QuestionLoc) {
  ASTContext &Context = SemaRef.Context;
  Cond = SemaRef.DefaultLvalueConversion(Cond.get());
  LHS = SemaRef.DefaultLvalueConversion(LHS.get());
  RHS = SemaRef.DefaultLvalueConversion(RHS.get());
  if (Cond.isInvalid() || LHS.isInvalid() || RHS.isInvalid())
    return QualType();
  if (!Cond.get()->getType()->isBooleanType()) {
    Diag(QuestionLoc, diag::err_glsl_condition) << Cond.get()->getSourceRange();
    return QualType();
  }
  QualType A = LHS.get()->getType(), B = RHS.get()->getType();
  if (Context.hasSameUnqualifiedType(A, B))
    return A.getUnqualifiedType();
  // The two of one shape, converted to the larger element type: a scalar
  // stands beside a scalar alone.
  QualType Common = commonType(Context, A, B);
  if (Common.isNull() || isVectorOrMatrix(A) != isVectorOrMatrix(B)) {
    Diag(QuestionLoc, diag::err_glsl_binary_operands)
        << ":" << A << B << LHS.get()->getSourceRange()
        << RHS.get()->getSourceRange();
    return QualType();
  }
  LHS = spreadTo(SemaRef, LHS.get(), Common);
  RHS = spreadTo(SemaRef, RHS.get(), Common);
  return Common;
}

bool SemaGLSL::checkInOutArgument(Expr *Arg, ParmVarDecl *Param) {
  const auto *Storage = Param->getAttr<GLSLStorageAttr>();
  if (!Storage || !(Storage->isOut() || Storage->isInout()))
    return false;
  if (Arg->isLValue() && !Arg->getType().isConstQualified())
    return false;

  // In the words of glslang: what is wrong with the argument, and then that
  // it cannot be passed.
  Expr *Inner = Arg->IgnoreParens();
  bool Const = Arg->getType().isConstQualified() ||
               isa<FloatingLiteral, IntegerLiteral, CXXBoolLiteralExpr>(Inner);
  Diag(Arg->getBeginLoc(), diag::err_glsl_lvalue_required)
      << Const << Arg->getSourceRange();
  Diag(Arg->getBeginLoc(), diag::err_glsl_out_argument)
      << Arg->getSourceRange();
  return true;
}

ExprResult SemaGLSL::ActOnSubscript(Expr *Base, SourceLocation LLoc,
                                    Expr *Index, SourceLocation RLoc) {
  ASTContext &Context = SemaRef.Context;
  ExprResult B = SemaRef.DefaultFunctionArrayConversion(Base);
  ExprResult I = SemaRef.DefaultFunctionArrayLvalueConversion(Index);
  if (B.isInvalid() || I.isInvalid())
    return ExprError();
  if (B.get()->isTypeDependent() || I.get()->isTypeDependent())
    return ExprResult();
  // An array is read as a pointer to its first element: what is indexed is
  // still the array, which keeps its size and its being an l-value. A vector
  // and a matrix are indexed as they are, which keeps theirs too.
  Expr *BaseRead = B.get();
  QualType BT = BaseRead->getType();
  if (const auto *Decay = dyn_cast<ImplicitCastExpr>(BaseRead))
    if (Decay->getCastKind() == CK_ArrayToPointerDecay)
      BT = Decay->getSubExpr()->getType();
  SourceRange Range(Base->getBeginLoc(), RLoc);

  // The index is an integer.
  if (!I.get()->getType()->isIntegerType() ||
      I.get()->getType()->isBooleanType()) {
    Diag(LLoc, diag::err_glsl_index_integer) << I.get()->getSourceRange();
    return ExprError();
  }

  // What is indexed: an element of an array or of a vector, or a column of a
  // matrix, which is a row of clang's.
  QualType Result;
  unsigned Size = 0;
  unsigned Kind = 0;
  if (const auto *A = Context.getAsArrayType(BT)) {
    Result = A->getElementType();
    if (const auto *CA = dyn_cast<ConstantArrayType>(A))
      Size = CA->getSize().getZExtValue();
  } else if (const auto *V = BT->getAs<VectorType>()) {
    Result = V->getElementType();
    Size = V->getNumElements();
    Kind = 1;
  } else if (const auto *M = BT->getAs<ConstantMatrixType>()) {
    Result = Context.getExtVectorType(M->getElementType(), M->getNumColumns());
    Size = M->getNumRows();
    Kind = 2;
  } else {
    // In the words of glslang: the name of what is indexed.
    const IdentifierInfo *Name = nullptr;
    if (const auto *Ref = dyn_cast<DeclRefExpr>(Base->IgnoreParenCasts()))
      Name = Ref->getDecl()->getIdentifier();
    Diag(LLoc, diag::err_glsl_index_not_indexable)
        << (Name != nullptr) << StringRef(Name ? Name->getName() : "expression")
        << Range;
    return ExprError();
  }

  // A constant index is inside.
  if (std::optional<llvm::APSInt> Idx =
          I.get()->getIntegerConstantExpr(Context)) {
    if (*Idx < 0) {
      Diag(LLoc, diag::err_glsl_index_negative)
          << *Idx << I.get()->getSourceRange();
      return ExprError();
    }
    if (Size && Idx->uge(Size)) {
      Diag(LLoc, diag::err_glsl_index_range)
          << Kind << *Idx << I.get()->getSourceRange();
      return ExprError();
    }
  } else if (Kind == 0 && !Size) {
    // An array of a function that has no size yet is given one by a constant
    // index alone.
    const auto *Ref = dyn_cast<DeclRefExpr>(Base->IgnoreParenImpCasts());
    if (Ref && cast<VarDecl>(Ref->getDecl())->hasLocalStorage()) {
      Diag(LLoc, diag::err_glsl_array_index_unsized)
          << I.get()->getSourceRange();
      return ExprError();
    }
  }

  // An l-value when the base is one, an x-value when it is an array that is
  // not, as the stock rule has it.
  ExprValueKind VK = Base->isLValue() ? VK_LValue : VK_XValue;
  ExprObjectKind OK = Base->getObjectKind();
  return new (Context)
      ArraySubscriptExpr(BaseRead, I.get(), Result, VK, OK, RLoc);
}

ExprResult SemaGLSL::ActOnNonRecordMember(Expr *Base, SourceLocation OpLoc,
                                          const DeclarationNameInfo &Member) {
  ASTContext &Context = SemaRef.Context;
  IdentifierInfo *Name = Member.getName().getAsIdentifierInfo();
  if (!Name || Base->getType()->isRecordType() || Base->isTypeDependent())
    return ExprResult();
  SourceLocation Loc = Member.getLoc();
  StringRef Spelling = Name->getName();
  SourceRange Range(Loc, Loc.getLocWithOffset(Spelling.size()));
  QualType T = Base->getType();

  // What has a swizzle: a vector, and a scalar, which has 4.20 of the desktop
  // profile alone.
  QualType Elements;
  unsigned Size;
  bool Scalar = false;
  if (const auto *V = T->getAs<VectorType>()) {
    Elements = V->getElementType();
    Size = V->getNumElements();
  } else if (T->isConstantMatrixType()) {
    Diag(Loc, diag::err_glsl_field_not_apply) << Name << T << Range;
    return ExprError();
  } else if (T->isArrayType()) {
    Diag(Loc, diag::err_glsl_field_array) << Name << Range;
    return ExprError();
  } else if (rankOf(T) != NoRank) {
    const LangOptions &LangOpts = SemaRef.getLangOpts();
    if (LangOpts.GLSLES) {
      Diag(Loc, diag::err_glsl_profile_feature) << "scalar swizzle" << Range;
      return ExprError();
    }
    if (LangOpts.getGLSLVersion() < LangOptions::GLSL_420) {
      Diag(Loc, diag::err_glsl_version_feature) << "scalar swizzle" << Range;
      return ExprError();
    }
    Elements = T.getUnqualifiedType();
    Size = 1;
    Scalar = true;
  } else {
    return ExprResult();
  }

  // The three sets of GLSL, and where each letter stands in its set. No more
  // than four letters, each of one set, and none beyond what has the base.
  static constexpr StringRef Sets[3] = {"xyzw", "rgba", "stpq"};
  if (Spelling.empty() || Spelling.size() > 4) {
    Diag(Loc, diag::err_glsl_swizzle_too_long) << Name << Range;
    return ExprError();
  }
  int Set = -1;
  unsigned Indices[4];
  for (auto [N, C] : llvm::enumerate(Spelling)) {
    int Letter = -1, SetOf = -1;
    for (int S = 0; S != 3; ++S)
      if (size_t P = Sets[S].find(C); P != StringRef::npos) {
        Letter = static_cast<int>(P);
        SetOf = S;
      }
    if (Letter < 0) {
      Diag(Loc, diag::err_glsl_swizzle_unknown) << Name << Range;
      return ExprError();
    }
    if (static_cast<unsigned>(Letter) >= Size) {
      Diag(Loc, diag::err_glsl_swizzle_range) << Name << Range;
      return ExprError();
    }
    if (Set < 0)
      Set = SetOf;
    else if (SetOf != Set) {
      Diag(Loc, diag::err_glsl_swizzle_set) << Name << Range;
      return ExprError();
    }
    Indices[N] = Letter;
  }

  // A scalar: `s.x` is the scalar itself, `s.xx` a vector filled with it.
  if (Scalar) {
    if (Spelling.size() == 1)
      return Base;
    QualType V = Context.getExtVectorType(Elements, Spelling.size());
    ExprResult Value = SemaRef.DefaultLvalueConversion(Base);
    if (Value.isInvalid())
      return ExprError();
    return SemaRef.ImpCastExprToType(Value.get(), V, CK_VectorSplat);
  }

  // A vector: `v.x` is an element, `v.xy` a vector of as many elements, of
  // the type named for it when there is one.
  QualType Ret;
  ExprValueKind VK = Base->getValueKind();
  if (Spelling.size() == 1) {
    Ret = Elements;
  } else {
    bool Repeated = false;
    bool Seen[4] = {};
    for (unsigned Index : llvm::ArrayRef(Indices).take_front(Spelling.size())) {
      Repeated = Repeated || Seen[Index];
      Seen[Index] = true;
    }
    if (Repeated)
      VK = VK_PRValue;
    QualType VT = Context.getExtVectorType(Elements, Spelling.size());
    Ret = VT;
    for (Sema::ExtVectorDeclsType::iterator
             I = SemaRef.ExtVectorDecls.begin(SemaRef.getExternalSource(),
                                              true),
             E = SemaRef.ExtVectorDecls.end();
         I != E; ++I)
      if (Context.hasSameType(VT, (*I)->getUnderlyingType())) {
        Ret = Context.getTypeDeclType(*I);
        break;
      }
  }
  if (VK != VK_PRValue)
    Ret = Context.getQualifiedType(Ret, T.getQualifiers());
  return new (Context) ExtVectorElementExpr(Ret, VK, Base, *Name, Loc);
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

bool SemaGLSL::isQualifier(const ParsedAttr &Attribute) {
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
    return false;
  }
}

bool SemaGLSL::hasQualifier(const ParsedAttributesView &Attributes) {
  for (const ParsedAttr &Attribute : Attributes)
    if (isQualifier(Attribute))
      return true;
  return false;
}

void SemaGLSL::ActOnBlockWithoutInstance(Scope *S, RecordDecl *Block,
                                         SourceLocation Loc) {
  ASTContext &Context = SemaRef.Context;
  DeclContext *Where = SemaRef.CurContext;

  // A block defined again, as a shader does with gl_PerVertex, keeps the
  // instance it has: its members are reached through that one already.
  for (Decl *D : Where->decls())
    if (auto *V = dyn_cast<VarDecl>(D))
      if (V->isImplicit() && V->getType()->getAsRecordDecl() == Block)
        return;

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
