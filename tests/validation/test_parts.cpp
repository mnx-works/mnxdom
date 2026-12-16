/*
 * Copyright (C) 2025, Robert Patterson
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
#include <string>
#include <filesystem>
#include <iterator>
#include <set>

#include "gtest/gtest.h"
#include "mnxdom.h"
#include "test_utils.h"

TEST(Parts, DuplicateId)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "duplicate_parts.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "ID \"P1\" already exists for type \"part\" at /parts/0");
}

TEST(Parts, MeasuresMismatch)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "measures_mismatch.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "contains a different number of measures (4) than are defined globally (3)");
}

TEST(Parts, MissingInitialClefs)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "missing_initial_clef.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "Missing clef at the beginning of staff 1 in part P1 (first measure).");
}

TEST(Parts, MissingInitialPercussionClef)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "test_cases" / "noteheads.json";
    auto doc = mnx::Document::create(inputPath);
    doc.root()["parts"][1]["measures"][0].erase("clefs");
    expectSemanticError(doc, inputPath, "Missing clef at the beginning of staff 1 in part <no-id> (first measure).");
}

TEST(Parts, MeasureRepeatOverlap)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "measure_repeat_overlap.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath,
        "Measure repeat in part P1 occurs at measure index 3, which is already covered by the measure repeat at index 2.");
}

TEST(Parts, MeasureRepeatUnderflow)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "measure_repeat_underflow.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath,
        "Measure repeat in part P1 at measure index 0 has a repeat count of 1, which reaches back before the start of the part.");
}

TEST(Parts, MeasureRepeatOverrun)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "measure_repeat_overrun.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath,
        "Measure repeat in part P1 at measure index 2 spans 2 measures, which extends past the end of the part (3 measures).");
}

TEST(Parts, ClefInvalidStaff)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "clef_invalid_staff.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "Clef references non-existent staff 2 in part P1.");
}

TEST(Parts, StaffConfigInvalidStaff)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "staff_config_invalid_staff.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "Staff config references non-existent staff 2 in part P1.");
}

TEST(Parts, InvalidLyricsLineIds)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "lyrics_invalid_lineids.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, { "Lyric line ID \"1\" is not listed in global.lyrics.lineOrder.", "Lyric line ID \"2\" is not listed in global.lyrics.lineOrder." });
}

TEST(Parts, EventErrors)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "event_errors.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "ID \"ev5n1\" already exists",
        "ID \"ev6\" already exists",
        "ID \"ev7\" already exists",
        "Event \"ev7\" is a rest but also has notes"
    });
}

TEST(Parts, FullMeasureWithNonEmptyContent)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "sequence_fullmeasure_nonempty_content.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "has full measure rest but content is not empty");
}

TEST(Parts, DuplicateSequenceVoice)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "duplicate_sequence_voice.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "Voice \"layer1\" already exists at");
}

TEST(Parts, EmptySequenceVoice)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "empty_sequence_voice.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "has empty voice identifier");
}

TEST(Parts, TieErrors)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "bad_ties.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "Tie points to a note in a different part",
        "Tie points to a note with a different pitch"
    });
}

TEST(Parts, EnharmonicTies)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "test_cases" / "enharmonic_ties.json";
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(fullValidate(doc, inputPath)) << "full validation";
}

TEST(Parts, BeamToGraceError)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "8th_plus_grace.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "Event \"ev7\" attempts to beam a grace note to a non grace note",
        "Event \"ev8\" attempts to beam a grace note to a non grace note"
    });
}

TEST(Parts, BeamAcrossVoicesError)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "layer1-2.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "Event \"ev10\" attempts to beam events from different voices together",
        "Event \"ev11\" attempts to beam events from different voices together"
    });
}

TEST(Parts, AlterationError)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "big_alter.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "Note \"note1\" has alteration value 4. MNX files are limited to +/-3."
    });
}

TEST(Parts, BeamWrongMeasure)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "beam_wrong_measure.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "First event in beam is not in the same measure as the beam."
    });
}

TEST(Parts, BeamOutOfOrder)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "beam_out_of_order.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "Beam events are out of sequence."
    });
}

TEST(Parts, ArpeggioSpanPositionError)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "arpeggio_bad_position.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "Arpeggio span notes must be in the same rhythmic position."
    });
}

TEST(Parts, NonArpeggioPitchOrderError)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "non_arpeggio_bad_order.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "Non-arpeggio span start note must be lower in sounded pitch than the end note."
    });
}

TEST(Parts, ValidArpeggioSpan)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "test_cases" / "arpeggio_valid.json";
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(fullValidate(doc, inputPath)) << "full validation";
}

TEST(Parts, ValidArpeggioSpanImplicitPrimaryGraceIndex)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "test_cases" / "arpeggio_valid_implicit_grace_index.json";
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(fullValidate(doc, inputPath)) << "full validation";
}

TEST(Parts, ValidArpeggioSameSequenceImplicitPrimaryGraceIndex)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "test_cases" / "arpeggio_same_sequence_implicit_primary_valid.json";
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(fullValidate(doc, inputPath)) << "full validation";
}

TEST(Parts, ValidArpeggioSameSequenceImplicitGraceIndex)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "test_cases" / "arpeggio_same_sequence_implicit_grace_index_valid.json";
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(fullValidate(doc, inputPath)) << "full validation";
}

TEST(Parts, ArpeggioSameSequenceGraceIndexMismatch)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "arpeggio_same_sequence_grace_index_mismatch.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, {
        "Arpeggio span notes must be in the same rhythmic position."
    });
}

TEST(Parts, DynamicsMissingRequiredAttributesByType)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "dynamics_missing_required_attrs.json";
    auto doc = mnx::Document::create(inputPath);
    auto schemaResult = mnx::validation::schemaValidate(doc);
    EXPECT_FALSE(schemaResult) << "schema should reject dynamics missing their type's required fields";

    std::set<std::string> actualPointers;
    for (const auto& err : schemaResult.errors) {
        actualPointers.insert(err.pointer.to_string());
    }
    for (int i = 0; i < 4; ++i) {
        const auto pointer = "/parts/0/measures/0/dynamics/" + std::to_string(i);
        EXPECT_TRUE(actualPointers.count(pointer)) << "expected a schema error at " << pointer;
    }
}

TEST(Parts, SlurTargetIsNote)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "slur_target_is_note.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "ID \"n2\" has type \"note\", but expected \"event\".");
}

TEST(Parts, PositionedTextRoundTrip)
{
    setupTestDataPaths();
    const auto inputPath = getInputPath() / "test_cases" / "positioned_text.json";
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(fullValidate(doc, inputPath));
    auto texts = doc.parts()[0].measures()[0].text().value();
    EXPECT_EQ(texts[0].type(), mnx::TextType::General);
    EXPECT_FALSE(texts[0].voice());
    EXPECT_FALSE(texts[0].staff()) << "omitted staff applies to all staves and is not range-checked";
    EXPECT_EQ(texts[1].staff(), 1);
    EXPECT_EQ(texts[1].type(), mnx::TextType::Expression);
    EXPECT_EQ(texts[1].voice(), "upper");
    EXPECT_EQ(texts[0].text().get<mnx::text::Text>(0).text(), "Allegro ");
    EXPECT_EQ(texts[0].text().get<mnx::text::Smufl>(2).glyphs().toStdVector(),
        std::vector<std::string>{"metNoteQuarterUp"});
    EXPECT_EQ(texts[1].position()->fraction(), mnx::FractionValue(1, 4));
    const auto serialized = doc.dump();
    const auto reparsed = mnx::Document::create(serialized.data(), serialized.size());
    EXPECT_EQ(reparsed.dump(), serialized);
    EXPECT_TRUE(fullValidate(reparsed, inputPath));
}

TEST(Parts, TextInvalidStaff)
{
    setupTestDataPaths();
    const auto inputPath = getInputPath() / "errors" / "text_invalid_staff.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "Text references non-existent staff 2 in part P1.");
}

TEST(Parts, TextInvalidChunks)
{
    setupTestDataPaths();
    const auto inputPath = getInputPath() / "errors" / "text_invalid_chunks.json";
    auto doc = mnx::Document::create(inputPath);
    const auto result = mnx::validation::schemaValidate(doc);
    EXPECT_FALSE(result);
    bool foundEmpty = false;
    bool foundInvalidType = false;
    bool foundEmptyGlyphs = false;
    bool foundMissingGlyphs = false;
    for (const auto& error : result.errors) {
        const auto pointer = error.pointer.to_string();
        foundEmpty |= pointer.find("/parts/0/measures/0/text/0/text") == 0;
        foundInvalidType |= pointer.find("/parts/0/measures/0/text/1/text/0") == 0;
        foundEmptyGlyphs |= pointer.find("/parts/0/measures/0/text/2/text/0") == 0;
        foundMissingGlyphs |= pointer.find("/parts/0/measures/0/text/3/text/0") == 0;
    }
    EXPECT_TRUE(foundEmpty);
    EXPECT_TRUE(foundEmptyGlyphs);
    EXPECT_TRUE(foundMissingGlyphs);
    EXPECT_TRUE(foundInvalidType) << [&]() {
        std::string errors;
        for (const auto& error : result.errors) errors += error.to_string() + "\n";
        return errors;
    }();
}

namespace {

std::filesystem::path tablaturePath()
{
    setupTestDataPaths();
    return getInputPath() / "test_cases" / "tablature.json";
}

constexpr const char* kTuning = "/parts/0/measures/0/stringConfigs";

} // namespace

TEST(Parts, TablatureValid)
{
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(fullValidate(doc, inputPath));
}

TEST(Parts, TablatureWithoutInitialClef)
{
    // MNX has no tablature clef, so a part that starts with a string config may start without a clef.
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    doc.root()["parts"][0]["measures"][0].erase("clefs");
    EXPECT_TRUE(fullValidate(doc, inputPath));
}

TEST(Parts, TablatureWithoutInitialClefOrInitialStringConfig)
{
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    doc.root()["parts"][0]["measures"][0].erase("clefs");
    // The tuning now starts on beat 3, so the part does not start with one.
    doc.root()[mnx::json_pointer(std::string(kTuning) + "/0/position")] = mnx::json{{"fraction", {1, 2}}};
    expectSemanticErrors(doc, inputPath, {
        "Missing clef at the beginning of staff 1 in part guitar (first measure).",
        "Note \"n1\" has tablature but no string config is active in part guitar.",
        "Note \"n2\" has tablature but no string config is active in part guitar."
    });
}

TEST(Parts, TablatureWithoutStringConfig)
{
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    doc.root()["parts"][0]["measures"][0].erase("stringConfigs");
    expectSemanticErrors(doc, inputPath, {
        "Note \"n1\" has tablature but no string config is active in part guitar.",
        "Note \"n6\" has tablature but no string config is active in part guitar."
    });
}

TEST(Parts, TablatureBeforeStringConfigPosition)
{
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    // The tuning now starts on beat 3, so the first two notes have no active config.
    doc.root()[mnx::json_pointer(std::string(kTuning) + "/0/position")] = mnx::json{{"fraction", {1, 2}}};
    expectSemanticErrors(doc, inputPath, {
        "Note \"n1\" has tablature but no string config is active in part guitar.",
        "Note \"n2\" has tablature but no string config is active in part guitar."
    });
}

TEST(Parts, TablatureStringOutOfRange)
{
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    doc.root()[mnx::json_pointer("/parts/0/measures/0/sequences/0/content/0/notes/0/tab/string")] = 7;
    expectSemanticError(doc, inputPath,
        "Note \"n1\" has tablature on string 7, but the active string config in part guitar has only 6 strings.");
}

TEST(Parts, TablatureStringConfigChange)
{
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    // A four-string tuning from beat 3 onward makes later notes on strings 5 and 6 invalid.
    auto& configs = doc.root()[mnx::json_pointer(kTuning)];
    mnx::json fourStrings = configs[0];
    fourStrings["config"]["strings"].erase(5);
    fourStrings["config"]["strings"].erase(4);
    fourStrings["position"] = mnx::json{{"fraction", {1, 2}}};
    configs.push_back(fourStrings);
    expectSemanticError(doc, inputPath,
        "Note \"n5\" has tablature on string 5, but the active string config in part guitar has only 4 strings.");
}

TEST(Parts, StringConfigPastEndOfMeasure)
{
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    doc.root()[mnx::json_pointer(std::string(kTuning) + "/0/position")] = mnx::json{{"fraction", {1, 1}}};
    expectSemanticError(doc, inputPath, "String config is positioned at or past the end of the measure in part guitar.");
}

TEST(Parts, TablatureFretMismatch)
{
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    // C4 on string 5 (A2) at fret 3 sounds C3: an octave too low.
    doc.root()[mnx::json_pointer("/parts/0/measures/0/sequences/0/content/0/notes/0/pitch/octave")] = 4;
    // MNX does not specify fret spacing, so a mismatch is a warning, not an error.
    const auto input = mnx::validation::schemaValidate(doc, withIdCollection);
    ASSERT_TRUE(input);
    const auto result = mnx::validation::semanticValidate(doc, input.ids.value());
    EXPECT_TRUE(result);
    ASSERT_EQ(result.warnings.size(), 1u);
    EXPECT_EQ(result.warnings[0].message,
        "Note \"n1\" has tablature string 5, fret 3 (MIDI 48), which does not match its pitch (MIDI 60) with semitone frets.");
    EXPECT_EQ(result.warnings[0].pointer, mnx::json_pointer("/parts/0/measures/0/sequences/0/content/0/notes/0/tab"));
}

TEST(Parts, TablatureFretEnharmonicAndOmitted)
{
    const auto inputPath = tablaturePath();
    auto doc = mnx::Document::create(inputPath);
    // B#2 is enharmonically C3, which string 5 (A2) at fret 3 sounds.
    doc.root()[mnx::json_pointer("/parts/0/measures/0/sequences/0/content/0/notes/0/pitch")] =
        mnx::json{{"step", "B"}, {"octave", 2}, {"alter", 1}};
    // An omitted fret is calculated by consumers, so it is not checked.
    doc.root()[mnx::json_pointer("/parts/0/measures/0/sequences/0/content/1/notes/0/tab")].erase("fret");
    doc.root()[mnx::json_pointer("/parts/0/measures/0/sequences/0/content/1/notes/0/pitch/octave")] = 5;
    EXPECT_TRUE(fullValidate(doc, inputPath));
}

namespace {

std::filesystem::path positionsPath()
{
    setupTestDataPaths();
    return getInputPath() / "validation" / "lyric_extenders.json";
}

/// Adds one of each positioned measure item to part p0, measure 0 (4/4), and to global measure 0.
/// Ottava end targets global measure "m2" (also 4/4). A nonzero @p startGraceIndex is added to every start position.
void addPositionedItems(mnx::Document& doc, mnx::FractionValue start, mnx::FractionValue end, unsigned startGraceIndex = 0)
{
    const auto frac = [&](mnx::FractionValue f, bool isStart = true) {
        auto result = mnx::json{{"fraction", {f.numerator(), f.denominator()}}};
        if (isStart && startGraceIndex > 0) {
            result["graceIndex"] = startGraceIndex;
        }
        return result;
    };
    auto& root = doc.root();
    // EntityMap::build compares ottava positions by global measure id, so every global measure needs one.
    for (size_t i = 0; i < root["global"]["measures"].size(); ++i) {
        root["global"]["measures"][i]["id"] = "m" + std::to_string(i + 1);
    }
    root[mnx::json_pointer("/global/measures/0/tempos")] = mnx::json::array({
        {{"value", {{"base", "quarter"}}}, {"bpm", 120}, {"location", frac(start)}}});
    auto& measure = root[mnx::json_pointer("/parts/0/measures/0")];
    measure["clefs"].push_back({{"clef", {{"sign", "F"}, {"staffPosition", 2}}}, {"position", frac(start)}});
    measure["staffConfigs"] = mnx::json::array({{{"config", {{"lines", 1}}}, {"position", frac(start)}}});
    measure["text"] = mnx::json::array({{{"text", mnx::json::array({{{"text", "dolce"}}})}, {"position", frac(end, false)}}});
    measure["dynamics"] = mnx::json::array({{{"position", frac(start)}, {"type", "immediate"}, {"value", "p"}}});
    measure["ottavas"] = mnx::json::array({{{"position", frac(start)}, {"value", 1},
        {"end", {{"measure", "m2"}, {"position", frac(end, false)}}}}});
}

std::vector<std::string> semanticMessages(const mnx::Document& doc)
{
    const auto input = mnx::validation::schemaValidate(doc, withIdCollection);
    EXPECT_TRUE(input) << "schema validation failed";
    std::vector<std::string> messages;
    if (input.ids) {
        for (const auto& error : mnx::validation::semanticValidate(doc, input.ids.value()).errors) {
            messages.push_back(error.message);
        }
    }
    return messages;
}

} // namespace

TEST(Parts, PositionsPastMeasureEnd)
{
    const auto inputPath = positionsPath();
    auto doc = mnx::Document::create(inputPath);
    addPositionedItems(doc, mnx::FractionValue(5, 4), mnx::FractionValue(5, 4));
    expectSemanticErrors(doc, inputPath, {
        "Clef is positioned at or past the end of the measure in part p0.",
        "Staff config is positioned at or past the end of the measure in part p0.",
        "Text is positioned past the end of the measure in part p0.",
        "Dynamic is positioned past the end of the measure in part p0.",
        "Ottava is positioned at or past the end of the measure in part p0.",
        "Ottava end is positioned past the end of measure \"m2\".",
        "Location of tempo is at or past the end of its measure."
    });
}

TEST(Parts, PositionsAtMeasureEnd)
{
    // Inside the measure, everything is valid.
    auto inside = mnx::Document::create(positionsPath());
    addPositionedItems(inside, mnx::FractionValue(1, 4), mnx::FractionValue(1));
    EXPECT_TRUE(semanticMessages(inside).empty());
    // At the barline, only end-inclusive items (text, dynamics, ottava end) are valid.
    auto doc = mnx::Document::create(positionsPath());
    addPositionedItems(doc, mnx::FractionValue(1), mnx::FractionValue(1));
    const std::vector<std::string> expected = {
        "Location of tempo is at or past the end of its measure.",
        "Clef is positioned at or past the end of the measure in part p0.",
        "Staff config is positioned at or past the end of the measure in part p0.",
        "Ottava is positioned at or past the end of the measure in part p0."
    };
    EXPECT_EQ(semanticMessages(doc), expected);
    // At the barline with a grace index, items sit before trailing grace notes, so all are valid.
    auto trailingGrace = mnx::Document::create(positionsPath());
    addPositionedItems(trailingGrace, mnx::FractionValue(1), mnx::FractionValue(1), 1);
    EXPECT_TRUE(semanticMessages(trailingGrace).empty());
}

TEST(Parts, MeasureCountMismatchStillValidatesLaterParts)
{
    const auto inputPath = positionsPath();
    auto doc = mnx::Document::create(inputPath);
    auto& root = doc.root();
    auto& firstPartMeasures = root[mnx::json_pointer("/parts/0/measures")];
    firstPartMeasures.push_back(firstPartMeasures.back());
    root[mnx::json_pointer("/parts/1/measures/0/clefs/0/staff")] = 2;
    expectSemanticErrors(doc, inputPath, {
        "contains a different number of measures (4) than are defined globally (3)",
        "Clef references non-existent staff 2 in part p1."
    });
}
