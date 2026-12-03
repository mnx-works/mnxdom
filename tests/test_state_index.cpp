/*
 * Copyright (C) 2026, Robert Patterson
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

#include <map>
#include <string>
#include <string_view>

#include "gtest/gtest.h"
#include "mnxdom.h"
#include "test_utils.h"

using namespace mnx;

namespace {

// Part P1 (2 staves, transposed) and part P2 (1 staff) over three measures: 3/4, 3/4 (carried), 2/4.
// P1 measure 0: staff 1 starts in G and changes to C at 1/2; staff 2 starts in F and changes to C before
// its last grace note (grace index 1); staff 2's staff config changes at 1/4. Event b3 is on staff 2's
// sequence but crosses to staff 1. P1 measure 1 changes the string config at 1/4.
// P2 measure 0 has two clefs at the same position: the later one is in effect.
constexpr std::string_view STATE_DOCUMENT = R"json({
    "mnx": { "version": 1 },
    "global": {
        "measures": [
            { "id": "m0", "key": { "fifths": 2 }, "time": { "count": 3, "unit": 4 } },
            { "id": "m1" },
            { "id": "m2", "key": { "fifths": -1 }, "time": { "count": 2, "unit": 4 } }
        ]
    },
    "parts": [
        {
            "id": "P1",
            "staves": 2,
            "transposition": { "interval": { "halfSteps": -2, "staffDistance": -1 } },
            "measures": [
                {
                    "clefs": [
                        { "clef": { "sign": "G", "staffPosition": -2 } },
                        { "staff": 2, "clef": { "sign": "F", "staffPosition": 2 } },
                        { "position": { "fraction": [1, 2] }, "clef": { "sign": "C", "staffPosition": 0 } },
                        { "staff": 2, "position": { "fraction": [0, 1], "graceIndex": 1 }, "clef": { "sign": "C", "staffPosition": 0 } }
                    ],
                    "staffConfigs": [
                        { "staff": 2, "position": { "fraction": [1, 4] }, "config": { "lines": 1 } }
                    ],
                    "stringConfigs": [
                        { "config": { "strings": [ { "pitch": { "step": "E", "octave": 4 } } ] } }
                    ],
                    "sequences": [
                        {
                            "content": [
                                { "type": "event", "id": "a0", "duration": { "base": "quarter" }, "notes": [ { "pitch": { "step": "C", "octave": 5 } } ] },
                                { "type": "event", "id": "a1", "duration": { "base": "quarter" }, "notes": [ { "pitch": { "step": "D", "octave": 5 } } ] },
                                { "type": "event", "id": "a2", "duration": { "base": "quarter" }, "notes": [ { "pitch": { "step": "E", "octave": 5 } } ] }
                            ]
                        },
                        {
                            "staff": 2,
                            "content": [
                                {
                                    "type": "grace",
                                    "content": [
                                        { "type": "event", "id": "b0", "duration": { "base": "eighth" }, "notes": [ { "pitch": { "step": "C", "octave": 3 } } ] },
                                        { "type": "event", "id": "b1", "duration": { "base": "eighth" }, "notes": [ { "pitch": { "step": "D", "octave": 3 } } ] }
                                    ]
                                },
                                { "type": "event", "id": "b2", "duration": { "base": "quarter" }, "notes": [ { "pitch": { "step": "E", "octave": 3 } } ] },
                                { "type": "event", "id": "b3", "staff": 1, "duration": { "base": "quarter" }, "notes": [ { "pitch": { "step": "F", "octave": 4 } } ] },
                                { "type": "event", "id": "b4", "duration": { "base": "quarter" }, "notes": [ { "pitch": { "step": "G", "octave": 3 } } ] }
                            ]
                        }
                    ]
                },
                {
                    "stringConfigs": [
                        {
                            "position": { "fraction": [1, 4] },
                            "config": { "strings": [ { "pitch": { "step": "A", "octave": 4 } }, { "pitch": { "step": "D", "octave": 4 } } ] }
                        }
                    ],
                    "sequences": [
                        {
                            "content": [
                                { "type": "event", "id": "c0", "duration": { "base": "quarter" }, "notes": [ { "pitch": { "step": "C", "octave": 5 } } ] },
                                { "type": "event", "id": "c1", "duration": { "base": "quarter" }, "notes": [ { "pitch": { "step": "D", "octave": 5 } } ] },
                                { "type": "event", "id": "c2", "duration": { "base": "quarter" }, "notes": [ { "pitch": { "step": "E", "octave": 5 } } ] }
                            ]
                        },
                        { "staff": 2, "content": [], "fullMeasure": { "visualDuration": { "base": "whole" } } }
                    ]
                },
                {
                    "sequences": [
                        { "content": [], "fullMeasure": { "visualDuration": { "base": "whole" } } },
                        { "staff": 2, "content": [], "fullMeasure": { "visualDuration": { "base": "whole" } } }
                    ]
                }
            ]
        },
        {
            "id": "P2",
            "measures": [
                {
                    "clefs": [
                        { "clef": { "sign": "G", "staffPosition": -2 } },
                        { "clef": { "sign": "F", "staffPosition": 2 } }
                    ],
                    "sequences": [ { "content": [], "fullMeasure": { "visualDuration": { "base": "whole" } } } ]
                },
                { "sequences": [ { "content": [], "fullMeasure": { "visualDuration": { "base": "whole" } } } ] },
                { "sequences": [ { "content": [], "fullMeasure": { "visualDuration": { "base": "whole" } } } ] }
            ]
        }
    ]
})json";

Document createDocument(std::string_view json)
{
    return Document::create(json.data(), json.size());
}

TimelinePosition at(size_t measure, FractionValue elapsedTime, std::optional<unsigned> graceIndex = std::nullopt)
{
    return TimelinePosition{ measure, elapsedTime, graceIndex };
}

std::optional<ClefSign> clefSign(const std::optional<part::Clef>& clef)
{
    return clef ? std::optional<ClefSign>(clef->sign()) : std::nullopt;
}

} // namespace

TEST(StateIndex, StateDocumentIsValid)
{
    auto doc = createDocument(STATE_DOCUMENT);
    const auto schema = validation::schemaValidate(doc, withIdCollection);
    for (const auto& error : schema.errors) {
        ADD_FAILURE() << error.to_string();
    }
    ASSERT_TRUE(schema.ids);
    const auto semantic = validation::semanticValidate(doc, schema.ids.value());
    for (const auto& error : semantic.errors) {
        ADD_FAILURE() << error.to_string();
    }
    EXPECT_FALSE(doc.hasStateIndex()) << "validation must not install a state index";
    EXPECT_FALSE(doc.hasEntityMap()) << "validation must not install an entity map";
}

TEST(StateIndex, ChangesPerKind)
{
    auto doc = createDocument(STATE_DOCUMENT);
    EXPECT_FALSE(doc.hasStateIndex());
    doc.buildStateIndex(); // needs no ids or entity map
    ASSERT_TRUE(doc.hasStateIndex());
    EXPECT_FALSE(doc.hasEntityMap());
    const auto& states = doc.getStateIndex();

    EXPECT_EQ(states.measureCount(), 3u);
    EXPECT_EQ(states.timeChanges().size(), 2u);
    EXPECT_EQ(states.keyChanges().size(), 2u);
    EXPECT_EQ(states.clefChanges(0, 1).size(), 2u);
    EXPECT_EQ(states.clefChanges(0, 2).size(), 2u);
    EXPECT_EQ(states.clefChanges(1, 1).size(), 1u) << "same position: one entry, the later array element";
    EXPECT_EQ(states.staffConfigChanges(0, 2).size(), 1u);
    EXPECT_TRUE(states.staffConfigChanges(0, 1).empty());
    EXPECT_EQ(states.stringConfigChanges(0).size(), 2u);
    EXPECT_TRUE(states.stringConfigChanges(1).empty());
    EXPECT_TRUE(states.clefChanges(0, 2).rbegin()->first == at(0, 0, 1));
}

TEST(StateIndex, Lookups)
{
    auto doc = createDocument(STATE_DOCUMENT);
    doc.buildStateIndex();
    const auto& states = doc.getStateIndex();

    // global state carries forward
    EXPECT_EQ(states.timeAt(1)->count(), 3);
    EXPECT_EQ(states.calcMeasureDuration(0), FractionValue(3, 4));
    EXPECT_EQ(states.calcMeasureDuration(1), FractionValue(3, 4));
    EXPECT_EQ(states.calcMeasureDuration(2), FractionValue(2, 4));
    EXPECT_EQ(states.calcKeyFields(1).fifths, 2);
    EXPECT_EQ(states.calcKeyFields(2).fifths, -1);
    EXPECT_EQ(states.calcKeyFields(99).fifths, -1) << "past the last measure, the last change stays in effect";

    // staff 1: G, then C from 1/2
    EXPECT_EQ(clefSign(states.clefAt(0, 1, at(0, FractionValue(1, 4), 0))), ClefSign::GClef);
    EXPECT_EQ(clefSign(states.clefAt(0, 1, at(0, FractionValue(1, 2), 0))), ClefSign::CClef);
    EXPECT_EQ(clefSign(states.clefAt(0, 1, TimelinePosition::measureStart(2))), ClefSign::CClef);
    // staff 2: F, then C before the last grace note at 0
    EXPECT_EQ(clefSign(states.clefAt(0, 2, at(0, 0, 2))), ClefSign::FClef);
    EXPECT_EQ(clefSign(states.clefAt(0, 2, at(0, 0, 1))), ClefSign::CClef);
    EXPECT_EQ(clefSign(states.clefAt(0, 2, at(0, 0, 0))), ClefSign::CClef);
    EXPECT_EQ(clefSign(states.clefAt(1, 1, at(0, 0))), ClefSign::FClef) << "same position: the later array element wins";

    // staff config: only staff 2, from 1/4
    EXPECT_FALSE(states.staffConfigAt(0, 2, at(0, 0, 0)));
    EXPECT_EQ(states.staffConfigAt(0, 2, at(0, FractionValue(1, 4), 0))->lines(), 1u);
    EXPECT_FALSE(states.staffConfigAt(0, 1, TimelinePosition::measureStart(2)));

    // string config: one string, then two from measure 1 at 1/4
    EXPECT_EQ(states.stringConfigAt(0, at(1, 0, 0))->strings().size(), 1u);
    EXPECT_EQ(states.stringConfigAt(0, at(1, FractionValue(1, 4), 0))->strings().size(), 2u);
    EXPECT_FALSE(states.stringConfigAt(1, at(1, 0)));
}

TEST(StateIndex, EmptyDocumentAndOutOfRange)
{
    Document empty;
    const auto emptyStatesPtr = util::StateIndex::build(empty); // standalone, not installed
    const util::StateIndex& emptyStates = *emptyStatesPtr;
    EXPECT_FALSE(empty.hasStateIndex());
    EXPECT_EQ(emptyStates.measureCount(), 0u);
    EXPECT_TRUE(emptyStates.timeChanges().empty());
    EXPECT_FALSE(emptyStates.timeAt(0));
    EXPECT_EQ(emptyStates.calcMeasureDuration(0), FractionValue(1, 1));
    EXPECT_EQ(emptyStates.calcKeyFields(0).fifths, 0);

    auto doc = createDocument(STATE_DOCUMENT);
    doc.root()["parts"][1]["measures"][0]["clefs"][0]["staff"] = 5; // P2 has one staff
    doc.root()["parts"][1]["measures"].push_back(doc.root()["parts"][1]["measures"][2]); // more part than global measures
    EXPECT_NO_THROW(doc.buildStateIndex());
    const auto& states = doc.getStateIndex();
    EXPECT_EQ(states.clefChanges(1, 1).size(), 1u);
    EXPECT_TRUE(states.clefChanges(1, 5).empty());
    EXPECT_FALSE(states.clefAt(0, 3, at(0, 0)));
    EXPECT_FALSE(states.clefAt(0, 0, at(0, 0)));
    EXPECT_FALSE(states.clefAt(9, 1, at(0, 0)));
    EXPECT_FALSE(states.stringConfigAt(9, at(0, 0)));
}

TEST(StateIndex, WalkerPositions)
{
    auto doc = createDocument(STATE_DOCUMENT);
    doc.buildEntityMapFromIndex(validation::schemaValidate(doc, withIdCollection).ids.value());
    const auto& map = doc.getEntityMap();
    const auto& states = doc.getStateIndex();

    std::map<std::string, ClefSign> clefs;
    std::vector<FractionValue> fullMeasureDurations;
    util::SequenceWalkHooks hooks;
    hooks.onEvent = [&](const sequence::Event& event, const FractionValue&, const FractionValue&,
                        util::SequenceWalkContext& ctx) -> bool {
        EXPECT_EQ(ctx.stateIndex, &states);
        EXPECT_TRUE(ctx.position() == map.getEventInfo(event).position()) << event.id_or("");
        const int staff = event.staff().value_or(event.getEnclosingElement<Sequence>()->staff());
        clefs[event.id_or("")] = ctx.stateIndex->clefAt(0, staff, ctx.position())->sign();
        return true;
    };
    hooks.onFullMeasure = [&](const Sequence&, const sequence::FullMeasureRest&, const FractionValue&,
                              const FractionValue& duration, util::SequenceWalkContext&) -> bool {
        fullMeasureDurations.push_back(duration);
        return true;
    };
    for (const auto measure : doc.parts()[0].measures()) {
        for (const auto sequence : measure.sequences()) {
            ASSERT_TRUE(util::walkSequenceContent(sequence, hooks));
        }
    }
    EXPECT_EQ(clefs.size(), 11u);
    EXPECT_EQ(clefs["b0"], ClefSign::FClef);
    EXPECT_EQ(clefs["b1"], ClefSign::CClef) << "clef change before the last grace note";
    EXPECT_EQ(clefs["b2"], ClefSign::CClef);
    EXPECT_EQ(clefs["b3"], ClefSign::GClef) << "cross-staff event reads staff 1";
    EXPECT_EQ(clefs["a2"], ClefSign::CClef);
    EXPECT_EQ(clefs["c0"], ClefSign::CClef);
    EXPECT_EQ(fullMeasureDurations, (std::vector<FractionValue>{ FractionValue(3, 4), FractionValue(2, 4), FractionValue(2, 4) }));

    // every wrapper reaches the same index
    EXPECT_EQ(&map.get<sequence::Event>("b3").document().getStateIndex(), &states);
}

TEST(StateIndex, WalkerIndexChoice)
{
    auto doc = createDocument(STATE_DOCUMENT);
    const auto sequence = doc.parts()[0].measures()[2].sequences()[0];
    FractionValue duration;
    util::SequenceWalkHooks hooks;
    hooks.onFullMeasure = [&](const Sequence&, const sequence::FullMeasureRest&, const FractionValue&,
                              const FractionValue& actual, util::SequenceWalkContext&) -> bool {
        duration = actual;
        return true;
    };

    const auto states = util::StateIndex::build(doc);
    util::SequenceWalkContext ctx;
    ctx.stateIndex = states.get();
    ASSERT_TRUE(util::walkSequenceContent(sequence, hooks, &ctx));
    EXPECT_EQ(duration, FractionValue(2, 4));
    EXPECT_FALSE(doc.hasStateIndex()) << "a supplied index is used instead of the document's";

    EXPECT_EQ(ctx.stateIndex, states.get()) << "a supplied index is left in place";

    doc.buildStateIndex();
    const util::StateIndex* indexDuringWalk = nullptr;
    hooks.onFullMeasure = [&](const Sequence&, const sequence::FullMeasureRest&, const FractionValue&,
                              const FractionValue& actual, util::SequenceWalkContext& walkCtx) -> bool {
        duration = actual;
        indexDuringWalk = walkCtx.stateIndex;
        return true;
    };
    util::SequenceWalkContext defaultCtx;
    ASSERT_TRUE(util::walkSequenceContent(sequence, hooks, &defaultCtx));
    EXPECT_EQ(indexDuringWalk, &doc.getStateIndex()) << "without one, the document's index is used";
    EXPECT_EQ(defaultCtx.stateIndex, nullptr) << "the borrowed index is not left in the caller's context";
    EXPECT_EQ(duration, FractionValue(2, 4));
}

TEST(StateIndex, WalkerNumbersAdjacentGraceItemsAsOneRun)
{
    // Two grace items before one primary event: MNX counts every grace note to the left of the primary event.
    auto doc = createDocument(R"json({
        "mnx": { "version": 1 },
        "global": { "measures": [ { "time": { "count": 4, "unit": 4 } } ] },
        "parts": [ { "measures": [ {
            "clefs": [ { "clef": { "sign": "G", "staffPosition": -2 } } ],
            "sequences": [ { "content": [
                { "type": "grace", "content": [
                    { "type": "event", "id": "g1", "duration": { "base": "eighth" }, "notes": [ { "pitch": { "step": "C", "octave": 4 } } ] },
                    { "type": "event", "id": "g2", "duration": { "base": "eighth" }, "notes": [ { "pitch": { "step": "D", "octave": 4 } } ] }
                ] },
                { "type": "grace", "content": [
                    { "type": "event", "id": "g3", "duration": { "base": "eighth" }, "notes": [ { "pitch": { "step": "E", "octave": 4 } } ] }
                ] },
                { "type": "event", "id": "p", "duration": { "base": "whole" }, "notes": [ { "pitch": { "step": "F", "octave": 4 } } ] }
            ] } ]
        } ] } ]
    })json");
    doc.buildEntityMapFromIndex(validation::schemaValidate(doc, withIdCollection).ids.value());
    const auto& map = doc.getEntityMap();

    std::map<std::string, unsigned> graceIndices;
    util::SequenceWalkHooks hooks;
    hooks.onEvent = [&](const sequence::Event& event, const FractionValue&, const FractionValue&,
                        util::SequenceWalkContext& ctx) -> bool {
        graceIndices[event.id_or("")] = ctx.graceIndex;
        EXPECT_TRUE(ctx.position() == map.getEventInfo(event).position()) << event.id_or("");
        return true;
    };
    ASSERT_TRUE(util::walkSequenceContent(doc.parts()[0].measures()[0].sequences()[0], hooks));
    EXPECT_EQ(graceIndices, (std::map<std::string, unsigned>{ { "g1", 3 }, { "g2", 2 }, { "g3", 1 }, { "p", 0 } }));
}

TEST(StateIndex, WalkerNeedsNoIndexWithoutFullMeasureRests)
{
    auto doc = createDocument(STATE_DOCUMENT);
    // Event start times need no state, so they work before any index is built.
    const auto event = doc.parts()[0].measures()[0].sequences()[0].content()[2].get<sequence::Event>();
    EXPECT_EQ(event.calcStartTime(), FractionValue(1, 2));
    EXPECT_FALSE(doc.hasStateIndex()) << "the walker never builds an index";
}
