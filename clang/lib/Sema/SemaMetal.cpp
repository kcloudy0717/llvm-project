//===- SemaMetal.cpp - Semantic Analysis for Metal constructs -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
// The semantic analysis of what the headers of Metal need from the compiler.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaMetal.h"

#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Type.h"
#include "clang/Basic/AddressSpaces.h"
#include "clang/Basic/BuiltinTraits.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Basic/Specifiers.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/Sema.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSwitch.h"
#include <optional>
#include <utility>

using namespace clang;

namespace {

enum class RuleKind {
  Arg,     // The type of an argument.
  Pointed, // The type an argument points to.
  Elem,    // The element type of an argument.
  Unsig,   // The unsigned counterpart of the element type of an argument.
  Vector,  // A type, or a vector of it with as many elements as an argument.
  Fixed,   // A type the rule names.
  Void,    // No result.
};

/// A rule, and for Fixed and Vector the type it names.
struct RuleForm {
  RuleKind Kind;
  unsigned Argument;
  llvm::StringLiteral Type;
};

/// The rule of a builtin of Metal and the number of arguments its calls take:
/// from MinArgs up to MaxArgs, or from MinArgs up when MaxArgs is -1.
struct Rule {
  RuleForm Form;
  int MinArgs;
  int MaxArgs;
};

#define ARG(K)                                                                 \
  RuleForm { RuleKind::Arg, K, llvm::StringLiteral("") }
#define POINTED(K)                                                             \
  RuleForm { RuleKind::Pointed, K, llvm::StringLiteral("") }
#define ELEM(K)                                                                \
  RuleForm { RuleKind::Elem, K, llvm::StringLiteral("") }
#define UNSIG(K)                                                               \
  RuleForm { RuleKind::Unsig, K, llvm::StringLiteral("") }
#define VECTOR(K, T)                                                           \
  RuleForm { RuleKind::Vector, K, #T }
#define FIXED(...)                                                             \
  RuleForm { RuleKind::Fixed, 0, #__VA_ARGS__ }
#define VOID                                                                   \
  RuleForm { RuleKind::Void, 0, llvm::StringLiteral("") }
// A rule may hold a comma of its own, VECTOR(0, int), so the rest is one list.
#define METAL_BUILTIN(ID, ...)                                                 \
  case Builtin::ID:                                                            \
    return Rule{__VA_ARGS__};

/// The rule of a builtin function of Metal, and none for any other builtin.
std::optional<Rule> ruleOf(unsigned BuiltinID) {
  switch (BuiltinID) {
#define GET_METAL_TYPE_RULES
#include "clang/Basic/Builtins.inc"
  default:
    return std::nullopt;
  }
}

#undef METAL_BUILTIN
#undef VOID
#undef FIXED
#undef VECTOR
#undef UNSIG
#undef ELEM
#undef POINTED
#undef ARG

/// The type as the type checker sees it: no sugar, no qualifiers on it.
QualType plain(QualType T) {
  return T.getCanonicalType().getLocalUnqualifiedType();
}

bool isOneOf(QualType T, ArrayRef<QualType> Types) {
  return llvm::is_contained(Types, plain(T));
}

/// The scalar a type is made of and how many of them there are: a vector has
/// its elements, anything else is one of itself.
std::pair<QualType, unsigned> elements(QualType T) {
  if (const auto *V = T->getAs<VectorType>())
    return {V->getElementType(), V->getNumElements()};
  return {T, 1};
}

/// Whether the type is one of the scalars, or a vector of a number of them
/// among the counts.
bool isScalarOrVectorOf(ASTContext &C, QualType T, ArrayRef<QualType> Scalars,
                        ArrayRef<unsigned> Counts) {
  auto [Scalar, Count] = elements(plain(T));
  return llvm::is_contained(Counts, Count) && isOneOf(Scalar, Scalars);
}

/// The scalars a pixel or the attribute of a vertex is made of: every integer
/// and floating-point type of Metal up to 32 bits.
SmallVector<QualType, 9> smallScalars(ASTContext &C) {
  return {C.BoolTy,        C.CharTy,          C.UnsignedCharTy,
          C.ShortTy,       C.UnsignedShortTy, C.IntTy,
          C.UnsignedIntTy, C.HalfTy,          C.FloatTy};
}

/// The scalars the data of an imageblock with an explicit layout is made of:
/// the small ones and the 64-bit integers.
SmallVector<QualType, 11> layoutScalars(ASTContext &C) {
  SmallVector<QualType, 11> Scalars = smallScalars(C);
  Scalars.push_back(C.LongTy);
  Scalars.push_back(C.UnsignedLongTy);
  return Scalars;
}

/// The channels of a texture with color data.
SmallVector<QualType, 7> colorChannels(ASTContext &C) {
  return {C.ShortTy,        C.UnsignedShortTy, C.IntTy,  C.UnsignedIntTy,
          C.UnsignedLongTy, C.HalfTy,          C.FloatTy};
}

/// Whether the type is written as a packed vector: a vector of the attribute
/// `packed_vector_type`, which has no padding after its last elements.
bool isPackedVector(QualType T) {
  const auto *V = T->getAs<ExtVectorType>();
  return V && V->isPacked();
}

/// Whether the type is one the predefines make for the handles of the
/// runtime: the enumerations named `__metal_*_t`. They stand for a texture, a
/// sampler, an imageblock and the other objects a shader can't take apart.
bool isHandle(QualType T) {
  const auto *E = plain(T)->getAs<EnumType>();
  if (!E || !E->getDecl()->getDeclContext()->isTranslationUnit())
    return false;
  llvm::StringRef Name = E->getDecl()->getName();
  return Name.starts_with("__metal_") && Name.ends_with("_t");
}

/// Whether the declaration is in the namespace that has the names given, the
/// innermost last, and that is in the translation unit.
bool isInNamespace(const NamedDecl *D, ArrayRef<llvm::StringRef> Namespaces) {
  const DeclContext *Context = D->getDeclContext();
  for (llvm::StringRef Name : llvm::reverse(Namespaces)) {
    if (!Context->isNamespace() ||
        cast<NamespaceDecl>(Context)->getName() != Name)
      return false;
    Context = Context->getParent();
  }
  return Context->isTranslationUnit();
}

/// Whether the type is the record the standard library of Metal declares in
/// its namespace under the name.
bool isMetalRecord(QualType T, llvm::StringLiteral Name) {
  const auto *RD = plain(T)->getAsRecordDecl();
  return RD && RD->getIdentifier() && RD->getName() == Name &&
         isInNamespace(RD, {"metal"});
}

/// Whether the type is a texture, a sampler or an imageblock: a handle the
/// runtime hands out, wrapped in the type of the standard library.
bool isTextureOrSampler(ASTContext &C, QualType T) {
  return isMetalRecord(T, "texture") || isMetalRecord(T, "depth2d") ||
         isMetalRecord(T, "depth2d_ms") ||
         isMetalRecord(T, "depth2d_ms_array") ||
         isMetalRecord(T, "depthcube") || isMetalRecord(T, "depthcube_array") ||
         isMetalRecord(T, "sampler") || isMetalRecord(T, "imageblock");
}

/// Whether the type is the atomic of the standard library.
bool isAtomic(QualType T) {
  const auto *RD = plain(T)->getAsRecordDecl();
  return RD && RD->getIdentifier() && RD->getName() == "_atomic" &&
         isInNamespace(RD, {"metal"});
}

/// Whether the type is the atomic of the standard library over one of the
/// scalars.
bool isAtomicOf(ASTContext &C, QualType T, ArrayRef<QualType> Scalars) {
  const auto *RD = plain(T)->getAsRecordDecl();
  if (!RD || !RD->getIdentifier() || RD->getName() != "_atomic" ||
      !isInNamespace(RD, {"metal"}))
    return false;
  const auto *S = dyn_cast<ClassTemplateSpecializationDecl>(RD);
  return S && S->getTemplateArgs().size() == 1 &&
         isOneOf(S->getTemplateArgs()[0].getAsType(), Scalars);
}

/// Whether a pointer or a reference is in an address space a buffer lives in.
bool isInBufferAddressSpace(QualType T) {
  LangAS AS = T.getAddressSpace();
  return AS == LangAS::metal_device || AS == LangAS::metal_device_coherent ||
         AS == LangAS::metal_system_coherent || AS == LangAS::metal_constant;
}

/// The type an argument of a pointer type points to, with its arrays taken
/// off.
QualType pointed(QualType T) {
  QualType Pointee = plain(T->getPointeeType());
  while (const auto *A = Pointee->getAsArrayTypeUnsafe())
    Pointee = plain(A->getElementType());
  return Pointee;
}

/// Whether the type is a pointer or a reference that a buffer can be bound
/// to: one in the device or the constant address space, to a value that is
/// no pointer and no function.
bool isBuffer(QualType T) {
  T = T.getCanonicalType();
  if (!(T->isPointerType() || T->isReferenceType()) ||
      !isInBufferAddressSpace(T))
    return false;
  QualType Pointee = pointed(T);
  return !Pointee->isPointerType() && !Pointee->isReferenceType() &&
         !Pointee->isFunctionType();
}

/// Whether a buffer can hold a value of the type: a scalar that is no handle
/// of the runtime, an array or a structure whose members a buffer can hold,
/// or a pointer or a reference in the address space of a buffer to a value
/// that is none of those.
bool isBufferPointee(ASTContext &C, QualType T) {
  T = plain(T);
  if (T->isPointerType() || T->isReferenceType()) {
    if (!isInBufferAddressSpace(T))
      return false;
    QualType Pointee = plain(T->getPointeeType());
    return !Pointee->isPointerType() && !Pointee->isReferenceType() &&
           !Pointee->isFunctionType() && !isTextureOrSampler(C, Pointee);
  }
  if (isHandle(T) || T->isFunctionType())
    return false;
  if (const auto *A = T->getAsArrayTypeUnsafe())
    return isBufferPointee(C, A->getElementType());
  if (const auto *RD = T->getAsRecordDecl())
    // The members of the bases belong to the base, which the buffer holds by
    // its own declaration.
    return llvm::all_of(RD->fields(), [&](const FieldDecl *F) {
      return isBufferPointee(C, F->getType());
    });
  return true;
}

/// Whether the field has the attribute of Metal with the name.
bool hasMetalAttribute(const FieldDecl *F, llvm::StringLiteral Name) {
  for (const auto *A : F->attrs())
    if (const auto *M = dyn_cast<MetalAttributeAttr>(A))
      if (M->getAttrName() && M->getAttrName()->getName() == Name)
        return true;
  return false;
}

/// Whether a member of a structure of an imageblock with an explicit layout
/// can have the type: a scalar, a vector or a matrix of the layout's scalars,
/// an array of them, or a structure of them with members.
bool isExplicitLayoutMember(ASTContext &C, QualType T) {
  T = plain(T);
  if (T->isMatrixType())
    return isOneOf(T->castAs<MatrixType>()->getElementType(), layoutScalars(C));
  if (isScalarOrVectorOf(C, T, layoutScalars(C), {1, 2, 3, 4, 8, 16}))
    return true;
  if (const auto *A = T->getAsArrayTypeUnsafe())
    return isExplicitLayoutMember(C, A->getElementType());
  if (const auto *RD = T->getAsRecordDecl())
    return RD->isStruct() && !RD->field_empty() && !isAtomic(T) &&
           llvm::all_of(RD->fields(), [&](const FieldDecl *F) {
             return isExplicitLayoutMember(C, F->getType());
           });
  return false;
}

/// Whether the field is one of a structure of an imageblock with an explicit
/// layout: one without a color attachment, of a type the layout takes, or
/// with a location for the attributes of a vertex.
bool isExplicitLayoutField(ASTContext &C, const FieldDecl *F) {
  QualType T = plain(F->getType());
  if (hasMetalAttribute(F, "attribute")) {
    return !isPackedVector(F->getType()) &&
           isScalarOrVectorOf(C, pointed(F->getType()), smallScalars(C),
                              {1, 2, 3, 4});
  }
  // A color attachment makes the layout the runtime's, unless it is on an
  // array.
  if (hasMetalAttribute(F, "color") && !T->isArrayType())
    return false;
  return isExplicitLayoutMember(C, T);
}

/// Whether a field of the vertices or the primitives of a mesh can have the
/// type: a scalar or a vector of the small types, an atomic of one of them,
/// or a structure whose fields all can.
bool isMeshField(ASTContext &C, QualType T, unsigned Depth) {
  T = plain(T);
  if (isPackedVector(T))
    return false;
  if (isAtomicOf(C, T, {C.IntTy, C.UnsignedIntTy, C.FloatTy, C.HalfTy}))
    return true;
  if (isScalarOrVectorOf(C, T, smallScalars(C), {1, 2, 3, 4}))
    return true;
  const auto *RD = T->getAsRecordDecl();
  return Depth < 8 && RD && RD->isStruct() &&
         llvm::all_of(
             RD->fields(),
             [&](const FieldDecl *F) {
               return isMeshField(C, F->getType(), Depth + 1);
             });
}

/// Whether the type is a structure whose every field can be one of the
/// vertices or the primitives of a mesh.
bool isMeshStruct(ASTContext &C, QualType T) {
  const auto *RD = plain(T)->getAsRecordDecl();
  return RD && RD->isStruct() &&
         llvm::all_of(RD->fields(), [&](const FieldDecl *F) {
           return isMeshField(C, F->getType(), 1);
         });
}

/// Whether the type is a structure of the control points of a patch: every
/// field has a location for the attributes of a vertex, and is a scalar or a
/// vector of the small types or a structure.
bool isPatchControlPointStruct(ASTContext &C, QualType T) {
  const auto *RD = plain(T)->getAsRecordDecl();
  return RD && RD->isStruct() &&
         llvm::all_of(RD->fields(), [&](const FieldDecl *F) {
           if (!hasMetalAttribute(F, "attribute"))
             return false;
           if (plain(F->getType())->getAsRecordDecl())
             return true;
           return !isPackedVector(F->getType()) &&
                  isScalarOrVectorOf(C, F->getType(), smallScalars(C),
                                     {1, 2, 3, 4});
         });
}

/// Whether the type is a structure of an imageblock whose layout the runtime
/// computes: every field is a color attachment of a type the layout takes.
bool isImplicitLayoutImageblockStruct(ASTContext &C, QualType T) {
  const auto *RD = plain(T)->getAsRecordDecl();
  return RD && RD->isStruct() && !RD->field_empty() &&
         llvm::all_of(RD->fields(), [&](const FieldDecl *F) {
           return hasMetalAttribute(F, "color") &&
                  isScalarOrVectorOf(C, F->getType(),
                                     {C.ShortTy, C.UnsignedShortTy, C.IntTy,
                                      C.UnsignedIntTy, C.HalfTy, C.FloatTy},
                                     {1, 2, 3, 4});
         });
}

/// Whether the type is a structure of an imageblock with an explicit layout.
bool isExplicitLayoutImageblockStruct(ASTContext &C, QualType T) {
  const auto *RD = plain(T)->getAsRecordDecl();
  return RD && RD->isStruct() && !RD->field_empty() &&
         llvm::all_of(RD->fields(), [&](const FieldDecl *F) {
           return isExplicitLayoutField(C, F);
         });
}

/// The side a type of a texture's channel comes in: floating-point, signed
/// or unsigned.
enum class ChannelKind { Floating, Signed, Unsigned };

std::optional<ChannelKind> channelKind(ASTContext &C, QualType T) {
  if (isOneOf(T, {C.FloatTy, C.HalfTy}))
    return ChannelKind::Floating;
  if (isOneOf(T, {C.CharTy, C.ShortTy, C.IntTy}))
    return ChannelKind::Signed;
  if (isOneOf(T, {C.UnsignedCharTy, C.UnsignedShortTy, C.UnsignedIntTy}))
    return ChannelKind::Unsigned;
  return std::nullopt;
}

/// Whether a slice of an imageblock with the storage type can be written to
/// a texture with the channel: the storage is a scalar or a vector of 1, 2 or
/// 4 elements of a type of the channel's side.
bool isColorTextureImageblockSliceStorageValid(ASTContext &C, QualType Storage,
                                               QualType Channel) {
  std::optional<ChannelKind> Side = channelKind(C, Channel);
  auto [Scalar, Count] = elements(plain(Storage));
  return Side && channelKind(C, Scalar) == Side &&
         llvm::is_contained(ArrayRef<unsigned>{1, 2, 4}, Count);
}

/// Whether the type is one of the tags with which the ray tracing of the
/// standard library names a kind of intersection data.
bool isIntersectionTag(QualType T) {
  const auto *RD = plain(T)->getAsRecordDecl();
  if (!RD || !RD->getIdentifier() ||
      !isInNamespace(RD, {"metal", "raytracing"}))
    return false;
  return llvm::StringSwitch<bool>(RD->getName())
      .Case("instancing", true)
      .Case("triangle_data", true)
      .Case("world_space_data", true)
      .Case("primitive_motion", true)
      .Case("instance_motion", true)
      .Case("extended_limits", true)
      .Case("curve_data", true)
      .Case("max_levels", true)
      .Case("intersection_function_buffer", true)
      .Case("user_data", true)
      .Default(false);
}

} // namespace

SemaMetal::SemaMetal(Sema &S) : SemaBase(S) {}

bool SemaMetal::isBuiltin(unsigned BuiltinID) const {
  return ruleOf(BuiltinID).has_value();
}

QualType SemaMetal::namedType(llvm::StringRef Name) {
  ASTContext &C = getASTContext();
  if (Name == "float2")
    return C.getExtVectorType(C.FloatTy, 2);
  if (Name == "void *")
    return C.getPointerType(C.VoidTy);
  if (Name == "const device void *")
    return C.getPointerType(
        C.getConstType(C.getAddrSpaceQualType(C.VoidTy, LangAS::metal_device)));
  QualType Scalar = llvm::StringSwitch<QualType>(Name)
                        .Case("bool", C.BoolTy)
                        .Case("int", C.IntTy)
                        .Case("unsigned int", C.UnsignedIntTy)
                        .Case("unsigned short", C.UnsignedShortTy)
                        .Case("unsigned char", C.UnsignedCharTy)
                        .Case("unsigned long", C.UnsignedLongTy)
                        .Case("float", C.FloatTy)
                        .Default(QualType());
  if (!Scalar.isNull())
    return Scalar;

  // The name of one of the types the predefines make for the handles of the
  // runtime.
  DeclarationName Handle(&C.Idents.get(Name));
  for (NamedDecl *D : C.getTranslationUnitDecl()->lookup(Handle))
    if (auto *TD = dyn_cast<TypeDecl>(D))
      return C.getTypeDeclType(TD);
  return QualType();
}

ExprResult SemaMetal::CheckBuiltinCall(unsigned BuiltinID, CallExpr *TheCall) {
  ASTContext &C = getASTContext();
  std::optional<Rule> R = ruleOf(BuiltinID);
  if (!R)
    return ExprResult(TheCall);

  int NumArgs = TheCall->getNumArgs();
  bool TooFew = NumArgs < R->MinArgs;
  if (TooFew || (R->MaxArgs >= 0 && NumArgs > R->MaxArgs)) {
    Diag(TheCall->getRParenLoc(), diag::err_metal_builtin_num_args)
        << TooFew << C.BuiltinInfo.getName(BuiltinID)
        << (TooFew ? R->MinArgs : R->MaxArgs) << NumArgs;
    return ExprError();
  }

  // A builtin of Metal has no signature, and the rule takes the types of
  // the arguments as they are written: only an lvalue becomes its value.
  for (unsigned I = 0, N = TheCall->getNumArgs(); I != N; ++I)
    if (Expr *E = TheCall->getArg(I); E->isGLValue())
      TheCall->setArg(I, SemaRef.DefaultFunctionArrayLvalueConversion(E).get());

  QualType Argument = R->Form.Argument < (unsigned)NumArgs
                          ? TheCall->getArg(R->Form.Argument)->getType()
                          : QualType();
  QualType Result;
  switch (R->Form.Kind) {
  case RuleKind::Arg:
    Result = Argument;
    break;
  case RuleKind::Pointed:
    Result = Argument.isNull() ? QualType() : Argument->getPointeeType();
    break;
  case RuleKind::Elem:
    Result = elements(Argument).first;
    break;
  case RuleKind::Unsig: {
    auto [Element, Count] = elements(Argument);
    if (Element->isSignedIntegerType())
      Element = C.getCorrespondingUnsignedType(Element);
    Result = Count > 1 ? C.getExtVectorType(Element, Count) : Element;
    break;
  }
  case RuleKind::Vector: {
    Result = namedType(R->Form.Type);
    if (unsigned Count = elements(Argument).second;
        Count > 1 && !Result.isNull())
      Result = C.getExtVectorType(Result, Count);
    break;
  }
  case RuleKind::Fixed:
    Result = namedType(R->Form.Type);
    break;
  case RuleKind::Void:
    Result = C.VoidTy;
    break;
  }
  if (Result.isNull()) {
    Diag(TheCall->getBeginLoc(), diag::err_metal_builtin_type)
        << C.BuiltinInfo.getName(BuiltinID) << R->Form.Type
        << !R->Form.Type.empty();
    return ExprError();
  }
  TheCall->setType(Result.getUnqualifiedType());
  return ExprResult(TheCall);
}

bool SemaMetal::EvaluateTypeTrait(TypeTrait Kind, ArrayRef<QualType> Args) {
  ASTContext &C = getASTContext();
  QualType T = Args[0];
  switch (Kind) {
  case UTT_IsMetalBuffer:
    return isBuffer(T);
  case UTT_IsMetalBufferPointee:
    return isBufferPointee(C, T);
  case UTT_IsMetalColorTextureChannel:
    return isScalarOrVectorOf(C, T, colorChannels(C), {1});
  case UTT_IsMetalDepthTextureChannel:
    return isOneOf(T, {C.FloatTy});
  case UTT_IsMetalSimdgroupMatrixElement:
    return isOneOf(T, {C.HalfTy, C.BFloat16Ty, C.FloatTy});
  case UTT_IsMetalVertexValueUnderlyingType:
    return isScalarOrVectorOf(C, T, smallScalars(C), {1, 2, 3, 4});
  case UTT_IsMetalExplicitLayoutImageblockStruct:
    return isExplicitLayoutImageblockStruct(C, T);
  case UTT_IsMetalImplicitLayoutImageblockStruct:
    return isImplicitLayoutImageblockStruct(C, T);
  case UTT_IsMetalExplicitLayoutImageblockSliceStorage:
    return isScalarOrVectorOf(C, T,
                              {C.CharTy, C.UnsignedCharTy, C.ShortTy,
                               C.UnsignedShortTy, C.IntTy, C.UnsignedIntTy,
                               C.HalfTy, C.FloatTy},
                              {1, 2, 4});
  case UTT_IsMetalImplicitLayoutImageblockSliceStorage:
    return isScalarOrVectorOf(C, T,
                              {C.ShortTy, C.UnsignedShortTy, C.IntTy,
                               C.UnsignedIntTy, C.HalfTy, C.FloatTy},
                              {1, 2, 3, 4});
  case UTT_IsMetalIntersectionTag:
    return isIntersectionTag(T);
  case UTT_IsMetalMeshVertex:
    // The position of the vertices can be a `float4` by itself.
    return (isOneOf(T, {C.FloatTy}) && elements(plain(T)).second == 4) ||
           isMeshStruct(C, T);
  case UTT_IsMetalMeshPrimitive:
    return T->isVoidType() || isMeshStruct(C, T);
  case UTT_IsMetalPatchControlPointStruct:
    return isPatchControlPointStruct(C, T);
  case BTT_IsMetalColorTextureImageblockSliceStorageValid:
    return isColorTextureImageblockSliceStorageValid(C, T, Args[1]);
  default:
    llvm_unreachable("not a type trait of Metal");
  }
}

/// The restrictions of the language.

namespace {

/// Whether \p T is `float4`, the type of the position a vertex function
/// returns.
bool isFloat4(ASTContext &C, QualType T) {
  const auto *Vec = T->getAs<ExtVectorType>();
  return Vec && Vec->getVectorKind() == VectorKind::Generic &&
         Vec->getNumElements() == 4 &&
         C.hasSameUnqualifiedType(Vec->getElementType(), C.FloatTy);
}

/// Whether \p T is what a vertex function returns: nothing, a `float4`, or a
/// structure with a `float4` member at the attribute `position`.
bool isVertexReturn(ASTContext &C, QualType T) {
  if (T->isVoidType() || isFloat4(C, T))
    return true;
  const auto *Record = T->getAsRecordDecl();
  if (!Record)
    return false;
  for (const FieldDecl *Field : Record->fields())
    if (isFloat4(C, Field->getType()))
      if (const auto *A = Field->getAttr<MetalAttributeAttr>())
        if (A->getAttrName() && A->getAttrName()->isStr("position"))
          return true;
  return false;
}

/// Whether \p T is one of the resources the standard library declares, which
/// are an input of a function by their own type: a texture, a sampler, an
/// imageblock, and what ray tracing reads. A class of the namespace `metal`
/// is one by its name alone: `array` and `vec` are passed like any structure
/// and vector.
bool isResource(QualType T) {
  const auto *Record = T->getAsCXXRecordDecl();
  if (!Record)
    return false;
  bool InMetal = false;
  for (const DeclContext *DC = Record->getDeclContext(); DC;
       DC = DC->getParent())
    if (const auto *NS = dyn_cast<NamespaceDecl>(DC))
      if (NS->getName() == "metal") {
        InMetal = true;
        break;
      }
  if (!InMetal)
    return false;
  StringRef Name = Record->getName();
  return Name == "sampler" || Name == "imageblock" || Name == "intersector" ||
         Name == "visibility_table" || Name.starts_with("texture") ||
         Name.starts_with("depth") || Name.ends_with("acceleration_structure");
}

/// Whether \p T is what a color attachment is read as: a scalar or a vector
/// of `float`, `half`, `int`, `uint`, `short` or `ushort`, or a structure of
/// one member that is one. Not a packed vector, and no type of 8 bits.
bool isColorType(QualType T) {
  QualType Element = T;
  if (const auto *Vector = T->getAs<VectorType>()) {
    if (Vector->getVectorKind() == VectorKind::MetalPacked)
      return false;
    Element = Vector->getElementType();
  } else if (const auto *Record = T->getAs<RecordType>()) {
    if (Record->getDecl()->field_empty() ||
        std::next(Record->getDecl()->field_begin()) !=
            Record->getDecl()->field_end())
      return false;
    return isColorType(Record->getDecl()->field_begin()->getType());
  }
  if (const auto *Builtin = Element->getAs<BuiltinType>())
    switch (Builtin->getKind()) {
    case BuiltinType::Float:
    case BuiltinType::Half:
    case BuiltinType::Int:
    case BuiltinType::UInt:
    case BuiltinType::Short:
    case BuiltinType::UShort:
      return true;
    default:
      return false;
    }
  return false;
}

/// Where the attribute of the color input \p P is to be written: on the member
/// of a structure it is read through, and on the parameter itself otherwise.
SourceLocation colorAttributeLocation(const ParmVarDecl *P) {
  if (const auto *Record = P->getType()->getAs<RecordType>())
    if (Record->getDecl()->field_begin() != Record->getDecl()->field_end())
      return Record->getDecl()->field_begin()->getLocation();
  return P->getLocation().isValid() ? P->getLocation() : P->getBeginLoc();
}

/// The index of the function \p FD in the selects of the diagnostics: 0 for a
/// kernel function, 1 for a vertex function, 2 for a fragment function, and
/// none for a function that is none of them.
std::optional<unsigned> kindOfFunction(const FunctionDecl *FD) {
  // A kernel function is written `kernel`, which is the kernel of OpenCL, or
  // `[[kernel]]`.
  if (FD->hasAttr<DeviceKernelAttr>() || FD->hasAttr<MetalKernelAttr>())
    return 0;
  if (FD->hasAttr<MetalVertexAttr>())
    return 1;
  if (FD->hasAttr<MetalFragmentAttr>())
    return 2;
  return std::nullopt;
}

/// The qualifier of function kind the function \p FD is written with, for the
/// diagnostics: `'kernel'`, `'vertex'` or `'fragment'`, and nothing for a
/// function that is none of them.
llvm::StringRef functionQualifier(const FunctionDecl *FD) {
  switch (kindOfFunction(FD).value_or(3)) {
  case 0:
    return "'kernel'";
  case 1:
    return "'vertex'";
  case 2:
    return "'fragment'";
  default:
    return {};
  }
}

/// Whether \p T points: a pointer or a reference does, to a function as well,
/// and a pointer to a member too.
bool isPointerLike(QualType T) {
  return T->isAnyPointerType() || T->isReferenceType() || T->isFunctionType() ||
         T->isMemberPointerType();
}

/// The chunk of the declarator \p D that is applied to its type before the
/// others, the parentheses and the arrays aside: the pointer or the reference
/// its qualifiers stand on, and what a function has as its return type. An
/// array is of the address space of its element, so the pointer of `device int
/// (*p)[4]` points to the device address space. Null for a declarator without
/// a chunk.
const DeclaratorChunk *chunkNextToType(const Declarator &D) {
  for (unsigned I = D.getNumTypeObjects(); I > 0; --I)
    if (D.getTypeObject(I - 1).Kind != DeclaratorChunk::Paren &&
        D.getTypeObject(I - 1).Kind != DeclaratorChunk::Array)
      return &D.getTypeObject(I - 1);
  return nullptr;
}

/// The coherent qualifier among the type specifiers of the declarator \p D,
/// if one is written with a scope that is one, the system being \p SystemScope:
/// the address space it names and where it is written. One with another scope
/// is refused where the qualifier is read.
std::optional<std::pair<LangAS, SourceLocation>> coherentOf(const Declarator &D,
                                                            bool SystemScope) {
  for (const ParsedAttr &A : D.getDeclSpec().getAttributes()) {
    if (A.getKind() != ParsedAttr::AT_MetalCoherent)
      continue;
    StringRef Name = A.getArgAsIdent(0)->getIdentifierInfo()->getName();
    if (Name != "device" && !(Name == "system" && SystemScope))
      return std::nullopt;
    LangAS Space = Name == "system" ? LangAS::metal_system_coherent
                                    : LangAS::metal_device_coherent;
    return std::make_pair(Space, A.getLoc());
  }
  return std::nullopt;
}

/// The address space the type \p T is written with, as the pointee of a
/// pointer must be. One written on \p T itself, or on the element of an array,
/// the pointee of a pointer or a reference, or what parentheses hold: so the
/// pointers of `device int **` all stand on the address space of the innermost,
/// and `T (&r)[4]` on the address space of `T`. A typedef name is of no
/// address space of its own, whatever its declaration says. A pointer to a
/// function is looked at by the caller alone.
std::optional<LangAS> writtenAddressSpace(QualType T) {
  while (true) {
    // One written on the type itself, a typedef name with it included.
    LangAS Space = T.getLocalQualifiers().getAddressSpace();
    if (Space != LangAS::Default)
      return Space;
    const Type *Ty = T.getTypePtr();
    if (isa<TypedefType>(Ty))
      return std::nullopt;
    if (const auto *Array = dyn_cast<ArrayType>(Ty))
      T = Array->getElementType();
    else if (const auto *Pointer = dyn_cast<PointerType>(Ty))
      T = Pointer->getPointeeType();
    else if (const auto *Reference = dyn_cast<ReferenceType>(Ty))
      T = Reference->getPointeeTypeAsWritten();
    else if (const auto *Paren = dyn_cast<ParenType>(Ty))
      T = Paren->getInnerType();
    else
      return std::nullopt;
  }
}

/// Where the declarator \p D names what it declares, or the end of its type
/// where it names nothing, as a parameter without a name.
SourceLocation nameOrTypeEnd(const Declarator &D) {
  if (D.getIdentifierLoc().isValid())
    return D.getIdentifierLoc();
  return D.getDeclSpec().getEndLoc();
}

/// Whether the coherent qualifier is written on the type of the declarator
/// \p D with no pointer or reference to stand on: it qualifies an object. With
/// a pointer the qualifier is looked at with the pointer, and the type of a
/// function is its return type.
bool qualifiesCoherentObject(const Declarator &D, bool SystemScope) {
  if (!coherentOf(D, SystemScope))
    return false;
  if (const DeclaratorChunk *Chunk = chunkNextToType(D))
    return Chunk->Kind != DeclaratorChunk::Pointer &&
           Chunk->Kind != DeclaratorChunk::Reference &&
           Chunk->Kind != DeclaratorChunk::Function;
  return true;
}

} // namespace

void SemaMetal::CheckDeclSpecifiers(const DeclSpec &DS, bool First) {
  if (!First)
    return;
  if (DS.getStorageClassSpec() == DeclSpec::SCS_register)
    Diag(DS.getStorageClassSpecLoc(), diag::err_metal_register);
  // `double` is named by its own word, `long double` included, and `long long`
  // by its width.
  if (DS.getTypeSpecType() == DeclSpec::TST_double)
    Diag(DS.getTypeSpecTypeLoc(), diag::err_metal_unsupported) << "'double'";
  else if (DS.getTypeSpecType() == DeclSpec::TST_int &&
           DS.getTypeSpecWidth() == TypeSpecifierWidth::LongLong)
    Diag(DS.getTypeSpecWidthLoc(), diag::err_metal_unsupported)
        << "'long long'";
}

bool SemaMetal::hasInternals() const {
  return SemaRef.getPreprocessor().getMetalInternals();
}

void SemaMetal::CheckPointer(QualType Pointee, Declarator &D, unsigned Index) {
  // A pointer to a function is the program's own: it takes no address space.
  if (Pointee->isFunctionType())
    return;

  const DeclaratorChunk &Chunk = D.getTypeObject(Index);
  const bool Reference = Chunk.Kind == DeclaratorChunk::Reference;
  std::optional<LangAS> Space = writtenAddressSpace(Pointee);
  if (!Space) {
    Diag(Chunk.Loc, diag::err_metal_pointer_address_space) << Reference;
    // What is declared with the type is invalid, and nothing more is said of
    // its initializer, of its uses, or of a later declaration of the function
    // it is a parameter of. The type of a typedef is the typedef's own.
    if (D.getDeclSpec().getStorageClassSpec() != DeclSpec::SCS_typedef &&
        D.getContext() != DeclaratorContext::AliasDecl &&
        D.getContext() != DeclaratorContext::AliasTemplate)
      D.setInvalidType(true);
  }

  // The coherent qualifier stands on the pointer next to the type it is
  // written in, and beside the device address space only.
  if (!coherentOf(D, hasInternals()) || chunkNextToType(D) != &Chunk)
    return;
  if (Space != LangAS::metal_device_coherent &&
      Space != LangAS::metal_system_coherent)
    Diag(Chunk.Loc, diag::err_metal_coherent_pointer) << Reference;
}

void SemaMetal::CheckCoherent(Declarator &D) {
  // A parameter and a field are looked at with the parameter and the field,
  // after their address space.
  if (D.getContext() == DeclaratorContext::Prototype ||
      D.getContext() == DeclaratorContext::Member ||
      !qualifiesCoherentObject(D, hasInternals()))
    return;

  // A type of its own keeps the qualifier to itself: a typedef is declared
  // in the context of a variable.
  if (D.getDeclSpec().getStorageClassSpec() == DeclSpec::SCS_typedef)
    return;
  switch (D.getContext()) {
  case DeclaratorContext::TypeName:
  case DeclaratorContext::FunctionalCast:
  case DeclaratorContext::TemplateParam:
  case DeclaratorContext::TemplateArg:
  case DeclaratorContext::TemplateTypeArg:
  case DeclaratorContext::AliasDecl:
  case DeclaratorContext::AliasTemplate:
  case DeclaratorContext::TrailingReturn:
  case DeclaratorContext::ConversionId:
  case DeclaratorContext::RequiresExpr:
  case DeclaratorContext::Association:
    return;
  default:
    break;
  }
  // The address space the type has is not reported a second time.
  Diag(nameOrTypeEnd(D), diag::err_metal_coherent_automatic);
  D.setInvalidType(true);
}

void SemaMetal::CheckCoherentParameter(Declarator &D) {
  if (qualifiesCoherentObject(D, hasInternals()))
    Diag(nameOrTypeEnd(D), diag::err_metal_coherent_on_parameter);
}

void SemaMetal::CheckCoherentField(Declarator &D) {
  if (qualifiesCoherentObject(D, hasInternals()))
    Diag(nameOrTypeEnd(D), diag::err_metal_coherent_on_field);
}

void SemaMetal::CheckVariableDeclaration(VarDecl *VD) {
  if (VD->getType()->isDependentType())
    return;

  if (VD->isLocalVarDecl()) {
    // `thread_local` is named with its own word already.
    if (VD->isStaticLocal() && VD->getTSCSpec() == TSCS_unspecified) {
      Diag(VD->getLocation(), diag::err_metal_static_local);
      return;
    }
    // A variable of the threadgroup address space is declared in a kernel
    // function and nowhere else.
    if (getASTContext().getBaseElementType(VD->getType()).getAddressSpace() ==
        LangAS::metal_threadgroup) {
      const auto *FD = dyn_cast<FunctionDecl>(VD->getDeclContext());
      std::optional<unsigned> Kind = FD ? kindOfFunction(FD) : std::nullopt;
      if (!Kind || *Kind != 0)
        Diag(VD->getBeginLoc(), diag::err_metal_threadgroup_local)
            << Kind.value_or(0);
    }
    return;
  }

  if (VD->isFileVarDecl() || VD->isStaticDataMember())
    if (getASTContext().getBaseElementType(VD->getType()).getAddressSpace() !=
        LangAS::metal_constant)
      Diag(VD->getLocation(), diag::err_metal_program_scope_variable);
}

bool SemaMetal::CheckFunctionName(const Declarator &D, FunctionDecl *FD) {
  // No function is named `main`; a static member function is a function.
  const auto *Method = dyn_cast<CXXMethodDecl>(FD);
  if ((Method && !Method->isStatic()) || !FD->getDeclName().isIdentifier() ||
      FD->getName() != "main")
    return false;
  // What clang says of `main` in C++ about its function specifiers and its
  // storage class comes first, as `CheckMain` has it.
  const DeclSpec &DS = D.getDeclSpec();
  if (FD->getStorageClass() == StorageClass::SC_Static)
    Diag(DS.getStorageClassSpecLoc(), diag::err_static_main)
        << FixItHint::CreateRemoval(DS.getStorageClassSpecLoc());
  if (FD->isInlineSpecified())
    Diag(DS.getInlineSpecLoc(), diag::err_inline_main)
        << FixItHint::CreateRemoval(DS.getInlineSpecLoc());
  if (FD->isConstexpr())
    Diag(DS.getConstexprSpecLoc(), diag::err_constexpr_main)
        << FixItHint::CreateRemoval(DS.getConstexprSpecLoc());
  Diag(FD->getLocation(), diag::err_metal_function_named_main)
      << kindOfFunction(FD).value_or(3);
  return true;
}

void SemaMetal::CheckFunctionDeclarator(FunctionDecl *FD, bool IsDefinition) {
  std::optional<unsigned> Kind = kindOfFunction(FD);
  if (!Kind)
    return;
  // A function of the three kinds is found by its name. It is no member
  // function, `static` or not; a function of no class is not `static`; and one
  // that is `static` is not refused for its namespace as well.
  if (isa<CXXMethodDecl>(FD))
    Diag(FD->getLocation(), diag::err_metal_function_member) << *Kind;
  else if (FD->getStorageClass() == StorageClass::SC_Static)
    Diag(FD->getLocation(), diag::err_metal_function_static_storage) << *Kind;
  else
    for (const DeclContext *Context = FD->getDeclContext(); Context;
         Context = Context->getParent())
      if (const auto *Space = dyn_cast<NamespaceDecl>(Context);
          Space && Space->isAnonymousNamespace()) {
        Diag(FD->getLocation(), diag::err_metal_function_anonymous_namespace)
            << *Kind;
        break;
      }

  // A function whose declaration was refused, by its name, by its return value
  // or by the declaration before it, is not looked at for its return type; its
  // inputs it is, where it is defined.
  QualType Return = FD->getReturnType();
  if (!FD->isInvalidDecl() && !Return->isDependentType() &&
      ((*Kind == 0 && !Return->isVoidType()) ||
       (*Kind == 1 && !isVertexReturn(getASTContext(), Return)) ||
       (*Kind == 2 && Return->isAnyPointerType()))) {
    Diag(FD->getReturnTypeSourceRange().getBegin(),
         diag::err_metal_function_return_type)
        << Return << *Kind;
    FD->setInvalidDecl();
  }

  // An input of a qualified function that is neither a pointer nor a
  // reference is named by an attribute. One in another address space than
  // `thread` is refused as a parameter already. The inputs are looked at where
  // the function is defined: a declaration says nothing of them.
  if (!IsDefinition)
    return;
  SmallVector<const ParmVarDecl *, 4> Unnamed;
  bool ColorNamed = false;
  for (const ParmVarDecl *P : FD->parameters()) {
    QualType Type = P->getType();
    LangAS Space = Type.getAddressSpace();
    if (Type->isDependentType() || isPointerLike(Type) || isResource(Type) ||
        (Space != LangAS::Default && Space != LangAS::metal_thread))
      continue;
    if (const auto *Named = P->getAttr<MetalAttributeAttr>()) {
      ColorNamed |=
          Named->getAttrName() && Named->getAttrName()->isStr("color");
      continue;
    }
    // `thread` is the address space of every value, and is not named.
    Unnamed.push_back(P);
  }
  if (Unnamed.empty())
    return;

  // The input of a fragment function that no attribute names is read as its
  // color attachment: one of it, beside no input named by `color`, and of a
  // type a color attachment is.
  if (*Kind == 2) {
    if (Unnamed.size() > 1 || ColorNamed) {
      Diag(FD->getLocation(), diag::err_metal_implicit_color_input)
          << (Unnamed.size() > 1);
      for (const ParmVarDecl *P : Unnamed)
        Diag(colorAttributeLocation(P),
             diag::note_metal_color_attribute_explicit);
      return;
    }
    if (isColorType(Unnamed.front()->getType()))
      return;
  }
  for (const ParmVarDecl *P : Unnamed)
    Diag(P->getBeginLoc(), diag::err_metal_input_declaration)
        << getASTContext().removeAddrSpaceQualType(P->getType()) << *Kind
        << P->getSourceRange();
}

bool SemaMetal::CheckRedeclaration(FunctionDecl *New, FunctionDecl *Old) {
  StringRef NewQualifier = functionQualifier(New);
  StringRef OldQualifier = functionQualifier(Old);
  if (NewQualifier == OldQualifier)
    return false;
  Diag(New->getLocation(), diag::err_metal_redeclaration_qualified)
      << New->getDeclName() << NewQualifier.empty() << NewQualifier
      << OldQualifier.empty() << OldQualifier;
  Diag(Old->getLocation(), diag::note_previous_declaration);
  return true;
}

void SemaMetal::CheckCall(FunctionDecl *FD, SourceLocation CalleeEnd) {
  std::optional<unsigned> Kind = kindOfFunction(FD);
  if (!Kind)
    return;
  // The call is named at its left parenthesis, the token after what it calls.
  std::optional<Token> Paren = Lexer::findNextToken(
      CalleeEnd, SemaRef.getSourceManager(), SemaRef.getLangOpts());
  Diag(Paren ? Paren->getLocation() : CalleeEnd,
       diag::err_metal_call_of_function)
      << *Kind << FD->getNameAsString();
}

bool SemaMetal::CheckLambda(SourceLocation Loc) {
  if (hasInternals() ||
      SemaRef.getLangOpts().getMetalVersion() >= LangOptions::Metal_320)
    return true;
  Diag(Loc, diag::err_metal_unsupported_plural) << "lambda expressions";
  return false;
}

bool SemaMetal::CheckNew(SourceLocation Loc, bool IsPlacement) {
  // The placement form of `new` is of Metal 4.1: its operator is the one the
  // header of the standard library declares for a type in an address space.
  if (SemaRef.getLangOpts().getMetalVersion() >= LangOptions::Metal_410 &&
      IsPlacement)
    return true;
  Diag(Loc, diag::err_metal_unsupported) << "'new'";
  return false;
}

void SemaMetal::CheckBaseSpecifiers(SourceLocation Loc) {
  if (hasInternals())
    return;
  Diag(Loc, diag::err_metal_unsupported_plural) << "derived classes";
}

bool SemaMetal::CheckCoherentScope(llvm::StringRef Scope, SourceLocation Loc) {
  if (Scope == "device" || (Scope == "system" && hasInternals()))
    return true;
  Diag(Loc, diag::err_metal_coherent_scope);
  return false;
}
