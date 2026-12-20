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

using namespace mnx;

TEST(Performers, BuildAndRead)
{
    Document doc;
    auto measure = doc.global().measures().append();
    doc.assignId(measure, "m1");
    for (const std::string partId : { "fl", "picc" }) {
        auto part = doc.parts().append();
        doc.assignId(part, partId);
        auto partMeasure = part.measures().append();
        partMeasure.ensure_clefs().append(ClefSign::GClef, -2);
    }
    EXPECT_FALSE(doc.performers());

    auto performer = doc.ensure_performers().append();
    doc.assignId(performer, "player");
    performer.set_name("Flute / Piccolo");
    performer.set_shortName("Fl./Picc.");
    EXPECT_TRUE(performer.parts().push_back("fl"));
    EXPECT_TRUE(performer.parts().push_back("picc"));
    EXPECT_FALSE(performer.parts().push_back("fl"));
    auto changes = performer.ensure_instrumentChanges();
    changes.append("fl", MeasureRhythmicPosition::make("m1", FractionValue(0)));
    changes.append("picc", MeasureRhythmicPosition::make("m1", FractionValue(1, 2)));
    EXPECT_TRUE(fullValidate(doc, "performers"));
    EXPECT_TRUE(validation::hasValidDocumentRoot(doc));

    const std::string json = doc.dump();
    auto reread = Document::create(json.data(), json.size());
    ASSERT_TRUE(reread.performers());
    ASSERT_EQ(reread.performers()->size(), 1u);
    const auto result = reread.performers()->at(0);
    EXPECT_EQ(result.name(), "Flute / Piccolo");
    EXPECT_EQ(result.shortName(), "Fl./Picc.");
    EXPECT_EQ(result.parts().toStdVector(), (std::vector<std::string>{ "fl", "picc" }));
    ASSERT_TRUE(result.instrumentChanges());
    ASSERT_EQ(result.instrumentChanges()->size(), 2u);
    const auto change = result.instrumentChanges()->at(1);
    EXPECT_EQ(change.part(), "picc");
    EXPECT_EQ(change.location().measure(), "m1");
    EXPECT_EQ(change.location().position().fraction(), FractionValue(1, 2));

    reread.buildEntityMapFromIndex(validation::schemaValidate(reread, withIdCollection).ids.value());
    EXPECT_TRUE(reread.getEntityMap().tryGet<Performer>("player"));
}
