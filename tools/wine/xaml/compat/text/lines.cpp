// SPDX-License-Identifier: MIT
// lines.cpp: nisse's line maker for the toolkit's text, in place of Microsoft's line services (N-927t). NOT YET WRITTEN: says so when asked.
#include "precomp.h"
#include "TextFormatter.h"
#include "TextRunCache.h"
using namespace RichTextServices;

namespace {
class Runs final : public TextRunCache { public: void Clear() override {} };
}

Result::Enum TextRunCache::Create(TextRunCache **cache) { *cache = new Runs(); return Result::Success; }
Result::Enum TextFormatter::Create(IFontAndScriptServices *, TextFormatter **formatter) { *formatter = nullptr; return Result::NotImplemented; }
