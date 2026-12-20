/*
 * Copyright (C) 2024, Robert Patterson
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */
#include <algorithm>

#include "gtest/gtest.h"

#include "mnxdom.h"

#include "test_utils.h"

using namespace mnx;

TEST(Layouts, FullScoreDetect)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "test_cases" / "chamberorch.json";
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(fullValidate(doc, inputPath));

    auto fullScoreLayout = doc.findFullScoreLayout();
    ASSERT_TRUE(fullScoreLayout);
    EXPECT_EQ(fullScoreLayout->id_or(""), "S0-ScrVw");
}

TEST(Layouts, BuildLayoutSpans)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "layoutspans.json";
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(validateSchema(doc, inputPath)) << "schema validatation failed"; // empty group means semantic fails: tested elsewhere

    doc.buildEntityMapFromIndex(mnx::validation::schemaValidate(doc, withIdCollection).ids.value());
    auto layout = doc.getEntityMap().tryGet<mnx::Layout>("S0-ScrVw");
    ASSERT_TRUE(layout);

    auto spans = util::buildLayoutSpans(layout.value());
    // Expected (after sorting):
    // Group A: [0,3], depth 0
    // Staff S0: [0,0], depth 2
    // Group B: [1,2], depth 1
    // Staff S1: [1,1], depth 3
    // Staff S2: [2,2], depth 3
    // Staff S3: [3,3], depth 2
    ASSERT_EQ(spans->size(), 6u);

    const auto& s = *spans;

    EXPECT_EQ(s[0].kind, mnx::util::LayoutSpan::Kind::Group);
    EXPECT_EQ(s[0].startIndex, 0u);
    EXPECT_EQ(s[0].endIndex, 3u);
    EXPECT_EQ(s[0].depth, 0u);
    ASSERT_TRUE(s[0].label.has_value());
    EXPECT_EQ(*s[0].label, "A");

    EXPECT_EQ(s[1].kind, mnx::util::LayoutSpan::Kind::Staff);
    EXPECT_EQ(s[1].startIndex, 0u);
    EXPECT_EQ(s[1].endIndex, 0u);
    EXPECT_EQ(s[1].depth, 2u);
    ASSERT_TRUE(s[1].label.has_value());
    EXPECT_EQ(*s[1].label, "S0");

    EXPECT_EQ(s[2].kind, mnx::util::LayoutSpan::Kind::Group);
    EXPECT_EQ(s[2].startIndex, 1u);
    EXPECT_EQ(s[2].endIndex, 2u);
    EXPECT_EQ(s[2].depth, 1u);
    ASSERT_TRUE(s[2].label.has_value());
    EXPECT_EQ(*s[2].label, "B");

    EXPECT_EQ(s[3].kind, mnx::util::LayoutSpan::Kind::Staff);
    EXPECT_EQ(s[3].startIndex, 1u);
    EXPECT_EQ(s[3].endIndex, 1u);
    EXPECT_EQ(s[3].depth, 3u);
    ASSERT_TRUE(s[3].label.has_value());
    EXPECT_EQ(*s[3].label, "S1");

    EXPECT_EQ(s[4].kind, mnx::util::LayoutSpan::Kind::Staff);
    EXPECT_EQ(s[4].startIndex, 2u);
    EXPECT_EQ(s[4].endIndex, 2u);
    EXPECT_EQ(s[4].depth, 3u);
    ASSERT_TRUE(s[4].label.has_value());
    EXPECT_EQ(*s[4].label, "S2");

    EXPECT_EQ(s[5].kind, mnx::util::LayoutSpan::Kind::Staff);
    EXPECT_EQ(s[5].startIndex, 3u);
    EXPECT_EQ(s[5].endIndex, 3u);
    EXPECT_EQ(s[5].depth, 2u);
    ASSERT_TRUE(s[5].label.has_value());
    EXPECT_EQ(*s[5].label, "S3");

    ASSERT_TRUE(s[0].labelRef.has_value());
    EXPECT_EQ(s[0].labelRef->ref, LabelRefType::ShortName);
    EXPECT_EQ(s[0].labelRef->target, "P1");
    EXPECT_FALSE(s[1].labelRef.has_value()); // labelRef on S0 is on its source, not the staff
    ASSERT_TRUE(s[2].labelRef.has_value());   // group B: omitted target is left to the application
    EXPECT_EQ(s[2].labelRef->ref, LabelRefType::Auto);
    EXPECT_FALSE(s[2].labelRef->target);
    ASSERT_TRUE(s[3].labelRef.has_value());   // staff S1: omitted target falls back to the first source's part
    EXPECT_EQ(s[3].labelRef->ref, LabelRefType::ShortName);
    EXPECT_EQ(s[3].labelRef->target, "P2");

    EXPECT_EQ(s[0].barlineOverride, StaffGroupBarlineOverride::None);
    EXPECT_EQ(s[1].barlineOverride, StaffGroupBarlineOverride::None);
    EXPECT_EQ(s[2].barlineOverride, StaffGroupBarlineOverride::Unified);
    EXPECT_EQ(s[3].barlineOverride, StaffGroupBarlineOverride::None);
    EXPECT_EQ(s[4].barlineOverride, StaffGroupBarlineOverride::None);
    EXPECT_EQ(s[5].barlineOverride, StaffGroupBarlineOverride::None);
}

TEST(Layouts, StaffGroupBarlineOverride)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "layoutspans.json";
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(validateSchema(doc, inputPath)) << "schema validation failed";

    doc.buildEntityMapFromIndex(mnx::validation::schemaValidate(doc, withIdCollection).ids.value());
    auto layout = doc.getEntityMap().tryGet<mnx::Layout>("S0-ScrVw");
    ASSERT_TRUE(layout);
    ASSERT_EQ(layout->content().size(), 1u);

    auto groupA = layout->content()[0].get<layout::Group>();
    EXPECT_FALSE(groupA.calcIsPartGroup());
    EXPECT_EQ(groupA.calcBarlineOverride(), StaffGroupBarlineOverride::None);

    ASSERT_EQ(groupA.content().size(), 4u);
    auto groupB = groupA.content()[1].get<layout::Group>();
    EXPECT_TRUE(groupB.calcIsPartGroup());
    EXPECT_EQ(groupB.calcBarlineOverride(), StaffGroupBarlineOverride::Unified);

    groupB.set_barlineStyle(StaffGroupBarlineStyle::Unified);
    EXPECT_EQ(groupB.calcBarlineOverride(), StaffGroupBarlineOverride::Unified);

    groupB.set_barlineStyle(StaffGroupBarlineStyle::Mensurstrich);
    EXPECT_EQ(groupB.calcBarlineOverride(), StaffGroupBarlineOverride::Mensurstrich);

    groupB.set_barlineStyle(StaffGroupBarlineStyle::Individual);
    EXPECT_EQ(groupB.calcBarlineOverride(), StaffGroupBarlineOverride::None);
}

TEST(Layouts, SquareBracket)
{
    const auto doc = mnx::Document::create(std::filesystem::path(MNX_W3C_EXAMPLES_PATH) / "bracket-square.json");
    auto group = doc.layouts().value()[0].content().get<mnx::layout::Group>(0)
        .content().get<mnx::layout::Group>(1);
    EXPECT_EQ(group.symbol(), mnx::LayoutSymbol::Square);
    group.set_symbol(mnx::LayoutSymbol::Square);
    EXPECT_EQ(mnx::json::parse(group.dump())["symbol"], "square");
    EXPECT_TRUE(mnx::validation::schemaValidate(doc));
}

TEST(Layouts, LabelRef)
{
    auto doc = mnx::Document();
    auto layout = doc.ensure_layouts().append();
    auto group = layout.content().appendGroup();
    auto staff = group.content().appendStaff();
    auto source = staff.sources().append("P1");

    EXPECT_FALSE(group.labelRef());
    EXPECT_FALSE(staff.labelRef());
    EXPECT_FALSE(source.labelRef());

    auto sourceRef = source.ensure_labelRef();
    EXPECT_EQ(sourceRef.ref(), LabelRefType::Auto); // MNX default
    EXPECT_FALSE(sourceRef.target());
    EXPECT_EQ(json::parse(sourceRef.dump()), json::object()); // default is not serialized

    sourceRef.set_ref(LabelRefType::Name);
    EXPECT_EQ(json::parse(sourceRef.dump()), (json{{"ref", "name"}}));

    auto staffRef = staff.ensure_labelRef();
    staffRef.set_ref(LabelRefType::ShortName);
    staffRef.set_target("P1");
    EXPECT_EQ(json::parse(staffRef.dump()), (json{{"ref", "shortName"}, {"target", "P1"}}));

    group.ensure_labelRef().set_ref(LabelRefType::Auto);
    EXPECT_EQ(json::parse(group.labelRef()->dump()), (json{{"ref", "auto"}}));

    ASSERT_TRUE(staff.labelRef());
    EXPECT_EQ(staff.labelRef()->target(), "P1");
    staff.clear_labelRef();
    EXPECT_FALSE(staff.labelRef());
}

TEST(Layouts, StaffSourceStaffDefaultsToOne)
{
    auto doc = mnx::Document();
    auto layout = doc.ensure_layouts().append();
    auto staff = layout.content().appendStaff();
    auto source = staff.sources().append("P1");

    EXPECT_EQ(source.staff(), 1); // MNX default
    EXPECT_FALSE(json::parse(source.dump()).contains("staff")); // default is not serialized

    source.set_staff(2);
    EXPECT_EQ(source.staff(), 2);
    EXPECT_EQ(json::parse(source.dump())["staff"], 2);

    // An omitted staff selects staff 1, so it is the same part staff as an explicit staff 1:
    // two such sources without voices are not distinguishable.
    source.clear_staff();
    auto explicitStaff1 = staff.sources().append("P1");
    explicitStaff1.set_staff(1);
    EXPECT_FALSE(util::analyzeLayoutStaffVoices(staff));

    explicitStaff1.set_staff(2);
    const auto keys = util::analyzeLayoutStaffVoices(staff);
    ASSERT_TRUE(keys);
    EXPECT_EQ(keys->size(), 2u);
    EXPECT_TRUE(keys->contains(util::StaffKey{"P1", 1}));
    EXPECT_TRUE(keys->contains(util::StaffKey{"P1", 2}));
}

TEST(Layouts, LayoutSpanLabelRefIsIndependent)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "layoutspans.json";
    std::optional<std::vector<util::LayoutSpan>> spans;
    {
        auto doc = mnx::Document::create(inputPath);
        doc.buildEntityMapFromIndex(mnx::validation::schemaValidate(doc, withIdCollection).ids.value());
        auto layout = doc.getEntityMap().tryGet<mnx::Layout>("S0-ScrVw");
        ASSERT_TRUE(layout);
        spans = util::buildLayoutSpans(layout.value());
        ASSERT_TRUE(spans);
        ASSERT_EQ(spans->size(), 6u);

        // The staff fallback target is applied to the span, not the document.
        auto staffS1 = layout->content()[0].get<layout::Group>().content()[1].get<layout::Group>()
                           .content()[0].get<layout::Staff>();
        ASSERT_TRUE(staffS1.labelRef());
        EXPECT_FALSE(staffS1.labelRef()->target());
    }
    // The document is gone; spans remain valid and freely assignable.
    EXPECT_EQ((*spans)[0].labelRef->ref, LabelRefType::ShortName);
    EXPECT_EQ((*spans)[0].labelRef->target, "P1");
    EXPECT_EQ((*spans)[3].labelRef->target, "P2");
    (*spans)[0] = (*spans)[3];
    EXPECT_EQ((*spans)[0].labelRef->target, "P2");
    auto copy = *spans;
    *spans = copy;
    EXPECT_EQ((*spans)[3].labelRef->ref, LabelRefType::ShortName);
}

TEST(Layouts, BuildDefaultLayoutSpans)
{
    auto doc = mnx::Document();
    auto flute = doc.parts().append();
    doc.assignId(flute, "flute");
    flute.set_name("Flute");
    auto piano = doc.parts().append();
    doc.assignId(piano, "piano");
    piano.set_name("Piano");
    piano.set_staves(2);
    auto noId = doc.parts().append();
    noId.set_name("Unnamed Part");

    const auto spans = util::buildDefaultLayoutSpans(doc);
    // flute staff, piano group, piano staff 1, piano staff 2, no-id staff
    ASSERT_EQ(spans.size(), 5u);

    EXPECT_EQ(spans[0].kind, util::LayoutSpan::Kind::Staff);
    EXPECT_FALSE(spans[0].label);
    ASSERT_TRUE(spans[0].labelRef);
    EXPECT_EQ(spans[0].labelRef->ref, LabelRefType::Auto);
    EXPECT_EQ(spans[0].labelRef->target, "flute");

    EXPECT_EQ(spans[1].kind, util::LayoutSpan::Kind::Group);
    EXPECT_FALSE(spans[1].label);
    ASSERT_TRUE(spans[1].labelRef);
    EXPECT_EQ(spans[1].labelRef->ref, LabelRefType::Auto);
    EXPECT_EQ(spans[1].labelRef->target, "piano");

    // the piano group carries the label, so its staves do not
    EXPECT_FALSE(spans[2].label);
    EXPECT_FALSE(spans[2].labelRef);
    EXPECT_FALSE(spans[3].label);
    EXPECT_FALSE(spans[3].labelRef);

    // without a part id, a label ref cannot identify the part, so the name is used
    EXPECT_FALSE(spans[4].labelRef);
    EXPECT_EQ(spans[4].label, "Unnamed Part");
}

namespace {

Document loadExample(const std::string& name)
{
    return Document::create(std::filesystem::path(MNX_W3C_EXAMPLES_PATH) / name);
}

// Replaces the layouts with one bracketed group of staves. Each staff is given as a JSON array of sources.
void setLayoutStaves(Document& doc, const std::vector<std::string>& staffSources, const std::string& barlineStyle = "individual")
{
    json content = json::array();
    for (const auto& sources : staffSources) {
        content.push_back({ { "type", "staff" }, { "sources", json::parse(sources) } });
    }
    json group = { { "type", "group" }, { "symbol", "bracket" }, { "barlineStyle", barlineStyle } };
    group["content"] = std::move(content);
    json layout;
    layout["content"] = json::array({ std::move(group) });
    doc.root()["layouts"] = json::array({ std::move(layout) });
}

std::vector<std::string> referencePartIds(const std::vector<PerformerPart>& performerParts)
{
    std::vector<std::string> result;
    for (const auto& performerPart : performerParts) {
        result.push_back(performerPart.referencePart().id_or(""));
    }
    return result;
}

// Returns the reference part ids of the performer parts that match the full score layout, if there is one.
std::optional<std::vector<std::string>> findFullScoreParts(const Document& doc)
{
    return doc.findFullScoreLayout() ? std::make_optional(referencePartIds(doc.calcPerformerParts())) : std::nullopt;
}

// Adds an empty part with a number of staves.
void addPart(Document& doc, const std::string& id, int staves)
{
    auto part = doc.parts().append();
    doc.assignId(part, id);
    part.set_or_clear_staves(staves);
}

// Makes a document in which one performer starts with the first part and changes to the second.
Document makeDoubling(const std::string& firstId, int firstStaves, const std::string& secondId, int secondStaves)
{
    Document doc;
    auto measure = doc.global().measures().append();
    doc.assignId(measure, "m1");
    addPart(doc, firstId, firstStaves);
    addPart(doc, secondId, secondStaves);
    auto performer = doc.ensure_performers().append();
    performer.parts().push_back(firstId);
    performer.parts().push_back(secondId);
    auto changes = performer.ensure_instrumentChanges();
    changes.append(firstId, MeasureRhythmicPosition::make("m1", FractionValue(0)));
    changes.append(secondId, MeasureRhythmicPosition::make("m1", FractionValue(1, 2)));
    return doc;
}

} // namespace

TEST(Layouts, PerformerPartsCombineDoubledParts)
{
    auto doc = loadExample("instrument-doubling.json");
    const auto performerParts = doc.calcPerformerParts();
    EXPECT_EQ(referencePartIds(performerParts), (std::vector<std::string>{ "fl1", "fl2" }));
    EXPECT_FALSE(performerParts[0].performer);
    ASSERT_TRUE(performerParts[1].performer);
    EXPECT_EQ(performerParts[1].performer->name(), "Flute 2 / Piccolo");
    ASSERT_EQ(performerParts[1].parts.size(), 2u);
    EXPECT_TRUE(std::any_of(performerParts[1].parts.begin(), performerParts[1].parts.end(),
        [](const Part& part) { return part.id() == "picc"; }));

    // Percussion 2 has no instrument changes, so its parts stay separate.
    auto percussion = loadExample("multi-percussion.json");
    EXPECT_EQ(referencePartIds(percussion.calcPerformerParts()), (std::vector<std::string>{ "timp", "vib", "woodblocks" }));
}

TEST(Layouts, PerformerPartsIgnoreInvalidPerformers)
{
    const std::vector<std::string> separate = { "fl1", "fl2", "picc" };
    auto missing = loadExample("instrument-doubling.json");
    missing.root()[json_pointer("/performers/0/parts/2")] = "nowhere";
    EXPECT_EQ(referencePartIds(missing.calcPerformerParts()), separate);

    auto shared = loadExample("instrument-doubling.json");
    shared.root()[json_pointer("/performers/1")] = json{ { "parts", { "fl1", "picc" } } };
    EXPECT_EQ(referencePartIds(shared.calcPerformerParts()), separate);

    auto unlisted = loadExample("instrument-doubling.json");
    unlisted.root()[json_pointer("/performers/0/instrumentChanges/1/part")] = "fl1";
    EXPECT_EQ(referencePartIds(unlisted.calcPerformerParts()), separate);
}

TEST(Layouts, FullScoreWithDoubledParts)
{
    using Ids = std::vector<std::string>;
    const Ids combined = { "fl1", "fl2" };
    const Ids separate = { "fl1", "fl2", "picc" };

    // The piccolo is shown only by a staff change.
    auto doc = loadExample("instrument-doubling.json");
    EXPECT_EQ(findFullScoreParts(doc), combined);
    EXPECT_EQ(findFullScoreParts(loadExample("multi-percussion.json")), (Ids{ "timp", "vib", "woodblocks" }));

    const std::string fl1 = R"([{"part":"fl1"}])", fl2 = R"([{"part":"fl2"}])", picc = R"([{"part":"picc"}])";
    const std::string shared = R"([{"part":"fl2"},{"part":"picc"}])";
    setLayoutStaves(doc, { fl1, shared });
    EXPECT_EQ(findFullScoreParts(doc), combined);
    setLayoutStaves(doc, { fl1, fl2, picc });
    EXPECT_EQ(findFullScoreParts(doc), separate); // the layout does not combine the parts

    setLayoutStaves(doc, { fl1, R"([{"part":"fl1"},{"part":"picc"}])" });
    EXPECT_FALSE(findFullScoreParts(doc)); // a staff that shows two players
    setLayoutStaves(doc, { fl1, shared, picc });
    EXPECT_FALSE(findFullScoreParts(doc)); // a part staff shown twice
    setLayoutStaves(doc, { fl2, fl1 });
    EXPECT_FALSE(findFullScoreParts(doc)); // out of order
    setLayoutStaves(doc, { picc, fl1, fl2 });
    EXPECT_FALSE(findFullScoreParts(doc)); // separate parts out of order
    setLayoutStaves(doc, { fl1 });
    EXPECT_FALSE(findFullScoreParts(doc)); // a player is missing

    // Parts that merely share a staff are not combined.
    setLayoutStaves(doc, { fl1, shared });
    doc.clear_performers();
    EXPECT_FALSE(findFullScoreParts(doc));
    setLayoutStaves(doc, { fl1, fl2, picc });
    EXPECT_EQ(findFullScoreParts(doc), separate);
}

TEST(Layouts, FullScoreGrandStaffDoubling)
{
    auto doc = makeDoubling("piano", 2, "harpsichord", 2);
    setLayoutStaves(doc, {
        R"([{"part":"piano","staff":1},{"part":"harpsichord","staff":1}])",
        R"([{"part":"piano","staff":2},{"part":"harpsichord","staff":2}])"
    }, "instrument");
    const auto found = doc.findFullScoreLayout();
    ASSERT_TRUE(found);
    EXPECT_EQ(doc.calcPerformerParts().size(), 1u);
    const auto spans = util::buildLayoutSpans(found.value());
    ASSERT_TRUE(spans);
    // Both staves show the same instrument, so their barlines are connected.
    EXPECT_EQ(spans->at(0).barlineOverride, StaffGroupBarlineOverride::Unified);

    setLayoutStaves(doc, { R"([{"part":"piano","staff":1}])", R"([{"part":"harpsichord","staff":2}])" }, "instrument");
    EXPECT_FALSE(doc.layouts()->at(0).content()[0].get<layout::Group>().calcIsPartGroup());

    setLayoutStaves(doc, { R"([{"part":"piano","staff":1}])", "[]" }, "instrument"); // a staff with no sources is ignored
    EXPECT_TRUE(doc.layouts()->at(0).content()[0].get<layout::Group>().calcIsPartGroup());
}

TEST(Layouts, FullScoreDoublingWithDifferentStaffCounts)
{
    using Ids = std::vector<std::string>;
    auto doc = makeDoubling("flute", 1, "piano", 2);
    EXPECT_EQ(referencePartIds(doc.calcPerformerParts()), (Ids{ "piano" })); // the most staves

    const std::string flute = R"([{"part":"flute"}])", upper = R"([{"part":"piano","staff":1}])", lower = R"([{"part":"piano","staff":2}])";
    setLayoutStaves(doc, { flute, upper, lower });
    EXPECT_EQ(findFullScoreParts(doc), (Ids{ "flute", "piano" }));
    setLayoutStaves(doc, { R"([{"part":"flute"},{"part":"piano","staff":1}])", lower });
    EXPECT_EQ(findFullScoreParts(doc), (Ids{ "piano" }));
    setLayoutStaves(doc, { flute, lower }); // the piano's upper staff is shown by a staff change
    EXPECT_EQ(findFullScoreParts(doc), (Ids{ "piano" }));
}

TEST(Layouts, ReferencePartTies)
{
    using Ids = std::vector<std::string>;
    // If the parts are played, the order of the performer's parts and of the document's parts does not matter.
    auto doc = makeDoubling("flute", 1, "piano", 2);
    addPart(doc, "harp", 2);
    auto performer = doc.performers()->at(0);
    performer.parts().push_back("harp");
    EXPECT_EQ(referencePartIds(doc.calcPerformerParts()), (Ids{ "piano" }));
    auto changes = performer.ensure_instrumentChanges();
    changes.at(1).set_part("harp");
    changes.append("piano", MeasureRhythmicPosition::make("m1", FractionValue(3, 4)));
    EXPECT_EQ(referencePartIds(doc.calcPerformerParts()), (Ids{ "harp" }));

    // A layout that combines only some of the performer's parts is not a full score layout.
    setLayoutStaves(doc, {
        R"([{"part":"flute"},{"part":"piano","staff":1}])", R"([{"part":"piano","staff":2}])",
        R"([{"part":"harp","staff":1}])", R"([{"part":"harp","staff":2}])"
    });
    EXPECT_FALSE(doc.findFullScoreLayout());
}

TEST(Layouts, DefaultSpansCombineDoubledParts)
{
    auto doc = makeDoubling("flute", 1, "piano", 2);
    auto spans = util::buildDefaultLayoutSpans(doc);
    ASSERT_EQ(spans.size(), 3u); // one group of two staves
    EXPECT_EQ(spans[0].kind, util::LayoutSpan::Kind::Group);
    EXPECT_EQ(spans[0].endIndex, 1u);
    ASSERT_TRUE(spans[0].labelRef);
    EXPECT_EQ(spans[0].labelRef->target, "piano"); // the performer has no name

    auto performer = doc.performers()->at(0);
    doc.assignId(performer, "player");
    performer.set_name("Flute / Piano");
    spans = util::buildDefaultLayoutSpans(doc);
    ASSERT_TRUE(spans[0].labelRef);
    EXPECT_EQ(spans[0].labelRef->target, "player");

    // The parts stay separate if the full score layout separates them, and are combined if there is no such layout.
    const std::string flute = R"([{"part":"flute"}])", upper = R"([{"part":"piano","staff":1}])", lower = R"([{"part":"piano","staff":2}])";
    setLayoutStaves(doc, { flute, upper, lower });
    EXPECT_EQ(doc.calcPerformerParts().size(), 2u);
    EXPECT_EQ(util::buildDefaultLayoutSpans(doc).back().endIndex, 2u);
    setLayoutStaves(doc, { flute });
    EXPECT_FALSE(doc.findFullScoreLayout());
    EXPECT_EQ(doc.calcPerformerParts().size(), 1u);
    EXPECT_EQ(util::buildDefaultLayoutSpans(doc).back().endIndex, 1u);
}
