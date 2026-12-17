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
#include "clang/AST/RecordLayout.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/Type.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/GLSLShaderStage.h"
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
#include "llvm/ADT/SmallPtrSet.h"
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

// A qualifier of `layout(...)`: its name and where it is written, as `name`
// or as `name = value`.
struct LayoutIdentifier {
  const IdentifierInfo *Name;
  SourceLocation Loc;
  Expr *Value = nullptr; // of `name = value`
};

void layoutIdentifiers(const Decl *D, SmallVectorImpl<LayoutIdentifier> &Out) {
  for (const auto *Layout : D->specific_attrs<GLSLLayoutAttr>())
    for (Expr *Qualifier : llvm::make_range(Layout->qualifiers_begin(),
                                            Layout->qualifiers_end())) {
      const auto *Identifier = dyn_cast<UnresolvedLookupExpr>(Qualifier);
      if (!Identifier)
        if (const auto *Assignment = dyn_cast<BinaryOperator>(Qualifier))
          Identifier = dyn_cast<UnresolvedLookupExpr>(Assignment->getLHS());
      if (Identifier && Identifier->getName().isIdentifier())
        Out.push_back({Identifier->getName().getAsIdentifierInfo(),
                       Identifier->getNameLoc(),
                       dyn_cast<BinaryOperator>(Qualifier)
                           ? dyn_cast<BinaryOperator>(Qualifier)->getRHS()
                           : nullptr});
    }
}

// Where the identifier \p Name of a layout is written.
SourceLocation FormatLoc(ArrayRef<LayoutIdentifier> Layout, StringRef Name) {
  for (const LayoutIdentifier &I : Layout)
    if (I.Name->getName() == Name)
      return I.Loc;
  return SourceLocation();
}

// Whether the layout written on \p D has the identifier \p Name, plain or
// with a value: `layout(buffer_reference)`.
bool hasLayoutIdentifier(const Decl *D, StringRef Name) {
  SmallVector<LayoutIdentifier, 4> Identifiers;
  layoutIdentifiers(D, Identifiers);
  return llvm::any_of(Identifiers, [&](const LayoutIdentifier &I) {
    return I.Name->isStr(Name);
  });
}

// The attributes of one kind \p AttrTy on \p D, in a vector. The iterator of
// clang advances as it is compared, so the range is walked as a range-for
// walks it, once.
template <typename AttrTy>
SmallVector<const AttrTy *, 2> attrsOf(const Decl *D) {
  SmallVector<const AttrTy *, 2> Out;
  for (const auto *A : D->specific_attrs<AttrTy>())
    Out.push_back(A);
  return Out;
}

// The identifiers of layout(...): of the core, of Vulkan and of its common
// extensions. One that takes an assigned value is marked.
constexpr StringRef LAYOUT_IDENTIFIERS[][2] = {
    {"shared", ""},
    {"std140", ""},
    {"std430", ""},
    {"packed", ""},
    {"scalar", ""},
    {"row_major", ""},
    {"column_major", ""},
    {"push_constant", ""},
    {"buffer_reference", ""},
    {"offset", "v"},
    {"align", "v"},
    {"binding", "v"},
    {"set", "v"},
    {"location", "v"},
    {"component", "v"},
    {"index", "v"},
    {"points", ""},
    {"lines", ""},
    {"line_strip", ""},
    {"lines_adjacency", ""},
    {"triangles", ""},
    {"triangle_strip", ""},
    {"triangles_adjacency", ""},
    {"quads", ""},
    {"isolines", ""},
    {"equal_spacing", ""},
    {"fractional_even_spacing", ""},
    {"fractional_odd_spacing", ""},
    {"cw", ""},
    {"ccw", ""},
    {"vertices", "v"},
    {"invocations", "v"},
    {"max_vertices", "v"},
    {"max_primitives", "v"},
    {"primitives", "v"},
    {"stream", "v"},
    {"xfb_buffer", "v"},
    {"xfb_offset", "v"},
    {"xfb_size", "v"},
    {"xfb_stride", "v"},
    {"early_fragment_tests", ""},
    {"post_depth_coverage", ""},
    {"depth_any", ""},
    {"depth_greater", ""},
    {"depth_less", ""},
    {"depth_unchanged", ""},
    {"origin_upper_left", ""},
    {"pixel_center_integer", ""},
    {"constant_id", "v"},
    {"local_size_x", "v"},
    {"local_size_y", "v"},
    {"local_size_z", "v"},
    {"local_size", "v"},
    {"input_attachment_index", "v"},
    {"override_coverage", ""},
    {"derivative_group_quads", ""},
    {"derivative_group_linear", ""},
    {"output_points", ""},
    {"output_line_strip", ""},
    {"output_triangle_strip", ""},
    {"output_vertices", "v"},
    {"blend_support_multiply", ""},
    {"blend_support_screen", ""},
    {"blend_support_overlay", ""},
    {"blend_support_darken", ""},
    {"blend_support_lighten", ""},
    {"blend_support_colordodge", ""},
    {"blend_support_colorburn", ""},
    {"blend_support_hardlight", ""},
    {"blend_support_softlight", ""},
    {"blend_support_difference", ""},
    {"blend_support_exclusion", ""},
    {"blend_support_hsl_hue", ""},
    {"blend_support_hsl_saturation", ""},
    {"blend_support_hsl_color", ""},
    {"blend_support_hsl_luminosity", ""},
    {"blend_support_all_equations", ""},
};
// What a layout identifier is of: the least #version of a desktop shader
// that has it, and the extension that has it before, as the reference
// compiler admits them for Vulkan.
struct LayoutVersion {
  StringRef Name;
  unsigned Version;
  std::optional<GLSLExtension> Extension;
};
constexpr LayoutVersion LAYOUT_VERSIONS[] = {
    {"index", LangOptions::GLSL_330, std::nullopt},
    {"origin_upper_left", LangOptions::GLSL_330, std::nullopt},
    {"pixel_center_integer", LangOptions::GLSL_330, std::nullopt},
    {"push_constant", LangOptions::GLSL_330, std::nullopt},
    {"binding", LangOptions::GLSL_420,
     GLSLExtension::ARB_shading_language_420pack},
    {"set", LangOptions::GLSL_420, GLSLExtension::ARB_shading_language_420pack},
    {"offset", LangOptions::GLSL_420, std::nullopt},
    {"align", LangOptions::GLSL_420, std::nullopt},
    {"early_fragment_tests", LangOptions::GLSL_420, std::nullopt},
    {"depth_any", LangOptions::GLSL_420, GLSLExtension::ARB_conservative_depth},
    {"depth_greater", LangOptions::GLSL_420,
     GLSLExtension::ARB_conservative_depth},
    {"depth_less", LangOptions::GLSL_420,
     GLSLExtension::ARB_conservative_depth},
    {"depth_unchanged", LangOptions::GLSL_420,
     GLSLExtension::ARB_conservative_depth},
    {"std430", LangOptions::GLSL_430, std::nullopt},
    {"component", LangOptions::GLSL_440, GLSLExtension::ARB_enhanced_layouts},
    {"xfb_buffer", LangOptions::GLSL_440, std::nullopt},
    {"xfb_offset", LangOptions::GLSL_440, std::nullopt},
    {"xfb_stride", LangOptions::GLSL_440, std::nullopt},
    {"xfb_size", LangOptions::GLSL_440, std::nullopt},
    {"invocations", LangOptions::GLSL_400, GLSLExtension::ARB_gpu_shader5},
    {"stream", LangOptions::GLSL_400, GLSLExtension::ARB_gpu_shader5},
    {"vertices", LangOptions::GLSL_400, GLSLExtension::ARB_tessellation_shader},
    {"quads", LangOptions::GLSL_400, GLSLExtension::ARB_tessellation_shader},
    {"isolines", LangOptions::GLSL_400, GLSLExtension::ARB_tessellation_shader},
    {"equal_spacing", LangOptions::GLSL_400,
     GLSLExtension::ARB_tessellation_shader},
    {"fractional_even_spacing", LangOptions::GLSL_400,
     GLSLExtension::ARB_tessellation_shader},
    {"fractional_odd_spacing", LangOptions::GLSL_400,
     GLSLExtension::ARB_tessellation_shader},
    {"cw", LangOptions::GLSL_400, GLSLExtension::ARB_tessellation_shader},
    {"ccw", LangOptions::GLSL_400, GLSLExtension::ARB_tessellation_shader},
};
// The formats of an image, which are identifiers of layout too.
constexpr StringRef IMAGE_FORMATS[] = {
    "rgba32f",
    "rgba16f",
    "r32f",
    "rgba32ui",
    "rgba16ui",
    "r32ui",
    "rgba32i",
    "rgba16i",
    "r32i",
    "rgba8",
    "r8",
    "rg8",
    "rgb8",
    "rgba8_snorm",
    "r8_snorm",
    "rg8_snorm",
    "rgb8_snorm",
    "rgba16i",
    "rg16i",
    "rgb16i",
    "rgba8i",
    "r8i",
    "rg8i",
    "rgb8i",
    "rgba8ui",
    "r8ui",
    "rg8ui",
    "rgb8ui",
    "rgba16ui",
    "rg16ui",
    "rgb16ui",
    "r16f",
    "rg16f",
    "rgb16f",
    "r11f_g11f_b10f",
    "r16",
    "rg16",
    "rgb16",
    "r16_snorm",
    "rg16_snorm",
    "rgb16_snorm",
    "r16i",
    "rg16i",
    "rgb16i",
    "r16ui",
    "rg16ui",
    "rgb16ui",
    "r32ui",
    "rg32ui",
    "rgb32ui",
    "rg32i",
    "rgb32i",
    "rg32f",
    "rgb32f",
    "rgb10_a2",
    "rgb10_a2ui",
    "bgra8",
    "bgra8_snorm",
    "rgba16_snorm",
    "rgba16_sfloat",
    "r64f",
    "rg64f",
    "r64i",
    "rg64i",
    "r64ui",
    "rg64ui",
};

// Whether \p Name is one of the lists above.
bool isLayoutIdentifier(StringRef Name, bool &TakesValue) {
  for (const auto &I : LAYOUT_IDENTIFIERS)
    if (Name == I[0]) {
      TakesValue = !I[1].empty();
      return true;
    }
  TakesValue = false;
  return llvm::is_contained(IMAGE_FORMATS, Name);
}

// Whether \p Record is a block of buffer_reference: its name is the type
// of what it declares, reached through no instance.
bool isReferenceBlock(const RecordDecl *Record) {
  return Record && hasLayoutIdentifier(Record, "buffer_reference");
}

// Whether \p V is a built-in declared again: what has its name is in a
// built-in header. The declaration is not chained to it yet, so it is looked
// for.
bool redeclaresBuiltIn(Sema &S, Scope *S_, const VarDecl *V) {
  LookupResult Found(S, V->getDeclName(), V->getLocation(),
                     Sema::LookupOrdinaryName);
  S.LookupName(Found, S_);
  for (NamedDecl *D : Found)
    if (S.getSourceManager().isInSystemHeader(D->getLocation()))
      return true;
  return false;
}

// Whether \p T is an interface block, whose instance is what is declared.
bool isBlockType(QualType T) {
  const auto *Record = T->getAsRecordDecl();
  return Record && Record->getAttr<GLSLStorageAttr>();
}

// Whether \p T is an interface block or an array of them: what its
// declaration declares is the instance.
bool isBlockOrArrayOfBlocks(Sema &S, QualType T) {
  return isBlockType(S.Context.getBaseElementType(T));
}

// The words GLSL keeps for a later version, which are no keyword of C++:
// the rest of its reserved words is.
constexpr StringRef RESERVED_IDENTIFIERS[] = {
    "active", "common",    "filter",   "input",  "interface",
    "output", "partition", "resource", "superp", "fixed",
};

// The primitives an interface of a stage goes by.
constexpr StringRef INPUT_PRIMITIVES[] = {
    "points",          "lines",     "line_strip",
    "triangle_strip",  "triangles", "triangles_adjacency",
    "lines_adjacency", "quads",     "isolines",
};
constexpr StringRef OUTPUT_PRIMITIVES[] = {"points", "line_strip",
                                           "triangle_strip"};

// The identifiers of layout that are a non-negative integer.
bool isNonNegativeLayoutIdentifier(StringRef Name) {
  return Name == "binding" || Name == "set" || Name == "location" ||
         Name == "component" || Name == "index" || Name == "offset" ||
         Name == "align" || Name == "input_attachment_index" ||
         Name == "stream" || Name.starts_with("xfb_") || Name == "vertices" ||
         Name == "max_vertices" || Name == "invocations" ||
         Name == "constant_id" || Name.starts_with("local_size");
}

// The word a storage qualifier is written with.
const char *nameOfStorage(GLSLStorageAttr::StorageType Storage) {
  switch (Storage) {
  case GLSLStorageAttr::Uniform:
    return "uniform";
  case GLSLStorageAttr::Buffer:
    return "buffer";
  case GLSLStorageAttr::Shared:
    return "shared";
  case GLSLStorageAttr::In:
    return "in";
  case GLSLStorageAttr::Out:
    return "out";
  case GLSLStorageAttr::InOut:
    return "inout";
  }
  llvm_unreachable("a storage qualifier");
}

// The kind of a storage qualifier, from how it is spelled: the value the
// attribute carries is set by its making from a spelling not at all.
GLSLStorageAttr::StorageType storageOf(const GLSLStorageAttr *A) {
  return A->isUniform()  ? GLSLStorageAttr::Uniform
         : A->isBuffer() ? GLSLStorageAttr::Buffer
         : A->isShared() ? GLSLStorageAttr::Shared
         : A->isIn()     ? GLSLStorageAttr::In
         : A->isOut()    ? GLSLStorageAttr::Out
                         : GLSLStorageAttr::InOut;
}

// The word an interpolation, an auxiliary or a memory qualifier is written
// with.
const char *nameOfQualifier(const Attr *A) {
  if (const auto *I = dyn_cast<GLSLInterpolationAttr>(A))
    return I->isSmooth() ? "smooth" : I->isFlat() ? "flat" : "noperspective";
  if (const auto *X = dyn_cast<GLSLAuxiliaryAttr>(A))
    return X->isCentroid() ? "centroid" : X->isSample() ? "sample" : "patch";
  if (const auto *M = dyn_cast<GLSLMemoryAttr>(A))
    return M->isCoherent()             ? "coherent"
           : M->isRestrict()           ? "restrict"
           : M->isReadonly()           ? "readonly"
           : M->isWriteonly()          ? "writeonly"
           : M->isNontemporal()        ? "nontemporal"
           : M->isNonuniform()         ? "nonuniformEXT"
           : M->isSubgroupuniformEXT() ? "subgroupuniformEXT"
                                       : "";
  return "";
}

// An opaque type: a sampler, a texture, an image or a subpass input, which
// the built-in header declares as a structure with nothing in it.
bool isOpaqueType(QualType T) {
  const auto *Record = T->getAsRecordDecl();
  return Record && Record->field_empty();
}

// An image: an opaque type whose name says image.
bool isImageType(QualType T) {
  return isOpaqueType(T) && T->getAsRecordDecl()->getName().contains("image");
}

// A subpass input: an opaque type whose name says subpass.
bool isSubpassInputType(QualType T) {
  return isOpaqueType(T) &&
         T->getAsRecordDecl()->getName().starts_with("subpassInput");
}

// The first format of an image in the layout of \p D, if one is written.
std::optional<StringRef> imageFormatOf(ArrayRef<LayoutIdentifier> Layout) {
  for (const LayoutIdentifier &I : Layout) {
    StringRef Name = I.Name->getName();
    if (llvm::is_contained(IMAGE_FORMATS, Name))
      return Name;
  }
  return std::nullopt;
}

// The declarations the qualifiers of an argument come from: the variable it
// names, through members, and the member itself.
void qualifierDeclsOf(const Expr *E, SmallVectorImpl<const Decl *> &Out) {
  while (true) {
    E = E->IgnoreParenCasts();
    if (const auto *M = dyn_cast<MemberExpr>(E)) {
      Out.push_back(M->getMemberDecl());
      E = M->getBase();
      continue;
    }
    if (const auto *S = dyn_cast<ArraySubscriptExpr>(E)) {
      E = S->getBase();
      continue;
    }
    if (const auto *Ref = dyn_cast<DeclRefExpr>(E))
      Out.push_back(Ref->getDecl());
    return;
  }
}

// Where the type of \p D is written.
SourceLocation typeLocation(const DeclaratorDecl *D) {
  return D->getTypeSourceInfo()
             ? D->getTypeSourceInfo()->getTypeLoc().getBeginLoc()
             : D->getLocation();
}

// Whether the stage is one of the two tessellation shaders.
bool isTessellationStage(LangOptions::GLSLShaderStage Stage) {
  return Stage == LangOptions::GLSL_StageTessControl ||
         Stage == LangOptions::GLSL_StageTessEvaluation;
}

// The component count of a vector or a matrix, of its element type otherwise.
unsigned componentCount(QualType T) {
  if (const auto *V = T->getAs<VectorType>())
    return V->getNumElements();
  if (const auto *M = T->getAs<ConstantMatrixType>())
    return M->getNumRows() * M->getNumColumns();
  return 1;
}

// Whether \p T is a sampler, an image or a texture, or a structure with one inside.
static bool holdsSampler(QualType T) {
  T = T.getCanonicalType();
  if (const auto *Record = T->getAsRecordDecl())
    return Record->field_empty() || llvm::any_of(Record->fields(), [](const FieldDecl *F) {
      return holdsSampler(F->getType());
    });
  if (const auto *Array = T->getAsArrayTypeUnsafe())
    return holdsSampler(Array->getElementType());
  return false;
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
        << BinaryOperator::getOpcodeStr(Opc) << GLSL.typeString(LHS.get())
        << GLSL.typeString(RHS.get()) << LHS.get()->getSourceRange()
        << RHS.get()->getSourceRange();
    return QualType();
  };
  auto bring = [&]() {
    LHS = spreadTo(S, LHS.get(), Common);
    RHS = spreadTo(S, RHS.get(), Common);
  };

  // The comma: the left operand is evaluated, and the right one is the value.
  if (Opc == BO_Comma)
    return B;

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
      if (!canCompare(A)) {
        if (holdsSampler(A))
          S.Diag(Loc, diag::err_glsl_cannot_use_samplers)
              << BinaryOperator::getOpcodeStr(Opc);
        return fail();
      }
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

// ---- The words of the reference compiler for a type ----
//
// TType::getCompleteString of glslang: the layout and the flags of what is
// read, its storage, then the dimensions, the precision and the base type,
// `layout( binding=0) uniform highp sampler2D`, ` temp highp 4-component
// vector of float`. What it says of a type in a message is this, in quotes.

// The word of a scalar, as TType::getBasicString has it; empty for the others.
StringRef basicWordOf(QualType T) {
  if (const auto *B = T.isNull() ? nullptr : T->getAs<BuiltinType>()) {
    switch (B->getKind()) {
    case BuiltinType::Float:     return "float";
    case BuiltinType::Int:       return "int";
    case BuiltinType::UInt:      return "uint";
    case BuiltinType::Bool:      return "bool";
    case BuiltinType::Double:    return "double";
    case BuiltinType::Float16:
    case BuiltinType::Half:      return "float16_t";
    case BuiltinType::SChar:     return "int8_t";
    case BuiltinType::UChar:     return "uint8_t";
    case BuiltinType::Short:     return "int16_t";
    case BuiltinType::UShort:    return "uint16_t";
    case BuiltinType::LongLong:  return "int64_t";
    case BuiltinType::ULongLong: return "uint64_t";
    case BuiltinType::Void:      return "void";
    default:                     return {};
    }
  }
  return {};
}

// The word of a built-in variable, as GetBuiltInVariableString has it, where
// it is not its name in GLSL without `gl_`.
constexpr std::pair<StringRef, StringRef> BUILT_IN_WORDS[] = {
    {"gl_DrawID", "DrawId"},
    {"gl_FrontFacing", "Face"},
    {"gl_PatchVerticesIn", "PatchVertices"},
    {"gl_SampleID", "SampleId"},
    {"gl_SampleMask", "SampleMaskIn"},
};

// The word of a built-in variable, by its name in GLSL.
StringRef builtInWordOf(StringRef Name) {
  for (const auto &[OfGLSL, Word] : BUILT_IN_WORDS)
    if (OfGLSL == Name)
      return Word;
  return Name.starts_with("gl_") ? Name.substr(3) : StringRef();
}

// The words the reference compiler reserves, as its ReservedSet has them; a
// keyword of C++ that is not here it reads as a name.
constexpr StringRef RESERVED_WORDS[] = {
    "common", "partition", "active", "asm", "class", "union", "enum",
    "typedef", "template", "this", "goto", "public", "static", "extern",
    "external", "interface", "long", "short", "half", "fixed", "unsigned",
    "input", "output", "hvec2", "hvec3", "hvec4", "fvec2", "fvec3", "fvec4",
    "sampler3DRect", "filter", "sizeof", "cast", "namespace", "using"};

// The built-in variables the reference compiler names where it names a
// storage: GetStorageQualifierString has each of these for its own.
constexpr StringRef NAMED_STORAGES[] = {"gl_Position", "gl_PointSize", "gl_ClipVertex",
                                        "gl_FragCoord",  "gl_FrontFacing", "gl_PointCoord",
                                        "gl_FragDepth"};

// Whether \p D is one the built-in library declares.
bool isBuiltInDecl(const Decl *D) {
  return D && D->getASTContext().getSourceManager().isInSystemHeader(
                  D->getLocation());
}

// What \p E is made of: whether every leaf of it is a literal or a const, what
// the reference compiler folds to a constant, and whether a leaf is a
// variable, a parameter or a member, which gives the expression the precision
// of its type.
void leavesOf(const Expr *E, bool &AllConst, bool &HasVariable) {
  E = E ? E->IgnoreParenCasts() : nullptr;
  if (!E)
    return;
  switch (E->getStmtClass()) {
  case Expr::FloatingLiteralClass:
  case Expr::IntegerLiteralClass:
  case Expr::CharacterLiteralClass:
  case Expr::CXXBoolLiteralExprClass:
  case Expr::ImaginaryLiteralClass:
  case Expr::StringLiteralClass:
  case Expr::ConstantExprClass:
    return;

  case Expr::DeclRefExprClass: {
    const auto *D = cast<DeclRefExpr>(E)->getDecl();
    if (isa<EnumConstantDecl>(D))
      return;
    HasVariable = true;
    AllConst = AllConst && isa<ValueDecl>(D) &&
               cast<ValueDecl>(D)->getType().isConstQualified();
    return;
  }
  case Expr::MemberExprClass: {
    HasVariable = true;
    const auto *M = cast<MemberExpr>(E);
    const auto *F = dyn_cast<FieldDecl>(M->getMemberDecl());
    AllConst = AllConst && F && !F->isMutable();
    leavesOf(M->getBase(), AllConst, HasVariable);
    return;
  }
  case Expr::ArraySubscriptExprClass: {
    const auto *S = cast<ArraySubscriptExpr>(E);
    leavesOf(S->getBase(), AllConst, HasVariable);
    leavesOf(S->getIdx(), AllConst, HasVariable);
    return;
  }
  case Expr::ExtVectorElementExprClass:
    leavesOf(cast<ExtVectorElementExpr>(E)->getBase(), AllConst, HasVariable);
    return;

  case Expr::InitListExprClass:
    for (const auto *I : cast<InitListExpr>(E)->inits())
      leavesOf(I, AllConst, HasVariable);
    return;

  case Expr::CallExprClass: {
    const auto *C = cast<CallExpr>(E);
    const auto *F = C->getDirectCallee();
    // A function of the shader is read, a built-in reads what it is given.
    AllConst = AllConst && F && isBuiltInDecl(F);
    HasVariable = HasVariable || (F && !isBuiltInDecl(F));
    for (const auto *A : C->arguments())
      leavesOf(A, AllConst, HasVariable);
    return;
  }

  case Expr::UnaryOperatorClass:
    leavesOf(cast<UnaryOperator>(E)->getSubExpr(), AllConst, HasVariable);
    return;
  case Expr::BinaryOperatorClass: {
    const auto *B = cast<BinaryOperator>(E);
    leavesOf(B->getLHS(), AllConst, HasVariable);
    leavesOf(B->getRHS(), AllConst, HasVariable);
    return;
  }
  case Expr::ConditionalOperatorClass: {
    const auto *C = cast<ConditionalOperator>(E);
    leavesOf(C->getCond(), AllConst, HasVariable);
    leavesOf(C->getTrueExpr(), AllConst, HasVariable);
    leavesOf(C->getFalseExpr(), AllConst, HasVariable);
    return;
  }
  default:
    if (const auto *Cast = dyn_cast<CastExpr>(E)) {
      leavesOf(Cast->getSubExpr(), AllConst, HasVariable);
      return;
    }
    AllConst = false;
  }
}

} // namespace

SemaGLSL::SemaGLSL(Sema &S) : SemaBase(S) {}

StringRef SemaGLSL::storageWrittenAs(const ParsedAttributesView &Qualifiers) {
  for (const ParsedAttr &Qualifier : Qualifiers)
    if (Qualifier.getKind() == ParsedAttr::AT_GLSLStorage && Qualifier.getAttrName())
      return Qualifier.getAttrName()->getName();
  return {};
}

bool SemaGLSL::isBlockOfStorage(const RecordDecl &Block, StringRef Storage) {
  const auto *Written = Block.getAttr<GLSLStorageAttr>();
  return Written && Storage == nameOfStorage(storageOf(Written));
}

bool SemaGLSL::isReservedWord(StringRef Word) {
  return llvm::is_contained(RESERVED_WORDS, Word);
}

void SemaGLSL::diagnoseKeyword(SourceLocation Loc, StringRef Word) {
  Diag(Loc, isReservedWord(Word) ? diag::err_glsl_reserved_word
                                 : diag::err_glsl_undeclared)
      << Word;
}

std::string SemaGLSL::typeString(const Expr *E, bool Quoted) {
  QualType T;
  TypeWords W;
  if (!E || !describe(E, T, W))
    return Quoted ? "''" : "";
  const std::string S = completeString(T, W, {});
  return Quoted ? "'" + S + "'" : S;
}

std::string SemaGLSL::typeString(QualType T, bool Quoted, StringRef Storage) {
  TypeWords W;
  W.Storage = Storage;
  W.Precision = precisionOf(nullptr, T);
  const std::string S = completeString(T.getUnqualifiedType(), W, {});
  return Quoted ? "'" + S + "'" : S;
}

std::string SemaGLSL::typeString(const ValueDecl *D, bool Quoted) {
  if (!D)
    return Quoted ? "''" : "";
  TypeWords W;
  describe(D, W);
  const std::string S = completeString(D->getType(), W, {});
  return Quoted ? "'" + S + "'" : S;
}

// The word of a storage qualifier.
static StringRef wordOfStorage(const GLSLStorageAttr *A) {
  return A->isUniform()  ? "uniform"
         : A->isBuffer() ? "buffer"
         : A->isShared() ? "shared"
         : A->isIn()     ? "in"
         : A->isOut()    ? "out"
                         : "inout";
}

// The layout written on \p D as the reference compiler prints it, what comes
// between `layout(` and `)`: the identifiers that take a value, in the order
// it prints them, then the others. \p Member is a member of the block \p D,
// which the packing of the block places.
static std::string layoutStringOf(const Decl *D, ASTContext &C,
                                  const FieldDecl *Member) {
  SmallVector<LayoutIdentifier, 4> Ids;
  layoutIdentifiers(D, Ids);
  static constexpr StringRef VALUED[] = {
      "location",              "component", "index",  "set",
      "binding",               "stream",    "offset", "align",
      "input_attachment_index", "constant_id", "xfb_buffer",
      "xfb_offset",            "xfb_stride"};
  static constexpr StringRef PACKINGS[] = {"std140", "std430", "scalar", "packed", "shared"};
  const auto has = [&](StringRef Name) {
    return llvm::any_of(
        Ids, [&](const LayoutIdentifier &I) { return I.Name->isStr(Name); });
  };
  const auto number = [&](StringRef Name) -> std::optional<int64_t> {
    for (const LayoutIdentifier &I : Ids)
      if (I.Name->isStr(Name) && I.Value) {
        Expr::EvalResult R;
        if (I.Value->EvaluateAsInt(R, C))
          return R.Val.getInt().getSExtValue();
      }
    return std::nullopt;
  };
  const auto *Block = cast<RecordDecl>(D);
  const bool Packing = llvm::any_of(PACKINGS, has);
  const bool Placed = Member && Packing && Block->isCompleteDefinition();

  std::string S;
  for (StringRef Name : VALUED) {
    // The offset of a member of a packed block is the packing's, where none
    // is written.
    if (Name == "offset" && Placed && !number(Name)) {
      const ASTRecordLayout &Layout = C.getASTRecordLayout(Block);
      S += " offset=" +
           std::to_string(Layout.getFieldOffset(Member->getFieldIndex()) / 8);
    } else if (const auto V = number(Name)) {
      S += " " + Name.str() + "=" + std::to_string(*V);
    }
  }
  // The order of a matrix: the one written, else the column-major one of a
  // packing.
  if (has("row_major"))
    S += " row_major";
  else if (has("column_major") || Packing)
    S += " column_major";
  for (StringRef Name : PACKINGS)
    if (has(Name))
      S += " " + Name.str();
  for (StringRef Name : {"push_constant", "buffer_reference"})
    if (has(Name))
      S += " " + Name.str();
  return S;
}

// The flags of \p D the reference compiler prints before a type, in its
// order; an input of a fragment shader and an output of any other shader are
// smooth where nothing else is written.
static void flagsOf(const Decl *D, StringRef Storage,
                    LangOptions::GLSLShaderStage Stage,
                    SmallVectorImpl<StringRef> &Flags) {
  if (D->hasAttr<GLSLInvariantAttr>())
    Flags.push_back("invariant");
  for (const auto *X : D->specific_attrs<GLSLAuxiliaryAttr>())
    if (X->isCentroid())
      Flags.push_back("centroid");
  if (D->hasAttr<GLSLInterpolationAttr>()) {
    for (const auto *I : D->specific_attrs<GLSLInterpolationAttr>())
      Flags.push_back(I->isSmooth() ? "smooth"
                                   : I->isFlat() ? "flat" : "noperspective");
  } else if (Storage == "in" && Stage == LangOptions::GLSL_StageFragment ||
             Storage == "out" && Stage != LangOptions::GLSL_StageFragment) {
    Flags.push_back("smooth");
  }
  for (const auto *X : D->specific_attrs<GLSLAuxiliaryAttr>())
    if (X->isPatch())
      Flags.push_back("patch");
  for (const auto *X : D->specific_attrs<GLSLAuxiliaryAttr>())
    if (X->isSample())
      Flags.push_back("sample");
  for (const auto *M : D->specific_attrs<GLSLMemoryAttr>())
    Flags.push_back(M->isCoherent()             ? "coherent"
                    : M->isRestrict()           ? "restrict"
                    : M->isReadonly()           ? "readonly"
                    : M->isWriteonly()          ? "writeonly"
                    : M->isNontemporal()        ? "nontemporal"
                    : M->isSubgroupuniformEXT() ? "subgroupuniformEXT"
                                                : "nonuniform");
  if (const auto *Value = dyn_cast<ValueDecl>(D))
    if (Value->getType().isVolatileQualified())
      Flags.push_back("volatile");
}

void SemaGLSL::describe(const ValueDecl *D, TypeWords &W) const {
  const auto *Field = dyn_cast<FieldDecl>(D);
  if (const auto *Indirect = dyn_cast<IndirectFieldDecl>(D))
    Field = Indirect->getAnonField();
  const auto *V = dyn_cast<VarDecl>(D);
  const bool BuiltIn = isBuiltInDecl(D);

  // A built-in variable the reference compiler names where it names a storage.
  if (BuiltIn && D->getIdentifier() &&
      llvm::is_contained(NAMED_STORAGES, D->getName())) {
    W.Storage = D->getName();
    W.BuiltIn = builtInWordOf(D->getName());
    return;
  }

  ASTContext &C = SemaRef.Context;
  // The block of a member, and the block of an instance: its storage is the
  // member's, and its layout, with where the packing places the member.
  const RecordDecl *Block = nullptr;
  if (Field)
    Block = dyn_cast<RecordDecl>(Field->getDeclContext());
  else if (V)
    Block = V->getType()->getAsRecordDecl();
  if (Block && !Block->hasAttr<GLSLStorageAttr>())
    Block = nullptr;
  if (Block) {
    W.Storage = wordOfStorage(Block->getAttr<GLSLStorageAttr>());
    const std::string Layout = layoutStringOf(Block, C, Field);
    W.Layout = Layout.empty() ? "" : "layout(" + Layout + ")";
  } else if (Field) {
    // A member of a structure: the reference compiler gives it the global
    // storage, wherever the structure is declared.
    W.Storage = "global";
  } else if (V) {
    const auto *A = V->getAttr<GLSLStorageAttr>();
    if (isa<ParmVarDecl>(V))
      W.Storage = A && A->isOut() ? "out" : A && A->isInout() ? "inout" : "in";
    else if (V->getType().isConstQualified())
      W.Storage = "const";
    else
      W.Storage = A ? wordOfStorage(A)
                    : V->hasLocalStorage() ? "temp" : "global";
    if (!isa<ParmVarDecl>(V)) {
      const std::string Layout = layoutStringOf(V, C, nullptr);
      W.Layout = Layout.empty() ? "" : "layout(" + Layout + ")";
    }
  }

  flagsOf(D, W.Storage, SemaRef.getLangOpts().getGLSLStage(), W.Flags);

  // The precision: what is written, else what the type has by default; the
  // built-in library declares without one.
  if (!BuiltIn)
    W.Precision = precisionOf(D, D->getType());
  if (BuiltIn && Field && D->getIdentifier())
    W.BuiltIn = builtInWordOf(D->getName());
}

// The precision of \p D's type: the qualifier written on \p D, else what a
// precision statement gave its scalar, else highp for float, int and uint.
StringRef SemaGLSL::precisionOf(const Decl *D, QualType T) const {
  if (D)
    for (const auto *P : D->specific_attrs<GLSLPrecisionAttr>())
      return P->isHighp() ? "highp" : P->isMediump() ? "mediump" : "lowp";
    const QualType Scalar = elementsAre(
      SemaRef.Context.getBaseElementType(T.getUnqualifiedType().getCanonicalType()));
  if (const auto It = DefaultPrecision.find(Scalar); It != DefaultPrecision.end())
    return It->second;
  if (isOpaqueType(Scalar))
    return "highp";
  switch (rankOf(Scalar)) {
  case Float:
  case Int:
  case UInt: return "highp";
  default:   return {};
  }
}

// The type of \p E and the words the reference compiler gives it.
bool SemaGLSL::describe(const Expr *E, QualType &T, TypeWords &W) const {
  if (!E)
    return false;
    T = E->getType().getUnqualifiedType();
  E = E->IgnoreParenCasts();

  // What is read through a name, or through a member of what a name names,
  // has the words of what it reads.
  const auto *Ref = dyn_cast<DeclRefExpr>(E);
  const auto *Member = dyn_cast<MemberExpr>(E);
  if (Ref || Member) {
    const auto *D =
        dyn_cast<ValueDecl>(Ref ? Ref->getDecl() : Member->getMemberDecl());
    if (D) {
      describe(D, W);
      T = D->getType().getUnqualifiedType();
      return true;
    }
  }

  // What the literals and the consts make is a constant.
  bool AllConst = true, HasVariable = false;
  leavesOf(E, AllConst, HasVariable);
  if (AllConst) {
    W.Storage = "const";
    if (HasVariable)
      W.Precision = precisionOf(nullptr, T);
    return true;
  }

  // A call: what a built-in gives has the words of its first argument; what a
  // function of the shader gives has the words of its return type.
  if (const auto *Call = dyn_cast<CallExpr>(E)) {
    const auto *F = Call->getDirectCallee();
    if (F && !isBuiltInDecl(F)) {
      W.Storage = "global";
      W.Precision = precisionOf(F, F->getReturnType());
      return true;
    }
    if (Call->getNumArgs() && describe(Call->getArg(0), T, W)) {
      T = Call->getType().getUnqualifiedType();
      return true;
    }
  }

  // The rest is a temporary, with the precision of what it is made of.
  W.Storage = "temp";
  if (HasVariable)
    W.Precision = precisionOf(nullptr, T);
  return true;
}

// What the reference compiler calls the type \p T with the words \p W: a
// structure and a block name their members, and a member is named \p Name.
std::string SemaGLSL::completeString(QualType T, const TypeWords &W,
                                     StringRef Name) const {
  std::string S = W.Layout;
  for (StringRef F : W.Flags)
    S += " " + F.str();
  if (!W.Storage.empty())
    S += " " + W.Storage.str();

  // The dimensions, the outer first, then the precision, then the shape.
  SmallVector<const ArrayType *, 2> Arrays;
  QualType Element = T;
  while (const auto *A = Element->getAsArrayTypeUnsafe()) {
    Arrays.push_back(A);
    Element = A->getElementType();
  }
  for (const auto *A : Arrays) {
    if (const auto *CA = dyn_cast<ConstantArrayType>(A))
      S += " " + std::to_string(CA->getSize().getZExtValue()) +
           "-element array of";
    else
      S += " unsized 1-element array of";
  }
  if (!W.Precision.empty())
    S += " " + W.Precision.str();
  if (const auto *M = Element->getAs<ConstantMatrixType>())
    S += " " + std::to_string(M->getNumColumns()) + "X" +
         std::to_string(M->getNumRows()) + " matrix of";
    else if (const auto *V = Element->getAs<VectorType>())
    S += " " + std::to_string(V->getNumElements()) + "-component vector of";
  Element = elementsAre(Element);

  // The base: a scalar, an opaque type by the name it is written with, a
  // structure or a block with its members.
  const RecordDecl *Record = Element->getAsRecordDecl();
  if (StringRef Base = basicWordOf(Element); !Base.empty()) {
    S += " " + Base.str();
  } else if (Record && Record->field_empty()) {
    StringRef Written = Record->getName();
    if (const auto *TD = T->getAs<TypedefType>())
      if (TD->getDecl()->getUnderlyingType()->getAsRecordDecl() == Record)
        Written = TD->getDecl()->getName();
    S += " " + Written.str();
  } else if (Record) {
    S += Record->hasAttr<GLSLStorageAttr>() ? " block{" : " structure{";
    bool First = true;
    for (const auto *F : Record->fields()) {
      TypeWords FW;
      describe(F, FW);
      S += First ? "" : ", ";
      First = false;
      S += completeString(F->getType(), FW, F->getName());
    }
    S += "}";
  } else {
    S += " " + T.getAsString(SemaRef.Context.getPrintingPolicy());
  }

  if (!W.BuiltIn.empty())
    S += " " + W.BuiltIn.str();
  if (!Name.empty())
    S += " " + Name.str();
  return S;
}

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
  const LangOptions &LangOpts = SemaRef.getLangOpts();
  StringRef Name = Kind == DiscardStmt::Kind::Discard  ? "discard"
                   : Kind == DiscardStmt::Kind::Demote ? "demote"
                                                       : "terminateInvocation";
  // The two of an extension are of it, and all three end what a fragment
  // shader writes, alone.
  std::optional<GLSLExtension> Extension;
  if (Kind == DiscardStmt::Kind::Demote)
    Extension = GLSLExtension::EXT_demote_to_helper_invocation;
  else if (Kind == DiscardStmt::Kind::TerminateInvocation)
    Extension = GLSLExtension::EXT_terminate_invocation;
  if (Extension &&
      !SemaRef.getPreprocessor().isGLSLExtensionEnabled(*Extension))
    Diag(DiscardLoc, diag::err_glsl_undeclared) << Name;
  else if (LangOpts.getGLSLStage() != LangOptions::GLSL_StageFragment)
    Diag(DiscardLoc, diag::err_glsl_not_in_stage)
        << Name << getGLSLShaderStageName(LangOpts.getGLSLStage());
  return new (SemaRef.Context) DiscardStmt(Kind, DiscardLoc);
}

ExprResult SemaGLSL::BuildLogicalXor(SourceLocation OpLoc, ExprResult LHS,
                                     ExprResult RHS) {
  assert(LHS.get() && RHS.get() && "an operand of `^^` is missing");

  QualType LHSType = LHS.get()->getType();
  QualType RHSType = RHS.get()->getType();
  if (!LHSType->isBooleanType() || !RHSType->isBooleanType()) {
    Diag(OpLoc, diag::err_glsl_binary_operands)
        << "^^" << typeString(LHS.get()) << typeString(RHS.get())
        << LHS.get()->getSourceRange() << RHS.get()->getSourceRange();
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
    Diag(NameLoc, diag::err_glsl_length_type) << typeString(Base, false) << Range;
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
    // The cast that it is wraps the splat, so that the expression is written
    // where the constructor is, and not where its argument is alone.
    return castTo(TInfo, SemaRef.ImpCastExprToType(Scalar, Ty, CK_VectorSplat).get(),
                  LParenLoc, RParenLoc);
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
          << (I + 1) << typeString(Arg) << typeString(F) << Arg->getSourceRange();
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
  // A sampler is assigned to by no operation, as the reference compiler has
  // it, before anything else of the assignment is said.
    if (Opc == BO_Assign && holdsSampler(A))
    Diag(LHS.get()->getBeginLoc(), diag::err_glsl_cannot_use_samplers) << "=";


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
            << "assign" << typeString(RHS.get()) << typeString(LHS.get())
            << LHS.get()->getSourceRange() << RHS.get()->getSourceRange();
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
          << "assign" << typeString(RHS.get()) << typeString(LHS.get())
          << LHS.get()->getSourceRange() << RHS.get()->getSourceRange();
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
          << "assign" << typeString(RHS.get()) << typeString(LHS.get())
          << LHS.get()->getSourceRange() << RHS.get()->getSourceRange();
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
        << UnaryOperator::getOpcodeStr(Opc) << typeString(Input, false)
        << Input->getSourceRange();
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
        << ":" << typeString(LHS.get()) << typeString(RHS.get())
        << LHS.get()->getSourceRange() << RHS.get()->getSourceRange();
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
  if (checkLValue(Arg, "assign")) {
    // And then that it cannot be passed, as the reference compiler says.
    Diag(Arg->getBeginLoc(), diag::err_glsl_out_argument)
        << Arg->getSourceRange();
    return true;
  }
  return false;
}

bool SemaGLSL::checkMemoryQualifiers(Expr *Arg, ParmVarDecl *Param,
                                     SourceLocation Loc) {
  SmallVector<const Decl *, 4> Decls;
  qualifierDeclsOf(Arg, Decls);
  bool Bad = false;
  auto Has = [](ArrayRef<const Decl *> Ds, bool Write) {
    for (const Decl *D : Ds)
      for (const auto *A : attrsOf<GLSLMemoryAttr>(D))
        if (Write ? A->isWriteonly() : A->isReadonly())
          return true;
    return false;
  };
  for (bool Write : {true, false})
    if (Has(Decls, Write) && !Has(ArrayRef<const Decl *>(Param), Write)) {
      Diag(Loc, diag::err_glsl_memory_qualifier)
          << (Write ? "writeonly" : "readonly");
      Bad = true;
    }
  return Bad;
}

bool SemaGLSL::checkLValue(Expr *E, StringRef Op) {
  // An array is written as a whole when its elements are, which is not what
  // the rule of C++ says of it.
  if (const auto *AT = E->getType()->getAsArrayTypeUnsafe()) {
    bool Const = E->getType().isConstQualified() ||
                 AT->getElementType().isConstQualified();
    if (E->isLValue() && !Const)
      return false;
    Diag(E->getBeginLoc(), diag::err_glsl_lvalue_required)
        << Op << Const << E->getSourceRange();
    return true;
  }
  // A name reached through members, elements and swizzles: what it names
  // says why it cannot be written.
  const Expr *Name = E;
  while (true) {
    Name = Name->IgnoreParenCasts();
    if (const auto *M = dyn_cast<MemberExpr>(Name)) {
      Name = M->getBase();
      continue;
    }
    if (const auto *S = dyn_cast<ArraySubscriptExpr>(Name)) {
      // In a tessellation control shader the per-vertex output is indexed by
      // gl_InvocationID, and the index is one of the patch's vertices.
      if (SemaRef.getLangOpts().getGLSLStage() ==
          LangOptions::GLSL_StageTessControl) {
        const auto *Base =
            dyn_cast<DeclRefExpr>(S->getBase()->IgnoreParenCasts());
        const auto *Of = Base ? dyn_cast<VarDecl>(Base->getDecl()) : nullptr;
        if (Of && Of->getName() == "gl_out") {
          const Expr *Index = S->getIdx()->IgnoreParenCasts();
          std::optional<llvm::APSInt> Constant;
          Expr::EvalResult Evaluated;
          if (!Index->isTypeDependent() &&
              Index->EvaluateAsInt(Evaluated, SemaRef.Context))
            Constant = Evaluated.Val.getInt();
          const auto *By = dyn_cast<DeclRefExpr>(Index);
          const auto *ByWhat = By ? dyn_cast<VarDecl>(By->getDecl()) : nullptr;
          if (Constant && Vertices && Constant->getZExtValue() >= Vertices) {
            Diag(S->getBeginLoc(), diag::err_glsl_index_out_of_range)
                << std::to_string(Constant->getSExtValue());
            return true;
          }
          if (!ByWhat || ByWhat->getName() != "gl_InvocationID") {
            Diag(S->getBeginLoc(), diag::err_glsl_tesc_index);
            return true;
          }
        }
      }
      Name = S->getBase();
      continue;
    }
    if (const auto *W = dyn_cast<ExtVectorElementExpr>(Name)) {
      Name = W->getBase();
      continue;
    }
    break;
  }
    const auto *Ref = dyn_cast<DeclRefExpr>(Name);
  const auto *V = Ref ? dyn_cast<VarDecl>(Ref->getDecl()) : nullptr;
  // The member of a block that names no instance is written as the instance
  // is, and is said by the block's name.
    StringRef BlockName;
  if (const auto *Indirect = Ref ? dyn_cast<IndirectFieldDecl>(Ref->getDecl()) : nullptr)
    if (const auto *Instance = Indirect->getVarDecl())
      V = Instance;
  if (V && !V->getDeclName())
    if (const auto *Block = V->getType()->getAsRecordDecl())
      BlockName = Block->getName();
  // A parameter is written as any variable is, but a sampler never.
  if (V && isa<ParmVarDecl>(V) && !isOpaqueType(V->getType()))
    V = nullptr;

  // What keeps it from being written: an input or a uniform whatever clang
  // says of the type (a built-in output is one to write); then what is const
  // or no l-value.
  const char *Why = nullptr;
  StringRef Of;
  if (V) {
        const auto *Storage = V->getAttr<GLSLStorageAttr>();
    if (Storage && !V->getDeclName())
      Storage = attrsOf<GLSLStorageAttr>(V).back();
    if (!Storage && !V->getDeclName() && V->getType()->getAsRecordDecl())
      Storage = V->getType()->getAsRecordDecl()->getAttr<GLSLStorageAttr>();
                                Of = V->getDeclName() ? StringRef(V->getName()) : BlockName;
    // The built-in header declares `gl_WorkGroupSize` as an input; the
    // reference compiler has it as a const, and says so without its name.
    const bool Const = V->getType().isConstQualified() || Of == "gl_WorkGroupSize";
    if (Of == "gl_FragCoord")
      Why = "can't modify gl_FragCoord";
    else if (Const) {
      Of = StringRef();
      Why = "can't modify a const";
    } else if (Storage && Storage->isUniform())
      Why = "can't modify a uniform";
    else if (Storage && Storage->isIn())
      Why = "can't modify shader input";
    else if (isOpaqueType(V->getType()))
      Why = "can't modify a sampler";
        if (Why) {
      // What has no name of its own, the instance of a block that names
      // none, is said without one.
      if (Of.empty())
        Diag(E->getBeginLoc(), diag::err_glsl_lvalue_required)
                        << Op << Const << E->getSourceRange();
      else
        Diag(E->getBeginLoc(), diag::err_glsl_lvalue_named)
            << Op << Of << Why << E->getSourceRange();
      return true;
    }
  }
    // A parameter is said by its name, as any variable is.
  Of = Ref && isa<ParmVarDecl>(Ref->getDecl())
           ? StringRef(cast<NamedDecl>(Ref->getDecl())->getName())
           : StringRef();
  Expr::isModifiableLvalueResult Kind = E->isModifiableLvalue(SemaRef.Context);
  if (Kind == Expr::MLV_Valid)
    return false;
  if (Kind == Expr::MLV_ConstQualified)
    Why = "can't modify a const";
  else if (!E->isLValue() &&
           isa<FloatingLiteral, IntegerLiteral, CXXBoolLiteralExpr>(
               E->IgnoreParenCasts()))
    Why = "can't modify a const";
  if (Of.empty())
    Diag(E->getBeginLoc(), diag::err_glsl_lvalue_required)
        << Op << (Why != nullptr) << E->getSourceRange();
  else
    Diag(E->getBeginLoc(), diag::err_glsl_lvalue_named)
        << Op << Of << Why << E->getSourceRange();
  return true;
}

// What is indexed is an array, a vector or a matrix: anything else is said
// to be none of them, in the words of the reference compiler, with the name of
// what is indexed, before the stock rule reads a subscript operator into it.
bool SemaGLSL::checkSubscriptBase(Expr *Base, SourceLocation LLoc,
                                  SourceLocation RLoc) {
  const QualType BT = Base->getType();
  if (BT->isDependentType() || SemaRef.Context.getAsArrayType(BT) ||
      BT->isVectorType() || BT->isConstantMatrixType())
    return false;
  const auto *Ref = dyn_cast<DeclRefExpr>(Base->IgnoreParenCasts());
  const IdentifierInfo *Name = Ref ? Ref->getDecl()->getIdentifier() : nullptr;
  Diag(LLoc, diag::err_glsl_index_not_indexable)
      << (Name == nullptr) << StringRef(Name ? Name->getName() : "expression")
      << SourceRange(Base->getBeginLoc(), RLoc);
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
  if (!Name || Base->isTypeDependent())
    return ExprResult();
  SourceLocation Loc = Member.getLoc();
  StringRef Spelling = Name->getName();
  SourceRange Range(Loc, Loc.getLocWithOffset(Spelling.size()));
  QualType T = Base->getType();
  // A sampler or a texture has no member at all.
  if (isOpaqueType(T)) {
    Diag(Loc, diag::err_glsl_field_not_apply) << Spelling << typeString(Base, false) << Range;
    return ExprError();
  }
  if (T->isRecordType())
    return ExprResult();


  // What has a swizzle: a vector, and a scalar, which has 4.20 of the desktop
  // profile alone.
  QualType Elements;
  unsigned Size;
  bool Scalar = false;
  if (const auto *V = T->getAs<VectorType>()) {
    Elements = V->getElementType();
    Size = V->getNumElements();
  } else if (T->isConstantMatrixType()) {
    Diag(Loc, diag::err_glsl_field_not_apply)
        << Spelling << typeString(Base, false) << Range;
    return ExprError();
  } else if (T->isArrayType()) {
    Diag(Loc, diag::err_glsl_field_array) << Spelling << Range;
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
    Diag(Loc, diag::err_glsl_swizzle_too_long) << Spelling << Range;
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
      Diag(Loc, diag::err_glsl_swizzle_unknown) << Spelling << Range;
      return ExprError();
    }
    if (static_cast<unsigned>(Letter) >= Size) {
      Diag(Loc, diag::err_glsl_swizzle_range) << Spelling << Range;
      return ExprError();
    }
    if (Set < 0)
      Set = SetOf;
    else if (SetOf != Set) {
      Diag(Loc, diag::err_glsl_swizzle_set) << Spelling << Range;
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

void SemaGLSL::ActOnBlockWithoutInstance(
    Scope *S, RecordDecl *Block, SourceLocation Loc,
    const ParsedAttributesView &Qualifiers) {
  ASTContext &Context = SemaRef.Context;
  DeclContext *Where = SemaRef.CurContext;
  checkBlock(S, Block);
  if (isReferenceBlock(Block))
    return;

  // A block defined again, as a shader does with gl_PerVertex, keeps the
  // instance it has: its members are reached through that one already. What
  // is written on it is looked at here, as that instance is not theirs. The
  // built-in header declares its own: there nothing is declared again.
  if (SemaRef.getSourceManager().isInSystemHeader(Block->getLocation()) &&
      !SemaRef.getSourceManager().isInSystemHeader(Loc)) {
    checkRedeclaredBlock(Loc, Qualifiers);
    return;
  }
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
  // What is written on the block is written on its instance: of this
  // declaration, as a block declared again keeps the first one's fields.
  SemaRef.ProcessDeclAttributeList(S, Instance, Qualifiers);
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

void SemaGLSL::checkRedeclaredBlock(SourceLocation Loc,
                                    const ParsedAttributesView &Qualifiers) {
  const LangOptions &LangOpts = SemaRef.getLangOpts();
  LangOptions::GLSLShaderStage Stage = LangOpts.getGLSLStage();
  StringRef StageName = getGLSLShaderStageName(Stage);
  bool In = false, Out = false;
  for (const ParsedAttr &A : Qualifiers) {
    StringRef Name = A.getAttrName() ? A.getAttrName()->getName() : StringRef();
    switch (A.getKind()) {
    case ParsedAttr::AT_GLSLInterpolation:
      Diag(A.getLoc(), diag::err_glsl_interpolation_on_block);
      break;
    case ParsedAttr::AT_GLSLAuxiliary:
      if (Name == "patch" && !isTessellationStage(Stage))
        Diag(A.getLoc(), diag::err_glsl_not_in_stage) << "patch" << StageName;
      else
        Diag(A.getLoc(), diag::err_glsl_auxiliary_on_block) << Name;
      break;
    case ParsedAttr::AT_GLSLInvariant:
      Diag(A.getLoc(), diag::err_glsl_invariant_on_block);
      break;
    case ParsedAttr::AT_GLSLStorage:
      if (Name == "inout")
        Diag(A.getLoc(), diag::err_glsl_inout_global);
      In = In || Name == "in";
      Out = Out || Name == "out";
      break;
    default:
      break;
    }
  }
  if (In && Out)
    Diag(Loc, diag::err_glsl_inout_global);
  // An input is of every stage but the first, an output of every one but the
  // last two.
  if (In && Stage == LangOptions::GLSL_StageVertex)
    Diag(Loc, diag::err_glsl_block_not_in_stage) << 0 << StageName;
  if (Out && (Stage == LangOptions::GLSL_StageFragment ||
              Stage == LangOptions::GLSL_StageCompute))
    Diag(Loc, diag::err_glsl_block_not_in_stage) << 1 << StageName;
}

void SemaGLSL::checkLiteralExtension(
    Sema &S, SourceLocation Loc, std::initializer_list<StringRef> What,
    std::initializer_list<GLSLExtension> Extensions) {
  for (GLSLExtension E : Extensions)
    if (S.getPreprocessor().isGLSLExtensionEnabled(E))
      return;
  std::vector<std::string> Names;
  for (GLSLExtension E : Extensions)
    Names.push_back(std::string(getGLSLExtensionName(E)));
  Diag(Loc, diag::err_glsl_extension_not_requested)
      << llvm::join(What, "") << llvm::join(Names, " or ");
}

// --- the restrictions of Vulkan's GLSL, as the reference compiler has them
// -------------------------, as the reference compiler has them
// -------------------------

void SemaGLSL::checkQualifiers(Scope *S, Decl *D) {
  SourceManager &SM = SemaRef.getSourceManager();
  if (SM.isInSystemHeader(D->getLocation()))
    return;
  const LangOptions &LangOpts = SemaRef.getLangOpts();
  LangOptions::GLSLShaderStage Stage = LangOpts.getGLSLStage();
  StringRef StageName = getGLSLShaderStageName(Stage);
  bool Tessellation = isTessellationStage(Stage);
  bool InFunction = D->getDeclContext()->isFunctionOrMethod();

  // An implicit declaration is the compiler's own, not the shader's: the
  // assignment of a structure brings one of a pointer-like kind.
  if (D->isImplicit())
    return;

  // A word GLSL keeps for later, which C++ does not know as a keyword.
  if (const auto *N = dyn_cast<NamedDecl>(D))
    if (N->getDeclName().isIdentifier() &&
        llvm::is_contained(RESERVED_IDENTIFIERS, N->getName()))
      Diag(N->getLocation(), diag::err_glsl_reserved_word) << N->getName();

  // The names the built-ins own, which a shader declares again but names anew
  // never.
  bool BuiltInAgain = false;
  if (const auto *V = dyn_cast<VarDecl>(D))
    if (!isa<ParmVarDecl>(V) && V->getDeclName().isIdentifier() &&
        V->getName().starts_with("gl_")) {
      // The instance of a block that declares a built-in again is one too.
      const Decl *Previous = V->getPreviousDecl();
      BuiltInAgain =
          !InFunction &&
          ((Previous && SM.isInSystemHeader(Previous->getLocation())) ||
           isBlockOrArrayOfBlocks(SemaRef, V->getType()) ||
           redeclaresBuiltIn(SemaRef, S, V));
      if (!BuiltInAgain)
        Diag(V->getLocation(), diag::err_glsl_reserved_identifier)
            << V->getName();
    }

  // No pointer and no reference: not as a type, and not as what a function
  // returns.
  QualType Declared;
  if (const auto *VD = dyn_cast<ValueDecl>(D))
    Declared = VD->getType();
  else if (const auto *FD = dyn_cast<FunctionDecl>(D))
    Declared = FD->getReturnType();
  if (!Declared.isNull() &&
      (Declared->isPointerType() || Declared->isReferenceType())) {
    Diag(D->getBeginLoc(), diag::err_glsl_pointer)
        << (Declared->isReferenceType() ? 0 : 1);
    if (!isa<FunctionDecl>(D))
      return;
  }

  // The subroutines are of OpenGL.
  if (const auto *Subroutine = D->getAttr<GLSLSubroutineAttr>()) {
    Diag(Subroutine->getLocation(), diag::err_glsl_not_in_spirv)
        << "subroutine";
    if (InFunction && !isa<ParmVarDecl>(D))
      Diag(Subroutine->getLocation(), diag::err_glsl_nested_scope)
          << "subroutine";
    Diag(Subroutine->getLocation(), diag::err_glsl_unimplemented)
        << "subroutine";
  }

  auto Storages = attrsOf<GLSLStorageAttr>(D);
  auto hasStorage = [&](GLSLStorageAttr::StorageType K) {
    return llvm::any_of(Storages,
                        [K](const auto *A) { return storageOf(A) == K; });
  };
  SmallVector<LayoutIdentifier, 4> Layout;
  layoutIdentifiers(D, Layout);
  checkLayout(D);
  auto hasLayout = [&](StringRef Name) {
    return llvm::any_of(
        Layout, [&](const LayoutIdentifier &I) { return I.Name->isStr(Name); });
  };

  // The qualifiers of a function are those of its return type: none is
  // allowed, but one of interpolation or a precision.
  if (const auto *F = dyn_cast<FunctionDecl>(D)) {
    for (const auto *A : Storages) {
      GLSLStorageAttr::StorageType K = storageOf(A);
      if (K == GLSLStorageAttr::InOut)
        Diag(A->getLocation(), diag::err_glsl_inout_global);
      else if (K == GLSLStorageAttr::Buffer)
        Diag(A->getLocation(), diag::err_glsl_buffers_blocks_only);
      else
        Diag(A->getLocation(), diag::err_glsl_return_qualifiers)
            << nameOfStorage(K);
    }
    if (F->getReturnType().isConstQualified())
      Diag(F->getBeginLoc(), diag::err_glsl_return_qualifiers) << "const";
    for (const auto *A : attrsOf<GLSLMemoryAttr>(D))
      if (!A->isNonuniform())
        Diag(A->getLocation(), diag::err_glsl_memory_on_this_type);
    return;
  }

  // A parameter takes in, out, inout and a precision: nothing else.
  if (const auto *P = dyn_cast<ParmVarDecl>(D)) {
    if (const auto *Record = P->getType()->getAsRecordDecl())
      if (Record->getAttr<GLSLStorageAttr>() && !isReferenceBlock(Record))
        Diag(typeLocation(P), diag::err_glsl_block_type_used) << P->getType();
    for (const auto *A : Storages) {
      GLSLStorageAttr::StorageType K = storageOf(A);
      if (K == GLSLStorageAttr::Uniform || K == GLSLStorageAttr::Buffer)
        Diag(A->getLocation(), diag::err_glsl_storage_not_on_parameter)
            << nameOfStorage(K);
      else if (K == GLSLStorageAttr::Shared &&
               Stage != LangOptions::GLSL_StageCompute)
        Diag(A->getLocation(), diag::err_glsl_not_in_stage)
            << "shared" << StageName;
    }
    for (const auto *A : attrsOf<GLSLInterpolationAttr>(D))
      Diag(A->getLocation(), diag::err_glsl_auxiliary_on_parameter);
    for (const auto *A : attrsOf<GLSLAuxiliaryAttr>(D)) {
      if (A->isPatch() && !Tessellation)
        Diag(A->getLocation(), diag::err_glsl_not_in_stage)
            << "patch" << StageName;
      else
        Diag(A->getLocation(), diag::err_glsl_auxiliary_on_parameter);
    }
    for (const auto *A : attrsOf<GLSLInvariantAttr>(D))
      Diag(A->getLocation(), diag::err_glsl_invariant_on_parameter);
    for (const auto *A : attrsOf<GLSLLayoutAttr>(D))
      Diag(A->getLocation(), diag::err_glsl_layout_on_parameter);
    // An opaque type goes in, never out.
    if (isOpaqueType(P->getType()))
      for (const auto *A : Storages)
        if (A->isOut() || A->isInout())
          Diag(typeLocation(P), diag::err_glsl_opaque_out_parameter)
              << P->getType().getAsString();
    return;
  }

  // A member of a structure takes no storage, interpolation or layout
  // qualifier; a member of an interface block what its block lets it.
  if (const auto *M = dyn_cast<FieldDecl>(D)) {
    if (const auto *Block = M->getType()->getAsRecordDecl())
      if (Block->getAttr<GLSLStorageAttr>() && !isReferenceBlock(Block))
        Diag(typeLocation(M), diag::err_glsl_block_type_used) << M->getType();
    const RecordDecl *Record = M->getParent();
    const auto *OfBlock = Record ? Record->getAttr<GLSLStorageAttr>() : nullptr;
    bool InBlock = OfBlock != nullptr;
    bool InBufferBlock =
        InBlock && (OfBlock->isUniform() || OfBlock->isBuffer());
    for (const auto *A : Storages)
      if (InBufferBlock || !InBlock)
        Diag(A->getLocation(), diag::err_glsl_qualifiers_on_member)
            << M->getName();
      else if (storageOf(A) != storageOf(OfBlock))
        Diag(A->getLocation(), diag::err_glsl_member_storage_contradicts)
            << M->getName();
    auto CheckAuxiliary = [&](const Attr *A, bool Patch) {
      if (Patch && !Tessellation)
        Diag(A->getLocation(), diag::err_glsl_not_in_stage)
            << "patch" << StageName;
      else if (!InBlock)
        Diag(A->getLocation(), diag::err_glsl_qualifiers_on_member)
            << M->getName();
      else if (InBufferBlock)
        Diag(A->getLocation(), diag::err_glsl_auxiliary_on_block_member)
            << M->getName();
    };
    for (const auto *A : attrsOf<GLSLInterpolationAttr>(D))
      CheckAuxiliary(A, false);
    for (const auto *A : attrsOf<GLSLAuxiliaryAttr>(D))
      CheckAuxiliary(A, A->isPatch());
    for (const auto *A : attrsOf<GLSLInvariantAttr>(D))
      if (!(InBlock && OfBlock->isOut()))
        Diag(A->getLocation(), diag::err_glsl_invariant_output_only);
    for (const auto *A : attrsOf<GLSLLayoutAttr>(D)) {
      if (!InBlock)
        Diag(A->getLocation(), diag::err_glsl_layout_on_member)
            << M->getName();
      else if (InBufferBlock && hasLayout("location"))
        Diag(A->getLocation(), diag::err_glsl_location_on_buffer_member);
    }
    for (const auto *A : attrsOf<GLSLMemoryAttr>(D)) {
      if (A->isNonuniform())
        Diag(A->getLocation(), diag::err_glsl_nonuniform_on_member);
      else if (!InBlock)
        Diag(A->getLocation(), diag::err_glsl_memory_on_member)
            << M->getName();
    }
    // An array of no size is the last member of a storage buffer, alone.
    if (M->getType()->isIncompleteArrayType() &&
        !(InBlock && OfBlock->isBuffer()))
      Diag(M->getLocation(), diag::err_glsl_array_size_required)
          << M->getSourceRange();
    return;
  }

  // What is left is a variable.
  const auto *V = dyn_cast<VarDecl>(D);
  if (!V)
    return;
  QualType T = V->getType();
  bool Local = InFunction;
  SourceLocation TypeLoc = typeLocation(V);

  // The name of a block is not the type of a variable: its instance is made
  // where the block is, and has the block's qualifier. One of a built-in
  // declared again is an array, as `gl_out[]` is, or has no name.
  if (const auto *Record =
          SemaRef.Context.getBaseElementType(T)->getAsRecordDecl())
    if (Record->getAttr<GLSLStorageAttr>() && !isReferenceBlock(Record)) {
      bool OfTheBlock = LastBlockInstance == V && LastBlockOfInstance == Record;
      if (!OfTheBlock) {
        if (Storages.empty())
          Diag(TypeLoc, diag::err_glsl_block_type_used)
              << T.getUnqualifiedType();
        else
          Diag(TypeLoc, diag::err_glsl_syntax_identifier);
      } else {
        if (SM.isInSystemHeader(Record->getLocation()) &&
            SemaRef.Context.getAsConstantArrayType(T))
          Diag(V->getLocation(), diag::err_glsl_block_array_size)
              << Record->getName();
        if (SM.isInSystemHeader(Record->getLocation()) && !T->isArrayType())
          Diag(V->getLocation(), diag::err_glsl_block_instance_name)
              << V->getName();
        if (InstancesOfLastBlock > 1)
          Diag(V->getLocation(), diag::err_glsl_syntax_comma);
      }
    }

  // A variable at file scope has one of the storages, and what it takes with
  // it; in a function it has none of them.
  for (const auto *A : Storages) {
    GLSLStorageAttr::StorageType K = storageOf(A);
    if (Local) {
      Diag(A->getLocation(), diag::err_glsl_nested_scope) << nameOfStorage(K);
      continue;
    }
    switch (K) {
    case GLSLStorageAttr::InOut:
      Diag(A->getLocation(), diag::err_glsl_inout_global);
      break;
    case GLSLStorageAttr::Buffer:
      if (!isBlockOrArrayOfBlocks(SemaRef, T))
        Diag(A->getLocation(), diag::err_glsl_buffers_blocks_only);
      break;
    case GLSLStorageAttr::Shared:
      if (Stage != LangOptions::GLSL_StageCompute)
        Diag(A->getLocation(), diag::err_glsl_not_in_stage)
            << "shared" << StageName;
      break;
    case GLSLStorageAttr::Uniform:
      // For Vulkan, what is not opaque is in a block.
      if (!isOpaqueType(SemaRef.Context.getBaseElementType(T)) &&
          !isBlockOrArrayOfBlocks(SemaRef, T))
        Diag(A->getLocation(), diag::err_glsl_uniform_outside_block);
      break;
    case GLSLStorageAttr::In:
    case GLSLStorageAttr::Out: {
      bool In = K == GLSLStorageAttr::In;
      // A built-in declared again brings what it takes.
      if (BuiltInAgain)
        break;
      if (!hasLayout("location"))
        Diag(A->getLocation(), diag::err_glsl_location_required);
      // What is not interpolated is flat; a 64-bit one is not an output.
      QualType E = elementsAre(T);
      ScalarRank R = rankOf(E);
      bool Flat = llvm::any_of(attrsOf<GLSLInterpolationAttr>(D),
                               [](const auto *I) { return I->isFlat(); });
      if (R == Double || R == Int64 || R == UInt64)
        if (!In)
          Diag(A->getLocation(), diag::err_glsl_out_no_64bit);
      if ((isIntegerRank(R) || R == Double) && !Flat)
                Diag(TypeLoc, diag::err_glsl_must_be_flat) << basicWordOf(E) << !In;
      break;
    }
    }
  }

  // `in out` is `inout`, which is of a parameter alone.
  if (hasStorage(GLSLStorageAttr::In) && hasStorage(GLSLStorageAttr::Out))
    Diag(Storages.front()->getLocation(), diag::err_glsl_inout_global);

  auto Interpolations = attrsOf<GLSLInterpolationAttr>(D);
  for (const auto *A : Interpolations) {
    if (Local)
      Diag(A->getLocation(), diag::err_glsl_nested_scope) << nameOfQualifier(A);
    else if (Stage == LangOptions::GLSL_StageFragment &&
             hasStorage(GLSLStorageAttr::Out))
      Diag(A->getLocation(), diag::err_glsl_interpolation_frag_out);
  }
  if (Interpolations.size() > 1)
    Diag(Interpolations[1]->getLocation(), diag::err_glsl_one_interpolation);
  for (const auto *A : attrsOf<GLSLAuxiliaryAttr>(D)) {
    if (A->isPatch() && !Tessellation)
      Diag(A->getLocation(), diag::err_glsl_not_in_stage)
          << "patch" << StageName;
    else if (Local)
      Diag(A->getLocation(), diag::err_glsl_nested_scope) << nameOfQualifier(A);
  }
  for (const auto *A : attrsOf<GLSLInvariantAttr>(D)) {
    if (Local)
      Diag(A->getLocation(), diag::err_glsl_nested_scope) << "invariant";
    else if (!hasStorage(GLSLStorageAttr::Out))
      Diag(A->getLocation(), diag::err_glsl_invariant_output_only);
  }
  if (Local && !attrsOf<GLSLLayoutAttr>(D).empty())
    Diag(Layout.front().Loc, diag::err_glsl_layout_needs_storage)
        << Layout.front().Name->getName();

  // What the layout says is of the storage and the type: a binding is of a
  // block or of an opaque type in uniform or buffer; a format is of an image,
  // which has one or is writeonly; a subpass input says its index.
  if (hasLayout("binding") && !BuiltInAgain) {
    bool UniformOrBuffer = hasStorage(GLSLStorageAttr::Uniform) ||
                           hasStorage(GLSLStorageAttr::Buffer);
    bool BlockOrOpaque = isBlockOrArrayOfBlocks(SemaRef, T) ||
                         isOpaqueType(SemaRef.Context.getBaseElementType(T));
    if (!UniformOrBuffer)
      Diag(V->getLocation(), diag::err_glsl_binding_needs_storage);
    else if (!BlockOrOpaque)
      Diag(V->getLocation(), diag::err_glsl_binding_needs_type);
  }
  if (std::optional<StringRef> Format = imageFormatOf(Layout))
    if (!isImageType(SemaRef.Context.getBaseElementType(T)))
      Diag(FormatLoc(Layout, *Format), diag::err_glsl_layout_only_images)
          << *Format;
  if (isImageType(SemaRef.Context.getBaseElementType(T)) &&
      !imageFormatOf(Layout) &&
      !llvm::any_of(attrsOf<GLSLMemoryAttr>(D),
                    [](const auto *A) { return A->isWriteonly(); }))
    Diag(TypeLoc, diag::err_glsl_version_feature)
        << "image variables not declared 'writeonly' and without a format "
           "layout qualifier";
  if (isSubpassInputType(SemaRef.Context.getBaseElementType(T)) &&
      !hasLayout("input_attachment_index"))
    Diag(TypeLoc, diag::err_glsl_subpass_needs_index);

  // The memory qualifiers are of a buffer, of a shared array, of an image and
  // of a parameter; nonuniformEXT of an input or of a parameter.
  bool OfBuffer = hasStorage(GLSLStorageAttr::Buffer) ||
                  hasStorage(GLSLStorageAttr::Shared) || isImageType(T);
  for (const auto *A : attrsOf<GLSLMemoryAttr>(D)) {
    if (A->isNonuniform()) {
      if (!Storages.empty() && !hasStorage(GLSLStorageAttr::In))
        Diag(A->getLocation(), diag::err_glsl_nonuniform_in_only);
    } else if (!Local && !OfBuffer) {
      Diag(A->getLocation(), diag::err_glsl_memory_on_this_type);
    }
  }

    // The atomic counters of OpenGL: Vulkan has none, as the reference
  // compiler says where one is declared.
  if (const auto *Counter =
          SemaRef.Context.getBaseElementType(T)->getAsRecordDecl();
      Counter && Counter->getName() == "atomic_uint")
    Diag(TypeLoc, diag::err_glsl_atomic_uint);
  // An opaque type is in a uniform variable, which says its binding, or in a
  // parameter.
  else if (isOpaqueType(SemaRef.Context.getBaseElementType(T))) {
    // In a function, the storage is said of first, as the reference compiler
    // does.
    if (Local && Storages.empty())
      Diag(TypeLoc, diag::err_glsl_opaque_not_allowed) << T << V->getName();
    else if (!Local && !hasStorage(GLSLStorageAttr::Uniform))
      Diag(TypeLoc, diag::err_glsl_opaque_not_allowed) << T << V->getName();
    else if (!Local && !hasLayout("binding"))
      Diag(V->getLocation(), diag::err_glsl_binding_required);
  }

  // `const` is one storage beside the others, and one alone.
  if (!Local && T.isConstQualified() && !Storages.empty())
    Diag(Storages.front()->getLocation(), diag::err_glsl_too_many_storage)
        << nameOfStorage(storageOf(Storages.front()));

  // The interface block the variable is of.
  if (const auto *Record = T->getAsRecordDecl())
    if (Record->getAttr<GLSLStorageAttr>())
      checkBlock(S, const_cast<RecordDecl *>(Record));
}

void SemaGLSL::checkBlock(Scope *S, RecordDecl *Block) {
  SourceManager &SM = SemaRef.getSourceManager();
  if (SM.isInSystemHeader(Block->getLocation()))
    return;
  const auto *Storage = Block->getAttr<GLSLStorageAttr>();
  if (!Storage)
    return;
    const LangOptions &LangOpts = SemaRef.getLangOpts();
  LangOptions::GLSLShaderStage Stage = LangOpts.getGLSLStage();
  StringRef StageName = getGLSLShaderStageName(Stage);
  bool Tessellation = isTessellationStage(Stage);

  

  // The names of the built-in blocks, which a shader declares again but never
  // names anew.
  const Decl *Previous = Block->getPreviousDecl();
  if (Block->getName().starts_with("gl_") &&
      !(Previous && SM.isInSystemHeader(Previous->getLocation())))
    Diag(Block->getLocation(), diag::err_glsl_block_name)
        << Block->getName();

  // What is written on the block is written on the block, not on its members.
  for (const auto *A : attrsOf<GLSLInterpolationAttr>(Block))
    Diag(A->getLocation(), diag::err_glsl_interpolation_on_block);
  for (const auto *A : attrsOf<GLSLAuxiliaryAttr>(Block)) {
    if (A->isPatch() && !Tessellation)
      Diag(A->getLocation(), diag::err_glsl_not_in_stage)
          << "patch" << StageName;
    else
      Diag(A->getLocation(), diag::err_glsl_auxiliary_on_block)
          << nameOfQualifier(A);
  }
  for (const auto *A : attrsOf<GLSLInvariantAttr>(Block))
    Diag(A->getLocation(), diag::err_glsl_invariant_on_block);

  // A block of uniforms or of a buffer says its binding, and has no location;
  // an input is of every stage but the first, an output of every one but the
  // last two.
  SmallVector<LayoutIdentifier, 4> Layout;
  layoutIdentifiers(Block, Layout);
  checkLayout(Block);
  auto Found = llvm::find_if(Layout, [](const LayoutIdentifier &I) {
    return I.Name->isStr("location");
  });
  if (Storage->isUniform() || Storage->isBuffer()) {
    if (Found != Layout.end())
      Diag(Found->Loc, diag::err_glsl_location_on_block);
    if (!hasLayoutIdentifier(Block, "binding") &&
        !hasLayoutIdentifier(Block, "buffer_reference") &&
        !hasLayoutIdentifier(Block, "push_constant"))
      Diag(Block->getLocation(), diag::err_glsl_block_binding_required);
  } else {
    if (Storage->isIn() && Stage == LangOptions::GLSL_StageVertex)
      Diag(Storage->getLocation(), diag::err_glsl_block_not_in_stage)
          << 0 << StageName;
    if (Storage->isOut() && (Stage == LangOptions::GLSL_StageFragment ||
                             Stage == LangOptions::GLSL_StageCompute))
      Diag(Storage->getLocation(), diag::err_glsl_block_not_in_stage)
          << 1 << StageName;
  }

  // std430 is of a storage buffer: on uniforms it is of
  // GL_EXT_scalar_block_layout.
  if (Storage->isUniform() && hasLayoutIdentifier(Block, "std430") &&
      !SemaRef.getPreprocessor().isGLSLExtensionEnabled(
          GLSLExtension::EXT_scalar_block_layout))
    Diag(Block->getLocation(), diag::err_glsl_extension_not_requested)
        << "std430 requires the buffer storage qualifier"
        << "GL_EXT_scalar_block_layout";
  // An interface of Vulkan says the location of what goes through it: the
  // block, or every member.
  if ((Storage->isIn() || Storage->isOut()) &&
      !hasLayoutIdentifier(Block, "location"))
    for (const FieldDecl *F : Block->fields())
      if (F->getIdentifier() && !hasLayoutIdentifier(F, "location"))
        Diag(F->getLocation(), diag::err_glsl_location_required);

  // No sampler, image or atomic counter is in a block.
  for (const FieldDecl *F : Block->fields())
    if (isOpaqueType(F->getType()))
      Diag(F->getLocation(), diag::err_glsl_block_member_opaque)
          << F->getDeclName();
}

void SemaGLSL::checkLayout(const Decl *D) {
  SourceManager &SM = SemaRef.getSourceManager();
  if (SM.isInSystemHeader(D->getLocation()))
    return;
  LangOptions::GLSLShaderStage Stage = SemaRef.getLangOpts().getGLSLStage();
  StringRef StageName = getGLSLShaderStageName(Stage);
  SmallVector<LayoutIdentifier, 4> Layout;
  layoutIdentifiers(D, Layout);
  for (const LayoutIdentifier &I : Layout) {
    StringRef Name = I.Name->getName();
    bool TakesValue = false;
    if (!isLayoutIdentifier(Name, TakesValue) || (TakesValue && !I.Value)) {
      Diag(I.Loc, diag::err_glsl_layout_unknown) << Name;
      continue;
    }
    // What a stage alone has, and what it says of its value.
    bool Compute = Stage == LangOptions::GLSL_StageCompute;
    bool TessControl = Stage == LangOptions::GLSL_StageTessControl;
    bool TessEval = Stage == LangOptions::GLSL_StageTessEvaluation;
    bool Geometry = Stage == LangOptions::GLSL_StageGeometry;
    bool Fragment = Stage == LangOptions::GLSL_StageFragment;
    bool OfStage = true;
    if (Name.starts_with("local_size"))
      OfStage = Compute;
    else if (Name == "vertices")
      OfStage = TessControl;
    else if (Name == "max_vertices" || Name == "stream")
      OfStage = Geometry;
    else if (Name == "early_fragment_tests" || Name == "post_depth_coverage" ||
             Name == "depth_any" || Name == "depth_greater" ||
             Name == "depth_less" || Name == "depth_unchanged" ||
             Name == "origin_upper_left" || Name == "pixel_center_integer" ||
             Name.starts_with("blend_support_"))
      OfStage = Fragment;
    else if (Name == "invocations")
      OfStage = Geometry;
    else if (Name == "triangles")
      OfStage = Geometry || TessEval;
    else if (Name == "points" || Name == "lines" || Name == "line_strip" ||
             Name == "lines_adjacency" || Name == "triangle_strip" ||
             Name == "triangles_adjacency")
      OfStage = Geometry;
    else if (Name == "quads" || Name == "isolines" ||
             Name.ends_with("_spacing") || Name == "cw" || Name == "ccw")
      OfStage = TessEval;
    if (!OfStage)
      Diag(I.Loc, I.Value ? diag::err_glsl_layout_not_in_stage
                          : diag::err_glsl_layout_unknown)
          << Name << StageName;
    if (Name.starts_with("derivative_group"))
      DerivativeGroupLayout = true;
    // A location is of 3.30, or of GL_ARB_explicit_attrib_location. On the
    // sides of the pipeline that separate shaders made, an output of any
    // stage but the fragment one and an input of any stage but the vertex
    // one, it is of 4.10 or of GL_ARB_separate_shader_objects.
    if (Name == "location" && !SemaRef.getLangOpts().GLSLES) {
      const Decl *Owner = D;
      if (const auto *F = dyn_cast<FieldDecl>(D))
        Owner = F->getParent();
      bool In = false, Out = false;
      for (const auto *A : attrsOf<GLSLStorageAttr>(Owner)) {
        In = In || A->isIn();
        Out = Out || A->isOut();
      }
      const auto &PP = SemaRef.getPreprocessor();
      auto On = [&](GLSLExtension E) { return PP.isGLSLExtensionEnabled(E); };
      const LangOptions &LangOpts = SemaRef.getLangOpts();
      unsigned Version = static_cast<unsigned>(LangOpts.getGLSLVersion());
      bool Separate = (Out && Stage != LangOptions::GLSL_StageFragment) ||
                      (In && Stage != LangOptions::GLSL_StageVertex);
      bool Explicit =
          Version >= 330 || On(GLSLExtension::ARB_explicit_attrib_location);
      bool Joined = !Separate || Version >= 410 ||
                    On(GLSLExtension::ARB_separate_shader_objects);
      if (!Explicit || !Joined)
        Diag(I.Loc, diag::err_glsl_version_feature)
            << (Separate ? (Out ? "location qualifier on output"
                                : "location qualifier on input")
                         : "location");
    }
    // What a version has, before the extension that has it.
    const LangOptions &LangOpts = SemaRef.getLangOpts();
    if (!LangOpts.GLSLES)
      for (const auto &V : LAYOUT_VERSIONS)
        if (Name == V.Name &&
            static_cast<unsigned>(LangOpts.getGLSLVersion()) < V.Version &&
            !(V.Extension &&
              SemaRef.getPreprocessor().isGLSLExtensionEnabled(*V.Extension))) {
          Diag(I.Loc, diag::err_glsl_version_feature) << Name;
          break;
        }
    if (!I.Value)
      continue;
    std::optional<llvm::APSInt> Value =
        I.Value->getIntegerConstantExpr(SemaRef.Context);
    if (!Value)
      continue;
    // A value is not negative, and a size is at least one and not more than
    // the implementation has.
    if (isNonNegativeLayoutIdentifier(Name) && *Value < 0)
      Diag(I.Loc, diag::err_glsl_layout_negative);
    if (Name.starts_with("local_size")) {
      if (*Value < 1)
        Diag(I.Loc, diag::err_glsl_local_size_at_least_one) << Name;
      unsigned Most = Name == "local_size_z" ? 64 : 1024;
      if (*Value > Most)
        Diag(I.Loc, diag::err_glsl_local_size_too_large);
    }
    if (Name == "vertices")
      Vertices = Value->getZExtValue();
    // Below 4.20, what is of a compute shader is of GL_ARB_compute_shader.
    if (Compute && Name.starts_with("local_size") &&
        !SemaRef.getLangOpts().GLSLES &&
        SemaRef.getLangOpts().getGLSLVersion() < LangOptions::GLSL_420 &&
        !SemaRef.getPreprocessor().isGLSLExtensionEnabled(
            GLSLExtension::ARB_compute_shader))
      Diag(I.Loc, diag::err_glsl_extension_not_requested)
          << "compute shaders" << "GL_ARB_compute_shader";
  }
}

void SemaGLSL::checkPrecisionType(DeclSpec &DS, SourceLocation Loc,
                                  const ParsedAttributesView &Precision) {
  Declarator D(DS, ParsedAttributesView::none(), DeclaratorContext::TypeName);
  QualType T = SemaRef.GetTypeForDeclarator(D)->getType();
  if (T.isNull())
    return;
  ScalarRank R = rankOf(T);
  if (R != Float && R != Int && R != UInt && !isOpaqueType(T)) {
    // In the words of the reference compiler: the scalar itself.
    Diag(Loc, diag::err_glsl_precision_type) << "'" + basicWordOf(elementsAre(T)).str() + "'";
    return;
  }
  // What the statement says is the precision the type has by default.
  StringRef Word = "highp";
  for (const ParsedAttr &A : Precision) {
    StringRef Name = A.getAttrName()->getName();
    Word = Name == "mediump" ? "mediump" : Name == "lowp" ? "lowp" : "highp";
  }
  if (!isOpaqueType(T))
    DefaultPrecision[elementsAre(T.getCanonicalType())] = Word;
}

void SemaGLSL::checkTranslationUnit(Sema &S) {
  SourceManager &SM = S.getSourceManager();
  DeclContext *TU = S.Context.getTranslationUnitDecl();

  // What the layouts of the shader say: the primitives of its interfaces, and
  // the locations of its outputs, which two of them do not share.
  bool InPrimitive = false, OutPrimitive = false, MaxVertices = false,
       Vertices = false;
  llvm::DenseMap<int64_t, SourceLocation> Locations;
  for (Decl *D : TU->decls()) {
    if (SM.isInSystemHeader(D->getLocation()))
      continue;
    const auto *Storage = D->getAttr<GLSLStorageAttr>();
    bool In = Storage && Storage->isIn(), Out = Storage && Storage->isOut();
    SmallVector<LayoutIdentifier, 4> Layout;
    layoutIdentifiers(D, Layout);
    for (const LayoutIdentifier &I : Layout) {
      StringRef N = I.Name->getName();
      Vertices |= Out && N == "vertices";
      MaxVertices |= Out && N == "max_vertices";
      InPrimitive |= In && llvm::is_contained(INPUT_PRIMITIVES, N);
      OutPrimitive |= Out && llvm::is_contained(OUTPUT_PRIMITIVES, N);
      // A built-in declared again brings its own location.
      bool BuiltIn = isa_and_nonnull<VarDecl>(D) &&
                     cast<VarDecl>(D)->getName().starts_with("gl_");
      if (Out && N == "location" && I.Value && !BuiltIn)
        if (std::optional<llvm::APSInt> V =
                I.Value->getIntegerConstantExpr(S.Context)) {
          auto Inserted =
              Locations.try_emplace(V->getSExtValue(), D->getLocation());
          if (!Inserted.second)
            Diag(D->getLocation(), diag::err_glsl_location_overlap)
                << static_cast<unsigned>(V->getZExtValue());
        }
    }
  }
  // What a stage has to say, as the reference compiler says it when it does
  // not.
  LangOptions::GLSLShaderStage Stage = S.getLangOpts().getGLSLStage();
  unsigned Missing;
  switch (Stage) {
  case LangOptions::GLSL_StageTessControl:
    Missing = 3;
    break;
  case LangOptions::GLSL_StageTessEvaluation:
    Missing = 0;
    break;
  case LangOptions::GLSL_StageGeometry:
    if (!InPrimitive)
      Diag(SourceLocation(), diag::err_glsl_stage_layout) << 0;
    if (!OutPrimitive)
      Diag(SourceLocation(), diag::err_glsl_stage_layout) << 1;
    Missing = 2;
    break;
  default:
    return;
  }
  bool Has = Stage == LangOptions::GLSL_StageTessControl ? Vertices
             : Stage == LangOptions::GLSL_StageGeometry  ? MaxVertices
                                                         : InPrimitive;
  if (!Has)
    Diag(SourceLocation(), diag::err_glsl_stage_layout) << Missing;
}

// Whether every component of the value \p V, a vector or an array of them,
// is a texel offset the implementation has.
bool texelOffsetsInRange(const APValue &V) {
  if (V.isVector()) {
    for (unsigned I = 0, N = V.getVectorLength(); I != N; ++I)
      if (V.getVectorElt(I).getInt() < -8 || V.getVectorElt(I).getInt() > 7)
        return false;
    return true;
  }
  if (V.isArray())
    for (unsigned I = 0, N = V.getArraySize(); I != N; ++I)
      if (!texelOffsetsInRange(V.getArrayInitializedElt(I)))
        return false;
  return true;
}

bool SemaGLSL::checkBuiltinCall(FunctionDecl *F, ArrayRef<Expr *> Args,
                                SourceLocation Loc) {
  ASTContext &Context = SemaRef.Context;
  StringRef Name = F->getName();
  auto Enabled = [&](GLSLExtension E) {
    return SemaRef.getPreprocessor().isGLSLExtensionEnabled(E);
  };

  // The derivatives of a compute shader are of a layout that groups its
  // invocations.
  if (SemaRef.getLangOpts().getGLSLStage() == LangOptions::GLSL_StageCompute &&
      !DerivativeGroupLayout &&
      (Name.starts_with("dFd") || Name.starts_with("fwidth")))
    Diag(Loc, diag::err_glsl_derivative_layout) << Name;

  // A writeonly image is not read, and a readonly one is not written.
  if (!Args.empty() && isImageType(Args[0]->getType())) {
    SmallVector<const Decl *, 4> Decls;
    qualifierDeclsOf(Args[0], Decls);
    auto Has = [&](bool Write) {
      return llvm::any_of(Decls, [&](const Decl *D) {
        return llvm::any_of(attrsOf<GLSLMemoryAttr>(D), [&](const auto *A) {
          return Write ? A->isWriteonly() : A->isReadonly();
        });
      });
    };
    bool Writes =
        Name.starts_with("imageStore") || Name.starts_with("imageAtomic");
    if ((Writes && Has(false)) || (Name == "imageLoad" && Has(true)))
      Diag(Loc, diag::err_glsl_memory_qualifier)
          << (Writes ? "readonly" : "writeonly");
  }

  // The samplerless texture functions, mix of integers, and fma of floats
  // below 4.00 are of an extension.
  bool Samplerless = llvm::is_contained({"textureSize", "textureQueryLevels",
                                         "textureQuerySamples", "texelFetch",
                                         "texelFetchOffset"},
                                        Name);
  bool IntegerMix = Name == "mix" && Args.size() >= 2 &&
                    (isIntegerRank(rankOf(elementsAre(Args[0]->getType()))) ||
                     isIntegerRank(rankOf(elementsAre(Args[1]->getType()))));
  const LangOptions &LangOpts = SemaRef.getLangOpts();
  bool OldFma = Name == "fma" && !Args.empty() && !LangOpts.GLSLES &&
                LangOpts.getGLSLVersion() < LangOptions::GLSL_400 &&
                rankOf(elementsAre(Args[0]->getType())) == Float;
  if (Samplerless && !Args.empty())
    if (const auto *R = Args[0]->getType()->getAsRecordDecl();
        R && R->getName().contains("texture") &&
        !Enabled(GLSLExtension::EXT_samplerless_texture_functions))
      Diag(Loc, diag::err_glsl_extension_not_requested)
          << Name << "GL_EXT_samplerless_texture_functions";
  if (IntegerMix && !Enabled(GLSLExtension::EXT_shader_integer_mix))
    Diag(Loc, diag::err_glsl_extension_not_requested)
        << "mix" << "GL_EXT_shader_integer_mix";
  if (OldFma && !Enabled(GLSLExtension::ARB_gpu_shader5) &&
      !Enabled(GLSLExtension::NV_gpu_shader5))
    Diag(Loc, diag::err_glsl_extension_not_requested)
        << "fma" << "GL_ARB_gpu_shader5 or GL_NV_gpu_shader5";

  // The first argument of the interpolate functions is an input, or what is
  // reached through one.
  if (Name.starts_with("interpolateAt") && !Args.empty()) {
    const Expr *E = Args[0];
    while (true) {
      E = E->IgnoreParenCasts();
      if (const auto *M = dyn_cast<MemberExpr>(E)) {
        E = M->getBase();
        continue;
      }
      if (const auto *S = dyn_cast<ArraySubscriptExpr>(E)) {
        E = S->getBase();
        continue;
      }
      if (const auto *W = dyn_cast<ExtVectorElementExpr>(E)) {
        E = W->getBase();
        continue;
      }
      break;
    }
    const auto *Ref = dyn_cast<DeclRefExpr>(E);
    const auto *V = Ref ? dyn_cast<VarDecl>(Ref->getDecl()) : nullptr;
    const auto *Storage = V ? V->getAttr<GLSLStorageAttr>() : nullptr;
    bool Interpolant =
        V && ((Storage && Storage->isIn()) ||
              SemaRef.getSourceManager().isInSystemHeader(V->getLocation()));
    if (!Interpolant)
      Diag(Args[0]->getBeginLoc(), diag::err_glsl_interpolant) << Name;
  }

  // The texel offset of the texture functions is the last argument that is a
  // vector of integers, or an array of them: a constant in the range the
  // implementation has, unless the extension lets it be one of the run time.
  bool OfOffsets = Name == "textureGatherOffsets";
  if (Name != "textureOffset" && Name != "texelFetchOffset" &&
      Name != "textureGatherOffset" && !OfOffsets)
    return false;
  auto IsOffset = [](QualType T) {
    T = T->getCanonicalTypeUnqualified();
    if (const auto *A = T->getAsArrayTypeUnsafe())
      T = A->getElementType();
    const auto *V = T->getAs<VectorType>();
    return V && V->getElementType()->isIntegerType();
  };
  const Expr *Offset = nullptr;
  for (const Expr *A : Args)
    if (IsOffset(A->getType()))
      Offset = A;
  if (!Offset)
    return false;
  // The offsets are a constant, or the const array that names them, whose
  // initializer is their value.
  Expr::EvalResult Result;
  const APValue *OfVariable = nullptr;
  if (const auto *Ref = dyn_cast<DeclRefExpr>(Offset->IgnoreParenCasts()))
    if (const auto *V = dyn_cast<VarDecl>(Ref->getDecl());
        V && V->getType().isConstQualified())
      OfVariable = V->evaluateValue();
  bool Constant =
      !Offset->isTypeDependent() &&
      (OfVariable || (Offset->EvaluateAsConstantExpr(Result, Context) &&
                      (Result.Val.isVector() || Result.Val.isArray())));
  if (SemaRef.getPreprocessor().isGLSLExtensionEnabled(
          GLSLExtension::EXT_texture_offset_non_const))
    return false;
  if (!Constant)
    Diag(Offset->getBeginLoc(), diag::err_glsl_texel_offset_constant)
        << OfOffsets;
  else if (!texelOffsetsInRange(OfVariable ? *OfVariable : Result.Val))
    Diag(Offset->getBeginLoc(), diag::err_glsl_texel_offset_range);
  return false;
}

// Whether the expression \p Item stands for a value of \p T, an array, a
// vector, a matrix or a structure: the same type, or a vector or a matrix of
// the same shape whose components convert.
bool itemFitsType(ASTContext &Context, const Expr *Item, QualType T) {
  QualType From = Item->getType().getUnqualifiedType();
  T = T.getUnqualifiedType();
  if (Context.hasSameUnqualifiedType(From, T))
    return true;
  if (!isVectorOrMatrix(T) || !isVectorOrMatrix(From) || !sameShape(From, T))
    return false;
  return convertsTo(rankOf(elementsAre(From)), rankOf(elementsAre(T)));
}

// The components of \p Item, read, in the order of the vector: a scalar as it
// is, a vector one per element.
void appendComponents(Sema &S, Expr *Item, SmallVectorImpl<Expr *> &To) {
  const auto *V = Item->getType()->getAs<VectorType>();
  if (!V || V->getNumElements() == 1) {
    To.push_back(Item);
    return;
  }
  if (!Item->isPRValue())
    Item = S.ImpCastExprToType(Item, Item->getType(), CK_LValueToRValue,
                               VK_PRValue)
               .get();
  static constexpr StringRef Names = "xyzw";
  ASTContext &Context = S.Context;
  for (unsigned I = 0, N = V->getNumElements(); I != N && I != 4; ++I)
    To.push_back(new (Context) ExtVectorElementExpr(
        V->getElementType(), VK_PRValue, Item,
        *S.getPreprocessor().getIdentifierInfo(Names.substr(I, 1)),
        Item->getBeginLoc()));
}

bool SemaGLSL::checkInitList(QualType T, const InitListExpr *List,
                             unsigned Param, bool Const, InitListExpr *&Read) {
  ASTContext &Context = SemaRef.Context;
  Read = nullptr;
  unsigned Count = List->getNumInits();
  SourceLocation LBrace = List->getLBraceLoc();
  if (Count == 0) {
    Diag(LBrace, diag::err_glsl_empty_initializer);
    return true;
  }
  // What is said where the count is wrong: of the item of the list around it,
  // of what is const, or of the initializer itself.
  auto WrongCount = [&](QualType Written, QualType Wanted) {
        // The types are said as the reference compiler names them: what is
    // written is a constant, what it initializes a temporary.
    std::string From = typeString(Written, true, "const"), To = typeString(Wanted);
    if (Param)
      Diag(LBrace, diag::err_glsl_ctor_argument) << Param << From << To;
    else if (Const)
      Diag(LBrace, diag::err_glsl_const_initializer);
    else
      Diag(LBrace, diag::err_glsl_cannot_convert) << "=" << From << To;
  };

  // One item per element or per member: a list where the type has them in
  // turn, or an expression that is of the type. Where a list around the items
  // reads another way, the list is built again with what was read.
  auto CheckItems = [&](ArrayRef<QualType> Types) {
    bool Bad = false, Changed = false;
    SmallVector<Expr *, 8> Items;
    for (unsigned I = 0; I != Count; ++I) {
      const Expr *Item = List->getInit(I);
      if (auto *Inner = dyn_cast<InitListExpr>(Item->IgnoreParenCasts());
          Inner && isWrittenList(Inner)) {
        InitListExpr *ReadIn = nullptr;
        if (I < Types.size())
          Bad = checkInitList(Types[I], Inner, I + 1, false, ReadIn) || Bad;
        Changed = Changed || ReadIn != nullptr;
        Items.push_back(ReadIn ? ReadIn : const_cast<Expr *>(Item));
        continue;
      }
      if (I < Types.size()) {
        QualType Element = Types[I];
        if (Element->isArrayType() || isVectorOrMatrix(Element) ||
            Element->getAsRecordDecl())
          if (!itemFitsType(Context, Item, Element)) {
            Diag(Item->getBeginLoc(), diag::err_glsl_ctor_argument)
                << (I + 1) << typeString(Item) << typeString(Element)
                << Item->getSourceRange();
            Bad = true;
          }
      }
      Items.push_back(const_cast<Expr *>(Item));
    }
    if (Changed) {
      Read = new (Context)
          InitListExpr(Context, LBrace, Items, List->getRBraceLoc(), false);
      Read->setType(Context.VoidTy);
    }
    return Bad;
  };

  // An array has an item per element; one without a size takes it from them.
  if (T->isArrayType()) {
    QualType Element = Context.getAsArrayType(T)->getElementType();
    SmallVector<QualType, 8> Types(Count, Element);
    bool Bad = CheckItems(Types);
    const auto *Array = Context.getAsConstantArrayType(T);
    if (!Bad && Array && Count != Array->getSize().getZExtValue()) {
      WrongCount(Context.getConstantArrayType(
                     Element, llvm::APInt(32, Count), Array->getSizeExpr(),
                     Array->getSizeModifier(),
                     Array->getIndexTypeCVRQualifiers()),
                 T);
      Bad = true;
    }
    return Bad;
  }

  // A structure has an item per member.
  if (const auto *Record = T->getAsRecordDecl()) {
    if (!Record->isCompleteDefinition() || isOpaqueType(T))
      return false;
    SmallVector<QualType, 8> Types;
    for (const FieldDecl *F : Record->fields())
      Types.push_back(F->getType());
    bool Bad = CheckItems(Types);
    if (!Bad && Count != Types.size()) {
      Diag(LBrace, diag::err_glsl_struct_members);
      Bad = true;
    }
    return Bad;
  }

  // The scalar an item gives, where it gives one: a scalar, or a list of one.
  auto ComponentOf = [this](const Expr *Item) -> const Expr * {
    Item = Item->IgnoreParenCasts();
    if (const auto *Inner = dyn_cast<InitListExpr>(Item)) {
      if (Inner->getNumInits() != 1 || !isWrittenList(Inner))
        return nullptr;
      Item = Inner->getInit(0)->IgnoreParenCasts();
    }
    return Item->getType()->isScalarType() ? Item : nullptr;
  };

  // A vector is filled exactly, by scalars.
  if (const auto *V = T->getAs<VectorType>()) {
    unsigned Total = 0;
    for (unsigned I = 0; I != Count; ++I)
      Total += ComponentOf(List->getInit(I)) != nullptr;
    if (Total != Count || Total != V->getNumElements()) {
      Diag(LBrace, diag::err_glsl_vector_size) << T.getAsString();
      return true;
    }
    return false;
  }

  // A matrix has an item per column: a list of as many scalars as there are
  // rows, or a vector of as many, or a scalar that is each of them. clang
  // reads the columns as one list. The typedef names a matrix as GLSL does,
  // by its columns and its rows, which are the rows and the columns of clang.
  if (const auto *M = T->getAs<ConstantMatrixType>()) {
    unsigned Columns = M->getNumRows(), Rows = M->getNumColumns();
    SmallVector<Expr *, 8> Flattened;
    bool Bad = false;
    for (unsigned I = 0, N = std::min(Count, Columns); I != N; ++I) {
      const Expr *Item = List->getInit(I)->IgnoreParenCasts();
      if (const auto *Inner = dyn_cast<InitListExpr>(Item);
          Inner && isWrittenList(Inner)) {
        bool Fits = Inner->getNumInits() == Rows;
        for (unsigned J = 0, K = Inner->getNumInits(); J != K; ++J) {
          const Expr *Component = ComponentOf(Inner->getInit(J));
          Fits = Fits && Component != nullptr;
          if (Component)
            Flattened.push_back(const_cast<Expr *>(Component));
        }
        if (!Fits) {
          Diag(Inner->getLBraceLoc(), diag::err_glsl_vector_size)
              << T.getAsString();
          Bad = true;
        }
        continue;
      }
      const auto *V = Item->getType()->getAs<VectorType>();
      if (V && V->getNumElements() == Rows) {
        appendComponents(SemaRef, const_cast<Expr *>(Item), Flattened);
        continue;
      }
      if (Item->getType()->isScalarType()) {
        // The scalar for each of the rows; the copies are their own nodes.
        Flattened.push_back(const_cast<Expr *>(Item));
        for (unsigned R = 1; R != Rows; ++R)
          Flattened.push_back(
              new (Context) ParenExpr(Item->getBeginLoc(), Item->getBeginLoc(),
                                      const_cast<Expr *>(Item)));
        continue;
      }
      Bad = true;
    }
    if (Bad || Count != Columns) {
      if (Count != Columns)
        Diag(LBrace, diag::err_glsl_matrix_columns) << T.getAsString();
      return true;
    }
    Read = new (Context)
        InitListExpr(Context, LBrace, Flattened, List->getRBraceLoc(), false);
    Read->setType(Context.VoidTy);
    return false;
  }

  // Nothing else takes a list.
  Diag(LBrace, diag::err_glsl_unexpected_list) << T.getUnqualifiedType();
  return true;
}

void SemaGLSL::noteBlockInstance(const VarDecl *V, const RecordDecl *Block,
                                 SourceLocation Declaration) {
  LastBlockInstance = V;
  InstancesOfLastBlock =
      LastBlockOfInstance == Block && DeclarationOfLastBlock == Declaration
          ? InstancesOfLastBlock + 1
          : 1;
  LastBlockOfInstance = Block;
  DeclarationOfLastBlock = Declaration;
}

bool SemaGLSL::isWrittenList(const InitListExpr *List) const {
  SourceLocation Brace = List->getLBraceLoc();
  if (Brace.isInvalid() || !Brace.isFileID())
    return false;
  const char *Text = SemaRef.getSourceManager().getCharacterData(Brace);
  return Text && *Text == '{';
}

Expr *SemaGLSL::checkInitializer(const VarDecl *V, Expr *Init) {
  SourceManager &SM = SemaRef.getSourceManager();
  if (SM.isInSystemHeader(V->getLocation()))
    return Init;
  QualType T = V->getType();
  // The instance of a block has no initializer.
  if (const auto *Record =
          SemaRef.Context.getBaseElementType(T)->getAsRecordDecl())
    if (Record->getAttr<GLSLStorageAttr>() && !isReferenceBlock(Record)) {
      Diag(Init->getBeginLoc(), diag::err_glsl_syntax_equal);
      return Init;
    }
    const auto *List = dyn_cast<InitListExpr>(Init->IgnoreParenCasts());
  if (!List || !isWrittenList(List)) {
    // What initializes is converted as GLSL converts, and where it is not
    // that is said once, as the reference compiler says it: the stock rule
    // would read its own conversion and say it again.
    // An array of no size takes the size of what initializes it, by the stock rule.
    const QualType From = Init->getType();
    ImplicitConversionKind Conversion;
    if (!From->containsErrors() && !T->containsErrors() && !From->isDependentType() &&
        !SemaRef.Context.getAsIncompleteArrayType(T) &&
        !SemaRef.Context.hasSameUnqualifiedType(From, T) &&
        !isImplicitConversion(From, T, Conversion)) {
      Diag(V->getLocation(), diag::err_glsl_convert)
          << "=" << typeString(Init) << typeString(V);
      return SemaRef.CreateRecoveryExpr(Init->getBeginLoc(), Init->getEndLoc(), {Init}).get();
    }
    return Init;
  }
  InitListExpr *Read = nullptr;
  checkInitList(T, List, 0, T.isConstQualified(), Read);
  return Read ? Read : Init;
}

void SemaGLSL::checkFunctionDeclarator(Sema &S, FunctionDecl *FD) {
  if (S.getSourceManager().isInSystemHeader(FD->getLocation()))
    return;
  // A structure of GLSL has no member functions, and no constructor of its
  // own: it is made by the rule of its members.
  if (FD->getDeclContext()->isRecord() && !FD->isImplicit())
    Diag(FD->getLocation(), diag::err_glsl_structure_member_function)
        << FD->getName();
  // No sampler or image comes back from a function.
  if (isOpaqueType(FD->getReturnType()) && !FD->isImplicit())
    Diag(FD->getBeginLoc(), diag::err_glsl_opaque_return);
  // `main` is the entry point: it takes nothing and returns nothing.
  if (!FD->getDeclContext()->isTranslationUnit() || FD->getName() != "main")
    return;
  if (FD->getNumParams() != 0)
    Diag(FD->getLocation(), diag::err_glsl_main_parameters);
  QualType R = FD->getReturnType();
  if (!R->isVoidType())
    Diag(FD->getBeginLoc(), diag::err_glsl_main_returns) << R;
}

void SemaGLSL::checkFunctionBody(Sema &S, FunctionDecl *FD, Stmt *Body) {
  SourceManager &SM = S.getSourceManager();
  if (SM.isInSystemHeader(FD->getLocation()))
    return;
  // A function has not the name of a built-in with parameters of the same
  // types: clang reads that as the built-in declared again, whose first
  // declaration is the built-in header's.
  if (const FunctionDecl *First = FD->getFirstDecl();
      First != FD && FD->getNumParams() != 0 &&
      SM.isInSystemHeader(First->getLocation())) {
    // The precision written on the first parameter, or the one its type has
    // where none is.
    StringRef Precision = "highp";
    if (const auto *A = FD->getParamDecl(0)->getAttr<GLSLPrecisionAttr>())
      Precision = A->isLowp() ? "lowp" : A->isMediump() ? "mediump" : "highp";
    Diag(FD->getLocation(), diag::err_glsl_overload_precision)
        << Precision << 1;
  }

  // What a body does that is looked for: it returns a value, and it calls the
  // functions of the shader.
  auto Walk = [&](Stmt *Root, SmallVectorImpl<const FunctionDecl *> &Callees) {
    bool Returns = false;
    SmallVector<Stmt *, 32> Stack;
    Stack.push_back(Root);
    while (!Stack.empty()) {
      Stmt *X = Stack.pop_back_val();
      if (!X)
        continue;
      if (const auto *R = dyn_cast<ReturnStmt>(X))
        Returns |= R->getRetValue() != nullptr;
      if (const auto *Call = dyn_cast<CallExpr>(X))
        if (const auto *Callee = Call->getDirectCallee())
          if (!SM.isInSystemHeader(Callee->getLocation()))
            Callees.push_back(Callee);
      for (Stmt *C : X->children())
        Stack.push_back(C);
    }
    return Returns;
  };

  // One that is not void returns a value somewhere in its body.
  SmallVector<const FunctionDecl *, 8> Callees;
  bool Returns = Walk(Body, Callees);
  if (!FD->getReturnType()->isVoidType() && !Returns)
    Diag(FD->getLocation(), diag::err_glsl_function_no_return)
        << FD->getName();

  // And one that reaches itself by its calls, through the functions defined
  // before it, recurses: a shader has no stack.
  llvm::SmallPtrSet<const FunctionDecl *, 16> Visited;
  while (!Callees.empty()) {
    const FunctionDecl *F = Callees.pop_back_val();
    if (F->getCanonicalDecl() == FD->getCanonicalDecl()) {
      Diag(FD->getLocation(), diag::err_glsl_recursion);
      Diag(FD->getLocation(), diag::note_glsl_recursion)
          << F->getName() << FD->getName();
      break;
    }
    if (!F->hasBody() || !Visited.insert(F).second)
      continue;
    Walk(F->getBody(), Callees);
  }
}
