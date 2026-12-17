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
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <initializer_list>
#include <optional>
#include <string>

namespace clang {
class DeclSpec;
enum class GLSLExtension : unsigned;
class Decl;
class FunctionDecl;
class Scope;
class Stmt;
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

  /// Whether \p E cannot be written, which is said then with \p Op, the word
  /// of the operation: it is an input, a uniform, a const, or no l-value at
  /// all, as the reference compiler says of it.
  bool checkLValue(Expr *E, StringRef Op);

  /// Whether the memory qualifiers of the argument \p Arg are not kept by the
  /// parameter \p Param it is passed to at \p Loc, which is said then.
  bool checkMemoryQualifiers(Expr *Arg, ParmVarDecl *Param, SourceLocation Loc);

  /// What the built-in function \p F takes as its arguments \p Args: the
  /// interpolant of the interpolate functions, and the constant texel offsets
  /// of the texture functions. Said where one is not what it takes.
  bool checkBuiltinCall(FunctionDecl *F, ArrayRef<Expr *> Args,
                        SourceLocation Loc);

  /// The initializer \p Init of the variable \p V as GLSL has it: a braced
  /// list gives one item per element or per member where there are any, as
  /// many as there are, and a matrix its columns, which clang reads as one
  /// list of scalars, which is what comes back then. What is not one is said.
  Expr *checkInitializer(const VarDecl *V, Expr *Init);

  /// Whether the list \p List is one the shader writes, with braces: a
  /// constructor of GLSL makes a list of its own for what it builds, which is
  /// written with parentheses.
  bool isWrittenList(const InitListExpr *List) const;

  /// Whether the memory qualifiers of the argument \p Arg are not kept by the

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

  /// Whether \p Base is nothing indexing applies to, which is said then, in
  /// the words of the reference compiler: before the stock rule reads a
  /// subscript operator into it.
  bool checkSubscriptBase(Expr *Base, SourceLocation LLoc, SourceLocation RLoc);

  /// The keyword of C++ that GLSL has not, at \p Loc: one its reference
  /// compiler reserves, `class`, or one it reads as a name, `delete`.
  void diagnoseKeyword(SourceLocation Loc, StringRef Word);

    /// Whether the reference compiler reserves the word \p Word.
  static bool isReservedWord(StringRef Word);

  /// The storage written among \p Qualifiers: `uniform`, `buffer`, `shared`, `in` or
  /// `out`; empty where none is.
  static StringRef storageWrittenAs(const ParsedAttributesView &Qualifiers);

  /// Whether the block \p Block is declared with the storage \p Storage, as the
  /// qualifiers of it are written.
  static bool isBlockOfStorage(const clang::RecordDecl &Block, StringRef Storage);

  /// Whether \p D is of an extension the shader did not ask for with
  /// #extension, which is said at \p Loc then.
  bool checkExtension(Sema &S, NamedDecl *D, SourceLocation Loc);

  /// What the qualifiers of GLSL are written on, once they all are on the
  /// declaration \p D: a variable, a parameter, the return type of a function
  /// or a member. What is wrong there is said, as the reference compiler says
  /// it: in a nested scope, on a parameter, of the wrong type.
  void checkQualifiers(Scope *S, Decl *D);

  /// The interface block \p Block: its qualifiers, its name and its members.
  void checkBlock(Scope *S, RecordDecl *Block);

  /// The identifiers of the layout written on \p D: one the language has
  /// not, one that takes no value, and one of another stage.
  void checkLayout(const Decl *D);

  /// The type of `precision highp T;` at \p Loc: float, int, uint or an
  /// opaque type, or said that it is none of them. What the statement says is
  /// kept, as the precision the type has by default.
  void checkPrecisionType(DeclSpec &DS, SourceLocation Loc,
                          const ParsedAttributesView &Precision);

  /// The function \p FD at its declaration: `main` takes nothing and returns
  /// nothing, and its return type carries no qualifier.
  void checkFunctionDeclarator(Sema &S, FunctionDecl *FD);

  /// The function \p FD with the body \p Body: one that is not void returns a
  /// value somewhere, and none calls itself.
  void checkFunctionBody(Sema &S, FunctionDecl *FD, Stmt *Body);

  /// The shader at its end \p S: the structure declared and never defined,
  /// and what its stage has to say of its layout.
  void checkTranslationUnit(Sema &S);

  /// The literal written at \p Loc is of one of \p Extensions, which is
  /// asked for then, as glslang asks: \p What names the literal.
  void checkLiteralExtension(Sema &S, SourceLocation Loc,
                             std::initializer_list<StringRef> What,
                             std::initializer_list<GLSLExtension> Extensions);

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

  /// What the reference compiler calls the type of \p E where it says what is
  /// wrong with it: the layout and the flags of what it reads, its storage,
  /// its precision, its dimensions and its base type, as its
  /// TType::getCompleteString spells them: `layout( binding=0) uniform highp
  /// sampler2D`, ` temp highp 4-component vector of float`. Between quotes,
  /// unless \p Quoted is false where the message has them itself.
  std::string typeString(const Expr *E, bool Quoted = true);

  /// The same of \p D, a variable, a parameter or a member, by its type.
  std::string typeString(const ValueDecl *D, bool Quoted = true);

  /// The same of a value of the type \p T, which the reference compiler
  /// gives the storage \p Storage: a temporary by default.
  std::string typeString(QualType T, bool Quoted = true,
                         StringRef Storage = "temp");

  /// Whether \p Attribute is a type qualifier of GLSL, and whether one is
  /// among \p Attributes.
  static bool isQualifier(const ParsedAttr &Attribute);
  static bool hasQualifier(const ParsedAttributesView &Attributes);

  /// A block of GLSL that names no instance, `uniform Camera { ... };`: its
  /// members are reached without one, as the members of an anonymous union
  /// are.
  void ActOnBlockWithoutInstance(Scope *S, RecordDecl *Block,
                                 SourceLocation Loc,
                                 const ParsedAttributesView &Qualifiers);

  /// What is written at \p Loc on a built-in block that a shader declares
  /// again: the instance it keeps is the built-in's, so its checks are made
  /// here.
  void checkRedeclaredBlock(SourceLocation Loc,
                            const ParsedAttributesView &Qualifiers);

  /// The variable \p V, made in the declaration that starts at \p
  /// Declaration, where the block \p Block is its declaration specifier: an
  /// instance of the block.
  void noteBlockInstance(const VarDecl *V, const RecordDecl *Block,
                         SourceLocation Declaration);

private:
  // The braced list \p List, which initializes \p T: the item \p Param of the
  // list around it (0 for none), and whether what it initializes is \p Const.
  // Where a matrix is given its columns, the list of clang is built: it is
  // \p Read then, and nothing where the list is read as it is written.
  bool checkInitList(QualType T, const InitListExpr *List, unsigned Param,
                     bool Const, InitListExpr *&Read);

  // The instance made last of a block, the block of it, the declaration it
  // was made in, and how many that declaration made: a block has one.
  const VarDecl *LastBlockInstance = nullptr;
  const RecordDecl *LastBlockOfInstance = nullptr;
  SourceLocation DeclarationOfLastBlock;
  unsigned InstancesOfLastBlock = 0;
  // What the layout of the shader said: that its invocations are grouped for
  // the derivatives, and how many vertices a tessellation control shader
  // writes.
  bool DerivativeGroupLayout = false;
  unsigned Vertices = 0;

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

  /// A value of the type \p TInfo names from \p Value, which is one: the cast
  /// a functional cast is. A list of components alone would be taken for an
  /// initializer list wherever the stock rules see one.
  ExprResult castTo(TypeSourceInfo *TInfo, Expr *Value,
                    SourceLocation LParenLoc, SourceLocation RParenLoc);

private:
  // What the reference compiler writes before a type: the layout and the
  // flags of what is read, its storage, its precision, and the word of a
  // built-in variable.
  struct TypeWords {
    std::string Layout;
    SmallVector<StringRef, 4> Flags;
    StringRef Storage;
    StringRef Precision;
    StringRef BuiltIn;
  };

  // The type of \p E and the words the reference compiler gives it; false
  // for no expression.
  bool describe(const Expr *E, QualType &T, TypeWords &W) const;
  // The words of a value declared as \p D: a variable, a parameter or a member.
  void describe(const ValueDecl *D, TypeWords &W) const;
  // What the reference compiler calls the type \p T with the words \p W: a
  // structure and a block name their members, and a member is named \p Name.
  std::string completeString(QualType T, const TypeWords &W, StringRef Name) const;
  // The precision of the type \p T declared as \p D: the qualifier written,
  // else what a precision statement gave its scalar, else highp for float, int
  // and uint.
  StringRef precisionOf(const Decl *D, QualType T) const;
  // What a `precision highp T;` statement said, by the scalar of \p T.
  llvm::DenseMap<QualType, StringRef> DefaultPrecision;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMAGLSL_H
