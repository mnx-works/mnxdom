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

#include "gtest/gtest.h"
#include "mnxdom.h"
#include "test_utils.h"

TEST(Scores, InvalidScoreLayoutId)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_bad_layout.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "ID \"does-not-exist\" not found in ID mapping");
}

TEST(Scores, InvalidScorePageLayoutId)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_page_bad_layout.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticErrors(doc, inputPath, { "ID \"does-not-exist\" not found", "ID \"m1\" not found" });
}

TEST(Scores, InvalidScoreSystemLayoutId)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_system_bad_layout.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "ID \"does-not-exist\" not found");
}

namespace {

std::filesystem::path staffChangesPath()
{
    setupTestDataPaths();
    return getInputPath() / "test_cases" / "staff_changes.json";
}

void setJson(mnx::Document& doc, const std::string& pointer, const mnx::json& value)
{
    doc.root()[mnx::json_pointer(pointer)] = value;
}

constexpr const char* kFirstChange = "/scores/0/pages/0/systems/0/staffChanges/0";

} // namespace

TEST(Scores, StaffChangesValid)
{
    const auto inputPath = staffChangesPath();
    auto doc = mnx::Document::create(inputPath);
    EXPECT_TRUE(fullValidate(doc, inputPath));
}

TEST(Scores, StaffChangeUnknownStaff)
{
    const auto inputPath = staffChangesPath();
    auto doc = mnx::Document::create(inputPath);
    setJson(doc, std::string(kFirstChange) + "/staff", "does-not-exist");
    expectSemanticError(doc, inputPath, "ID \"does-not-exist\" not found");
}

TEST(Scores, StaffChangeStaffNotInSystemLayout)
{
    const auto inputPath = staffChangesPath();
    auto doc = mnx::Document::create(inputPath);
    setJson(doc, std::string(kFirstChange) + "/staff", "combined");
    expectSemanticError(doc, inputPath,
        "Staff change \"sc1\" references staff \"combined\", which is not in the system's layout \"L1\".");

    // A system-level layout overrides the score layout.
    setJson(doc, "/scores/0/pages/0/systems/0/layout", "L2");
    EXPECT_TRUE(fullValidate(doc, inputPath));
}

TEST(Scores, StaffChangeNoLayout)
{
    const auto inputPath = staffChangesPath();
    auto doc = mnx::Document::create(inputPath);
    doc.root()["scores"][0].erase("layout");
    expectSemanticError(doc, inputPath, "Staff change \"sc1\" is in a system that has no layout.");
}

TEST(Scores, StaffChangeOutsideSystem)
{
    const auto inputPath = staffChangesPath();
    auto doc = mnx::Document::create(inputPath);
    setJson(doc, std::string(kFirstChange) + "/start/measure", "m3");
    setJson(doc, std::string(kFirstChange) + "/end/measure", "m4");
    expectSemanticErrors(doc, inputPath, {
        "Staff change \"sc1\" start is outside its system.",
        "Staff change \"sc1\" end is outside its system."
    });
}

TEST(Scores, StaffChangePastEndOfMeasure)
{
    const auto inputPath = staffChangesPath();
    auto doc = mnx::Document::create(inputPath);
    setJson(doc, std::string(kFirstChange) + "/start/position/fraction", mnx::json::array({1, 1}));
    setJson(doc, std::string(kFirstChange) + "/end/position/fraction", mnx::json::array({5, 4}));
    expectSemanticErrors(doc, inputPath, {
        "Staff change \"sc1\" start is past the end of measure \"m1\".",
        "Staff change \"sc1\" end is past the end of measure \"m2\"."
    });
}

TEST(Scores, StaffChangeEndNotAfterStart)
{
    const auto inputPath = staffChangesPath();
    auto doc = mnx::Document::create(inputPath);
    setJson(doc, std::string(kFirstChange) + "/end", mnx::json{{"measure", "m1"}, {"position", {{"fraction", {1, 2}}}}});
    expectSemanticError(doc, inputPath, "Staff change \"sc1\" ends at or before its start.");
}

TEST(Scores, StaffChangeBadSources)
{
    const auto inputPath = staffChangesPath();
    auto doc = mnx::Document::create(inputPath);
    setJson(doc, std::string(kFirstChange) + "/sources/0/staff", 3);
    setJson(doc, std::string(kFirstChange) + "/sources/1/part", "P-missing");
    expectSemanticErrors(doc, inputPath, {
        "Staff change \"sc1\" has invalid staff number (3) for part P1",
        "ID \"P-missing\" not found"
    });
}

TEST(Scores, StaffChangeDuplicateVoices)
{
    const auto inputPath = staffChangesPath();
    auto doc = mnx::Document::create(inputPath);
    setJson(doc, std::string(kFirstChange) + "/sources/1/staff", 1);
    expectSemanticError(doc, inputPath, "Staff change \"sc1\" has one or more part voices specified multiple times.");
}

TEST(Scores, InvalidMMRestStartMeasure)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_mmrest_bad_start.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "ID \"m3\" not found");
}

TEST(Scores, InvalidMMRestSpan)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_mmrest_bad_span.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "Multimeasure rest at measure \"m1\" in score \"Score\" spans non-existent measures");
}

TEST(Scores, InvalidMMRestOverlap)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_mmrest_overlap.json";
    auto doc = mnx::Document::create(inputPath);
    // The rests are out of measure order, so this also checks that array order does not matter.
    expectSemanticError(doc, inputPath, "Multimeasure rest at measure \"m1\" in score \"Score\" overlaps another multimeasure rest");

    // Adjacent rests do not overlap.
    setJson(doc, "/scores/0/multimeasureRests/1/duration", 1);
    fullValidate(doc, inputPath);
}

TEST(Scores, MMRestsInDifferentScoresMayOverlap)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "mmrest_edgecase.json";
    auto doc = mnx::Document::create(inputPath);
    const mnx::json secondScore = doc.root()["scores"][0];
    setJson(doc, "/scores/1", secondScore);
    fullValidate(doc, inputPath);
}

TEST(Scores, InvalidSystemStartMeasure)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_system_bad_measure.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "ID \"m1\" not found");
}

TEST(Scores, InvalidSystemMeasureSequence)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_system_bad_start.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "Score \"Score\" contains system that starts before previous system");
}

TEST(Scores, InvalidSystemMeasureSequence2)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_system_bad_start2.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "The first system in score \"Score\" starts after the first measure");
}

TEST(Scores, InvalidScoreWithPagesButNoSystems)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "score_no_systems.json";
    auto doc = mnx::Document::create(inputPath);
    expectSemanticError(doc, inputPath, "Score \"Score\" has pages but no systems");
}

TEST(Scores, EdgeCaseMMRest)
{
    setupTestDataPaths();
    std::filesystem::path inputPath = getInputPath() / "errors" / "mmrest_edgecase.json";
    auto doc = mnx::Document::create(inputPath);
    fullValidate(doc, inputPath);
}
