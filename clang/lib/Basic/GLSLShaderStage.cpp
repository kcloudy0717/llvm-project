//===-- GLSLShaderStage.cpp - The stages of a GLSL shader -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// The shader stages of GLSL: their names, and how a file says its own.
///
//===----------------------------------------------------------------------===//

#include "clang/Basic/GLSLShaderStage.h"
#include "clang/Basic/CharInfo.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/Path.h"

using namespace clang;

namespace {

// The stages under the names of -fshader-stage, the full name of a stage
// before its abbreviation.
constexpr struct {
  const char *Name;
  LangOptions::GLSLShaderStage Stage;
} Stages[] = {
    {"vertex", LangOptions::GLSL_StageVertex},
    {"vert", LangOptions::GLSL_StageVertex},
    {"tesscontrol", LangOptions::GLSL_StageTessControl},
    {"tesc", LangOptions::GLSL_StageTessControl},
    {"tessevaluation", LangOptions::GLSL_StageTessEvaluation},
    {"tese", LangOptions::GLSL_StageTessEvaluation},
    {"geometry", LangOptions::GLSL_StageGeometry},
    {"geom", LangOptions::GLSL_StageGeometry},
    {"fragment", LangOptions::GLSL_StageFragment},
    {"frag", LangOptions::GLSL_StageFragment},
    {"compute", LangOptions::GLSL_StageCompute},
    {"comp", LangOptions::GLSL_StageCompute},
    {"raygen", LangOptions::GLSL_StageRayGeneration},
    {"rgen", LangOptions::GLSL_StageRayGeneration},
    {"intersect", LangOptions::GLSL_StageRayIntersect},
    {"rint", LangOptions::GLSL_StageRayIntersect},
    {"anyhit", LangOptions::GLSL_StageRayAnyHit},
    {"rahit", LangOptions::GLSL_StageRayAnyHit},
    {"closesthit", LangOptions::GLSL_StageRayClosestHit},
    {"rchit", LangOptions::GLSL_StageRayClosestHit},
    {"miss", LangOptions::GLSL_StageRayMiss},
    {"rmiss", LangOptions::GLSL_StageRayMiss},
    {"callable", LangOptions::GLSL_StageRayCallable},
    {"rcall", LangOptions::GLSL_StageRayCallable},
    {"task", LangOptions::GLSL_StageTask},
    {"mesh", LangOptions::GLSL_StageMesh},
};

// Whether the line \p Line ends in a backslash, which makes the line after it
// part of it.
bool continuesOnNextLine(StringRef Line) {
  while (!Line.empty() && (Line.back() == '\r' || Line.back() == ' '))
    Line = Line.drop_back();
  return Line.ends_with("\\");
}

} // namespace

std::optional<LangOptions::GLSLShaderStage>
clang::getGLSLShaderStage(StringRef Name) {
  for (const auto &S : Stages)
    if (Name == S.Name)
      return S.Stage;
  return std::nullopt;
}

StringRef clang::getGLSLShaderStageName(LangOptions::GLSLShaderStage Stage) {
  for (const auto &S : Stages)
    if (S.Stage == Stage)
      return S.Name;
  return "vertex";
}

LangOptions::GLSLShaderStage clang::getGLSLShaderStageOfFile(StringRef Path) {
  StringRef Extension = llvm::sys::path::extension(Path);
  if (Extension.equals_insensitive(".glsl"))
    Extension = llvm::sys::path::extension(Path.drop_back(Extension.size()));
  SmallString<16> Lower;
  for (char C : Extension.drop_front())
    Lower.push_back(toLowercase(C));
  return getGLSLShaderStage(Lower).value_or(LangOptions::GLSL_StageUnset);
}

StringRef clang::glslSkipWhiteSpaceAndComments(StringRef Text) {
  bool Open = false;
  for (;;) {
    if (Open) {
      size_t End = Text.find("*/");
      if (End == StringRef::npos)
        return {};
      Text = Text.drop_front(End + 2);
      Open = false;
    } else if (!Text.empty() && isWhitespace(Text.front())) {
      Text = Text.drop_front();
    } else if (Text.consume_front("//")) {
      size_t End = Text.find('\n');
      if (End == StringRef::npos)
        return {};
      Text = Text.drop_front(End);
    } else if (Text.consume_front("/*")) {
      Open = true;
    } else {
      return Text;
    }
  }
}

bool clang::glslIsOnlyPreprocessing(StringRef Text) {
  bool Open = false;      // A block comment is open.
  bool Directive = false; // The line goes on from a directive.
  while (!Text.empty()) {
    auto [Line, Rest] = Text.split('\n');
    Text = Rest;
    if (Directive) {
      // What a directive goes on with is nobody's, whatever it says.
      Directive = continuesOnNextLine(Line);
      continue;
    }
    Line = Line.ltrim(" \t\r");
    // The comments before what the line says.
    while (Open || Line.starts_with("/*")) {
      size_t End = Line.find("*/");
      if (End == StringRef::npos) {
        Open = true;
        break;
      }
      Open = false;
      Line = Line.drop_front(End + 2).ltrim(" \t\r");
    }
    if (Open || Line.empty() || Line.consume_front("//"))
      continue;
    if (!Line.consume_front("#"))
      return false;
    Directive = continuesOnNextLine(Line);
  }
  return true;
}

LangOptions::GLSLShaderStage clang::readGLSLShaderStagePragma(StringRef Text) {
  size_t At = 0;
  for (;;) {
    size_t Start = Text.find('#', At);
    if (Start == StringRef::npos)
      return LangOptions::GLSL_StageUnset;
    // The `#` has to be the first of its line but for white space.
    size_t LineStart = Text.rfind('\n', Start);
    LineStart = LineStart == StringRef::npos ? 0 : LineStart + 1;
    if (!glslIsOnlyPreprocessing(Text.take_front(LineStart)))
      return LangOptions::GLSL_StageUnset;
    StringRef Rest = Text.substr(Start + 1);
    Rest = Rest.ltrim(" \t");
    if (Rest.consume_front("pragma")) {
      Rest = Rest.ltrim(" \t");
      if (Rest.consume_front("shader_stage")) {
        Rest = Rest.ltrim(" \t");
        if (Rest.consume_front("(")) {
          StringRef Name = Rest.ltrim(" \t").take_while(
              [](char C) { return isAlphanumeric(C) || C == '_'; });
          return getGLSLShaderStage(Name).value_or(
              LangOptions::GLSL_StageUnset);
        }
      }
    }
    At = Start + 1;
  }
}
