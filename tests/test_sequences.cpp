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
#include <optional>
#include <string>
#include <stdexcept>
#include <tuple>
#include <vector>

#include "gtest/gtest.h"
#include "mnxdom.h"
#include "util/MusicTheoryConversions.h"
#include "test_utils.h"

using namespace mnx;

TEST(TestSequences, NoteheadShapes)
{
    const std::pair<NoteheadShape, const char*> shapes[] = {
        { NoteheadShape::BackSlashed, "backSlashed" },
        { NoteheadShape::Circled, "circled" },
        { NoteheadShape::CircleX, "circleX" },
        { NoteheadShape::Custom, "custom" },
        { NoteheadShape::Diamond, "diamond" },
        { NoteheadShape::Oval, "oval" },
        { NoteheadShape::Plus, "plus" },
        { NoteheadShape::Slash, "slash" },
        { NoteheadShape::Slashed, "slashed" },
        { NoteheadShape::Square, "square" },
        { NoteheadShape::Triangle, "triangle" },
        { NoteheadShape::TriangleDown, "triangleDown" },
        { NoteheadShape::X, "x" }
    };
    EXPECT_EQ(NoteheadShape{}, NoteheadShape::Oval);
    EXPECT_EQ(sequence::Notehead::Required{}.shape, NoteheadShape::Oval);
    {
        sequence::Notehead missing(makeDocumentData(json::object()), json_pointer{});
        EXPECT_THROW(static_cast<void>(missing.shape()), std::runtime_error);
        EXPECT_FALSE(missing.glyph());
    }
    for (const auto& [shape, text] : shapes) {
        SCOPED_TRACE(text);
        sequence::Notehead head(makeDocumentData(json::object()), json_pointer{});
        head.set_shape(shape);
        head.set_glyph("noteheadBlack");
        const auto serialized = json::parse(head.dump());
        EXPECT_EQ(serialized["shape"], text);
        sequence::Notehead copy(makeDocumentData(serialized), json_pointer{});
        EXPECT_EQ(copy.shape(), shape);
        EXPECT_EQ(copy.glyph(), "noteheadBlack");
        copy.clear_glyph();
        EXPECT_EQ(copy.shape(), shape);
        EXPECT_EQ(json::parse(copy.dump()), (json{{ "shape", text }}));
        const sequence::Notehead::Required required = copy;
        EXPECT_EQ(required.shape, sequence::Notehead::make(shape).shape);
    }
}

TEST(TestSequences, NoteheadChildren)
{
    setupTestDataPaths();
    const auto inputPath = getInputPath() / "test_cases" / "noteheads.json";
    auto doc = Document::create(inputPath);
    auto event = doc.parts()[0].measures()[0].sequences()[0].content()[0].get<sequence::Event>();
    auto note = event.notes()->at(0);
    ASSERT_TRUE(note.notehead());
    EXPECT_EQ(note.notehead()->shape(), NoteheadShape::Oval);
    EXPECT_EQ(note.notehead()->dump(), R"({"shape":"oval"})");
    // Ensuring an existing child preserves its current shape.
    note.ensure_notehead(NoteheadShape::X);
    EXPECT_EQ(note.notehead()->shape(), NoteheadShape::Oval);
    note.notehead()->set_shape(NoteheadShape::TriangleDown);

    auto component = doc.parts()[1].kit()->at("snare");
    ASSERT_TRUE(component.notehead());
    EXPECT_EQ(component.notehead()->shape(), NoteheadShape::Diamond);
    EXPECT_EQ(component.notehead()->glyph(), "noteheadDiamondBlack");

    auto kitEvent = doc.parts()[1].measures()[0].sequences()[0].content()[0].get<sequence::Event>();
    auto kitNote = kitEvent.kitNotes()->at(0);
    EXPECT_FALSE(kitNote.notehead());
    auto head = kitNote.ensure_notehead(NoteheadShape::Oval);
    EXPECT_EQ(head.shape(), NoteheadShape::Oval);
    EXPECT_FALSE(head.glyph());
    EXPECT_EQ(head.dump(), R"({"shape":"oval"})");
    // Explicit kit-note overrides preserve the component's stored design.
    EXPECT_EQ(component.notehead()->shape(), NoteheadShape::Diamond);
    EXPECT_EQ(component.notehead()->glyph(), "noteheadDiamondBlack");

    std::istringstream serialized(doc.dump());
    Document restored(serialized);
    auto restoredNote = restored.parts()[0].measures()[0].sequences()[0].content()[0].get<sequence::Event>().notes()->at(0);
    EXPECT_EQ(restoredNote.notehead()->shape(), NoteheadShape::TriangleDown);
    auto restoredKitNote = restored.parts()[1].measures()[0].sequences()[0].content()[0].get<sequence::Event>().kitNotes()->at(0);
    EXPECT_EQ(restoredKitNote.notehead()->shape(), NoteheadShape::Oval);
    EXPECT_EQ(restored.parts()[1].kit()->at("snare").notehead()->glyph(), "noteheadDiamondBlack");

    kitNote.clear_notehead();
    note.clear_notehead();
    component.clear_notehead();
    EXPECT_FALSE(kitNote.notehead());
    EXPECT_FALSE(note.notehead());
    EXPECT_FALSE(component.notehead());
    EXPECT_EQ(note.ensure_notehead(NoteheadShape::X).shape(), NoteheadShape::X);
    EXPECT_EQ(component.ensure_notehead(NoteheadShape::Square).shape(), NoteheadShape::Square);
}

TEST(TestSequences, MusicTheoryPitchConversions)
{
    struct StepMapping {
        NoteStep step;
        music_theory::NoteName noteName;
    };

    const StepMapping mappings[] = {
        { NoteStep::C, music_theory::NoteName::C },
        { NoteStep::D, music_theory::NoteName::D },
        { NoteStep::E, music_theory::NoteName::E },
        { NoteStep::F, music_theory::NoteName::F },
        { NoteStep::G, music_theory::NoteName::G },
        { NoteStep::A, music_theory::NoteName::A },
        { NoteStep::B, music_theory::NoteName::B }
    };

    for (const auto& mapping : mappings) {
        EXPECT_EQ(util::toMusicTheoryNoteName(mapping.step), mapping.noteName);
        EXPECT_EQ(util::toMnxNoteStep(mapping.noteName), mapping.step);
    }

    const auto pitch = sequence::Pitch::make(NoteStep::F, 3, -1);
    const auto theoryPitch = util::toMusicTheoryPitch(pitch);
    EXPECT_EQ(theoryPitch.noteName, music_theory::NoteName::F);
    EXPECT_EQ(theoryPitch.octave, 3);
    EXPECT_EQ(theoryPitch.alteration, -1);
}

void checkSequence(const part::Measure& measure, size_t contentIdx, int expectedTranKeyFifths,
    const sequence::Pitch::Required& expected1stTransPitch)
{
    ASSERT_FALSE(measure.sequences().empty());
    auto sequence = measure.sequences()[0];
    ASSERT_GT(sequence.content().size(), contentIdx);
    auto item = sequence.content()[contentIdx];
    ASSERT_EQ(item.type(), sequence::Event::ContentTypeValue);
    auto event = item.get<sequence::Event>();
    ASSERT_TRUE(event.notes());
    ASSERT_FALSE(event.notes()->empty());
    auto note = event.notes()->at(0);
    auto firstTransPitch = note.pitch().calcTransposed();
    EXPECT_EQ(firstTransPitch.step, expected1stTransPitch.step) << "transposed pitch step does not match expected value";
    EXPECT_EQ(firstTransPitch.octave, expected1stTransPitch.octave) << "transposed pitch octave does not match expected value";
    EXPECT_EQ(firstTransPitch.alter, expected1stTransPitch.alter) << "transposed pitch alter does not match expected value";

    auto part = measure.getEnclosingElement<Part>();
    ASSERT_TRUE(part);
    const auto concertKey = measure.document().getStateIndex().calcKeyFields(measure.calcArrayIndex());
    auto expectedTranKeySig = KeySignature::make(expectedTranKeyFifths);
    if (auto partTran = part->transposition()) {
        EXPECT_EQ(partTran->calcTransposedKey(concertKey).fifths, expectedTranKeySig.fifths) << "transposed key does not match expected value";
    } else {
        EXPECT_EQ(concertKey.fifths, expectedTranKeySig.fifths) << "concert key does not match expected value";
    }
}

TEST(TestSequences, TransposedPitches)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "test_cases" / "key7-7-wrapped.json";
    auto doc = mnx::Document::create(inputPath);
    fullValidate(doc, inputPath);
    doc.buildStateIndex();

    ASSERT_GE(doc.parts().size(), 4);
    ASSERT_GE(doc.global().measures().size(), 2);

    {
        auto part = doc.parts()[0];
        checkSequence(part.measures()[0], 0, +7, { NoteStep::G, 4, +1 });
        checkSequence(part.measures()[1], 0, -7, { NoteStep::C, 5, -1 });
    }
    {
        auto part = doc.parts()[1];
        checkSequence(part.measures()[0], 0, -3, { NoteStep::G, 4, 0 });
        checkSequence(part.measures()[1], 0, -5, { NoteStep::B, 4, -1 });
    }
    {
        auto part = doc.parts()[2];
        checkSequence(part.measures()[0], 0, +4, { NoteStep::A, 4, 0 });
        checkSequence(part.measures()[1], 0, +2, { NoteStep::D, 5, 0 });
    }
    {
        auto part = doc.parts()[3];
        checkSequence(part.measures()[0], 0, -2, { NoteStep::B, 4, -1 });
        checkSequence(part.measures()[1], 0, -4, { NoteStep::B, 4, -1 });
    }
}

TEST(TestSequences, TransposedPitchesNoWrap)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "test_cases" / "key7-7.json";
    auto doc = mnx::Document::create(inputPath);
    fullValidate(doc, inputPath);
    doc.buildStateIndex();

    ASSERT_GE(doc.parts().size(), 4);
    ASSERT_GE(doc.global().measures().size(), 2);

    {
        auto part = doc.parts()[0];
        checkSequence(part.measures()[0], 0, +7, { NoteStep::C, 5, +1 });
        checkSequence(part.measures()[1], 0, -7, { NoteStep::C, 5, -1 });
    }
    {
        auto part = doc.parts()[1];
        checkSequence(part.measures()[0], 2, +9, { NoteStep::F, 5, +2 });
        checkSequence(part.measures()[1], 0, -5, { NoteStep::D, 5, -1 });
    }
    {
        auto part = doc.parts()[2];
        checkSequence(part.measures()[0], 0, +4, { NoteStep::E, 5, 0 });
        checkSequence(part.measures()[1], 0, -10, { NoteStep::E, 5, -2 });
    }
    {
        auto part = doc.parts()[3];
        checkSequence(part.measures()[0], 2, -2, { NoteStep::D, 6, 0 });
        checkSequence(part.measures()[1], 0, -4, { NoteStep::A, 5, -1 });
    }
}

TEST(TestSequences, TransposedPitchesEnharmonics)
{
    setupTestDataPaths();
    const auto inputPath = getInputPath() / "test_cases" / "enharmonics.mnx";
    auto doc = mnx::Document::create(inputPath);
    fullValidate(doc, inputPath);
    doc.buildStateIndex();

    ASSERT_EQ(doc.parts().size(), 1);
    const auto part = doc.parts()[0];
    ASSERT_EQ(part.measures().size(), 8);

    const sequence::Pitch::Required expected[] = {
        { NoteStep::G, 5, -1 },
        { NoteStep::A, 5, -3 },
        { NoteStep::B, 5, -5 },
        { NoteStep::C, 6, -6 },
        { NoteStep::E, 4, +1 },
        { NoteStep::D, 4, +3 },
        { NoteStep::C, 4, +5 },
        { NoteStep::B, 3, +6 }
    };

    for (size_t i = 0; i < 8; ++i) {
        SCOPED_TRACE(::testing::Message() << "measure " << i);
        const auto measure = part.measures()[i];
        ASSERT_EQ(measure.sequences().size(), 1);
        const auto sequence = measure.sequences()[0];
        ASSERT_GE(sequence.content().size(), 1);

        const auto item = sequence.content()[0];
        ASSERT_EQ(item.type(), sequence::Event::ContentTypeValue);
        const auto event = item.get<sequence::Event>();
        ASSERT_TRUE(event.notes());
        ASSERT_FALSE(event.notes()->empty());

        const auto note = event.notes()->at(0);
        const auto actual = note.pitch().calcTransposed();
        EXPECT_EQ(actual.step, expected[i].step);
        EXPECT_EQ(actual.octave, expected[i].octave);
        EXPECT_EQ(actual.alter, expected[i].alter);
    }
}

TEST(TestSequences, NoteTablature)
{
    auto doc = Document();
    auto globalMeasure = doc.global().measures().append();
    globalMeasure.ensure_time(4, TimeSignatureUnit::Quarter);
    auto part = doc.parts().append();
    auto measure = part.create_measures().append();
    auto clefs = measure.ensure_clefs();
    clefs.append(ClefSign::GClef, -2);
    auto sequence = measure.sequences().append();
    auto event = sequence.content().appendEvent(NoteValueBase::Whole);
    auto note = event.ensure_notes().append(sequence::Pitch::make(NoteStep::C, 4));
    EXPECT_FALSE(note.tab());

    auto tab = note.ensure_tab(5);
    EXPECT_EQ(tab.string(), 5);
    EXPECT_FALSE(tab.fret());
    EXPECT_EQ(json::parse(tab.dump()), (json{{ "string", 5 }}));
    tab.set_fret(3);
    EXPECT_EQ(tab.fret(), 3u);
    const sequence::NoteTablature::Required required = tab;
    EXPECT_EQ(required.string, sequence::NoteTablature::make(5).string);
    EXPECT_TRUE(validation::schemaValidate(doc));

    tab.set_string(0); // positive-integer: rejected by the schema, not the setter
    EXPECT_FALSE(validation::schemaValidate(doc));
}

TEST(TestSequences, StringConfigs)
{
    auto doc = Document();
    auto globalMeasure = doc.global().measures().append();
    globalMeasure.ensure_time(4, TimeSignatureUnit::Quarter);
    auto part = doc.parts().append();
    auto measure = part.create_measures().append();
    measure.ensure_clefs().append(ClefSign::GClef, -2);
    EXPECT_FALSE(measure.stringConfigs());

    auto stringConfig = measure.ensure_stringConfigs().append();
    EXPECT_FALSE(stringConfig.position());
    auto strings = stringConfig.config().strings();
    EXPECT_TRUE(strings.empty());
    const sequence::Pitch::Required tuning[] = {
        { NoteStep::E, 4, 0 }, { NoteStep::B, 3, 0 }, { NoteStep::G, 3, 0 },
        { NoteStep::D, 3, 0 }, { NoteStep::A, 2, 0 }, { NoteStep::E, 2, 0 }
    };
    for (const auto& pitch : tuning) {
        strings.append(pitch);
    }
    ASSERT_EQ(strings.size(), 6u);
    EXPECT_EQ(strings[4].calcArrayIndex(), 4u);
    EXPECT_EQ(strings[4].pitch().step(), NoteStep::A);
    EXPECT_EQ(strings[4].pitch().octave(), 2);
    const part::StringInfo::Required required = strings[5];
    EXPECT_EQ(required.pitch.step, part::StringInfo::make(tuning[5]).pitch.step);
    EXPECT_EQ(json::parse(strings[0].dump()), (json{{ "pitch", {{ "step", "E" }, { "octave", 4 }} }}));

    stringConfig.ensure_position(FractionValue(1, 2));
    EXPECT_EQ(stringConfig.position()->fraction(), FractionValue(1, 2));

    auto sequence = measure.sequences().append();
    auto event = sequence.content().appendEvent(NoteValueBase::Whole);
    auto note = event.ensure_notes().append(sequence::Pitch::make(NoteStep::A, 2));
    EXPECT_TRUE(validation::schemaValidate(doc));
    doc.buildStateIndex(); // the document is complete; calcTransposed reads the key from the index

    // String pitches are transposed exactly like note pitches in the same part measure.
    EXPECT_TRUE(strings[4].pitch().isSamePitch(note.pitch().calcTransposed()));
    part.ensure_transposition(Interval::make(-7, -12));
    const auto transposedString = strings[4].pitch().calcTransposed();
    const auto transposedNote = note.pitch().calcTransposed();
    EXPECT_EQ(transposedString.step, transposedNote.step);
    EXPECT_EQ(transposedString.octave, transposedNote.octave);
    EXPECT_EQ(transposedString.alter, transposedNote.alter);
    EXPECT_NE(transposedString.octave, 2);
}

TEST(TestSequences, FullMeasureRestMarkings)
{
    auto doc = Document();
    auto globalMeasure = doc.global().measures().append();
    globalMeasure.ensure_time(4, TimeSignatureUnit::Quarter);
    auto part = doc.parts().append();
    auto measure = part.create_measures().append();
    auto sequence = measure.sequences().append();
    auto fullMeasure = sequence.ensure_fullMeasure();
    EXPECT_FALSE(fullMeasure.markings());
    fullMeasure.ensure_markings().ensure_enclosure(BracketEnclosureSymbol::Parentheses);
    ASSERT_TRUE(fullMeasure.markings());
    ASSERT_TRUE(fullMeasure.markings()->enclosure());
    EXPECT_EQ(fullMeasure.markings()->enclosure()->symbol(), BracketEnclosureSymbol::Parentheses);
    EXPECT_TRUE(validation::schemaValidate(doc));
}

TEST(TestSequences, WalkFullMeasureRest)
{
    auto doc = Document();
    auto globalMeasure = doc.global().measures().append();
    globalMeasure.ensure_time(4, TimeSignatureUnit::Quarter);
    auto part = doc.parts().append();
    auto measure = part.create_measures().append();
    auto sequence = measure.sequences().append();
    auto fullMeasure = sequence.ensure_fullMeasure();

    int fullMeasureCalls = 0;
    FractionValue fullMeasureStart = 0;
    FractionValue fullMeasureDuration = 0;
    util::SequenceWalkContext ctx;
    util::SequenceWalkHooks hooks;
    hooks.onFullMeasure = [&](const Sequence& callbackSequence,
                              const sequence::FullMeasureRest& callbackFullMeasure,
                              const FractionValue& startDuration,
                              const FractionValue& actualDuration,
                              util::SequenceWalkContext&) -> bool {
        ++fullMeasureCalls;
        EXPECT_EQ(callbackSequence.pointer(), sequence.pointer());
        EXPECT_EQ(callbackFullMeasure.pointer(), fullMeasure.pointer());
        fullMeasureStart = startDuration;
        fullMeasureDuration = actualDuration;
        return true;
    };

    doc.buildStateIndex(); // a full-measure rest takes its duration from the index
    const bool walked = util::walkSequenceContent(sequence, hooks, &ctx);
    ASSERT_TRUE(walked);
    EXPECT_EQ(fullMeasureCalls, 1);
    EXPECT_EQ(fullMeasureStart, FractionValue(0));
    EXPECT_EQ(fullMeasureDuration, static_cast<FractionValue>(globalMeasure.time().value()));
    EXPECT_EQ(ctx.elapsedTime, fullMeasureDuration);
}

TEST(TestSequences, WalkItemDurations)
{
    Document doc;
    doc.global().measures().append();
    auto part = doc.parts().append();
    auto sequence = part.create_measures().append().sequences().append();
    auto content = sequence.content();

    content.appendEvent(NoteValueBase::Quarter, 1);
    auto grace = content.appendGrace();
    grace.content().appendEvent(NoteValueBase::Eighth);
    content.appendEvent(NoteValueBase::Eighth);
    auto tuplet = content.appendTuplet(NoteValueQuantity::make(3, NoteValue::make(NoteValueBase::Eighth)),
        NoteValueQuantity::make(2, NoteValue::make(NoteValueBase::Eighth)));
    auto tremolo = tuplet.content().appendMultiNoteTremolo(2, NoteValueQuantity::make(2, NoteValue::make(NoteValueBase::Eighth)));
    tremolo.content().appendEvent(NoteValueBase::Quarter); // each sounds for 1/multiple of its value
    tremolo.content().appendEvent(NoteValueBase::Quarter);
    tuplet.content().appendEvent(NoteValueBase::Eighth);
    content.appendSpace(FractionValue(1, 4));

    EXPECT_EQ(content[0].calcDuration(), FractionValue(3, 8));
    EXPECT_EQ(content[1].calcDuration(), FractionValue(0));
    EXPECT_EQ(content[3].calcDuration(), FractionValue(1, 4)) << "a tuplet takes its outer amount";
    EXPECT_EQ(tuplet.content()[0].calcDuration(), FractionValue(1, 4)) << "a tremolo takes its outer amount";
    EXPECT_EQ(content[4].calcDuration(), FractionValue(1, 4));

    // type, start, duration, as reported to onItem and again to onAfterItem
    using Report = std::tuple<std::string, FractionValue, FractionValue>;
    std::vector<Report> before;
    std::vector<Report> after;
    util::SequenceWalkHooks hooks;
    hooks.onItem = [&](const sequence::SequenceContentObject& item, const FractionValue& start, const FractionValue& duration,
        util::SequenceWalkContext&) {
        before.emplace_back(std::string(item.type()), start, duration);
        return util::SequenceWalkControl::Continue;
    };
    hooks.onAfterItem = [&](const sequence::SequenceContentObject& item, const FractionValue& start, const FractionValue& duration,
        util::SequenceWalkContext&) {
        after.emplace_back(std::string(item.type()), start, duration);
    };
    util::SequenceWalkContext ctx;
    ASSERT_TRUE(util::walkSequenceContent(sequence, hooks, &ctx));

    const std::vector<Report> expected = {
        { "event", FractionValue(0), FractionValue(3, 8) },
        { "grace", FractionValue(3, 8), FractionValue(0) },
        { "event", FractionValue(3, 8), FractionValue(0) },              // in the grace
        { "event", FractionValue(3, 8), FractionValue(1, 8) },
        { "tuplet", FractionValue(1, 2), FractionValue(1, 4) },
        { "tremolo", FractionValue(1, 2), FractionValue(1, 6) },         // two triplet eighths
        { "event", FractionValue(1, 2), FractionValue(1, 12) },          // in the tremolo
        { "event", FractionValue(7, 12), FractionValue(1, 12) },
        { "event", FractionValue(2, 3), FractionValue(1, 12) },          // in the tuplet
        { "space", FractionValue(3, 4), FractionValue(1, 4) },
    };
    EXPECT_EQ(before, expected);
    // A nested item's onAfterItem comes before its container's, so only check that each was reported.
    ASSERT_EQ(after.size(), expected.size());
    for (const Report& report : expected) {
        EXPECT_NE(std::find(after.begin(), after.end(), report), after.end()) << std::get<0>(report) << " missing from onAfterItem";
    }
    EXPECT_EQ(ctx.elapsedTime, FractionValue(1));
}

TEST(TestSequences, WalkItemDurationsOfOverfullTuplet)
{
    Document doc;
    doc.global().measures().append();
    auto part = doc.parts().append();
    auto sequence = part.create_measures().append().sequences().append();
    // A triplet that holds four eighths instead of three.
    auto tuplet = sequence.content().appendTuplet(NoteValueQuantity::make(3, NoteValue::make(NoteValueBase::Eighth)),
        NoteValueQuantity::make(2, NoteValue::make(NoteValueBase::Eighth)));
    for (int i = 0; i < 4; ++i) {
        tuplet.content().appendEvent(NoteValueBase::Eighth);
    }

    std::optional<FractionValue> before;
    std::optional<FractionValue> after;
    util::SequenceWalkHooks hooks;
    hooks.onItem = [&](const sequence::SequenceContentObject& item, const FractionValue&, const FractionValue& duration,
        util::SequenceWalkContext&) {
        if (item.type() == sequence::Tuplet::ContentTypeValue) {
            before = duration;
        }
        return util::SequenceWalkControl::Continue;
    };
    hooks.onAfterItem = [&](const sequence::SequenceContentObject& item, const FractionValue& start, const FractionValue& duration,
        util::SequenceWalkContext& ctx) {
        if (item.type() == sequence::Tuplet::ContentTypeValue) {
            after = duration;
            EXPECT_EQ(start + duration, ctx.elapsedTime);
        }
    };
    ASSERT_TRUE(util::walkSequenceContent(sequence, hooks));
    EXPECT_EQ(before, FractionValue(1, 4)) << "onItem gets the outer amount";
    EXPECT_EQ(after, FractionValue(1, 3)) << "onAfterItem gets what the content took";
}

TEST(TestSequences, WalkUnknownContentType)
{
    const std::string json = R"({
        "mnx": { "version": 1 },
        "global": { "measures": [ {} ] },
        "parts": [ { "measures": [ { "sequences": [ { "content": [
            { "type": "future-content" },
            { "duration": { "base": "quarter" }, "rest": {} }
        ] } ] } ] } ]
    })";
    auto doc = Document::create(json.data(), json.size());
    auto sequence = doc.parts()[0].measures()[0].sequences()[0];

    EXPECT_THROW(static_cast<void>(sequence.content()[0].calcDuration()), std::invalid_argument);
    EXPECT_THROW(util::walkSequenceContent(sequence, {}), std::invalid_argument) << "the duration of unknown content is unknown";
}

TEST(TestSequences, CalcHasNotes)
{
    Document doc;
    doc.global().measures().append();
    auto part = doc.parts().append();
    auto content = part.create_measures().append().sequences().append().content();
    const auto triplet = [] { return NoteValueQuantity::make(3, NoteValue::make(NoteValueBase::Eighth)); };
    const auto twoEighths = [] { return NoteValueQuantity::make(2, NoteValue::make(NoteValueBase::Eighth)); };

    auto note = content.appendEvent(NoteValueBase::Quarter);
    note.ensure_notes().append(sequence::Pitch::make(NoteStep::C, 4));
    auto rest = content.appendEvent(NoteValueBase::Quarter);
    rest.ensure_rest();
    auto kitNote = content.appendEvent(NoteValueBase::Quarter);
    kitNote.ensure_kitNotes().append("snare");
    auto space = content.appendSpace(FractionValue(1, 4));

    auto restTuplet = content.appendTuplet(triplet(), twoEighths());
    for (int i = 0; i < 3; ++i) {
        restTuplet.content().appendEvent(NoteValueBase::Eighth).ensure_rest();
    }
    // A note two levels down: a tuplet that holds a tremolo of notes.
    auto noteTuplet = content.appendTuplet(triplet(), twoEighths());
    noteTuplet.content().appendEvent(NoteValueBase::Eighth).ensure_rest();
    auto tremolo = noteTuplet.content().appendMultiNoteTremolo(2, twoEighths());
    tremolo.content().appendEvent(NoteValueBase::Quarter).ensure_notes().append(sequence::Pitch::make(NoteStep::D, 4));
    tremolo.content().appendEvent(NoteValueBase::Quarter).ensure_notes().append(sequence::Pitch::make(NoteStep::E, 4));
    auto grace = content.appendGrace();
    grace.content().appendEvent(NoteValueBase::Eighth).ensure_notes().append(sequence::Pitch::make(NoteStep::F, 4));

    EXPECT_TRUE(content[0].calcHasNotes());
    EXPECT_FALSE(content[1].calcHasNotes()) << "a rest";
    EXPECT_TRUE(content[2].calcHasNotes()) << "kit notes count";
    EXPECT_FALSE(content[3].calcHasNotes()) << "a space";
    EXPECT_FALSE(content[4].calcHasNotes()) << "a tuplet of rests";
    EXPECT_TRUE(content[5].calcHasNotes()) << "a tuplet with a tremolo of notes";
    EXPECT_TRUE(content[6].calcHasNotes()) << "grace notes count";
}

TEST(TestSequences, CalcHasNotesOfUnknownContentType)
{
    const std::string json = R"({
        "mnx": { "version": 1 },
        "global": { "measures": [ {} ] },
        "parts": [ { "measures": [ { "sequences": [ { "content": [
            { "type": "tuplet", "inner": { "multiple": 3, "duration": { "base": "eighth" } },
              "outer": { "multiple": 2, "duration": { "base": "eighth" } }, "content": [ { "type": "future-content" } ] }
        ] } ] } ] } ]
    })";
    auto doc = Document::create(json.data(), json.size());
    const auto tuplet = doc.parts()[0].measures()[0].sequences()[0].content()[0];
    EXPECT_THROW(static_cast<void>(tuplet.calcHasNotes()), std::invalid_argument) << "unknown content inside a tuplet";
}

TEST(TestSequences, PlacementsAndCaesura)
{
    Document doc;
    auto globalMeasure = doc.global().measures().append();
    doc.assignId(globalMeasure, "m1");
    auto part = doc.parts().append();
    doc.assignId(part, "P1");
    auto measure = part.measures().append();
    auto sequence = measure.sequences().append();

    EXPECT_EQ(sequence.directionHint(), DirectionHint::Auto) << "directionHint should default to auto";
    EXPECT_FALSE(nlohmann::json::parse(sequence.dump()).contains("directionHint")) << "default directionHint should not be serialized";
    sequence.set_directionHint(DirectionHint::Lower);
    EXPECT_EQ(nlohmann::json::parse(sequence.dump())["directionHint"], "lower");

    auto event = sequence.content().appendEvent(NoteValueBase::Quarter);
    doc.assignId(event, "e1");
    event.ensure_rest();
    auto markings = event.ensure_markings();

    auto caesura = markings.ensure_caesura();
    EXPECT_EQ(caesura.marks(), 2u) << "caesura marks should default to 2";
    EXPECT_EQ(caesura.shape(), CaesuraShape::Normal) << "caesura shape should default to normal";
    EXPECT_EQ(caesura.dump(), "{}") << "caesura defaults should not be serialized";
    caesura.set_marks(1);
    caesura.set_shape(CaesuraShape::Curved);
    EXPECT_EQ(nlohmann::json::parse(caesura.dump())["shape"], "curved");

    auto staccato = markings.ensure_staccato();
    EXPECT_EQ(staccato.placement(), Placement::Auto) << "marking placement should default to auto";
    staccato.set_placement(Placement::Above);
    EXPECT_EQ(nlohmann::json::parse(staccato.dump())["placement"], "above");

    auto fermata = event.ensure_fermata();
    EXPECT_EQ(fermata.placement(), Placement::Auto) << "fermata placement should default to auto";
    fermata.set_placement(Placement::Below);

    auto slur = event.ensure_slurs().append("e1");
    EXPECT_EQ(slur.side(), SlurTieSide::Auto) << "slur side should default to auto";
    EXPECT_EQ(slur.sideEnd(), SlurTieSide::Auto) << "slur sideEnd should default to auto";
    EXPECT_FALSE(nlohmann::json::parse(slur.dump()).contains("side")) << "default slur side should not be serialized";
    slur.set_side(SlurTieSide::Auto);
    EXPECT_EQ(nlohmann::json::parse(slur.dump())["side"], "auto");

    auto tuplet = sequence.content().appendTuplet(NoteValueQuantity::make(3, NoteValue::make(NoteValueBase::Eighth)),
        NoteValueQuantity::make(2, NoteValue::make(NoteValueBase::Eighth)));
    EXPECT_EQ(tuplet.placement(), Placement::Auto) << "tuplet placement should default to auto";
    tuplet.set_placement(Placement::Above);
    for (int i = 0; i < 3; i++) {
        tuplet.content().appendEvent(NoteValueBase::Eighth).ensure_rest();
    }

    EXPECT_TRUE(validation::schemaValidate(doc)) << "schema should validate with placements and caesura";
}

TEST(MusicTheoryTest, CalcMidiKey)
{
    using namespace music_theory;
    static_assert(calcMidiKey(Pitch(NoteName::C, 4)) == 60);
    static_assert(calcMidiKey(Pitch(NoteName::B, 3, 1)) == 60);
    static_assert(calcMidiKey(Pitch(NoteName::C, 4, -1)) == 59);

    EXPECT_EQ(calcMidiKey(Pitch(NoteName::A, 4)), 69);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::B, 4)), 71);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::G, 5)), 79);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::F, 3, 1)), 54);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::C, 4, 1)), calcMidiKey(Pitch(NoteName::D, 4, -1)));
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::B, 3, 2)), 61);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::C, 4, -2)), 58);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::C, 4, 13)), 73);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::C, 4, -13)), 47);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::C, -1)), 0);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::G, 9)), 127);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::C, -1, -1)), -1);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::G, 9, 1)), 128);
    EXPECT_EQ(calcMidiKey(Pitch(NoteName::C, -2)), -12);
}

TEST(TestSequences, Schema46NoteMarkingsAndExtenders)
{
    sequence::Note note(makeDocumentData(json::object()), json_pointer{});
    note.create_pitch(NoteStep::C, 4, 0);
    auto markings = note.ensure_markings();
    markings.ensure_slideIn(SlideIntoNoteType::Scoop);
    markings.ensure_slideOut(SlideOutOfNoteType::Falloff);
    EXPECT_EQ(json::parse(note.dump())["markings"]["slideIn"]["type"], "scoop");
    EXPECT_EQ(json::parse(note.dump())["markings"]["slideOut"]["type"], "falloff");
    markings.slideIn()->set_type(SlideIntoNoteType::Plop);
    markings.slideOut()->set_type(SlideOutOfNoteType::Doit);
    sequence::Note restored(makeDocumentData(json::parse(note.dump())), json_pointer{});
    EXPECT_EQ(restored.markings()->slideIn()->type(), SlideIntoNoteType::Plop);
    EXPECT_EQ(restored.markings()->slideOut()->type(), SlideOutOfNoteType::Doit);

    sequence::EventLyricLine lyric(makeDocumentData(json{{"text", "Ah"}}), json_pointer{});
    EXPECT_FALSE(lyric.extender());
    auto extender = lyric.ensure_extender();
    EXPECT_TRUE(extender.show());
    EXPECT_EQ(extender.dump(), "{}");
    extender.set_target("event2");
    extender.set_show(false);
    sequence::EventLyricLine copy(makeDocumentData(json::parse(lyric.dump())), json_pointer{});
    EXPECT_FALSE(copy.extender()->show());
    EXPECT_EQ(copy.extender()->target(), "event2");
}

TEST(TestSequences, Schema59Enclosures)
{
    setupTestDataPaths();
    const auto inputPath = getInputPath() / "test_cases" / "noteheads.json";
    auto doc = Document::create(inputPath);

    auto note = doc.parts()[0].measures()[0].sequences()[0].content()[0].get<sequence::Event>().notes()->at(0);
    EXPECT_FALSE(note.markings());
    auto noteEnclosure = note.ensure_markings().ensure_enclosure(BracketEnclosureSymbol::Parentheses);
    EXPECT_EQ(noteEnclosure.symbol(), BracketEnclosureSymbol::Parentheses);
    auto accidentalDisplay = note.ensure_accidentalDisplay(true);
    accidentalDisplay.ensure_enclosure(BracketEnclosureSymbol::Brackets);
    EXPECT_EQ(json::parse(note.dump())["markings"]["enclosure"]["symbol"], "parentheses");
    EXPECT_EQ(json::parse(note.dump())["accidentalDisplay"]["enclosure"]["symbol"], "brackets");

    auto kitNote = doc.parts()[1].measures()[0].sequences()[0].content()[0].get<sequence::Event>().kitNotes()->at(0);
    EXPECT_FALSE(kitNote.markings());
    kitNote.ensure_markings().ensure_enclosure(BracketEnclosureSymbol::Brackets);
    EXPECT_EQ(json::parse(kitNote.dump())["markings"]["enclosure"]["symbol"], "brackets");
    EXPECT_TRUE(validation::schemaValidate(doc));

    std::istringstream serialized(doc.dump());
    Document restored(serialized);
    auto restoredNote = restored.parts()[0].measures()[0].sequences()[0].content()[0].get<sequence::Event>().notes()->at(0);
    EXPECT_EQ(restoredNote.markings()->enclosure()->symbol(), BracketEnclosureSymbol::Parentheses);
    EXPECT_EQ(restoredNote.accidentalDisplay()->enclosure()->symbol(), BracketEnclosureSymbol::Brackets);
    auto restoredKitNote = restored.parts()[1].measures()[0].sequences()[0].content()[0].get<sequence::Event>().kitNotes()->at(0);
    EXPECT_EQ(restoredKitNote.markings()->enclosure()->symbol(), BracketEnclosureSymbol::Brackets);

    sequence::Rest rest(makeDocumentData(json::object()), json_pointer{});
    EXPECT_FALSE(rest.markings());
    rest.ensure_markings().ensure_enclosure(BracketEnclosureSymbol::Brackets);
    rest.markings()->enclosure()->set_symbol(BracketEnclosureSymbol::Parentheses);
    EXPECT_EQ(json::parse(rest.dump()), (json{{"markings", {{"enclosure", {{"symbol", "parentheses"}}}}}}));
    sequence::Rest restoredRest(makeDocumentData(json::parse(rest.dump())), json_pointer{});
    EXPECT_EQ(restoredRest.markings()->enclosure()->symbol(), BracketEnclosureSymbol::Parentheses);
    restoredRest.markings()->clear_enclosure();
    EXPECT_FALSE(restoredRest.markings()->enclosure());
}
