// SPDX-License-Identifier: MIT
// lines.cpp: nisse's line maker for the toolkit's text, in place of Microsoft's line services, which are not open (N-927t).
//
// What stays Microsoft's (open, MIT): a paragraph is taken apart by TextSegment into runs of one font, one script and one direction, each with the places where it may break. What is here: widths, where a line ends,
// the order of left-to-right and right-to-left stretches, heights, drawing, shortening with an ellipsis, and the way between a place on the line and a character. The rules come from the callers, from what
// WinUI's own code asks of line services (the parts of it that were followed closely say so), and from measuring Windows: tests/lines.cpp, lines.windows.
//
// Portions follow WinUI's LsTextLine.cpp, lineservicescallbacks.cpp, LsClient.cpp and TextStore.cpp: Copyright (c) Microsoft Corporation. All rights reserved. Licensed under the MIT License.
//
// Lengths are whole numbers of 1/300 of a unit, as there: sums of floats would drift away from Windows in the widths and, from there, in the line breaks. "Flow" coordinates grow in the direction of the paragraph.
#include "precomp.h"
#include "TextFormatter.h"
#include "TextRunCache.h"
#include "TextLine.h"
#include "TextLineBreak.h"
#include "TextSource.h"
#include "TextParagraphProperties.h"
#include "TextCollapsingSymbol.h"
#include "TextDrawingContext.h"
#include "TextSegment.h"
#include "TextRunData.h"
#include "TxMath.h"
#include "CharacterProperties.h"
#include "FontAndScriptServices.h"
#include "LsClient.h"
#include <memory>
#include <string>
#include <vector>
#include <limits.h>
#include <math.h>
using namespace RichTextServices;
using namespace RichTextServices::Internal;

namespace RichTextServices { namespace Internal {
// TextRunData shows its inside to the class of this name only
class LsRun
{
public:
    static FssScriptAnalysis const &Script(TextRunData const *d) { return d->m_scriptAnalysis; }
    static bool GlyphBased(TextRunData const *d) { return d->m_glyphBased; }
    static IDWriteNumberSubstitution *Numbers(TextRunData const *d) { return d->m_pNumberSubstitution; }
    static PALText::LineBreakpoint const *Breaks(TextRunData const *d) { return d->m_lineBreakpoints; }
};
} }

namespace {

const int Unit = 300, Widest = 0x3fffffff; // the widest line: as in line services
float FromUnits(int v) { return static_cast<float>(v) / Unit; }
int ToUnits(float v) { double r = floor(static_cast<double>(v * Unit) + 0.5); return r > Widest ? Widest : r < -Widest ? -Widest : static_cast<int>(r); }

template<class T> void Hold(T *&to, T *from) { if (from) from->AddRef(); if (to) to->Release(); to = from; }

// one run of the paragraph as the analysis left it
struct Run
{
    std::unique_ptr<TextRunData> data; int cp = 0, length = 0; TextRunType::Enum type = TextRunType::Hidden; bool hidden = false, tab = false;
    bool measured = false; int ascent = 0, height = 0; // of its font, for its lines
    TextCharactersRun *Text() const { return static_cast<TextCharactersRun *>(data->GetTextRun()); }
    ObjectRun *Object() const { return static_cast<ObjectRun *>(data->GetTextRun()); }
    bool Visible() const { return type == TextRunType::Text && !hidden; }
};

// text whose glyphs were made together: one run, or several that differ in nothing the glyphs depend on
struct Stretch
{
    bool shaped = false; int first = 0, end = 0; // its place in the paragraph, hidden characters included
    std::wstring text; std::vector<int> cps, runs; // for each character: its place in the paragraph, its run
    std::vector<XUINT16> clusters, glyphs; std::vector<FssShapingTextProperties> textProps; std::vector<FssShapingGlyphProperties> glyphProps; std::vector<int> advances; std::vector<XPOINT> offsets;
};

enum class Kind { Text, Tab, Object, NewLine };
// the smallest thing a line is made of: a cluster of characters and its glyphs, a tab, an object, the end of a line
struct Cell
{
    Kind kind = Kind::Text; int cp = 0, cpEnd = 0, chars = 1, run = 0, level = 0, width = 0; bool space = false, before = false, after = false; // before, after: may the line break there
    std::shared_ptr<Stretch> stretch; int c0 = 0, c1 = 0, g0 = 0, g1 = 0; int extra = 0; // extra: what justifying added
    int ascent = 0, height = 0; // of an object
    int u = 0; bool reversed = false; // its near edge along the paragraph's direction; does it run against that direction
    int Start() const { return reversed ? u + width - 1 : u; } // line services count a reversed stretch from its last unit, not from behind it
    int Finish() const { return reversed ? Start() - width : u + width; }
};

bool CanBreak(XUINT8 condition) { return condition == PALText::LineBreakingCondition::CanBreak || condition == PALText::LineBreakingCondition::MustBreak; }
bool SameForShaping(Run const &a, Run const &b)
{
    auto const &x = LsRun::Script(a.data.get()), &y = LsRun::Script(b.data.get());
    return x.script == y.script && x.shapes == y.shapes && a.data->GetBidiLevel() == b.data->GetBidiLevel() && a.data->GetFontFace()->Equals(b.data->GetFontFace()) && a.Text()->GetProperties()->EqualsForShaping(b.Text()->GetProperties());
}

struct Features
{
    FssTypographicFeatures all = {}; FssTypographicFeatures const *list = nullptr; XUINT32 length = 0;
    HRESULT Read(TextRunProperties *p, int chars)
    {
        auto inherited = p->GetInheritedProperties(); if (!inherited || inherited->m_typography.IsTypographyDefault()) return S_OK;
        XLONG count = 0; IFC_RETURN(inherited->m_typography.GetOpenTypeFeatureSelections(&count, reinterpret_cast<OpenTypeFeatureSelection **>(&all.Features))); all.FeatureCount = count; list = &all; length = chars; return S_OK;
    }
    ~Features() { delete[] all.Features; }
};

// a paragraph, analysed once and kept for all of its lines; the lines hold it too, so it may outlive the cache it was made for
struct Paragraph
{
    std::vector<Run> runs; std::vector<std::shared_ptr<Stretch>> stretches; int first = 0, end = 0; FlowDirection::Enum flow = FlowDirection::LeftToRight, detected = FlowDirection::LeftToRight;
    IFontAndScriptServices *services = nullptr; PALText::IGlyphAnalyzer *glyphs = nullptr; PALText::IScriptAnalyzer *scripts = nullptr;
    ~Paragraph() { ReleaseInterface(glyphs); ReleaseInterface(scripts); ReleaseInterface(services); }
    int RunAt(int cp) const { int a = 0, b = static_cast<int>(runs.size()) - 1; while (a < b) { int m = (a + b + 1) / 2; if (runs[m].cp <= cp) a = m; else b = m - 1; } return a; }

    // the direction the words themselves ask for (as TextStore::DetermineParagraphTextReadingOrder)
    Result::Enum Detect(TextSource *source, FlowDirection::Enum *direction)
    {
        Result::Enum txhr = Result::Success; PALText::ITextAnalyzer *analyzer = nullptr; TextSegment segment; FssReadingDirection::Enum reading; bool ambiguous = true;
        IFCTEXT(segment.Populate(0, source, *direction));
        if (segment.GetTotalLength() > 0) {
            IFC_FROM_HRESULT_RTS(services->CreateTextAnalyzer(&analyzer));
            IFC_FROM_HRESULT_RTS(analyzer->GetContentReadingDirection(&segment, 0, segment.GetTotalLength(), &reading, &ambiguous));
            if (!ambiguous) *direction = reading == FssReadingDirection::LeftToRight ? FlowDirection::LeftToRight : FlowDirection::RightToLeft;
        }
    Cleanup:
        segment.Clear(); ReleaseInterface(analyzer); return txhr;
    }
    Result::Enum Read(IFontAndScriptServices *pServices, TextSource *source, TextParagraphProperties *properties, int from)
    {
        Result::Enum txhr = Result::Success; TextSegment segment; int cp = from; bool end_seen = false; typedef TextParagraphProperties::Flags F;
        services = pServices; AddRefInterface(services); first = from; flow = detected = properties->GetFlowDirection();
        if (properties->GetFlags(F::DetermineTextReadingOrderFromContent)) { IFCTEXT(Detect(source, &flow)); detected = flow; }
        else if (properties->GetFlags(F::DetermineAlignmentFromContent)) IFCTEXT(Detect(source, &detected));
        IFC_FROM_HRESULT_RTS(services->CreateGlyphAnalyzer(&glyphs)); IFC_FROM_HRESULT_RTS(services->CreateScriptAnalyzer(&scripts));
        IFCTEXT(segment.Populate(from, source, flow)); IFCTEXT(segment.Analyze(services));
        while (TextRunData *d = segment.FetchNextRun()) {
            Run r; r.data.reset(d); r.cp = cp; r.length = d->GetLength(); r.type = d->GetTextRun()->GetType(); cp += r.length; end_seen = r.type == TextRunType::EndOfParagraph;
            if (r.type == TextRunType::Text) { r.tab = r.Text()->IsTab(); r.hidden = !r.tab && (static_cast<XUINT32>(LsRun::Script(d).shapes) & static_cast<XUINT32>(FssScriptShapes::NoVisual)); }
            else r.hidden = r.type == TextRunType::Hidden || r.type == TextRunType::DirectionalControl;
            runs.push_back(std::move(r));
        }
        end = cp; IFC_EXPECT_RTS(end_seen);
    Cleanup:
        return txhr;
    }

    // widths of plain text, one glyph for each character (as LineServicesGetRunCharacterWidths)
    Result::Enum MeasurePlain(Stretch &s, Run const &run)
    {
        Result::Enum txhr = Result::Success; auto properties = run.Text()->GetProperties(); auto face = run.data->GetFontFace(); auto inherited = properties->GetInheritedProperties(); FssFontMetrics metrics; int n = static_cast<int>(s.text.size()), expansion = 0; float scale; bool spaceLast = run.data->GetSpaceLastCharacter();
        std::vector<XUINT32> points(s.text.begin(), s.text.end()); std::vector<XINT32> design(n), kerning; std::unique_ptr<bool[]> spaceable;
        s.glyphs.resize(n); s.advances.resize(n); s.clusters.resize(n); IFC_FROM_HRESULT_RTS(face->GetGlyphIndices(points.data(), n, s.glyphs.data()));
        if (inherited && inherited->m_textOptions.GetMeasuringMode() == MeasuringMode::GdiClassic && face->HasTrueTypeOutlines()) {
            CMILMatrix same; same.SetToIdentity(); IFC_FROM_HRESULT_RTS(face->GetGdiCompatibleGlyphAdvances(properties->GetFontSize() * run.data->GetFontScale(), 1.0f, &same, &inherited->m_textOptions, FALSE, n, s.glyphs.data(), design.data()));
        } else IFC_FROM_HRESULT_RTS(face->GetDesignGlyphAdvances(n, s.glyphs.data(), design.data(), FALSE));
        for (int i = 0; i < n; i++) { s.clusters[i] = static_cast<XUINT16>(i); if (points[i] == UNICODE_ZERO_WIDTH_SPACE) design[i] = 0; }
        if (face->HasKerningPairs()) { kerning.resize(n); IFC_FROM_HRESULT_RTS(face->GetKerningPairAdjustments(n, s.glyphs.data(), kerning.data())); }
        face->GetMetrics(&metrics); scale = properties->GetFontSize() * run.data->GetFontScale() * Unit / metrics.DesignUnitsPerEm;
        if (properties->GetCharacterSpacing()) {
            std::vector<FssShapingGlyphProperties> props(n); for (auto &p : props) { p = {}; p.Justification = 2; p.IsClusterStart = 1; }
            expansion = Math::Round(properties->GetCharacterSpacing() * metrics.DesignUnitsPerEm / CharacterSpacingScale); spaceable.reset(new bool[n]); for (int i = 0; i < n; i++) spaceable[i] = true;
            IFC_FROM_HRESULT_RTS(glyphs->GetCharacterSpaceability(&LsRun::Script(run.data.get()), n, s.text.data(), s.clusters.data(), n, props.data(), spaceable.get()));
        }
        for (int i = 0; i < n; i++) {
            int width = design[i] + (kerning.empty() ? 0 : kerning[i]);
            if (expansion && width > 0 && spaceable[i] && (spaceLast || i < n - 1)) width = Math::Max(0, width + expansion);
            s.advances[i] = Math::Round(width * scale);
        }
    Cleanup:
        return txhr;
    }
    // glyphs and places of all other text (as LineServicesGetGlyphs and LineServicesGetGlyphPositions)
    Result::Enum Shape(Stretch &s, Run const &run, Run const &last, bool whole)
    {
        Result::Enum txhr = Result::Success; auto properties = run.Text()->GetProperties(); auto face = run.data->GetFontFace(); XUINT32 n = static_cast<XUINT32>(s.text.size()), count = 0; bool rtl = run.data->GetBidiLevel() & 1; XUINT16 *indices = nullptr; FssShapingGlyphProperties *glyphProperties = nullptr;
        Features features; auto const &script = LsRun::Script(run.data.get()); auto culture = properties->GetCultureInfo(); std::vector<XFLOAT> advances; std::vector<FssGlyphOffset> places; XFLOAT size = properties->GetFontSize() * run.data->GetFontScale();
        IFC_FROM_HRESULT_RTS(features.Read(properties, n)); s.clusters.resize(n); s.textProps.resize(n);
        IFC_FROM_HRESULT_RTS(glyphs->GetGlyphs(s.text.data(), n, face, FALSE, rtl, &script, culture.GetBuffer(), LsRun::Numbers(run.data.get()), features.list ? &features.list : nullptr, features.list ? &features.length : nullptr, features.list ? 1 : 0, s.clusters.data(), s.textProps.data(), &indices, &glyphProperties, &count));
        s.glyphs.assign(indices, indices + count); s.glyphProps.assign(glyphProperties, glyphProperties + count); advances.resize(count); places.resize(count);
        IFC_FROM_HRESULT_RTS(glyphs->GetGlyphPlacements(s.text.data(), s.clusters.data(), s.textProps.data(), n, s.glyphs.data(), s.glyphProps.data(), count, face, size, FALSE, rtl, &properties->GetInheritedProperties()->m_textOptions, &script, culture.GetBuffer(), features.list ? &features.list : nullptr, features.list ? &features.length : nullptr, features.list ? 1 : 0, advances.data(), places.data()));
        if (count && s.first == run.cp && run.data->GetInitialSpacing() > 0) { XFLOAT initial = run.data->GetInitialSpacing() * size / CharacterSpacingScale; advances[0] += initial; places[0].AdvanceOffset += initial; }
        if (properties->GetCharacterSpacing()) IFC_FROM_HRESULT_RTS(glyphs->ApplyCharacterSpacing(properties->GetCharacterSpacing() * size / CharacterSpacingScale, !whole || last.data->GetSpaceLastCharacter(), &script, n, s.text.data(), s.clusters.data(), count, s.glyphProps.data(), advances.data(), places.data()));
        s.advances.resize(count); s.offsets.resize(count); for (XUINT32 i = 0; i < count; i++) { s.advances[i] = ToUnits(advances[i]); s.offsets[i].x = ToUnits(places[i].AdvanceOffset); s.offsets[i].y = ToUnits(places[i].AscenderOffset); }
    Cleanup:
        delete[] indices; delete[] glyphProperties; return txhr;
    }
    // the glyphs for the text that begins at cp; limit: where the line breaks inside a word, or -1
    Result::Enum Glyphs(int cp, int limit, std::shared_ptr<Stretch> &out, int *at)
    {
        Result::Enum txhr = Result::Success; int r = RunAt(cp), last = r; std::shared_ptr<Stretch> s;
        if (limit < 0) for (auto const &k : stretches) if (k->first <= cp && cp < k->end) {
            int i = 0, n = static_cast<int>(k->cps.size()); while (i < n && k->cps[i] < cp) i++;
            if (i < n && k->cps[i] == cp && (!k->shaped || !i || IsLSSpaceCharacter(k->text[i - 1]))) { out = k; *at = i; return txhr; } // letters may look different where a line begins inside a word
        }
        s = std::make_shared<Stretch>(); s->shaped = LsRun::GlyphBased(runs[r].data.get()); s->first = s->shaped ? cp : runs[r].cp;
        for (int i = r; i < static_cast<int>(runs.size()); i++) {
            Run const &run = runs[i]; if (run.hidden) continue;
            if (!run.Visible() || run.tab || !run.data->GetFontFace()) break;
            if (i != r && (!s->shaped || !LsRun::GlyphBased(run.data.get()) || !SameForShaping(runs[last], run) || s->text.size() > 30000)) break;
            last = i; for (int c = Math::Max(run.cp, s->first); c < run.cp + run.length && (limit < 0 || c < limit); c++) { s->text += run.Text()->GetCharacters()[c - run.cp]; s->cps.push_back(c); s->runs.push_back(i); }
            if (limit >= 0 && limit <= run.cp + run.length) break;
        }
        IFC_EXPECT_RTS(!s->text.empty()); s->end = s->cps.back() + 1;
        if (s->shaped) IFCTEXT(Shape(*s, runs[r], runs[last], s->end == runs[last].cp + runs[last].length)) else IFCTEXT(MeasurePlain(*s, runs[r]));
        *at = s->shaped ? 0 : cp - s->first; if (limit < 0) stretches.push_back(s);
        out = s;
    Cleanup:
        return txhr;
    }
    // the cluster that begins with character i of a stretch
    void TakeCluster(std::shared_ptr<Stretch> const &s, int i, Cell &c) const
    {
        int n = static_cast<int>(s->text.size()), j = i + 1; while (j < n && s->clusters[j] == s->clusters[i]) j++;
        c.kind = Kind::Text; c.stretch = s; c.c0 = i; c.c1 = j; c.g0 = s->clusters[i]; c.g1 = j < n ? s->clusters[j] : static_cast<int>(s->glyphs.size()); c.cp = s->cps[i]; c.cpEnd = s->cps[j - 1]; c.chars = j - i; c.run = s->runs[i]; c.level = runs[c.run].data->GetBidiLevel();
        c.width = 0; for (int g = c.g0; g < c.g1; g++) c.width += s->advances[g]; c.space = c.chars == 1 && IsLSSpaceCharacter(s->text[i]);
        auto b = LsRun::Breaks(runs[c.run].data.get()); c.before = b && CanBreak(b[c.cp - runs[c.run].cp].breakConditionBefore); auto const &e = runs[s->runs[j - 1]]; auto f = LsRun::Breaks(e.data.get()); c.after = f && CanBreak(f[c.cpEnd - e.cp].breakConditionAfter);
    }
    Result::Enum Heights(Run &r, DirectUI::TextLineBounds bounds)
    {
        Result::Enum txhr = Result::Success; XFLOAT baseline, spacing, size;
        if (!r.measured) { auto p = r.Text()->GetProperties(); IFC_FROM_HRESULT_RTS(p->GetFontTypeface()->GetCompositeFontFamily()->GetTextLineBoundsMetrics(bounds, &baseline, &spacing)); size = p->GetFontSize(); r.ascent = ToUnits(baseline * size * r.data->GetFontScale()); r.height = ToUnits(spacing * size * r.data->GetFontScale()); r.measured = true; }
    Cleanup:
        return txhr;
    }
};

class Cache final : public TextRunCache { public: std::shared_ptr<Paragraph> paragraph; void Clear() override { paragraph.reset(); } };
class Break final : public TextLineBreak {};

enum class Ending { Paragraph, NewLine, Wrapped };
enum class Mode { Line, Words, Characters, Clip }; // a line as it is, or shortened

class Line final : public TextLine
{
public:
    Line(std::shared_ptr<Paragraph> p, TextSource *source, TextParagraphProperties *properties, int first) : m_p(std::move(p)), m_first(first)
    {
        m_width = m_widthIncludingTrailingWhitespace = m_start = m_height = m_textHeight = m_baseline = m_textBaseline = m_overhangLeading = m_overhangTrailing = 0; m_length = m_trailingWhitespaceLength = m_newlineLength = m_dependentLength = 0; m_pTextLineBreak = nullptr;
        Hold(m_source, source); Hold(m_properties, properties); m_alignmentFollowsReadingOrder = m_p->flow == properties->GetFlowDirection();
    }
    Result::Enum Format(float width, Mode mode);
    Result::Enum Arrange(XRECTF const &bounds) override;
    Result::Enum Draw(TextDrawingContext *context, XPOINTF const &origin, XFLOAT viewportWidth) override;
    Result::Enum Collapse(XFLOAT width, DirectUI::TextTrimming style, TextCollapsingSymbol *symbol, TextLine **out) override;
    bool HasCollapsed() const override { return m_collapsed; }
    bool HasMultiCharacterClusters() const override { return m_clusters; }
    Result::Enum GetCharacterHitFromDistance(XFLOAT distance, CharacterHit *hit) const override;
    Result::Enum GetDistanceFromCharacterHit(CharacterHit const &hit, XFLOAT *distance) const override;
    Result::Enum GetPreviousCaretCharacterHit(CharacterHit const &hit, CharacterHit *out) const override;
    Result::Enum GetNextCaretCharacterHit(CharacterHit const &hit, CharacterHit *out) const override;
    Result::Enum GetTextBounds(XINT32 first, XINT32 length, XUINT32 *count, TextBounds **bounds) const override;
    FlowDirection::Enum GetDetectedParagrahDirection() const override { return m_p->detected; }
    FlowDirection::Enum GetParagrahDirection() const override { return m_p->flow; }
private:
    std::shared_ptr<Paragraph> m_p; TextSource *m_source = nullptr; TextParagraphProperties *m_properties = nullptr; TextCollapsingSymbol *m_symbol = nullptr;
    int m_first, m_column = 0, m_content = 0, m_end = 0, m_clip = INT_MAX; float m_formattingWidth = 0; bool m_collapsed = false, m_clusters = false; Ending m_ending = Ending::Paragraph; std::vector<Cell> m_cells; // the first m_content of them are the line, the rest hangs out behind it
    ~Line() override { ReleaseInterface(m_pTextLineBreak); ReleaseInterface(m_symbol); ReleaseInterface(m_source); ReleaseInterface(m_properties); }
    Result::Enum Fill(Mode mode);
    Result::Enum Measure(Mode mode);
    void Place(int a, int b, int level, int from, int width, bool reversed);
    void Justify(int width);
    Result::Enum Bearing(Cell const &c, bool nearer, int *out) const;
    Cell const *At(int cp) const { Cell const *found = m_cells.empty() ? nullptr : &m_cells[0]; for (auto const &c : m_cells) { if (c.cp > cp) break; found = &c; } return found; } // the one that holds the character, or the one before it, or the first
    Result::Enum StopsInside(Cell const &c, bool *every) const;
    Result::Enum Inside(Cell const &c, int offset, bool trailing, int *distance) const;
    Result::Enum Closest(int cp, int *left, int *next, bool *found) const;
    bool NextVisible(int cp, int *out) const;
    Result::Enum DrawLines(TextDrawingContext *context, int x, int y, bool under) const;
    int Physical(int origin, int u) const { return m_p->flow == FlowDirection::RightToLeft ? origin - u : origin + u; }
};

// takes what fits: fills m_cells, m_end and m_ending
Result::Enum Line::Fill(Mode mode)
{
    Result::Enum txhr = Result::Success; auto wrapping = m_properties->GetTextWrapping(); bool breaks = mode != Mode::Line || wrapping != DirectUI::TextWrapping::NoWrap, atNext = false, cut = false; int pen = m_first == 0 ? ToUnits(m_properties->GetFirstLineIndent()) : 0, tabs = ToUnits(m_properties->GetDefaultIncrementalTab()), possible = 0, cp = m_first;
    bool after = false; // may the line break behind the last character that is not a space
    // takes in one thing; true: the line ends before it
    auto add = [&](Cell &c) {
        if (c.space) { pen += c.width; m_cells.push_back(c); return false; }
        if (!m_cells.empty() && mode != Mode::Characters && (c.kind == Kind::Tab || c.before || after)) { possible = static_cast<int>(m_cells.size()); if (atNext) return true; }
        if (c.kind == Kind::Tab) c.width = tabs > 0 ? (pen / tabs + 1) * tabs - pen : 0;
        if (breaks && !atNext && pen + c.width > m_column) {
            if (mode == Mode::Clip || (!possible && mode == Mode::Line && wrapping == DirectUI::TextWrapping::WrapWholeWords)) atNext = true; // on to the next place where it may break
            else if (!m_cells.empty()) { if (!possible) possible = static_cast<int>(m_cells.size()); return true; }
        }
        after = c.after; pen += c.width; m_cells.push_back(c); return false;
    };
    for (int r = m_p->RunAt(cp); !cut; ) {
        Run &run = m_p->runs[r]; Cell c; c.run = r; c.cp = cp; c.cpEnd = run.cp + run.length - 1; c.level = run.data->GetBidiLevel();
        if (run.type == TextRunType::EndOfParagraph) { m_ending = Ending::Paragraph; m_end = run.cp + run.length; break; }
        if (run.type == TextRunType::EndOfLine) { c.kind = Kind::NewLine; c.level = m_p->flow == FlowDirection::RightToLeft; c.width = pen < m_column; m_cells.push_back(c); m_ending = Ending::NewLine; m_end = run.cp + run.length; break; }
        if (run.type == TextRunType::Object) {
            ObjectRunMetrics m = {}; XPOINTF at = { FromUnits(pen), 0 }; auto p = run.Object()->GetProperties(); auto b = LsRun::Breaks(run.data.get()); float extra = run.data->GetInitialSpacing() / CharacterSpacingScale * p->GetFontSize();
            IFCTEXT(run.Object()->Format(m_source, Math::Max(0.0f, FromUnits(m_column - pen)), at, &m)); if (run.data->GetSpaceLastCharacter()) extra += p->GetCharacterSpacing() / CharacterSpacingScale * p->GetFontSize();
            c.kind = Kind::Object; c.width = ToUnits(m.width) + ToUnits(extra); c.ascent = ToUnits(m.baseline); c.height = ToUnits(m.height); c.before = b && CanBreak(b[0].breakConditionBefore); c.after = b && CanBreak(b[run.length - 1].breakConditionAfter); cut = add(c);
        } else if (run.tab) { auto b = LsRun::Breaks(run.data.get()); c.kind = Kind::Tab; c.before = true; c.after = b && CanBreak(b[0].breakConditionAfter); cut = add(c); }
        else if (run.Visible() && run.data->GetFontFace()) {
            std::shared_ptr<Stretch> s; int i = 0, n; IFCTEXT(m_p->Glyphs(cp, -1, s, &i)); n = static_cast<int>(s->text.size());
            while (i < n && !cut) { m_p->TakeCluster(s, i, c); i = c.c1; cut = add(c); }
            if (!cut) { cp = s->cps.back() + 1; r = s->runs.back(); if (cp == m_p->runs[r].cp + m_p->runs[r].length) r++; continue; }
        }
        cp = run.cp + run.length; r++;
    }
    if (cut) {
        std::vector<Cell> rest(m_cells.begin() + possible, m_cells.end()); m_cells.resize(possible); m_ending = Ending::Wrapped; m_end = m_cells.back().cpEnd + 1;
        // the break is inside a word whose letters depend on each other: make the glyphs of this part again, without what follows
        auto const &last = m_cells.back(); if (last.kind == Kind::Text && last.stretch->shaped && !last.space && last.c1 < static_cast<int>(last.stretch->text.size())) {
            auto old = last.stretch; int k = static_cast<int>(m_cells.size()); while (k > 0 && m_cells[k - 1].stretch == old) k--;
            std::shared_ptr<Stretch> s; int i = 0; IFCTEXT(m_p->Glyphs(m_cells[k].cp, m_end, s, &i)); m_cells.resize(k); while (i < static_cast<int>(s->text.size())) { Cell c; m_p->TakeCluster(s, i, c); i = c.c1; m_cells.push_back(c); }
        }
    }
    for (auto const &c : m_cells) m_clusters |= c.chars > 1;
Cleanup:
    return txhr;
}

// gives the cells a..b their places: they fill width units of flow from "from" on, in the paragraph's direction or against it. What has a higher level is a stretch of its own, turned around.
void Line::Place(int a, int b, int level, int from, int width, bool reversed)
{
    int pen = 0;
    for (int i = a; i < b; ) {
        int j = i + 1, w = m_cells[i].width; if (m_cells[i].level > level) for (; j < b && m_cells[j].level > level; j++) w += m_cells[j].width;
        int nearer = reversed ? from + width - pen - w : from + pen;
        if (m_cells[i].level > level) Place(i, j, level + 1, nearer, w, !reversed); else { m_cells[i].u = nearer; m_cells[i].reversed = reversed; }
        pen += w; i = j;
    }
}

// shares what is left of the line among the spaces behind the last tab
void Line::Justify(int width)
{
    int spaces = 0, from = 0, left = m_column - width; for (int i = 0; i < m_content; i++) { if (m_cells[i].kind == Kind::Tab) { from = i + 1; spaces = 0; } else if (m_cells[i].space) spaces++; }
    if (left <= 0 || !spaces) return;
    for (int i = from; i < m_content; i++) if (m_cells[i].space) { m_cells[i].extra = (left + spaces - 1) / spaces; left -= m_cells[i].extra; spaces--; m_cells[i].width += m_cells[i].extra; }
}

// the empty part of a glyph's own box, at the near or the far side of the line (as LineServicesGetAlignmentHelper)
Result::Enum Line::Bearing(Cell const &c, bool nearer, int *out) const
{
    Result::Enum txhr = Result::Success; FssGlyphMetrics glyph; FssFontMetrics font; *out = 0;
    if (c.kind == Kind::Text && c.g1 > c.g0) {
        auto const &run = m_p->runs[c.run]; auto face = run.data->GetFontFace(); bool left = nearer == (m_p->flow == FlowDirection::LeftToRight); XUINT16 index = c.stretch->glyphs[left == !(c.level & 1) ? c.g0 : c.g1 - 1];
        IFC_FROM_HRESULT_RTS(face->GetDesignGlyphMetrics(&index, 1, &glyph, FALSE)); face->GetMetrics(&font); int d = left ? glyph.LeftSideBearing : glyph.RightSideBearing; if (d > 0) *out = ToUnits(d * (run.Text()->GetProperties()->GetFontSize() * run.data->GetFontScale() / font.DesignUnitsPerEm));
    }
Cleanup:
    return txhr;
}

Result::Enum Line::Measure(Mode mode)
{
    Result::Enum txhr = Result::Success; int indent = m_first == 0 ? ToUnits(m_properties->GetFirstLineIndent()) : 0, base = m_p->flow == FlowDirection::RightToLeft ? 1 : 0, n = static_cast<int>(m_cells.size()), width = 0, all, ascent = 0, descent = 0, tallest = 0, nearer = 0, farther = 0; bool plain = false; float spacing = 0;
    for (m_content = n; m_content > 0 && (m_cells[m_content - 1].space || m_cells[m_content - 1].kind == Kind::NewLine); ) m_content--;
    // spaces at the end of a stretch that runs against the line hang out of it only when that stretch is the whole line; otherwise they stay between it and the rest
    for (int i = 0; i < m_content; i++) plain |= m_cells[i].level == base;
    if (plain) while (m_content < n && m_cells[m_content].space && m_cells[m_content].level != base) m_content++;
    for (int i = 0; i < m_content; i++) width += m_cells[i].width;
    if (mode == Mode::Line && m_ending == Ending::Wrapped && m_properties->GetTextWrapping() != DirectUI::TextWrapping::NoWrap && m_properties->GetFlags(TextParagraphProperties::Flags::Justify)) { Justify(indent + width); width = 0; for (int i = 0; i < m_content; i++) width += m_cells[i].width; }
    if (m_content && m_properties->GetFlags(TextParagraphProperties::Flags::TrimSideBearings)) {
        Cell const *l = &m_cells[0], *r = &m_cells[m_content - 1]; IFCTEXT(Bearing(*l, true, &nearer)); IFCTEXT(Bearing(*r, false, &farther));
    }
    Place(0, m_content, base, indent - nearer, width, false);
    all = width = indent - nearer + width; if (mode == Mode::Clip && width > m_column) all = width = m_clip = m_column;
    // what hangs out: behind the line, or, if the line is one stretch against the direction, in front of it
    for (int i = m_content, out = indent - nearer; i < n; i++) { Cell &c = m_cells[i]; bool against = m_content && !plain && c.level != base; c.reversed = against && ((c.level ^ base) & 1); if (against) { out -= c.width; c.u = out; } else c.u = all; all += c.width; }
    for (int i = 0; i < (m_ending == Ending::Wrapped ? m_content : n); i++) {
        Cell const &c = m_cells[i]; int a = c.ascent, h = c.height; if (c.kind == Kind::Text || c.kind == Kind::Tab) { Run &r = m_p->runs[c.run]; IFCTEXT(m_p->Heights(r, m_properties->GetTextLineBounds())); a = r.ascent; h = r.height; }
        ascent = Math::Max(ascent, a); descent = Math::Max(descent, h - a); tallest = Math::Max(tallest, h);
    }
    if (tallest || width > indent) { m_textHeight = FromUnits(Math::Max(tallest, ascent + descent)); m_textBaseline = FromUnits(ascent); }
    else { auto p = m_properties->GetDefaultTextRunProperties(); XFLOAT baseline, line; IFC_FROM_HRESULT_RTS(p->GetFontTypeface()->GetCompositeFontFamily()->GetTextLineBoundsMetrics(m_properties->GetTextLineBounds(), &baseline, &line)); m_textHeight = line * p->GetFontSize(); m_textBaseline = baseline * p->GetFontSize(); }
    m_height = m_textHeight; m_baseline = m_textBaseline; m_start = FromUnits(indent); m_length = m_end - m_first; if (m_ending == Ending::NewLine) m_newlineLength = m_cells.back().cpEnd - m_cells.back().cp + 1;
    m_trailingWhitespaceLength = m_content < n ? m_end - m_cells[m_content].cp : m_newlineLength;
    // the spacing behind the last character is not part of the line (as LsTextLine::DetermineTrailingCharacterSpacing)
    for (int r = m_p->RunAt(m_end - 1); r >= 0 && m_p->runs[r].cp + m_p->runs[r].length > m_first; r--) {
        Run const &run = m_p->runs[r]; if (run.type != TextRunType::Text && run.type != TextRunType::Object) continue;
        if (run.data->GetSpaceLastCharacter()) { auto p = run.type == TextRunType::Text ? run.Text()->GetProperties() : run.Object()->GetProperties(); spacing = p->GetCharacterSpacing() / CharacterSpacingScale * p->GetFontSize(); } break;
    }
    m_width = Math::Max(0.0f, FromUnits(width - farther) - spacing); m_widthIncludingTrailingWhitespace = Math::Max(0.0f, FromUnits(all) - spacing);
Cleanup:
    return txhr;
}

Result::Enum Line::Format(float width, Mode mode)
{
    Result::Enum txhr = Result::Success; m_formattingWidth = width; m_column = ToUnits(width);
    IFCTEXT(Fill(mode)); IFCTEXT(Measure(mode)); if (mode == Mode::Line && m_ending != Ending::Paragraph) m_pTextLineBreak = new Break();
Cleanup:
    return txhr;
}

Result::Enum Line::Collapse(XFLOAT width, DirectUI::TextTrimming style, TextCollapsingSymbol *symbol, TextLine **out)
{
    Result::Enum txhr = Result::Success; Line *l = new Line(m_p, m_source, m_properties, m_first); *out = nullptr; l->m_collapsed = true; Hold(l->m_symbol, symbol);
    IFCTEXT(l->Format(Math::Max(0.0f, width - (symbol ? symbol->GetWidth() : 0)), style == DirectUI::TextTrimming::Clip ? Mode::Clip : style == DirectUI::TextTrimming::CharacterEllipsis ? Mode::Characters : Mode::Words));
    l->m_formattingWidth = width; if (symbol) l->m_width += symbol->GetWidth(); l->m_widthIncludingTrailingWhitespace = l->m_width; l->m_length = m_length; l->m_newlineLength = m_newlineLength; l->m_trailingWhitespaceLength = 0; *out = l; l = nullptr;
Cleanup:
    ReleaseInterface(l); return txhr;
}

Result::Enum Line::Arrange(XRECTF const &bounds)
{
    Result::Enum txhr = Result::Success;
    for (auto const &c : m_cells) if (c.kind == Kind::Object) {
        XPOINTF p = { bounds.X + FromUnits(c.u), bounds.Y + m_baseline - FromUnits(c.ascent) };
        if (!m_alignmentFollowsReadingOrder) { p.x = bounds.X + bounds.Width - p.x - FromUnits(c.width); auto a = m_properties->GetTextAlignment(); if (a == DirectUI::TextAlignment::Right || a == DirectUI::TextAlignment::DetectFromContent) p.x += m_formattingWidth - bounds.Width; }
        IFCTEXT(m_p->runs[c.run].Object()->Arrange(p));
    }
Cleanup:
    return txhr;
}

// underlines or strike-through lines: one line under neighbors that have the same brush
Result::Enum Line::DrawLines(TextDrawingContext *context, int x, int y, bool under) const
{
    Result::Enum txhr = Result::Success;
    for (int i = 0; i < m_content; ) {
        auto has = [&](Cell const &c) { if (c.kind != Kind::Text && c.kind != Kind::Tab) return false; auto p = m_p->runs[c.run].Text()->GetProperties(); return under ? p->HasUnderline() : p->HasStrikethrough(); };
        auto measure = [&](Cell const &c, int *offset, int *thick) { auto const &run = m_p->runs[c.run]; FssFontMetrics f; run.data->GetFontFace()->GetMetrics(&f); float s = run.Text()->GetProperties()->GetFontSize() * run.data->GetFontScale() / f.DesignUnitsPerEm; *offset = ToUnits(-static_cast<float>(under ? f.UnderlinePosition : f.StrikethroughPosition) * s); *thick = ToUnits(static_cast<float>(under ? f.UnderlineThickness : f.StrikethroughThickness) * s); };
        Cell const &a = m_cells[i]; if (!has(a) || !m_p->runs[a.run].data->GetFontFace()) { i++; continue; }
        int offset, thick, width = 0, j = i; auto const &brush = m_p->runs[a.run].Text()->GetProperties()->GetForegroundBrushSource(); measure(a, &offset, &thick);
        for (; j < m_content && has(m_cells[j]) && m_cells[j].level == a.level && m_p->runs[m_cells[j].run].Text()->GetProperties()->GetForegroundBrushSource() == brush; j++) {
            if (m_cells[j].run != m_cells[i].run && m_p->runs[m_cells[j].run].data->GetFontFace()) { int o, t; measure(m_cells[j], &o, &t); if (under) { offset = Math::Max(offset, o); thick = Math::Max(thick, t); } else if (o != offset || t != thick) break; }
            width += m_cells[j].width;
        }
        // the whole line from its left end: a clipped one is only shorter
        int start = Physical(x, a.reversed ? a.u + a.width : a.u), left = a.level & 1 ? start - width : start, right = left + width; if (m_clip != INT_MAX) { int c = Physical(x, m_clip); if (m_p->flow == FlowDirection::RightToLeft) left = Math::Max(left, c); else right = Math::Min(right, c); }
        if (right > left) { XPOINTF p = { FromUnits(left), FromUnits(y + offset) }; IFCTEXT(context->DrawLine(p, FromUnits(right - left), FromUnits(thick), 0, brush, nullptr)); }
        i = j;
    }
Cleanup:
    return txhr;
}

Result::Enum Line::Draw(TextDrawingContext *context, XPOINTF const &origin, XFLOAT viewportWidth)
{
    Result::Enum txhr = Result::Success; bool rtl = m_p->flow == FlowDirection::RightToLeft; float top = origin.y + m_baseline; int x = ToUnits(rtl ? viewportWidth - origin.x : origin.x), y = ToUnits(top), n = static_cast<int>(m_cells.size()); IFC_EXPECT_RTS(context);
    IFCTEXT(DrawLines(context, x, y, true));
    for (int i = 0; i < n; ) {
        Cell const &a = m_cells[i]; if (a.kind != Kind::Text || (m_clip != INT_MAX && i >= m_content)) { i++; continue; }
        int j = i + 1, width = a.width; while (j < n && j != m_content && m_cells[j].kind == Kind::Text && m_cells[j].stretch == a.stretch && m_cells[j].run == a.run && m_cells[j].c0 == m_cells[j - 1].c1 && m_cells[j].level == a.level) width += m_cells[j++].width;
        auto const &run = m_p->runs[a.run]; auto const &s = *a.stretch; auto properties = run.Text()->GetProperties(); int c1 = m_cells[j - 1].c1, g1 = m_cells[j - 1].g1, glyphs = g1 - a.g0, start = Physical(x, a.reversed ? a.u + a.width : a.u); float size = properties->GetFontSize() * run.data->GetFontScale(); XRECTF_RB clip = {}, *clipped = nullptr;
        if (m_clip != INT_MAX) { float edge = FromUnits(Physical(x, m_clip) - start); clip.left = clip.top = XFLOAT_MIN; clip.right = clip.bottom = XFLOAT_MAX; (rtl ? clip.left : clip.right) = edge; clipped = &clip; }
        if (glyphs > 0 && !s.shaped) {
            auto g = new FssGlyphRun(); auto indices = new XUINT16[glyphs]; auto advances = new XFLOAT[glyphs]; for (int k = i, o = 0; k < j; k++) for (int q = m_cells[k].g0; q < m_cells[k].g1; q++, o++) { indices[o] = s.glyphs[q]; advances[o] = FromUnits(s.advances[q] + (q == m_cells[k].g0 ? m_cells[k].extra : 0)); }
            g->FontFace = run.data->GetFontFace(); g->FontEmSize = size; g->GlyphCount = glyphs; g->GlyphIndices = indices; g->GlyphAdvances = advances; g->GlyphOffsets = nullptr; g->IsSideways = false; g->BidiLevel = a.level; AddRefInterface(g->FontFace);
            XPOINTF p = { FromUnits(start), FromUnits(y) }; IFC_FROM_HRESULT_RTS(context->DrawGlyphRun(p, FromUnits(width), g, properties->GetForegroundBrushSource(), clipped)); // takes g over
        } else if (glyphs > 0) {
            std::vector<XUINT16> clusters(c1 - a.c0); for (int k = a.c0; k < c1; k++) clusters[k - a.c0] = s.clusters[k] - a.g0;
            std::vector<XLONG> natural(s.advances.begin() + a.g0, s.advances.begin() + g1), advances = natural; for (int k = i; k < j; k++) if (m_cells[k].extra) advances[m_cells[k].g1 - 1 - a.g0] += m_cells[k].extra;
            XPOINT p = { start, y }; IFC_FROM_HRESULT_RTS(context->DrawGlyphs(p, width, s.text.data() + a.c0, clusters.data(), s.textProps.data() + a.c0, c1 - a.c0, s.glyphs.data() + a.g0, s.glyphProps.data() + a.g0, advances.data(), natural.data(), s.offsets.data() + a.g0, glyphs, run.data->GetFontFace(), size, FALSE, a.level, &LsRun::Script(run.data.get()), properties->GetForegroundBrushSource(), clipped));
        }
        i = j;
    }
    IFCTEXT(DrawLines(context, x, y, false));
    if (m_symbol) { XPOINTF p = { origin.x + m_width - m_symbol->GetWidth(), top }; IFCTEXT(m_symbol->Draw(context, p, viewportWidth, m_p->flow)); }
Cleanup:
    return txhr;
}

// may the caret stand between the characters of one cluster (as StopAtEachCharacterInCell)
Result::Enum Line::StopsInside(Cell const &c, bool *every) const
{
    Result::Enum txhr = Result::Success; bool restricted = false; *every = c.kind != Kind::Object;
    if (c.kind == Kind::Text && c.chars > 1) {
        auto const &text = c.stretch->text; if (UnicodeData::CharacterProperties::IsExtendedCharacter(text[c.c0])) *every = false;
        IFC_FROM_HRESULT_RTS(m_p->scripts->IsRestrictCaretToClusters(&LsRun::Script(m_p->runs[c.run].data.get()), &restricted)); if (restricted) *every = false;
        int from = m_p->runs[c.run].cp + m_p->runs[c.run].length; for (int i = c.c0; i < c.c1 && c.stretch->cps[i] < from; i++) if (UnicodeData::CharacterProperties::IsSimpleCombiningMark(text[i])) *every = false; // only in the run the cluster begins in: measured
    }
Cleanup:
    return txhr;
}
// how far into the cluster its character number "offset" is (as LsTextLine::GetDistanceInsideTextCell)
Result::Enum Line::Inside(Cell const &c, int offset, bool trailing, int *distance) const
{
    Result::Enum txhr = Result::Success; bool every; int stops = c.cpEnd - c.cp + 1, at = 0; IFCTEXT(StopsInside(c, &every)); if (!every) stops = 1;
    for (int i = 1; i <= stops; i++) { int step = c.width / stops + (i <= c.width % stops); if (offset < i) { if (trailing) at += step; break; } at += step; }
    *distance = c.Start() + (c.reversed ? -at : at);
Cleanup:
    return txhr;
}
Result::Enum Line::GetCharacterHitFromDistance(XFLOAT distance, CharacterHit *hit) const
{
    Result::Enum txhr = Result::Success; int x = ToUnits(distance), nearest = INT_MAX; Cell const *c = nullptr; hit->firstCharacterIndex = m_first; hit->trailingLength = 0;
    for (auto const &k : m_cells) if (k.width > 0 && k.kind != Kind::NewLine) { int away = x < k.u ? k.u - x : x >= k.u + k.width ? x - (k.u + k.width) + 1 : 0; if (away < nearest) { nearest = away; c = &k; } }
    if (c) {
        bool every; IFCTEXT(StopsInside(*c, &every)); int stops = every ? c->cpEnd - c->cp + 1 : 1, next = every ? 1 : c->cpEnd - c->cp + 1, i; x = c->reversed ? c->Start() - x : x - c->Start();
        for (i = 0; i < stops; i++) { int step = c->width / stops + (i < c->width % stops); if (x <= step) { hit->firstCharacterIndex = c->cp + i; hit->trailingLength = x > step / 2 ? next : 0; break; } x -= step; }
        if (i == stops) { hit->firstCharacterIndex = c->cp + stops - 1; hit->trailingLength = next; }
    }
Cleanup:
    return txhr;
}
Result::Enum Line::GetDistanceFromCharacterHit(CharacterHit const &hit, XFLOAT *distance) const
{
    Result::Enum txhr = Result::Success; int x = 0; *distance = 0;
    if (hit.firstCharacterIndex >= static_cast<XINT32>(m_first + m_length)) *distance = m_widthIncludingTrailingWhitespace;
    else if (Cell const *c = At(hit.firstCharacterIndex)) { IFCTEXT(Inside(*c, hit.firstCharacterIndex - c->cp, hit.trailingLength != 0, &x)); *distance = FromUnits(x); }
Cleanup:
    return txhr;
}
// the place for the caret at or before a character, and how far it is to the next (as LsTextLine::GetClosestCaretIndex)
Result::Enum Line::Closest(int cp, int *left, int *next, bool *found) const
{
    Result::Enum txhr = Result::Success; bool every; Cell const *c = At(cp); *left = cp; *next = 1; *found = false; if (!c) return txhr;
    IFCTEXT(StopsInside(*c, &every)); *found = cp >= c->cp;
    if (!*found) *next = every ? 1 : c->cp - cp; else if (every) *left = Math::Min(cp, c->cpEnd); else { *left = c->cp; *next = c->cpEnd - c->cp + 1; }
Cleanup:
    return txhr;
}
bool Line::NextVisible(int cp, int *out) const
{
    for (int r = m_p->RunAt(cp); cp < static_cast<int>(m_first + m_length) && r < static_cast<int>(m_p->runs.size()); r++) { Run const &run = m_p->runs[r]; if (run.type == TextRunType::Text || run.type == TextRunType::Object) { *out = Math::Max(cp, run.cp); return *out < static_cast<int>(m_first + m_length); } cp = run.cp + run.length; }
    return false;
}
Result::Enum Line::GetPreviousCaretCharacterHit(CharacterHit const &hit, CharacterHit *out) const
{
    Result::Enum txhr = Result::Success; int left, next; bool found; if (!out) return Result::InvalidParameter; if (m_collapsed) return Result::InvalidOperation; *out = hit;
    IFCTEXT(Closest(hit.firstCharacterIndex, &left, &next, &found)); if (found && !hit.trailingLength && m_first < left && left == hit.firstCharacterIndex) IFCTEXT(Closest(hit.firstCharacterIndex - 1, &left, &next, &found));
    if (found) { out->firstCharacterIndex = left; out->trailingLength = 0; }
Cleanup:
    return txhr;
}
Result::Enum Line::GetNextCaretCharacterHit(CharacterHit const &hit, CharacterHit *out) const
{
    Result::Enum txhr = Result::Success; int cp, left, next; bool found; if (!out) return Result::InvalidParameter; if (m_collapsed) return Result::InvalidOperation; *out = hit;
    if (NextVisible(hit.firstCharacterIndex, &cp)) {
        IFCTEXT(Closest(cp, &left, &next, &found)); if (hit.trailingLength && hit.firstCharacterIndex + hit.trailingLength == left + next) { found = NextVisible(left + next, &cp); if (found) IFCTEXT(Closest(cp, &left, &next, &found)); }
        if (found) { out->firstCharacterIndex = left; out->trailingLength = next; }
    }
Cleanup:
    return txhr;
}
// the rectangles of a range of characters, one for each stretch of one direction; a stretch that lies whole inside another belongs to that one's rectangle
Result::Enum Line::GetTextBounds(XINT32 first, XINT32 length, XUINT32 *count, TextBounds **bounds) const
{
    Result::Enum txhr = Result::Success; int end = m_first + static_cast<int>(m_length); std::vector<TextBounds> found; *count = 0; *bounds = nullptr;
    if (length < 0) { first += length; length = -length; } if (first < m_first) { length += first - m_first; first = m_first; } if (first > end - length) length = end - first;
    int last = first + length - 1, n = static_cast<int>(m_cells.size()); Cell const *a = At(first), *b = At(last);
    if (!a || !b) { *bounds = new TextBounds[1](); *count = 1; (*bounds)[0].flowDirection = FlowDirection::LeftToRight; return txhr; }
    for (int i = static_cast<int>(a - m_cells.data()), z = static_cast<int>(b - m_cells.data()); i <= z && i < n; ) {
        int j = i, level = m_cells[i].level, from, to; for (int k = i + 1; k <= z && m_cells[k].level >= level; k++) if (m_cells[k].level == level) j = k;
        Cell const &s = m_cells[i], &e = m_cells[j]; if (&s == a) IFCTEXT(Inside(s, first - s.cp, first > s.cpEnd, &from)) else from = s.Start(); if (&e == b) IFCTEXT(Inside(e, last - e.cp, last >= e.cp, &to)) else to = e.Finish();
        if (from != to && m_height != 0) { TextBounds t; t.rect.X = FromUnits(Math::Min(from, to)); t.rect.Width = FromUnits(Math::Max(from, to) - Math::Min(from, to)); t.rect.Y = 0; t.rect.Height = m_height; t.flowDirection = level & 1 ? FlowDirection::RightToLeft : FlowDirection::LeftToRight; found.push_back(t); }
        i = j + 1;
    }
    if (found.empty()) { int from; TextBounds t; IFCTEXT(Inside(*a, first - a->cp, first > a->cpEnd, &from)); t.rect.X = FromUnits(from); t.rect.Width = 0; t.rect.Y = 0; t.rect.Height = m_height; t.flowDirection = a->level & 1 ? FlowDirection::RightToLeft : FlowDirection::LeftToRight; found.push_back(t); }
    *bounds = new TextBounds[found.size()]; *count = static_cast<XUINT32>(found.size()); for (size_t i = 0; i < found.size(); i++) (*bounds)[i] = found[i];
Cleanup:
    return txhr;
}

class Formatter final : public TextFormatter
{
    IFontAndScriptServices *m_services; // belongs to the text core, which owns the formatters too
public:
    explicit Formatter(IFontAndScriptServices *services) : m_services(services) {}
    Result::Enum FormatLine(TextSource *source, XUINT32 first, XFLOAT width, TextParagraphProperties *properties, TextLineBreak *, TextRunCache *cache, TextLine **out) override
    {
        Result::Enum txhr = Result::Success; Line *line = nullptr; std::shared_ptr<Paragraph> p; auto kept = static_cast<Cache *>(cache); int from = static_cast<int>(first); float widest = FromUnits(Widest), least = FromUnits(1); IFC_EXPECT_RTS(source); IFC_EXPECT_RTS(properties);
        if (kept) p = kept->paragraph; if (p && (from < p->first || from >= p->end)) p.reset();
        if (!p) { p = std::make_shared<Paragraph>(); IFCTEXT(p->Read(m_services, source, properties, from)); if (kept) kept->paragraph = p; }
        if (!(width >= 0 && width <= widest) || properties->GetTextWrapping() == DirectUI::TextWrapping::NoWrap) width = widest; else if (width < least) width = least;
        line = new Line(p, source, properties, from); IFCTEXT(line->Format(width, Mode::Line)); *out = line; line = nullptr;
    Cleanup:
        ReleaseInterface(line); return txhr;
    }
};
}

Result::Enum TextRunCache::Create(TextRunCache **cache) { *cache = new Cache(); return Result::Success; }
Result::Enum TextFormatter::Create(IFontAndScriptServices *services, TextFormatter **formatter) { *formatter = new Formatter(services); return Result::Success; }
