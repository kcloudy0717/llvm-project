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
#include "clang/Basic/BuiltinTraits.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/SemaBase.h"
#include "llvm/ADT/ArrayRef.h"

namespace clang {
class CallExpr;
class Declarator;
class DeclSpec;
class FunctionDecl;
class TypeSourceInfo;
class VarDecl;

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

  /// The restrictions of the language, each from what Apple's compiler
  /// refuses. `#pragma METAL internals : enable` lifts the three of them that
  /// the headers of the standard library need: derived classes, lambda
  /// expressions before Metal 3.2, and the system scope of `coherent`. A
  /// declaration that was refused is invalid: nothing more is said of it, and
  /// a declaration after it is not merged with it.

  /// Whether `#pragma METAL internals : enable` is in effect here.
  bool hasInternals() const;

  /// The type specifiers \p DS of a declarator. `long long` and `double` are
  /// not types of Metal, nor is `register` a storage class of it; the latter
  /// is named once per declaration, so \p First tells whether this is its
  /// first declarator.
  void CheckDeclSpecifiers(const DeclSpec &DS, bool First);

  /// The pointer or the reference of the chunk \p Index of the declarator
  /// \p D, whose pointee is \p Pointee where the type is being built. Its
  /// pointee carries an address space, and a pointer to a function is the
  /// program's own. The coherent qualifier stands on the one next to the type,
  /// beside the device address space. The type of one of no address space is
  /// given up: what is declared with it is invalid, and nothing more is said
  /// of it.
  void CheckPointer(QualType Pointee, Declarator &D, unsigned Index);

  /// The declarator \p D has the coherent qualifier on its type and no pointer
  /// or reference for it to stand on: the object it qualifies may not be one,
  /// and the type of a variable is given up, so that its address space is not
  /// reported a second time. A parameter and a field are looked at by the two
  /// that follow, once their address space is.
  void CheckCoherent(Declarator &D);
  void CheckCoherentParameter(Declarator &D);
  void CheckCoherentField(Declarator &D);

  /// The variable \p VD as it is declared. One at program scope resides in
  /// the constant address space; one in a function is not `static`; one in
  /// the threadgroup address space is declared in a kernel function.
  void CheckVariableDeclaration(VarDecl *VD);

  /// The function \p FD that the declarator \p D declares, by its name: no
  /// function of Metal is named `main`, whatever it returns and takes. What
  /// clang says of `main` in C++ about its function specifiers and its storage
  /// class comes first. Whether the name is `main`, which leaves the function
  /// invalid.
  bool CheckFunctionName(const Declarator &D, FunctionDecl *FD);

  /// The function \p FD once the declaration before it is merged with it. A
  /// function of the three kinds is no member function, is not `static` and is
  /// not declared in an anonymous namespace: it is found by its name. A kernel
  /// function returns nothing; a vertex function returns a position; a
  /// fragment function returns no pointer. Where \p IsDefinition, it takes only
  /// inputs that an attribute names, the one input of a fragment function that
  /// none names being its color attachment; a declaration says nothing of the
  /// inputs. A declaration that was refused already is not looked at for its
  /// return type.
  void CheckFunctionDeclarator(FunctionDecl *FD, bool IsDefinition);

  /// The function \p New redeclares \p Old: each has the qualifier of function
  /// kind that the other has. Whether it is a declaration of that function.
  bool CheckRedeclaration(FunctionDecl *New, FunctionDecl *Old);

  /// The function \p FD is called by an expression whose last token starts at
  /// \p CalleeEnd: the call is named at the parenthesis that follows it. A
  /// kernel, vertex or fragment function is called by none.
  void CheckCall(FunctionDecl *FD, SourceLocation CalleeEnd);

  /// The constructs of C++ that a standard of Metal does not have: a lambda
  /// expression before Metal 3.2, every `new` but its placement form from
  /// Metal 4.1, every `delete`, and a derived class. Whether a lambda
  /// expression at \p Loc is of the language; one that is not is refused
  /// there, and its body is not looked at. Whether a `new` at \p Loc is; the
  /// operator of the placement form is the one the header of the standard
  /// library declares for a type in an address space.
  bool CheckLambda(SourceLocation Loc);
  bool CheckNew(SourceLocation Loc, bool IsPlacement);
  void CheckBaseSpecifiers(SourceLocation Loc);

  /// The scope \p Scope written as the argument of `coherent` at \p Loc: the
  /// device, or the system under the internals pragma. Whether it is one.
  bool CheckCoherentScope(llvm::StringRef Scope, SourceLocation Loc);
};
} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMETAL_H
