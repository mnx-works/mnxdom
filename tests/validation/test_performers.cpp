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
#include "gtest/gtest.h"

#include "mnxdom.h"
#include "test_utils.h"

namespace {

const std::filesystem::path EXAMPLE = "instrument-doubling.json";
const std::string FL2 = "/parts/1/measures/";
const std::string PICC = "/parts/2/measures/";
const std::string CHANGES = "/performers/0/instrumentChanges";

// Loads the W3C example in which Flute 2 (fl2) changes to piccolo (picc) at the start of the third of four 4/4 measures.
mnx::Document loadDoubling()
{
    return mnx::Document::create(std::filesystem::path(MNX_W3C_EXAMPLES_PATH) / EXAMPLE);
}

void setJson(const mnx::Document& doc, const std::string& pointer, const std::string& value)
{
    doc.root()[mnx::json_pointer(pointer)] = mnx::json::parse(value);
}

std::string change(const std::string& part, const std::string& measure, const std::string& fraction)
{
    return R"({"part":")" + part + R"(","location":{"measure":")" + measure + R"(","position":{"fraction":)" + fraction + "}}}";
}

const std::string QUARTER = R"({"duration":{"base":"quarter"},"notes":[{"pitch":{"step":"C","octave":5}}]})";
const std::string HALF = R"({"duration":{"base":"half"},"notes":[{"pitch":{"step":"C","octave":5}}]})";
const std::string HALF_REST = R"({"duration":{"base":"half"},"rest":{}})";
const std::string GRACE = R"({"type":"grace","content":[{"duration":{"base":"eighth"},"notes":[{"pitch":{"step":"C","octave":5}}]}]})";

std::string sequences(const std::string& content)
{
    return R"([{"content":[)" + content + "]}]";
}

// Moves the change to the middle of the third measure, where fl2 then plays the first half and picc the second.
mnx::Document loadMidMeasureChange()
{
    auto doc = loadDoubling();
    setJson(doc, CHANGES + "/1", change("picc", "m3", "[1,2]"));
    setJson(doc, "/scores/0/pages/0/systems/0/staffChanges/0/start/position/fraction", "[1,2]");
    setJson(doc, FL2 + "2/sequences", sequences(HALF + "," + HALF_REST));
    setJson(doc, PICC + "2/sequences", sequences(HALF_REST + "," + HALF));
    return doc;
}

void expectInactive(const mnx::Document& doc, const std::string& what, const std::string& part)
{
    expectSemanticError(doc, EXAMPLE, what + " in part \"" + part + "\" is outside the ranges");
}

} // namespace

TEST(Performers, UnknownPart)
{
    auto doc = loadDoubling();
    setJson(doc, "/performers/0/parts", R"(["fl2","picc","nowhere"])");
    expectSemanticError(doc, EXAMPLE, "ID \"nowhere\" not found in ID mapping");
}

TEST(Performers, ChangeToUnlistedPart)
{
    auto doc = loadDoubling();
    setJson(doc, CHANGES + "/1/part", R"("fl1")");
    expectSemanticError(doc, EXAMPLE, "has an instrument change to part \"fl1\", which is not one of its parts");
}

TEST(Performers, SharedPart)
{
    auto doc = loadDoubling();
    setJson(doc, "/performers/1", R"({"parts":["fl1","picc"]})");
    expectSemanticError(doc, EXAMPLE, "its part \"picc\" also belongs to another performer");

    // Without instrument changes, performers may share a part.
    doc.root()[mnx::json_pointer("/performers/0")].erase("instrumentChanges");
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));
}

TEST(Performers, ChangeLocations)
{
    auto doc = loadDoubling();
    setJson(doc, CHANGES + "/0", change("fl2", "m2", "[0,1]"));
    expectSemanticError(doc, EXAMPLE, "has no instrument change at the beginning of the piece");

    setJson(doc, CHANGES, "[" + change("fl2", "m1", "[0,1]") + "," + change("picc", "m3", "[0,1]") + "," + change("fl2", "m3", "[0,1]") + "]");
    expectSemanticError(doc, EXAMPLE, "has an instrument change that is not later than the previous one");

    setJson(doc, CHANGES, "[" + change("fl2", "m1", "[0,1]") + "," + change("picc", "m2", "[4,4]") + "]");
    expectSemanticError(doc, EXAMPLE, "has an instrument change at or past the end of measure \"m2\"");

    setJson(doc, CHANGES + "/1", change("picc", "nowhere", "[0,1]"));
    expectSemanticError(doc, EXAMPLE, "ID \"nowhere\" not found in ID mapping");
}

TEST(Performers, InactiveEvents)
{
    auto doc = loadDoubling();
    setJson(doc, CHANGES + "/1", change("picc", "m4", "[0,1]"));
    expectInactive(doc, "Event", "picc"); // plays in m3, before the change

    setJson(doc, CHANGES + "/1", change("picc", "m2", "[0,1]"));
    expectInactive(doc, "Event", "fl2"); // plays in m2, after the change
}

TEST(Performers, ReturnToPart)
{
    auto doc = loadDoubling();
    const std::string first = change("fl2", "m1", "[0,1]") + "," + change("picc", "m3", "[0,1]");
    setJson(doc, FL2 + "3/sequences", sequences(HALF + "," + HALF));
    setJson(doc, PICC + "3/sequences", "[]");
    expectInactive(doc, "Event", "fl2");
    setJson(doc, CHANGES, "[" + first + "," + change("fl2", "m4", "[0,1]") + "]");
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));
}

TEST(Performers, ChangeInsideMeasure)
{
    auto doc = loadMidMeasureChange();
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));

    // A full-measure rest of the inactive part may extend across the change.
    setJson(doc, FL2 + "2/sequences", R"([{"content":[],"fullMeasure":{}}])");
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));

    // A note may not.
    setJson(doc, FL2 + "2/sequences", sequences(QUARTER + "," + HALF + "," + QUARTER));
    expectInactive(doc, "Event", "fl2");
}

TEST(Performers, TupletMustEndByChange)
{
    auto doc = loadMidMeasureChange();
    const auto tuplet = [](const std::string& base, const std::string& content) {
        const std::string duration = R"({"duration":{"base":")" + base + R"("},"multiple":)";
        return R"({"type":"tuplet","inner":)" + duration + R"(3},"outer":)" + duration + R"(2},"content":[)" + content + "]}";
    };
    const std::string quarterRest = R"({"duration":{"base":"quarter"},"rest":{}})";
    setJson(doc, FL2 + "2/sequences", sequences(tuplet("quarter", QUARTER + "," + QUARTER + "," + QUARTER) + "," + HALF_REST));
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));

    // The only note ends before the change, but the tuplet does not.
    setJson(doc, FL2 + "2/sequences", sequences(tuplet("half", HALF + "," + HALF_REST + "," + HALF_REST)));
    expectInactive(doc, "Tuplet", "fl2");

    setJson(doc, FL2 + "2/sequences", sequences(tuplet("half", HALF_REST + "," + HALF_REST + "," + HALF_REST)));
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));
}

TEST(Performers, GraceNotesAtChange)
{
    auto doc = loadMidMeasureChange();
    setJson(doc, FL2 + "2/sequences", sequences(HALF + "," + GRACE + "," + HALF_REST));  // trails the outgoing part's note
    setJson(doc, PICC + "2/sequences", sequences(HALF_REST + "," + GRACE + "," + HALF)); // leads into the incoming part's note
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));

    setJson(doc, PICC + "2/sequences", sequences(GRACE + "," + HALF_REST + "," + HALF));
    expectInactive(doc, "Event", "picc");
}

TEST(Performers, InactiveMeasureContent)
{
    auto doc = loadMidMeasureChange();
    const std::string hairpin = R"({"type":"gradual","wedgeType":"increasing","position":{"fraction":[0,1]},"end":{"measure":"m3","position":{"fraction":)";
    const std::string ottava = R"({"value":1,"position":{"fraction":[0,1]},"end":{"measure":"m3","position":{"fraction":)";
    const std::string text = R"({"text":[{"type":"text","text":"To Picc."}],"position":{"fraction":)";

    setJson(doc, FL2 + "2/dynamics", "[" + hairpin + "[1,2]}}}]");
    setJson(doc, FL2 + "2/ottavas", "[" + ottava + "[1,2]}}}]");
    setJson(doc, FL2 + "2/text", "[" + text + "[1,4]}}]");
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));

    setJson(doc, FL2 + "2/dynamics", "[" + hairpin + "[3,4]}}}," + R"({"type":"immediate","value":"f","position":{"fraction":[1,2]}}])");
    setJson(doc, FL2 + "2/ottavas", "[" + ottava + "[3,4]}}}]");
    setJson(doc, FL2 + "2/text", "[" + text + "[1,2]}}]");
    expectInactive(doc, "Dynamic", "fl2");
    expectInactive(doc, "Ottava", "fl2");
    expectInactive(doc, "Text", "fl2");
    const auto ids = mnx::validation::schemaValidate(doc, withIdCollection).ids.value();
    EXPECT_EQ(mnx::validation::semanticValidate(doc, ids).errors.size(), 4u); // both dynamics
}

TEST(Performers, InactiveMeasureRepeat)
{
    auto doc = loadDoubling();
    setJson(doc, FL2 + "1", R"({"measureRepeat":{"number":1},"sequences":[]})");
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));
    setJson(doc, FL2 + "1/measureRepeat/number", "2");
    expectInactive(doc, "Measure repeat", "fl2");

    // A repeat that extends past the end of the piece is a different error.
    auto tooLong = loadDoubling();
    setJson(tooLong, PICC + "3", R"({"measureRepeat":{"number":2},"sequences":[]})");
    const auto ids = mnx::validation::schemaValidate(tooLong, withIdCollection).ids.value();
    EXPECT_EQ(mnx::validation::semanticValidate(tooLong, ids).errors.size(), 1u);
}

TEST(Performers, OverlapWithoutChanges)
{
    auto doc = loadDoubling();
    doc.root()[mnx::json_pointer("/performers/0")].erase("instrumentChanges");
    setJson(doc, PICC + "0/sequences", sequences(HALF + "," + HALF));
    EXPECT_TRUE(fullValidate(doc, EXAMPLE));
}
