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
#include <algorithm>
#include <cassert>
#include <map>
#include <utility>
#include <set>
#include <unordered_map>

#include "mnxdom.h"
#include "music_theory/music_theory.hpp"
#include "util/MusicTheoryConversions.h"

namespace mnx {
    
// ****************
// ***** Base *****
// ****************

#ifndef DOXYGEN_SHOULD_IGNORE_THIS

template <typename T, typename Scope>
struct EnclosingKey {
    static_assert(sizeof(T) == 0, "EnclosingKey<T> must be specialized.");
};

template <>
struct EnclosingKey<Part, scope::Default> {
    static constexpr std::array<std::string_view, 1> value = { "parts" };
};
template std::optional<Part> Base::getEnclosingElement<Part>() const;

template <>
struct EnclosingKey<Layout, scope::Default> {
    static constexpr std::array<std::string_view, 1> value = { "layouts" };
};
template std::optional<Layout> Base::getEnclosingElement<Layout>() const;

template <>
struct EnclosingKey<part::Measure, scope::Default> {
    static constexpr std::array<std::string_view, 3> value = { "parts", "*", "measures" };
};
template std::optional<part::Measure> Base::getEnclosingElement<part::Measure>() const;

template <>
struct EnclosingKey<Sequence, scope::Default> {
    static constexpr std::array<std::string_view, 5> value = { "parts", "*", "measures", "*", "sequences" };
};
template std::optional<Sequence> Base::getEnclosingElement<Sequence>() const;

template <>
struct EnclosingKey<sequence::SequenceContentObject, scope::SequenceContent> {
    static constexpr std::array<std::string_view, 7> value = { "parts", "*", "measures", "*", "sequences", "*", "content" };
};
template std::optional<sequence::SequenceContentObject> Base::getEnclosingElement<sequence::SequenceContentObject, scope::SequenceContent>() const;

#endif // DOXYGEN_SHOULD_IGNORE_THIS

template <typename T, typename Scope>
std::optional<T> Base::getEnclosingElement() const
{
    // Compile-time pattern like {"parts"}, {"parts","*","measures"}, etc.
    constexpr auto& key = EnclosingKey<T, Scope>::value;
    constexpr std::size_t keySize = key.size();

    const std::string ptrStr = m_pointer.to_string();
    if (ptrStr.empty() || ptrStr[0] != '/') {
        return std::nullopt; // not a valid JSON pointer form
    }

    std::size_t pos = 1;                 // skip leading '/'
    std::size_t tokenIndex = 0;
    std::size_t enclosingEnd = std::string::npos;

    while (pos <= ptrStr.size()) {
        // Find end of current token
        std::size_t slash = ptrStr.find('/', pos);
        if (slash == std::string::npos) {
            slash = ptrStr.size();
        }
        MNX_ASSERT_IF(slash == pos) {
            break; // empty segment; shouldn't happen in valid pointers
        }

        std::string_view token(ptrStr.data() + pos, slash - pos);

        if (tokenIndex < keySize) {
            // Compare against key prefix (with "*" wildcard)
            if (key[tokenIndex] != "*" && token != key[tokenIndex]) {
                return std::nullopt;     // not under this enclosing family
            }
        } else if (tokenIndex == keySize) {
            // This is the trailing index segment we want to include
            enclosingEnd = slash;
            break;                       // we don't care about deeper segments
        }

        ++tokenIndex;
        pos = slash + 1;
    }

    // We must have seen at least keySize + 1 segments (the trailing index)
    if (enclosingEnd == std::string::npos) {
        return std::nullopt;
    }

    // pointer to the enclosing element: "/segments[0]/.../segments[keySize]"
    return T(m_data, json_pointer(ptrStr.substr(0, enclosingEnd)));
}

Document Base::document() const
{
    return Document(m_data);
}

// ********************
// ***** Document *****
// ********************

MnxdomGeneratorInfo::MnxdomGeneratorInfo(Base& parent, std::string_view key)
    : Object(parent, key)
{
    set_version(MNXDOM_VERSION);
    constexpr std::string_view commit = MNXDOM_GIT_COMMIT;
    if constexpr (!commit.empty()) {
        set_commit(std::string(commit));
    }
    constexpr std::string_view build = MNXDOM_BUILD_ID;
    if constexpr (!build.empty()) {
        set_build(std::string(build));
    }
}

util::EntityMap& Document::ensureEntityMap()
{
    auto& entityMap = documentData()->entityMap;
    if (!entityMap) {
        entityMap = std::make_shared<util::EntityMap>(documentData());
    }
    return *entityMap;
}

void Document::buildEntityMapFromIndex(const DocumentIdIndex& ids, EntityMapPolicies policies,
                                       const std::optional<ErrorHandler>& errorHandler)
{
    buildStateIndex();
    documentData()->entityMap = util::EntityMap::build(*this, ids, documentData()->stateIndex, policies, errorHandler);
}

void Document::buildStateIndex()
{
    documentData()->stateIndex = util::StateIndex::build(*this);
}

namespace {

// Builds the parts in score order, combining the parts of each performer whose parts share staves in the layout. If there
// is no layout, all the parts that can share staves are combined.
std::vector<PerformerPart> performerPartsForLayout(const Document& document, const std::optional<Layout>& layout)
{
    const auto parts = document.parts();
    std::unordered_map<std::string, size_t> partIndices;
    for (const auto part : parts) {
        if (const auto id = part.id()) {
            partIndices.emplace(id.value(), part.calcArrayIndex());
        }
    }

    // Returns true if the layout gives every staff of a performer's parts a staff of its own.
    const auto layoutStaves = layout ? util::flattenLayoutStaves(layout.value()) : std::nullopt;
    const auto layoutSeparatesParts = [&](const Performer& performer) {
        if (!layoutStaves) {
            return false;
        }
        const auto partIds = performer.parts();
        int partStaves = 0;
        for (const auto partId : partIds) {
            partStaves += parts[partIndices.at(partId)].staves();
        }
        return std::count_if(layoutStaves->begin(), layoutStaves->end(), [&](const layout::Staff& staff) {
            const auto sources = staff.sources();
            return std::any_of(sources.begin(), sources.end(), [&](const auto& source) { return partIds.contains(source.part()); });
        }) >= partStaves;
    };

    // Combine the parts of each performer whose parts share staves, keyed by the reference part's index in the document.
    std::map<size_t, PerformerPart> combined;
    std::set<size_t> combinedParts;
    if (const auto performers = document.performers()) {
        std::unordered_map<std::string, int> performerCounts; // number of performers that list each part
        for (const auto performer : performers.value()) {
            for (const auto partId : performer.parts()) {
                ++performerCounts[partId];
            }
        }
        for (const auto performer : performers.value()) {
            const auto changes = performer.instrumentChanges();
            const auto partIds = performer.parts();
            if (!changes || changes->empty()) {
                continue;
            }
            const bool partsAreValid = std::all_of(partIds.begin(), partIds.end(), [&](const std::string& partId) {
                return partIndices.count(partId) > 0 && performerCounts[partId] == 1;
            });
            const bool changesAreValid = std::all_of(changes->begin(), changes->end(), [&](const auto& change) {
                return partIds.contains(change.part());
            });
            if (!partsAreValid || !changesAreValid) {
                continue; // semantic validation reports these problems
            }
            if (layoutSeparatesParts(performer)) {
                continue;
            }
            // List the parts in the order they are first played, then any that are never played in document order.
            std::vector<size_t> candidates;
            for (const auto change : changes.value()) {
                candidates.push_back(partIndices.at(change.part()));
            }
            std::set<size_t> performerPartIndices;
            for (const auto partId : partIds) {
                performerPartIndices.insert(partIndices.at(partId));
            }
            candidates.insert(candidates.end(), performerPartIndices.begin(), performerPartIndices.end());
            const size_t referenceIndex = *std::max_element(candidates.begin(), candidates.end(), [&](size_t a, size_t b) {
                return parts[a].staves() < parts[b].staves(); // finds the first one, if tied
            });
            PerformerPart performerPart{ {}, 0, performer };
            for (const size_t index : performerPartIndices) {
                if (index == referenceIndex) {
                    performerPart.referencePartIndex = performerPart.parts.size();
                }
                performerPart.parts.push_back(parts[index]);
            }
            combinedParts.insert(performerPartIndices.begin(), performerPartIndices.end());
            combined.emplace(referenceIndex, std::move(performerPart));
        }
    }

    std::vector<PerformerPart> result;
    for (const auto part : parts) {
        const size_t index = part.calcArrayIndex();
        if (const auto it = combined.find(index); it != combined.end()) {
            result.push_back(it->second);
        } else if (combinedParts.count(index) == 0) {
            result.push_back({ { part }, 0, std::nullopt });
        }
    }
    return result;
}

} // namespace

std::optional<Layout> Document::findFullScoreLayout() const
{
    const auto layoutsOpt = layouts();
    if (!layoutsOpt) {
        return std::nullopt; // no layouts provided
    }
    for (const auto layout : layoutsOpt.value()) {
        // Map each part staff to the index of the layout staff that must show it.
        std::unordered_map<util::StaffKey, size_t, util::StaffKeyHash> expected;
        size_t staffCount = 0;
        for (const auto& performerPart : performerPartsForLayout(*this, layout)) {
            for (const auto& part : performerPart.parts) {
                const std::string partId = part.id_or("");
                if (partId.empty()) {
                    return std::nullopt; // parts with no ID cannot appear in any layout, no full score layout is possible.
                }
                for (int staff = 1; staff <= part.staves(); ++staff) {
                    if (!expected.emplace(util::StaffKey{ partId, staff }, staffCount + static_cast<size_t>(staff - 1)).second) {
                        return std::nullopt; // duplicate part id
                    }
                }
            }
            staffCount += static_cast<size_t>((std::max)(performerPart.referencePart().staves(), 0));
        }
        const auto staves = util::flattenLayoutStaves(layout);
        if (!staves || staves->size() != staffCount) {
            continue;
        }
        size_t staffIndex = 0;
        const bool matches = std::all_of(staves->begin(), staves->end(), [&](const layout::Staff& staff) {
            const size_t index = staffIndex++;
            const auto keys = util::analyzeLayoutStaffVoices(staff);
            return keys && !keys->empty() && std::all_of(keys->begin(), keys->end(), [&](const util::StaffKey& key) {
                const auto it = expected.find(key);
                return it != expected.end() && it->second == index;
            });
        });
        if (matches) {
            return layout;
        }
    }
    return std::nullopt;
}

std::vector<PerformerPart> Document::calcPerformerParts() const
{
    return performerPartsForLayout(*this, findFullScoreLayout());
}

// *********************
// ***** NoteValue *****
// *********************

unsigned NoteValue::calcNumberOfFlags() const
{
    switch (base()) {
        default: return 0;
        case NoteValueBase::Eighth: return 1;
        case NoteValueBase::Note16th: return 2;
        case NoteValueBase::Note32nd: return 3;
        case NoteValueBase::Note64th: return 4;
        case NoteValueBase::Note128th: return 5;
        case NoteValueBase::Note256th: return 6;
        case NoteValueBase::Note512th: return 7;
        case NoteValueBase::Note1024th: return 8;
        case NoteValueBase::Note2048th: return 9;
        case NoteValueBase::Note4096th: return 10;
    }
}

NoteValue::operator FractionValue() const
{
    using Num = FractionValue::NumType;

    Num num = 1;
    Num den = 1;

    // Base duration, with a quarter note = 1/4
    switch (base())
    {
        case NoteValueBase::Note4096th:     den = 4096; break;
        case NoteValueBase::Note2048th:     den = 2048; break;
        case NoteValueBase::Note1024th:     den = 1024; break;
        case NoteValueBase::Note512th:      den = 512;  break;
        case NoteValueBase::Note256th:      den = 256;  break;
        case NoteValueBase::Note128th:      den = 128;  break;
        case NoteValueBase::Note64th:       den = 64;   break;
        case NoteValueBase::Note32nd:       den = 32;   break;
        case NoteValueBase::Note16th:       den = 16;   break;
        case NoteValueBase::Eighth:         den = 8;    break;
        case NoteValueBase::Quarter:        den = 4;    break;
        case NoteValueBase::Half:           den = 2;    break;
        case NoteValueBase::Whole:          den = 1;    break;
        case NoteValueBase::Breve:          num = 2;    break;  // 2/1
        case NoteValueBase::Longa:          num = 4;    break;  // 4/1
        case NoteValueBase::Maxima:         num = 8;    break;  // 8/1
        case NoteValueBase::DuplexMaxima:   num = 16;   break;  // 16/1
    }

    const unsigned numDots = dots();
    if (numDots)
    {
        // Geometric factor: 1 + 1/2 + ... + 1/2^dots
        // = (2^(dots+1) - 1) / 2^dots
        const Num factorNum = (Num(1) << (numDots + 1U)) - Num(1);
        const Num factorDen = (Num(1) << numDots);

        num *= factorNum;
        den *= factorDen;
    }

    return FractionValue(num, den).reduced();
}

// ****************************
// ***** RhythmicPosition *****
// ****************************

int RhythmicPosition::compare(const RhythmicPosition& lhs,
                              const RhythmicPosition& rhs,
                              bool rhsIncludesTrailingGrace)
{
    const auto compareGrace = [](const std::optional<unsigned>& lhsGrace,
                                 const std::optional<unsigned>& rhsGrace,
                                 bool rhsIncludesTrailingMeasureGrace) -> int {
        if (rhsIncludesTrailingMeasureGrace && rhsGrace && rhsGrace.value() == 0 && lhsGrace && lhsGrace.value() > 0) {
            return 0;
        }
        if (!lhsGrace && !rhsGrace) {
            return 0;
        }
        if (!lhsGrace) {
            return -1;
        }
        if (!rhsGrace) {
            return 1;
        }
        if (*lhsGrace == *rhsGrace) {
            return 0;
        }
        // Grace indices count backwards from the main note (index zero).
        return *lhsGrace > *rhsGrace ? -1 : 1;
    };

    if (lhs.fraction() != rhs.fraction()) {
        return lhs.fraction() < rhs.fraction() ? -1 : 1;
    }
    return compareGrace(lhs.graceIndex(), rhs.graceIndex(), rhsIncludesTrailingGrace);
}

// ***************************
// ***** global::Measure *****
// ***************************

BarlineType global::Measure::calcBarlineType() const
{
    if (const auto thisBarline = barline()) {
        return thisBarline.value().type();
    }
    const auto parentArray = parent<Array<global::Measure>>();
    size_t arrayIndex = calcArrayIndex();
    return (arrayIndex + 1) == parentArray.size() ? BarlineType::Final : BarlineType::Regular;
}

int global::Measure::calcVisibleNumber() const
{
    return number_or(static_cast<int>(calcArrayIndex()) + 1);
}

// **************************
// ***** layout::Group ******
// **************************

bool layout::Group::calcIsPartGroup() const
{
    std::optional<std::set<std::string>> commonPartIds; // the parts that every staff so far draws from
    bool hasEmptyPartId = false;
    const auto collectPartIds = [&](const auto& self, const layout::LayoutContent& groupContent) -> void {
        for (auto element : groupContent) {
            if (element.type() == layout::Group::ContentTypeValue) {
                self(self, element.get<layout::Group>().content());
            } else if (element.type() == layout::Staff::ContentTypeValue) {
                const auto sources = element.get<layout::Staff>().sources();
                if (sources.empty()) {
                    continue;
                }
                std::set<std::string> partIds;
                for (const auto source : sources) {
                    const auto partId = source.part();
                    if (partId.empty()) {
                        hasEmptyPartId = true;
                    } else if (!commonPartIds || commonPartIds->count(partId) > 0) {
                        partIds.insert(partId);
                    }
                }
                commonPartIds = std::move(partIds);
            }
        }
    };

    collectPartIds(collectPartIds, content());
    return !hasEmptyPartId && commonPartIds && !commonPartIds->empty();
}

// *************************
// ***** part::Measure *****
// *************************

global::Measure part::Measure::getGlobalMeasure() const
{
    const auto measureIndex = calcArrayIndex();
    auto globalMeasures = document().global().measures();
    MNX_ASSERT_IF (measureIndex >= globalMeasures.size()) {
        throw std::logic_error("Part measure has higher index than global measure at " + dump());
    }
    return globalMeasures[measureIndex];
}

StaffGroupBarlineOverride layout::Group::calcBarlineOverride() const
{
    switch (barlineStyle()) {
    case StaffGroupBarlineStyle::Individual:
        return StaffGroupBarlineOverride::None;
    case StaffGroupBarlineStyle::Instrument:
        return calcIsPartGroup() ? StaffGroupBarlineOverride::Unified : StaffGroupBarlineOverride::None;
    case StaffGroupBarlineStyle::Unified:
        return StaffGroupBarlineOverride::Unified;
    case StaffGroupBarlineStyle::Mensurstrich:
        return StaffGroupBarlineOverride::Mensurstrich;
    }
    throw std::logic_error("Unknown StaffGroupBarlineStyle value.");
}

// ***********************************
// ***** part::PartTransposition *****
// ***********************************

KeySignature::Required part::PartTransposition::calcTransposedKey(const KeySignature::Required& concertKey) const
{
    const auto i = interval();
    int alteration = music_theory::calcAlterationFrom12EdoHalfsteps(i.staffDistance(), i.halfSteps());
    int result = concertKey.fifths + music_theory::calcKeySigChangeFromInterval(i.staffDistance(), alteration);
    if (const auto flipAt = keyFifthsFlipAt(); flipAt.has_value()) {
        constexpr int FIFTHS_WRAP = 12; // enharmonic wrap in fifths-space
        if (*flipAt >= 0) {
            // "subtract 12 fifths"
            if (result >= *flipAt) {
                result -= FIFTHS_WRAP;
            }
        } else {
            // negative flipAt means "add 12"
            if (result <= *flipAt) {
                result += FIFTHS_WRAP;
            }
        }
    }
    return KeySignature::make(result);
}

// ***************************
// ***** sequence::Event *****
// ***************************

std::optional<sequence::Note> sequence::Event::findNote(const std::string& noteId) const
{
    if (auto notes = this->notes()) {
        for (const auto note : notes.value()) {
            if (note.id() == noteId) {
                return note;
            }
        }
    }
    return std::nullopt;
}

bool sequence::Event::isGrace() const
{
    // Note that the top level sequence container is not a ContentObject,
    // but it does not matter for the purposes of this function. The type()
    // function returns a value other than "grace" in that case, which is all
    // that matters here.
    auto container = this->container<sequence::SequenceContentObject>();
    return container.type() == sequence::Grace::ContentTypeValue;
}

bool sequence::Event::isTremolo() const
{
    // Note that the top level sequence container is not a ContentObject,
    // but it does not matter for the purposes of this function. The type()
    // function returns a value other than "tremolo" in that case, which is all
    // that matters here.
    auto container = this->container<sequence::SequenceContentObject>();
    return container.type() == sequence::MultiNoteTremolo::ContentTypeValue;
}

Sequence sequence::Event::getSequence() const
{
    auto result = getEnclosingElement<Sequence>();
    MNX_ASSERT_IF(!result.has_value()) {
        throw std::logic_error("Event \"" + id_or("") + "\" at \"" + pointer().to_string() + "\" is not part of a sequence.");
    }
    return result.value();
}

size_t sequence::Event::getSequenceIndex() const
{
    auto result = getEnclosingElement<Sequence>();
    MNX_ASSERT_IF(!result.has_value()) {
        throw std::logic_error("Event \"" + id_or("<no-id>") + "\" at \"" + pointer().to_string() + "\" has no top-level sequence index.");
    }
    return result.value().calcArrayIndex();
}

// *******************************************
// ***** sequence::SequenceContentObject *****
// *******************************************

FractionValue sequence::SequenceContentObject::calcDuration() const
{
    if (type() == Event::ContentTypeValue) {
        return get<Event>().duration();
    } else if (type() == Tuplet::ContentTypeValue) {
        return get<Tuplet>().outer();
    } else if (type() == MultiNoteTremolo::ContentTypeValue) {
        return get<MultiNoteTremolo>().outer();
    } else if (type() == Space::ContentTypeValue) {
        return get<Space>().duration();
    } else if (type() == Grace::ContentTypeValue) {
        return 0;
    }
    throw std::invalid_argument("Sequence content \"" + std::string(type()) + "\" at \"" + pointer().to_string() + "\" has no known duration.");
}

bool sequence::SequenceContentObject::calcHasNotes() const
{
    const auto anyHasNotes = [](const SequenceContent& content) {
        for (const auto item : content) {
            if (item.calcHasNotes()) {
                return true;
            }
        }
        return false;
    };
    if (type() == Event::ContentTypeValue) {
        return !get<Event>().rest();
    } else if (type() == Tuplet::ContentTypeValue) {
        return anyHasNotes(get<Tuplet>().content());
    } else if (type() == MultiNoteTremolo::ContentTypeValue) {
        return anyHasNotes(get<MultiNoteTremolo>().content());
    } else if (type() == Grace::ContentTypeValue) {
        return anyHasNotes(get<Grace>().content());
    } else if (type() == Space::ContentTypeValue) {
        return false;
    }
    throw std::invalid_argument("Sequence content \"" + std::string(type()) + "\" at \"" + pointer().to_string() + "\" is of an unknown type.");
}

FractionValue sequence::Event::calcStartTime() const
{
    auto sequence = getEnclosingElement<Sequence>();
    MNX_ASSERT_IF(!sequence) {
        throw std::logic_error("Event \"" + id_or("<no-id>") + "\" at \"" + pointer().to_string() + "\" is not contained in a sequence.");
    }

    auto retval = std::optional<FractionValue>();
    auto thisPtr = pointer();
    util::iterateSequenceEvents(sequence.value(), [&](const sequence::Event& event,
                                                      const FractionValue& startDuration,
                                                      const FractionValue& /*actualDuration*/) -> bool {
        if (event.pointer() == thisPtr) {
            retval = startDuration;
            return false;
        }
        return true;
    });

    MNX_ASSERT_IF(!retval) {
        throw std::logic_error("Event \"" + id_or("<no-id>") + "\" at \"" + pointer().to_string() + "\" was not found in its enclosing sequence.");
    }
    return retval.value();
}

// ***************************
// ***** sequence::Pitch *****
// ***************************

bool sequence::Pitch::isSamePitch(const Pitch::Required& src) const
{
    if (src.alter == alter()
        && src.octave == octave()
        && src.step == step()) {
        return true;
    }
    music_theory::Transposer t(util::toMusicTheoryPitch(src));
    return t.isEnharmonicEquivalent(music_theory::calcDisplacement(util::toMusicTheoryPitch(*this)), alter());
}

sequence::Pitch::Required sequence::Pitch::calcTransposed() const
{
    // Resolve through the part measure rather than the sequence so that pitches outside
    // sequences (e.g., string-config tunings) are transposed by the same part transposition.
    auto partMeasure = getEnclosingElement<part::Measure>();
    MNX_ASSERT_IF(!partMeasure) {
        throw std::logic_error("unable to find enclosing part measure for pitch.");
    }
    const size_t measureIndex = partMeasure->calcArrayIndex();
    auto part = partMeasure->getEnclosingElement<Part>();
    MNX_ASSERT_IF(!part) {
        throw std::logic_error("unable to find enclosing part for pitch.");
    }

    if (auto partTrans = part->transposition()) {
        music_theory::Transposer t(util::toMusicTheoryPitch(*this));
        const auto interval = partTrans->interval();
        const int intervalDisp = interval.staffDistance();
        const int intervalAlt = music_theory::calcAlterationFrom12EdoHalfsteps(intervalDisp, interval.halfSteps());
        t.chromaticTranspose(intervalDisp, intervalAlt);
        const auto doc = document();
        MNX_ASSERT_IF(!doc.hasStateIndex()) {
            throw std::logic_error("calcTransposed requires a state index. Call Document::buildStateIndex or buildEntityMapFromIndex first.");
        }
        const auto concertKey = doc.getStateIndex().calcKeyFields(measureIndex);
        int expectedKeyFifths = music_theory::calcKeySigChangeFromInterval(intervalDisp, intervalAlt)
                                    + concertKey.fifths;
        auto actualTransKey = partTrans->calcTransposedKey(concertKey);
        const int fifthsDiff = expectedKeyFifths - actualTransKey.fifths;
        const int wraps = fifthsDiff / 12;          // trunc toward zero
        if (wraps != 0) {
            t.enharmonicTranspose(wraps);
        }
        if (getEnclosingElement<Sequence>()) { // only note pitches (not string-config pitches) have written overrides
            auto note = parent<sequence::Note>();
            if (auto written = note.written()) {
                t.enharmonicTranspose(written->diatonicDelta());
            }
        }
        int newAlter = t.alteration();
        int newOctaves{};
        int newNoteType = music_theory::positiveModulus(t.displacement(), music_theory::STANDARD_DIATONIC_STEPS, &newOctaves);
        return { util::toMnxNoteStep(music_theory::noteNames[newNoteType]), newOctaves + 4, newAlter };
    }
    return *this;
}

// ***************************
// ***** util::EntityMap *****
// ***************************

std::shared_ptr<util::EntityMap> util::EntityMap::build(const Document& document, const DocumentIdIndex& ids,
                                                        const std::shared_ptr<const StateIndex>& states,
                                                        EntityMapPolicies policies,
                                                        const std::optional<ErrorHandler>& errorHandler)
{
    MNX_ASSERT_IF(!states) {
        throw std::invalid_argument("EntityMap::build requires a state index.");
    }
    auto mapping = std::make_shared<util::EntityMap>(document.documentData(), errorHandler);
    for (const auto& item : ids) {
        mapping->add(item.id, item.location, item.typeName);
    }
    auto adaptGraceIndex = [&](std::optional<unsigned> value) -> std::optional<unsigned> {
        if (!policies.ottavasRespectGraceTargets) {
            return std::nullopt;
        }
        return value;
    };
    auto adaptVoiceTarget = [&](const std::optional<std::string>& voice) -> std::optional<std::string> {
        if (!policies.ottavasRespectVoiceTargets) {
            return std::nullopt;
        }
        return voice;
    };
    // global settings
    std::vector<std::string>& docLyricLines = mapping->m_lyricLineOrder;
    std::set<std::string> foundLyricLines;
    if (const auto lyrics = document.global().lyrics()) {
        docLyricLines = lyrics->lineOrder().toStdVector();
    }
    // parts: ottava spans, event positions, lyric lines, and beams
    for (const auto part : document.parts()) {
        struct OttavaSpan
        {
            int staff{ 1 };
            std::optional<std::string> voice;
            std::optional<util::EntityMap::MappedPosition> start;
            std::optional<util::EntityMap::MappedPosition> end;
            int value{};
            bool endsAtMeasureEnd{ false };
        };
        std::vector<OttavaSpan> ottavaSpans;
        const auto makeMappedPosition = [&](const global::Measure& globalMeasure,
                                            const FractionValue& fraction,
                                            std::optional<unsigned> graceIndex) {
            return util::EntityMap::MappedPosition(globalMeasure.id_or(""), fraction, graceIndex);
        };
        const auto calcOttavaShift = [&](int staff,
                                         const std::optional<std::string>& voice,
                                         const util::EntityMap::MappedPosition& position) {
            int total = 0;
            for (const auto& span : ottavaSpans) {
                if (staff != span.staff) {
                    continue;
                }
                if (span.voice && (!voice || *voice != *span.voice)) {
                    continue;
                }
                if (!span.start || mapping->comparePositions(position, span.start.value(), false) < 0) {
                    continue;
                }
                if (!span.end || mapping->comparePositions(position, span.end.value(), span.endsAtMeasureEnd) > 0) {
                    continue;
                }
                total += span.value;
            }
            return total;
        };
        for (const auto measure : part.measures()) {
            const auto measureIndex = measure.calcArrayIndex();
            if (measureIndex >= document.global().measures().size()) {
                // do not let mapping fail if global.measures has too few measures.
                // semantic validation flags this if it happens.
                break;
            }
            const auto globalMeasure = measure.getGlobalMeasure();
            if (const auto& ottavas = measure.ottavas()) {
                for (const auto& ottava : ottavas.value()) {
                    OttavaSpan span;
                    span.staff = ottava.staff();
                    span.voice = adaptVoiceTarget(ottava.voice());
                    span.start.emplace(makeMappedPosition(globalMeasure, ottava.position().fraction(),
                        adaptGraceIndex(ottava.position().graceIndex())));
                    const auto endMeasure = mapping->get<mnx::global::Measure>(ottava.end().measure(), ottava);
                    span.end.emplace(makeMappedPosition(endMeasure, ottava.end().position().fraction(),
                        adaptGraceIndex(ottava.end().position().graceIndex())));
                    span.value = static_cast<int>(ottava.value());
                    const auto measureIdx = endMeasure.calcArrayIndex();
                    if (measureIdx < states->measureCount()) {
                        span.endsAtMeasureEnd = span.end->fraction == states->calcMeasureDuration(measureIdx);
                    }
                    ottavaSpans.push_back(std::move(span));
                }
            }
            for (const auto sequence : measure.sequences()) {
                struct PendingGraceEvent
                {
                    sequence::Event event;
                    FractionValue startTime;
                    FractionValue actualDuration;
                    int staff;
                    std::optional<std::string> voice;
                };

                std::vector<PendingGraceEvent> pendingGraceEvents;
                const auto sequenceVoice = sequence.voice();
                const int sequenceStaff = sequence.staff();

                auto storeEventMapping = [&](const sequence::Event& event,
                                             const FractionValue& start,
                                             const FractionValue& actualDuration,
                                             std::optional<unsigned> graceIndex,
                                             int staffNumber,
                                             const std::optional<std::string>& voiceLabel) {
                    util::EntityMap::MappedPosition position = makeMappedPosition(globalMeasure, start,
                        adaptGraceIndex(graceIndex));
                    mapping->setEventInfo({event, measureIndex, start, actualDuration, graceIndex});
                    const int shift = calcOttavaShift(staffNumber, voiceLabel, position);
                    mapping->setEventOttavaShift(event.pointer().to_string(), shift);
                };

                auto flushPendingGraceEvents = [&]() {
                    if (pendingGraceEvents.empty()) {
                        return false;
                    }
                    unsigned graceIndex = 1;
                    for (auto it = pendingGraceEvents.rbegin(); it != pendingGraceEvents.rend(); ++it) {
                        storeEventMapping(it->event,
                                          it->startTime,
                                          it->actualDuration,
                                          std::optional<unsigned>(graceIndex),
                                          it->staff,
                                          it->voice);
                        ++graceIndex;
                    }
                    pendingGraceEvents.clear();
                    return true;
                };

                util::SequenceWalkHooks hooks;
                hooks.onEvent = [&](const sequence::Event& event,
                                    const FractionValue& startTime,
                                    const FractionValue& actualDuration,
                                    util::SequenceWalkContext& ctx) -> bool {
                    if (docLyricLines.empty()) {
                        if (const auto lyrics = event.lyrics()) {
                            if (const auto lines = lyrics->lines()) {
                                for (const auto& line : lines.value()) {
                                    foundLyricLines.emplace(line.first);
                                }
                            }
                        }
                    }
                    const int eventStaff = event.staff().value_or(sequenceStaff);
                    if (ctx.inGrace) {
                        pendingGraceEvents.push_back(PendingGraceEvent{
                            event,
                            startTime,
                            actualDuration,
                            eventStaff,
                            sequenceVoice
                        });
                        return true;
                    }
                    flushPendingGraceEvents();
                    storeEventMapping(event,
                                      startTime,
                                      actualDuration,
                                      std::optional<unsigned>(0),
                                      eventStaff,
                                      sequenceVoice);
                    return true;
                };

                util::SequenceWalkContext walkContext;
                walkContext.stateIndex = states.get();
                const bool walked = util::walkSequenceContent(sequence, hooks, &walkContext);
                MNX_ASSERT_IF(!walked) {
                    throw std::logic_error("Sequence walk aborted unexpectedly while building ID mapping.");
                }
                flushPendingGraceEvents();
            }
            if (const auto& beams = measure.beams()) {
                auto walkBeamLevels = [&](const part::Beam& beam,
                                          int level,
                                          const auto& selfRef) -> void {
                    const auto events = beam.events();
                    if (!events.empty()) {
                        mapping->setEventBeamStartLevel(events[0], level);
                    }
                    if (const auto childBeams = beam.beams()) {
                        for (const auto& child : childBeams.value()) {
                            selfRef(child, level + 1, selfRef);
                        }
                    }
                };
                for (const auto& beam : beams.value()) {
                    for (const auto& eventId : beam.events()) {
                        mapping->addEventToBeam(eventId, beam);
                    }
                    walkBeamLevels(beam, 1, walkBeamLevels);
                }
            }
        }
    }
    // lyric lines
    if (docLyricLines.empty()) {
        for (const auto& line : foundLyricLines) {
            docLyricLines.emplace_back(std::move(line));
        }
    }
    return mapping;
}

int util::EntityMap::comparePositions(const MappedPosition& lhs,
                                      const MappedPosition& rhs,
                                      bool rhsIncludesTrailingGrace) const
{
    const auto lhsMeasure = get<mnx::global::Measure>(lhs.measureId);
    const auto rhsMeasure = get<mnx::global::Measure>(rhs.measureId);
    const auto lhsMeasureIndex = lhsMeasure.calcArrayIndex();
    const auto rhsMeasureIndex = rhsMeasure.calcArrayIndex();
    if (lhsMeasureIndex != rhsMeasureIndex) {
        return lhsMeasureIndex < rhsMeasureIndex ? -1 : 1;
    }
    RhythmicPosition lhsPosition(lhs.fraction);
    RhythmicPosition rhsPosition(rhs.fraction);
    if (lhs.graceIndex) {
        lhsPosition.set_graceIndex(*lhs.graceIndex);
    }
    if (rhs.graceIndex) {
        rhsPosition.set_graceIndex(*rhs.graceIndex);
    }
    return RhythmicPosition::compare(lhsPosition, rhsPosition, rhsIncludesTrailingGrace);
}

// ****************************
// ***** util::StateIndex *****
// ****************************

std::shared_ptr<util::StateIndex> util::StateIndex::build(const Document& document)
{
    std::shared_ptr<StateIndex> result(new StateIndex(document.documentData())); // the constructor is private
    StateIndex& index = *result;

    // Changes are visited in array order, so at equal positions insert_or_assign keeps the later one.
    const auto globalMeasures = document.global().measures();
    index.m_measureCount = globalMeasures.size();
    for (size_t measureIndex = 0; measureIndex < index.m_measureCount; ++measureIndex) {
        const auto measure = globalMeasures[measureIndex];
        if (const auto time = measure.time()) {
            index.m_times.insert_or_assign(TimelinePosition::measureStart(measureIndex), time->pointer());
        }
        if (const auto key = measure.key()) {
            index.m_keys.insert_or_assign(TimelinePosition::measureStart(measureIndex), key->pointer());
        }
    }

    const auto parts = document.parts();
    index.m_parts.resize(parts.size());
    for (size_t partIndex = 0; partIndex < parts.size(); ++partIndex) {
        const auto part = parts[partIndex];
        PartChanges& changes = index.m_parts[partIndex];
        const auto staves = static_cast<size_t>((std::max)(part.staves(), 0));
        changes.clefs.resize(staves);
        changes.staffConfigs.resize(staves);
        const auto staffChanges = [staves](std::vector<Changes>& kind, int staff) -> Changes* {
            return staff >= 1 && static_cast<size_t>(staff) <= staves ? &kind[static_cast<size_t>(staff - 1)] : nullptr;
        };

        const auto measures = part.measures();
        const size_t count = (std::min)(measures.size(), index.m_measureCount);
        for (size_t measureIndex = 0; measureIndex < count; ++measureIndex) {
            const auto measure = measures[measureIndex];
            if (const auto clefs = measure.clefs()) {
                for (const auto clef : clefs.value()) {
                    if (const auto target = staffChanges(changes.clefs, clef.staff())) {
                        target->insert_or_assign(TimelinePosition::fromRhythmicPosition(measureIndex, clef.position()), clef.clef().pointer());
                    }
                }
            }
            if (const auto configs = measure.staffConfigs()) {
                for (const auto config : configs.value()) {
                    if (const auto target = staffChanges(changes.staffConfigs, config.staff())) {
                        target->insert_or_assign(TimelinePosition::fromRhythmicPosition(measureIndex, config.position()), config.config().pointer());
                    }
                }
            }
            if (const auto configs = measure.stringConfigs()) {
                for (const auto config : configs.value()) {
                    changes.stringConfigs.insert_or_assign(TimelinePosition::fromRhythmicPosition(measureIndex, config.position()), config.config().pointer());
                }
            }
        }
    }
    return result;
}
} // namespace mnx
