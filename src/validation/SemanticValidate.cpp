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
#include <array>
#include <memory>
#include <unordered_map>
#include <set>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "mnxdom.h"
#include "music_theory/music_theory.hpp"
#include "util/MusicTheoryConversions.h"

namespace mnx {
namespace validation {

#ifndef DOXYGEN_SHOULD_IGNORE_THIS

namespace {
struct ArpeggioSpanEndpoints
{
    sequence::Note startNote;
    sequence::Note endNote;
    sequence::Event startEvent;
    sequence::Event endEvent;
    Sequence startSequence;
    Sequence endSequence;
    part::Measure startMeasure;
    part::Measure endMeasure;
    Part startPart;
    Part endPart;
    util::EntityMap::MappedPosition startPosition;
    util::EntityMap::MappedPosition endPosition;
};

[[nodiscard]] bool sameRhythmicPosition(const util::EntityMap::MappedPosition& lhs,
                                        const util::EntityMap::MappedPosition& rhs,
                                        bool requireGraceIndexMatch)
{
    if (lhs.fraction != rhs.fraction) {
        return false;
    }
    if (!requireGraceIndexMatch) {
        return true;
    }
    return lhs.graceIndex == rhs.graceIndex;
}

[[nodiscard]] bool sameRhythmicPosition(const RhythmicPosition& lhs,
                                        const util::EntityMap::MappedPosition& rhs,
                                        bool requireGraceIndexMatch)
{
    if (lhs.fraction() != rhs.fraction) {
        return false;
    }
    if (!requireGraceIndexMatch || !lhs.graceIndex()) {
        return true;
    }
    return lhs.graceIndex() == rhs.graceIndex;
}

/// End-inclusive items (allowEnd) may sit at the barline; state changes and onsets may not, except before
/// trailing grace notes: a position at the measure length with a nonzero grace index is inside the measure.
[[nodiscard]] bool isPositionInMeasure(const RhythmicPosition& position, FractionValue measureLength, bool allowEnd)
{
    const FractionValue fraction = position.fraction();
    if (fraction == measureLength) {
        return allowEnd || position.graceIndex().value_or(0) > 0;
    }
    return fraction < measureLength;
}

/// A stretch of the timeline in which a performer plays one part.
struct ActiveRange
{
    std::string partId;
    TimelinePosition start;
    TimelinePosition end;       ///< exclusive
};

/// Tracks the multi-measure block covered by the most recent measure repeat in a part.
struct MeasureRepeatBlock
{
    size_t start{};     ///< index of the measure declaring the block
    size_t end{};       ///< one past the last measure the block covers
};

[[nodiscard]] int calcSoundedPitchSemitones(const sequence::Note& note)
{
    const auto pitch = note.pitch();
    return music_theory::calc12EdoHalfstepsInInterval(
        music_theory::calcDisplacement(util::toMusicTheoryPitch(pitch)),
        pitch.alter()
    );
}
} // namespace

class SemanticValidator
{
public:
    SemanticValidator(const Document& doc) : document(doc) {}

    SemanticValidationResult result;
    Document document;
    /// The validator's own entity map. It is never installed in the document, so validation does not replace
    /// a map the caller built. Validation code must use this rather than `document().getEntityMap()`.
    std::shared_ptr<const util::EntityMap> entities;
    /// The validator's own state index, built fresh for the same reason. Sequence walks are given it,
    /// so validation never builds or reads a state index installed in the document.
    std::shared_ptr<const util::StateIndex> states;
    bool hasGlobalLyrics{}; ///< set by validateGlobal

    /// Builds the validator's private entity map. Mapping errors are reported as validation errors.
    void buildEntities(const DocumentIdIndex& ids)
    {
        states = util::StateIndex::build(document);
        entities = util::EntityMap::build(document, ids, states, {}, [this](const std::string& message, const Base& location) {
            addError(message, location);
        });
    }

    void validateGlobal();
    void validateNavigation();
    void validateExtenders(const sequence::Event& event);
    void validateParts();
    void validatePerformers();
    void validateLayouts();
    void validateScores();

    void addError(const std::string& message, const Base& location)
    {
        result.errors.emplace_back(location.pointer(), location.jsonRef(), message);
    }

private:
    void validateSequenceContent(const mnx::sequence::SequenceContent& contentArray, const Base& location,
        FractionValue expectedDuration, bool allowEventsOnly = false, bool requireExactDuration = false, FractionValue* actualElapsedOut = nullptr);
    std::optional<ArpeggioSpanEndpoints> resolveArpeggioSpanEndpoints(const part::ArpeggioBase& arpeggioBase);
    std::optional<ArpeggioSpanEndpoints> validateArpeggioBase(const mnx::part::Measure& measure, const part::ArpeggioBase& arpeggioBase, std::string_view objectName);
    void validateArpeggios(const mnx::part::Measure& measure, const mnx::Array<mnx::part::Arpeggio>& arpeggios);
    void validateNonArpeggios(const mnx::part::Measure& measure, const mnx::Array<mnx::part::NonArpeggio>& nonArpeggios);
    void validateBeams(const mnx::Array<mnx::part::Beam>& beams, unsigned depth);
    void validateMeasureRepeat(const mnx::Part& part, const mnx::part::Measure& measure, size_t numMeasures, MeasureRepeatBlock& block);
    void checkPartPosition(std::string_view what, const RhythmicPosition& position, FractionValue measureLength,
        bool allowEnd, const mnx::Part& part, const Base& location);
    void validateNoteTab(const mnx::sequence::Note& note, const mnx::sequence::NoteTablature& tab,
        const std::optional<mnx::part::StringConfig>& activeStringConfig, const mnx::Part& part);
    void validateOttavas(const mnx::part::Measure& measure, const mnx::Array<mnx::part::Ottava>& ottavas);
    // Reports content in a performer's part outside the ranges where the part is active. Clefs, staff configs and string
    // configs are exempt.
    void validatePerformerInactiveContent(const mnx::Performer& performer, const mnx::Part& part, const std::vector<ActiveRange>& ranges);
    void validateLabelRef(const std::optional<mnx::layout::LabelRef>& labelRef);
    void validateStaffSources(const mnx::Array<mnx::layout::StaffSource>& sources, const Base& owner,
        const std::string& ownerDescription, const std::string& staffNumberDescription);
    void validateStaffChange(const mnx::score::StaffChange& staffChange, const std::optional<std::string>& layoutId,
        size_t systemStartIndex, size_t systemEndIndex);

    template <typename NoteType>
    void validateTies(const mnx::Array<mnx::sequence::Tie>& ties, const NoteType& note);

    template <typename T, typename KeyType>
    std::optional<T> tryGetValue(const KeyType& key, const Base& errorLocation);
};

void SemanticValidator::validateExtenders(const sequence::Event& event)
{
    const auto lyrics = event.lyrics();
    if (!lyrics || !lyrics->lines()) {
        return;
    }
    const auto& entityMap = *entities;
    const auto lines = *lyrics->lines();
    for (const auto& [lineId, line] : lines) {
        const auto extender = line.extender();
        if (!extender || !extender->show() || !extender->target()) {
            continue;
        }
        const auto targetId = *extender->target();
        const auto target = tryGetValue<sequence::Event>(targetId, *extender);
        if (!target) {
            continue;
        }
        const auto sourceInfo = entityMap.tryGetEventInfo(event);
        const auto targetInfo = entityMap.tryGetEventInfo(*target);
        if (!sourceInfo || !targetInfo) {
            addError("Cannot determine timing for lyric extender target \"" + targetId + "\".", *extender);
            continue;
        }
        const int order = entityMap.compareEventPositions(*targetInfo, *sourceInfo);
        if (order < 0) {
            addError("Lyric extender target \"" + targetId + "\" precedes its source event.", *extender);
            continue;
        }
        if (order == 0 || !target->lyrics() || !target->lyrics()->lines()
            || !target->lyrics()->lines()->contains(lineId)) {
            continue;
        }
        const auto sourceSequence = event.getSequence();
        const auto targetSequence = target->getSequence();
        const bool sameSequence = sourceSequence.pointer() == targetSequence.pointer();
        const bool samePart = event.getEnclosingElement<Part>()->pointer() == target->getEnclosingElement<Part>()->pointer();
        const bool sameVoice = samePart && sourceSequence.voice() && targetSequence.voice()
            && !sourceSequence.voice()->empty() && sourceSequence.voice() == targetSequence.voice();
        if (sameSequence || sameVoice) {
            result.warnings.emplace_back(extender->pointer(), extender->jsonRef(),
                "Lyric extender target \"" + targetId + "\" has a syllable in the same lyric line \"" + lineId + "\".");
        }
    }
}

void SemanticValidator::validateNavigation()
{
    size_t segnos = 0;
    size_t fines = 0;
    size_t codas = 0;
    std::vector<global::Jump> jumps;
    for (const auto measure : document.global().measures()) {
        const FractionValue measureTime = states->calcMeasureDuration(measure.calcArrayIndex());
        const auto checkLocation = [&](const auto& object, const RhythmicPosition& location, bool allowEnd) {
            using T = std::decay_t<decltype(object)>;
            // Fractions are unsigned; nonnegative encoding is checked by schema validation.
            if (!isPositionInMeasure(location, measureTime, allowEnd)) {
                addError("Location of " + std::string(T::JsonSchemaTypeName) + (allowEnd ? " is past" : " is at or past")
                    + " the end of its measure.", object);
            }
        };
        // Navigation markings may sit at the barline.
        if (const auto coda = measure.coda()) {
            codas++;
            checkLocation(*coda, coda->location(), true);
        }
        if (const auto segno = measure.segno()) {
            segnos++;
            checkLocation(*segno, segno->location(), true);
        }
        if (const auto fine = measure.fine()) {
            fines++;
            checkLocation(*fine, fine->location(), true);
        }
        if (const auto jump = measure.jump()) {
            checkLocation(*jump, jump->location(), true);
            jumps.push_back(*jump);
        }
        if (const auto tempos = measure.tempos()) {
            for (const auto tempo : tempos.value()) {
                if (const auto location = tempo.location()) {
                    checkLocation(tempo, location.value(), false);
                }
            }
        }
    }
    // A jump's destination may be anywhere in the piece, so destination counts are checked after the loop.
    for (const auto& jump : jumps) {
        const auto requireDestination = [&](size_t count, const std::string& name) {
            if (count != 1) {
                addError("Jump requires exactly one " + name + " destination; found " + std::to_string(count) + ".", jump);
            }
        };
        switch (jump.type()) {
        case JumpType::Dc:
            break;
        case JumpType::Segno:
            requireDestination(segnos, "segno");
            break;
        case JumpType::DcAlFine:
            requireDestination(fines, "fine");
            break;
        case JumpType::DsAlFine:
            requireDestination(segnos, "segno");
            requireDestination(fines, "fine");
            break;
        case JumpType::DcAlCoda:
        case JumpType::ToCoda:
            requireDestination(codas, "coda");
            break;
        case JumpType::DsAlCoda:
            requireDestination(segnos, "segno");
            requireDestination(codas, "coda");
            break;
        }
    }
}

template <typename T, typename KeyType>
std::optional<T> SemanticValidator::tryGetValue(const KeyType& key, const Base& errorLocation)
{
    try {
        return entities->get<T>(key, errorLocation);
    } catch (const util::mapping_error&) {
        // already reported error, so fall through
    }
    return std::nullopt;
}

std::optional<ArpeggioSpanEndpoints> SemanticValidator::resolveArpeggioSpanEndpoints(const part::ArpeggioBase& arpeggioBase)
{
    auto startNote = tryGetValue<sequence::Note>(arpeggioBase.span().start(), arpeggioBase);
    auto endNote = tryGetValue<sequence::Note>(arpeggioBase.span().end(), arpeggioBase);
    if (!startNote || !endNote) {
        return std::nullopt;
    }

    auto startEvent = startNote->parent<Array<sequence::Note>>().template parent<sequence::Event>();
    auto endEvent = endNote->parent<Array<sequence::Note>>().template parent<sequence::Event>();
    auto startSequence = startNote->getEnclosingElement<Sequence>();
    auto endSequence = endNote->getEnclosingElement<Sequence>();
    auto startMeasure = startNote->getEnclosingElement<part::Measure>();
    auto endMeasure = endNote->getEnclosingElement<part::Measure>();
    auto startPart = startNote->getEnclosingElement<Part>();
    auto endPart = endNote->getEnclosingElement<Part>();

    if (!startSequence || !endSequence || !startMeasure || !endMeasure || !startPart || !endPart) {
        addError("Unable to resolve arpeggio span endpoints.", arpeggioBase);
        return std::nullopt;
    }

    auto startPosition = entities->tryGetEventPosition(startEvent);
    auto endPosition = entities->tryGetEventPosition(endEvent);
    if (!startPosition || !endPosition) {
        addError("Unable to resolve arpeggio span endpoints.", arpeggioBase);
        return std::nullopt;
    }

    return ArpeggioSpanEndpoints{
        startNote.value(),
        endNote.value(),
        startEvent,
        endEvent,
        startSequence.value(),
        endSequence.value(),
        startMeasure.value(),
        endMeasure.value(),
        startPart.value(),
        endPart.value(),
        startPosition.value(),
        endPosition.value()
    };
}

std::optional<ArpeggioSpanEndpoints> SemanticValidator::validateArpeggioBase(const mnx::part::Measure& measure, const part::ArpeggioBase& arpeggioBase, std::string_view objectName)
{
    // start and end notes may be equal.
    
    auto endpoints = resolveArpeggioSpanEndpoints(arpeggioBase);
    if (!endpoints) {
        return std::nullopt;
    }

    if (endpoints->startPart.calcArrayIndex() != endpoints->endPart.calcArrayIndex()) {
        addError(std::string(objectName) + " span notes must be in the same part.", arpeggioBase);
    }
    if (endpoints->startMeasure.calcArrayIndex() != endpoints->endMeasure.calcArrayIndex()) {
        addError(std::string(objectName) + " span notes must be in the same bar.", arpeggioBase);
    }
    if (endpoints->startMeasure.calcArrayIndex() != measure.calcArrayIndex()
        || endpoints->endMeasure.calcArrayIndex() != measure.calcArrayIndex()) {
        addError(std::string(objectName) + " span notes must be in the same bar as the " + std::string(objectName) + ".", arpeggioBase);
    }
    const bool sameSequence = endpoints->startSequence.pointer() == endpoints->endSequence.pointer();
    if (!sameRhythmicPosition(endpoints->startPosition, endpoints->endPosition, sameSequence)) {
        addError(std::string(objectName) + " span notes must be in the same rhythmic position.", arpeggioBase);
        return std::nullopt;
    }
    if (!sameRhythmicPosition(arpeggioBase.position(), endpoints->startPosition, sameSequence)) {
        addError(std::string(objectName) + " position must match the span notes' rhythmic position.", arpeggioBase);
    }

    return endpoints;
}

void SemanticValidator::validateGlobal()
{
    auto global = document.global();

    result.lyricLines.clear();
    const auto lyricsGlobal = global.lyrics();
    hasGlobalLyrics = lyricsGlobal.has_value();
    if (lyricsGlobal) {
        // Schema validation enforces a non-empty, duplicate-free lineOrder.
        const auto lineOrder = lyricsGlobal->lineOrder();
        size_t x = 0;
        for (const auto& lineId : lineOrder) {
            result.lyricLines.emplace(lineId, lineOrder.pointer() / std::to_string(x));
            x++;
        }
        if (const auto lineMetadata = lyricsGlobal->lineMetadata()) {
            for (const auto& [lineId, instance] : lineMetadata.value()) {
                if (result.lyricLines.find(lineId) == result.lyricLines.end()) {
                    addError("Lyric line ID \"" + lineId + "\" is not listed in global.lyrics.lineOrder.", instance);
                }
            }
        }
    }

    if (const auto sounds = global.sounds()) {
        for (const auto& [soundId, sound] : sounds.value()) {
            if (auto midiNumber = sound.midiNumber()) {
                if (static_cast<int>(midiNumber.value()) < 0 || midiNumber.value() > 127) {
                    addError("Invalid midi number: " + std::to_string(midiNumber.value()), sound);
                }
            }
        }
    }
}

template <typename NoteType>
void SemanticValidator::validateTies(const mnx::Array<mnx::sequence::Tie>& ties, const NoteType& note)
{
    static_assert(std::is_base_of_v<mnx::sequence::NoteBase, NoteType>, "NoteType must be derived from NoteBase.");

    std::optional<mnx::Part> enclosingPart = note.template getEnclosingElement<Part>();
    if (!enclosingPart) {
        addError("The tied note has no part.", note);
        return;
    }

    for (const auto& tie : ties) {
        if (auto target = tie.target()) {
            if (tie.lv()) {
                addError("Tie has both a target and is an lv tie.", tie);
            }
            if (const auto targetNote = tryGetValue<NoteType>(target.value(), tie)) {
                if (targetNote->template getEnclosingElement<Part>()->calcArrayIndex() != enclosingPart->calcArrayIndex()) {
                    addError("Tie points to a note in a different part.", tie);
                }
                if constexpr (std::is_same_v<NoteType, mnx::sequence::Note>) {
                    if (!note.pitch().isSamePitch(targetNote->pitch())) {
                        addError("Tie points to a note with a different pitch.", tie);
                    }
                } else if constexpr (std::is_same_v<NoteType, mnx::sequence::KitNote>) {
                    if (targetNote->kitComponent() != note.kitComponent()) {
                        addError("Tie points to a different kit component.", tie);
                    }
                }
            } else {
                addError("Tie points to non-existent target " + target.value(), tie);
            }
        } else {
            if (!tie.lv()) {
                addError("Tie has neither a target nor is it an lv tie.", tie);
            } else if (tie.targetType()) {
                addError("Tie is an lv tie but also has targetType.", tie);
            }
        }
    }
}

void SemanticValidator::validateSequenceContent(const mnx::sequence::SequenceContent& contentArray, const Base& location,
    FractionValue expectedDuration, bool allowEventsOnly, bool requireExactDuration, FractionValue* actualElapsedOut)
{
    if (actualElapsedOut) {
        *actualElapsedOut = 0;
    }
    auto part = contentArray.getEnclosingElement<mnx::Part>();
    if (!part.has_value()) {
        addError("Sequence content array has no part.", contentArray);
        return;
    }
    auto elapsedTime = FractionValue(0);
    for (const auto content : contentArray) {
        if (content.type() == mnx::sequence::Event::ContentTypeValue) {
            auto event = content.get<mnx::sequence::Event>();
            elapsedTime += event.duration();
            if (event.rest().has_value()) {
                if (event.notes() && !event.notes().value().empty()) {
                    addError("Event \"" + event.id_or("<no-id>") + "\" is a rest but also has notes.", event);
                }
            } else {
                const bool notesExist = event.notes() && !event.notes().value().empty();
                const bool kitNotesExist = event.kitNotes() && !event.kitNotes().value().empty();
                if (!notesExist && !kitNotesExist) {
                    addError("Event \"" + event.id_or("<no-id>") + "\" is neither a rest nor has notes.", event);
                }
            }
            if (const auto notes = event.notes()) {
                // Looked up once per event, on its first note with tablature. The entity map has no timing for events
                // it could not place, such as those in part measures past the last global measure; validateParts
                // reports those, so their tablature is not checked.
                std::optional<std::optional<mnx::part::StringConfig>> activeStringConfig;
                bool eventPlaced = true;
                for (const auto note : notes.value()) {
                    const int noteAlter = note.pitch().alter();
                    if (std::abs(noteAlter) > 3) {
                        addError("Note \"" + note.id_or("<no-id>") + "\" has alteration value " + std::to_string(noteAlter) + ". MNX files are limited to +/-3.", note);
                    }
                    if (const auto ties = note.ties()) {
                        validateTies(ties.value(), note);
                    }
                    if (const auto tab = note.tab()) {
                        if (!activeStringConfig && eventPlaced) {
                            if (const auto eventInfo = entities->tryGetEventInfo(event)) {
                                activeStringConfig = states->stringConfigAt(part->calcArrayIndex(), eventInfo->position());
                            } else {
                                eventPlaced = false;
                            }
                        }
                        if (activeStringConfig) {
                            validateNoteTab(note, tab.value(), activeStringConfig.value(), part.value());
                        }
                    }
                }
            }
            if (const auto kitNotes = event.kitNotes()) {
                for (const auto kitNote : kitNotes.value()) {
                    if (!part->kit() || !part->kit()->contains(kitNote.kitComponent())) {
                        addError("Kit note has kit element " + kitNote.kitComponent() + " that is not defined in the part's kit.", kitNote);
                    }
                    if (const auto ties = kitNote.ties()) {
                        validateTies(ties.value(), kitNote);
                    }
                }
            }
            validateExtenders(event);
            if (auto lyrics = event.lyrics()) {
                if (!hasGlobalLyrics) {
                    addError("Event has lyrics, but global lyrics are not defined.", lyrics.value());
                } else if (auto lines = lyrics.value().lines()) {
                    for (const auto& line : lines.value()) {
                        if (result.lyricLines.find(line.first) == result.lyricLines.end()) {
                            addError("Lyric line ID \"" + line.first + "\" is not listed in global.lyrics.lineOrder.", line.second);
                        }
                    }
                }
            }
            if (const auto slurs = event.slurs()) {
                for (const auto& slur : slurs.value()) {
                    const auto targetEvent = tryGetValue<mnx::sequence::Event>(slur.target(), slur);
                    if (slur.endNote()) {
                        bool foundNote = false;
                        if (targetEvent) {
                            foundNote = targetEvent.value().findNote(slur.endNote().value()).has_value();
                        }
                        if (!foundNote) {
                            addError("Slur contains end note \"" + slur.endNote().value() + "\" that does not exist in target.", slur);
                        }
                    }
                    if (slur.startNote()) {
                        if (!event.findNote(slur.startNote().value())) {
                            addError("Slur contains start note \"" + slur.endNote().value()
                                + "\" that does not exist in the containing event.", slur);
                        }
                    }
                }
            }
        } else if (content.type() == mnx::sequence::Grace::ContentTypeValue) {
            if (allowEventsOnly) {
                addError("Content array contains grace note object, which is not permitted for type " + content.type(), content);
            }
            auto grace = content.get<mnx::sequence::Grace>();
            validateSequenceContent(grace.content(), grace, 0, /*allowEventsOnly*/true); // true => error on content other than events
        } else if (content.type() == mnx::sequence::Tuplet::ContentTypeValue) {
            if (allowEventsOnly) {
                addError("Content array contains tuplet object, which is not permitted for type " + content.type(), content);
            }
            auto tuplet = content.get<mnx::sequence::Tuplet>();
            FractionValue tupletElapsed;
            validateSequenceContent(tuplet.content(), tuplet, tuplet.inner(), /*allowEventsOnly*/false, /*requireExactDuration*/true, &tupletElapsed);
            if (tuplet.inner() != 0) {
                elapsedTime += tupletElapsed * tuplet.ratio();
            } else {
                addError("Encountered tuplet with zero length inner value.", tuplet);
            }
        } else if (content.type() == mnx::sequence::MultiNoteTremolo::ContentTypeValue) {
            if (allowEventsOnly) {
                addError("Content array contains multi-note tremolo object, which is not permitted for type " + content.type(), content);
            }
            auto tremolo = content.get<mnx::sequence::MultiNoteTremolo>();
            const auto multiple = tremolo.outer().multiple();
            if (multiple < 2) {
                addError("Multi-note tremolo has " + std::to_string(tremolo.outer().multiple()) + " events.", tremolo);
            }
            if (multiple > 0) {
                FractionValue tremoloElapsed;
                const FractionValue expectedInner = tremolo.outer() * multiple;
                validateSequenceContent(tremolo.content(), tremolo, expectedInner, /*allowEventsOnly*/true, /*requireExactDuration*/true, &tremoloElapsed);
            }
            elapsedTime += tremolo.outer();
        } else if (content.type() == mnx::sequence::Space::ContentTypeValue) {
            if (allowEventsOnly) {
                addError("Content array contains space object, which is not permitted for type " + content.type(), content);
            }
            auto space = content.get<mnx::sequence::Space>();
            elapsedTime += space.duration();
        } else {
            addError("Unknown content type \"" + content.type() + "\" encounterd in layout.", content);
        }
    }
    if (expectedDuration != 0) {
        if (elapsedTime > expectedDuration) {
            addError("Entries in content array add up to more than the expected value.", location);
        } else if (elapsedTime < expectedDuration && requireExactDuration) {
            addError("Entries in content array add up to less than the expected value.", location);
        }
    }
    if (actualElapsedOut) {
        *actualElapsedOut = elapsedTime;
    }
}

void SemanticValidator::validateBeams(const mnx::Array<mnx::part::Beam>& beams, unsigned depth)
{
    std::set<std::pair<unsigned, std::string>> ids;
    for (const auto beam : beams) {
        if (beam.events().empty()) {
            addError("Beam contains no events.", beam);
            continue;
        }
        const auto beamMeasure = beam.getEnclosingElement<mnx::part::Measure>();
        if (!beamMeasure) {
            addError("Unable to find enclosing measure for beam.", beam);
            continue;
        }
        size_t currentMeasureIndex = beamMeasure.value().calcArrayIndex();
        bool requireMeasuresEqualOnFirst = depth == 1;
        std::optional<bool> isGraceBeam;
        std::optional<std::string> voice;
        FractionValue currentSequenceTime = 0;
        for (const auto id : beam.events()) {
            if (ids.find(std::make_pair(depth, id)) != ids.end()) {
                addError("Event \"" + id + "\" is duplicated in beam at depth " + std::to_string(depth) + ".", beam);
                continue;
            }
            ids.emplace(std::make_pair(depth, id));
            if (const auto event = tryGetValue<mnx::sequence::Event>(id, beam)) {
                size_t nextMeasureIndex = currentMeasureIndex;
                if (const auto eventMeasure = event.value().getEnclosingElement<mnx::part::Measure>()) {
                    nextMeasureIndex = eventMeasure.value().calcArrayIndex();
                } else {
                    addError("Unable to find enclosing measure for event.", event.value());
                }
                const auto startTime = event.value().calcStartTime();
                if (requireMeasuresEqualOnFirst && nextMeasureIndex != currentMeasureIndex) {
                    addError("First event in beam is not in the same measure as the beam.", beam);
                } else if (nextMeasureIndex < currentMeasureIndex) {
                    addError("Beam measures are out of sequence", beam);
                } else if (nextMeasureIndex > currentMeasureIndex) {
                    currentSequenceTime = startTime;
                }
                requireMeasuresEqualOnFirst = false;
                currentMeasureIndex = nextMeasureIndex;
                const auto nextSequenceTime = startTime;
                if (nextSequenceTime < currentSequenceTime) {
                    addError("Beam events are out of sequence.", beam);
                }
                currentSequenceTime = nextSequenceTime;
                if (event.value().isTremolo()) {
                    addError("Beam containing event \"" + id + "\" is actually a multi-note tremolo and should not be a beam.", beam);
                    continue;
                }
                if (isGraceBeam.has_value()) {
                    if (isGraceBeam.value() != event.value().isGrace()) {
                        addError("Event \"" + id + "\" attempts to beam a grace note to a non grace note.", beam);
                    }
                } else {
                    isGraceBeam = event.value().isGrace();
                }
                if (voice.has_value()) {
                    if(voice.value() != event.value().getSequence().voice_or("")) {
                        addError("Event \"" + id + "\" attempts to beam events from different voices together.", beam);
                    }
                } else {
                    voice = event.value().getSequence().voice_or("");
                }
                const auto noteValue = event.value().duration();
                if (depth > noteValue.calcNumberOfFlags()) {
                    addError("Event \"" + id + "\" cannot have " + std::to_string(depth) + " beams", beam);
                }
            }
        }
        if (beam.direction() != BeamHookDirection::Auto && beam.events().size() != 1) {
            addError("Beam specifies a hook direction but contains more than one event.", beam);
        }
        if (auto singleBeam = beam.beams()) {
            validateBeams(singleBeam.value(), depth + 1);
        }
    }
}

void SemanticValidator::validateArpeggios(const mnx::part::Measure& measure, const mnx::Array<mnx::part::Arpeggio>& arpeggios)
{
    for (const auto arpeggio : arpeggios) {
        auto endpoints = validateArpeggioBase(measure, arpeggio, "Arpeggio");
        if (!endpoints) {
            continue;
        }

        const int startPitch = calcSoundedPitchSemitones(endpoints->startNote);
        const int endPitch = calcSoundedPitchSemitones(endpoints->endNote);
        if (arpeggio.direction() == MarkingUpDownAuto::Up && startPitch > endPitch) {
            addError("Arpeggio with direction \"up\" must start on a lower sounded pitch than it ends on.", arpeggio);
        } else if (arpeggio.direction() == MarkingUpDownAuto::Down && startPitch < endPitch) {
            addError("Arpeggio with direction \"down\" must start on a higher sounded pitch than it ends on.", arpeggio);
        }
    }
}

void SemanticValidator::validateNonArpeggios(const mnx::part::Measure& measure, const mnx::Array<mnx::part::NonArpeggio>& nonArpeggios)
{
    for (const auto nonArpeggio : nonArpeggios) {
        auto endpoints = validateArpeggioBase(measure, nonArpeggio, "Non-arpeggio");
        if (!endpoints) {
            continue;
        }

        const int startPitch = calcSoundedPitchSemitones(endpoints->startNote);
        const int endPitch = calcSoundedPitchSemitones(endpoints->endNote);
        if (startPitch >= endPitch) {
            addError("Non-arpeggio span start note must be lower in sounded pitch than the end note.", nonArpeggio);
        }
    }
}

void SemanticValidator::validateMeasureRepeat(const mnx::Part& part, const mnx::part::Measure& measure, size_t numMeasures,
    MeasureRepeatBlock& block)
{
    // A measure repeat of N measures occupies the N measures beginning with the one that carries it,
    // so only that first measure may declare it. The measures it covers are continuations.
    const auto measureRepeat = measure.measureRepeat();
    if (!measureRepeat) {
        return;
    }
    const size_t index = measure.calcArrayIndex();
    if (index < block.end) {
        addError("Measure repeat in part " + part.id_or("<no-id>") + " occurs at measure index "
            + std::to_string(index) + ", which is already covered by the measure repeat at index "
            + std::to_string(block.start) + ". Only the first measure of a repeated group may declare one.",
            measureRepeat.value());
        return;
    }
    const int number = measureRepeat.value().number();
    if (number < 1) {
        // Enforcing positivity belongs in the schema, which does not yet bound any integer type.
        // Treat a non-positive count as covering nothing rather than duplicating that check here.
        return;
    }
    block.start = index;
    block.end = index + static_cast<size_t>(number);
    if (static_cast<size_t>(number) > index) {
        addError("Measure repeat in part " + part.id_or("<no-id>") + " at measure index "
            + std::to_string(index) + " has a repeat count of " + std::to_string(number)
            + ", which reaches back before the start of the part.", measureRepeat.value());
    }
    if (block.end > numMeasures) {
        addError("Measure repeat in part " + part.id_or("<no-id>") + " at measure index "
            + std::to_string(index) + " spans " + std::to_string(number)
            + " measures, which extends past the end of the part (" + std::to_string(numMeasures)
            + " measures).", measureRepeat.value());
    }
}

void SemanticValidator::checkPartPosition(std::string_view what, const RhythmicPosition& position, FractionValue measureLength,
    bool allowEnd, const mnx::Part& part, const Base& location)
{
    if (!isPositionInMeasure(position, measureLength, allowEnd)) {
        addError(std::string(what) + (allowEnd ? " is positioned past" : " is positioned at or past")
            + " the end of the measure in part " + part.id_or("<no-id>") + ".", location);
    }
}

void SemanticValidator::validateOttavas(const mnx::part::Measure& measure, const mnx::Array<mnx::part::Ottava>& ottavas)
{    
    for (const auto ottava : ottavas) {
        if (auto endMeasure = tryGetValue<mnx::global::Measure>(ottava.end().measure(), ottava)) {
            size_t thisMeasureIndex = measure.calcArrayIndex();
            size_t endMeasureIndex = endMeasure.value().calcArrayIndex();
            if (thisMeasureIndex > endMeasureIndex) {
                addError("Ottava ends before it begins", ottava);
            } else if (thisMeasureIndex == endMeasureIndex && ottava.position().fraction() > ottava.end().position().fraction()) {
                addError("Ottava ends before it begins (in the same measure)", ottava);
            }
            if (!isPositionInMeasure(ottava.end().position(), states->calcMeasureDuration(endMeasureIndex), true)) {
                addError("Ottava end is positioned past the end of measure \"" + ottava.end().measure() + "\".", ottava);
            }
        }
    }
}

void SemanticValidator::validateParts()
{
    for (const auto part : document.parts()) {
        size_t x = part.calcArrayIndex();
        std::string partName = "[" + std::to_string(x) + "]";
        const auto measures = part.measures();
        size_t numPartMeasures = measures.size();
        size_t numGlobalMeasures = document.global().measures().size();
        if (numPartMeasures != numGlobalMeasures) {
            addError("Part" + partName + " contains a different number of measures (" + std::to_string(numPartMeasures)
                + ") than are defined globally (" + std::to_string(numGlobalMeasures) + ")", part);
            if (numGlobalMeasures < numPartMeasures) {
                continue; // skip this part: its measures past the global measures have no time
            }
        }
        if (part.staves() < 1) {
            addError("Part" + partName + " contains no staves (" + std::to_string(part.staves()) + ")", part);
        }
        if (auto kit = part.kit()) {
            auto sounds = document.global().sounds();
            for (const auto& [kitElementId, kitElement] : kit.value()) {
                if (kitElement.sound()) {
                    if (!sounds || !sounds->contains(kitElement.sound().value())) {
                        addError("Sound ID " + kitElement.sound().value() + " is not defined in global.sounds.", kitElement);
                    }
                }
            }
        }
        const int staffCount = part.staves();
        if (numPartMeasures > 0) {
            const auto firstMeasure = measures[0];
            // A clef at the start of the first measure, at any grace index, is in effect at its primary position.
            const TimelinePosition firstPrimary{ 0, FractionValue(0), 0u };
            // MNX has no tablature clef, so a part that starts with a string config may start without a clef.
            /// @todo Require the clef of a tablature part too once MNX has a tablature clef.
            const bool startsWithStringConfig = states->stringConfigAt(part.calcArrayIndex(), firstPrimary).has_value();
            for (int staffNumber = 1; staffNumber <= staffCount; ++staffNumber) {
                const bool hasInitialClef = states->clefAt(part.calcArrayIndex(), staffNumber, firstPrimary).has_value();
                if (!hasInitialClef && !startsWithStringConfig) {
                    addError("Missing clef at the beginning of staff " + std::to_string(staffNumber) +
                                 " in part " + part.id_or("<no-id>") + " (first measure).",
                             firstMeasure);
                }
            }
        }
        // The entity map and state index are built before validation, so every check that depends on them
        // (beams, arpeggios, ottavas, tablature) runs here as its measure comes up.
        MeasureRepeatBlock repeatBlock;
        for (const auto measure : measures) {
            const FractionValue measureTime = states->calcMeasureDuration(measure.calcArrayIndex());
            validateMeasureRepeat(part, measure, numPartMeasures, repeatBlock);
            if (auto clefs = measure.clefs()) {
                for (const auto clef : clefs.value()) {
                    const int staffNumber = clef.staff();
                    if (staffNumber < 1 || staffNumber > staffCount) {
                        addError("Clef references non-existent staff " + std::to_string(staffNumber) +
                                     " in part " + part.id_or("<no-id>") + ".",
                                 clef);
                    }
                    if (const auto position = clef.position()) {
                        checkPartPosition("Clef", position.value(), measureTime, false, part, clef);
                    }
                }
            }
            if (auto staffConfigs = measure.staffConfigs()) {
                for (const auto staffConfig : staffConfigs.value()) {
                    const int staffNumber = staffConfig.staff();
                    if (staffNumber < 1 || staffNumber > staffCount) {
                        addError("Staff config references non-existent staff " + std::to_string(staffNumber) +
                                     " in part " + part.id_or("<no-id>") + ".",
                                 staffConfig);
                    }
                    if (const auto position = staffConfig.position()) {
                        checkPartPosition("Staff config", position.value(), measureTime, false, part, staffConfig);
                    }
                }
            }
            if (auto stringConfigs = measure.stringConfigs()) {
                for (const auto stringConfig : stringConfigs.value()) {
                    if (const auto position = stringConfig.position()) {
                        checkPartPosition("String config", position.value(), measureTime, false, part, stringConfig);
                    }
                }
            }
            if (auto texts = measure.text()) {
                for (const auto text : texts.value()) {
                    if (const auto position = text.position()) {
                        checkPartPosition("Text", position.value(), measureTime, true, part, text);
                    }
                    const auto staff = text.staff();
                    if (!staff) {
                        continue;
                    }
                    const int staffNumber = staff.value();
                    if (staffNumber < 1 || staffNumber > staffCount) {
                        addError("Text references non-existent staff " + std::to_string(staffNumber) +
                                     " in part " + part.id_or("<no-id>") + ".",
                                 text);
                    }
                }
            }
            if (auto dynamics = measure.dynamics()) {
                for (const auto dynamic : dynamics.value()) {
                    // The specification does not keep a dynamic off the barline, and one can mark the end of a
                    // measure, such as after its trailing grace notes, so the end is allowed with any grace index.
                    checkPartPosition("Dynamic", dynamic.position(), measureTime, true, part, dynamic);
                }
            }
            if (auto ottavas = measure.ottavas()) {
                for (const auto ottava : ottavas.value()) {
                    checkPartPosition("Ottava", ottava.position(), measureTime, false, part, ottava);
                }
                validateOttavas(measure, ottavas.value());
            }
            std::unordered_map<std::string, std::string> measureVoices;
            for (const auto sequence : measure.sequences()) {
                if (sequence.staff() > part.staves()) {
                    addError("Sequence references non-existent part staff for part " + part.id_or("<no-id>") + ".", sequence);
                    continue;
                }
                if (sequence.fullMeasure() && !sequence.content().empty()) {
                    addError("Sequence \"" + sequence.id_or("<no-id>") + "\" has full measure rest but content is not empty.", sequence);
                }
                if (const auto voice = sequence.voice()) {
                    if (voice->empty()) {
                        addError("Sequence \"" + sequence.id_or("<no-id>") + "\" has empty voice identifier.", sequence);
                    } else if (auto insert = measureVoices.emplace(voice.value(), sequence.pointer().to_string()); !insert.second) {
                        addError("Voice \"" + voice.value() + "\" already exists at " + insert.first->second + ".", sequence);
                    }
                }
                validateSequenceContent(sequence.content(), sequence, measureTime);
            }
            if (auto beams = measure.beams()) {
                validateBeams(beams.value(), 1);
            }
            if (auto arpeggios = measure.arpeggios()) {
                validateArpeggios(measure, arpeggios.value());
            }
            if (auto nonArpeggios = measure.nonArpeggios()) {
                validateNonArpeggios(measure, nonArpeggios.value());
            }
        }
    }
}

void SemanticValidator::validateNoteTab(const mnx::sequence::Note& note, const mnx::sequence::NoteTablature& tab,
    const std::optional<mnx::part::StringConfig>& activeStringConfig, const mnx::Part& part)
{
    if (!activeStringConfig) {
        addError("Note \"" + note.id_or("<no-id>") + "\" has tablature but no string config is active in part "
            + part.id_or("<no-id>") + ".", tab);
        return;
    }
    const auto strings = activeStringConfig->strings();
    if (tab.string() > 0 && static_cast<size_t>(tab.string()) > strings.size()) {
        addError("Note \"" + note.id_or("<no-id>") + "\" has tablature on string "
            + std::to_string(tab.string()) + ", but the active string config in part "
            + part.id_or("<no-id>") + " has only " + std::to_string(strings.size()) + " strings.", tab);
    } else if (const auto fret = tab.fret(); fret && tab.string() > 0) {
        // String pitches and note pitches are both sounding pitches.
        const auto stringPitch = strings[static_cast<size_t>(tab.string() - 1)].pitch();
        const int openString = music_theory::calcMidiKey(util::toMusicTheoryPitch(stringPitch));
        const int fretted = openString + static_cast<int>(fret.value());
        const int notePitch = music_theory::calcMidiKey(util::toMusicTheoryPitch(note.pitch()));
        // MNX does not specify fret spacing, so this assumes semitone frets. Instruments with other spacing
        // (such as a diatonic dulcimer) could describe it only in vendor data, so a mismatch is a warning.
        if (fretted != notePitch) {
            result.warnings.emplace_back(tab.pointer(), tab.jsonRef(),
                "Note \"" + note.id_or("<no-id>") + "\" has tablature string " + std::to_string(tab.string())
                + ", fret " + std::to_string(fret.value()) + " (MIDI " + std::to_string(fretted)
                + "), which does not match its pitch (MIDI " + std::to_string(notePitch) + ") with semitone frets.");
        }
    }
}

void SemanticValidator::validatePerformers()
{
    const auto performers = document.performers();
    if (!performers) {
        return; // performers are *not* required in MNX
    }
    std::unordered_map<std::string, int> performerCounts; // number of performers that list each part
    for (const auto performer : performers.value()) {
        for (const auto partId : performer.parts()) {
            ++performerCounts[partId];
        }
    }
    const size_t measureCount = document.global().measures().size();
    for (const auto performer : performers.value()) {
        const std::string description = "Performer \"" + performer.id_or(performer.name_or("<no-id>")) + "\"";
        const auto partIds = performer.parts();
        const auto changes = performer.instrumentChanges();
        std::vector<mnx::Part> parts;
        for (const auto partId : partIds) {
            if (const auto part = tryGetValue<mnx::Part>(partId, performer)) { // adds error if part not found.
                parts.push_back(part.value());
            }
            if (changes && performerCounts[partId] > 1) {
                addError(description + " has instrument changes, but its part \"" + partId
                    + "\" also belongs to another performer.", performer);
            }
        }
        if (!changes) {
            continue; // the parts may overlap
        }
        std::vector<ActiveRange> ranges;
        bool rangesAreValid = true;
        std::optional<TimelinePosition> previous;
        for (const auto change : changes.value()) {
            if (!partIds.contains(change.part())) {
                addError(description + " has an instrument change to part \"" + change.part()
                    + "\", which is not one of its parts.", change);
                rangesAreValid = false;
            }
            const auto location = change.location();
            const auto measure = tryGetValue<mnx::global::Measure>(location.measure(), change); // adds error if measure not found.
            if (!measure) {
                rangesAreValid = false;
                continue;
            }
            const size_t measureIndex = measure->calcArrayIndex();
            if (!isPositionInMeasure(location.position(), states->calcMeasureDuration(measureIndex), false)) {
                addError(description + " has an instrument change at or past the end of measure \"" + location.measure() + "\".", change);
                rangesAreValid = false;
            }
            const auto position = TimelinePosition::fromRhythmicPosition(measureIndex, location.position());
            if (change.calcArrayIndex() == 0 && (measureIndex != 0 || position.elapsedTime != FractionValue(0))) {
                addError(description + " has no instrument change at the beginning of the piece.", change);
                rangesAreValid = false;
            }
            if (previous && !(previous.value() < position)) {
                addError(description + " has an instrument change that is not later than the previous one.", change);
                rangesAreValid = false;
            }
            previous = position;
            if (!ranges.empty() && ranges.back().partId == change.part()) {
                continue; // the same part stays active
            }
            if (!ranges.empty()) {
                ranges.back().end = position;
            }
            ranges.push_back({ change.part(), position, TimelinePosition::measureStart(measureCount) });
        }
        if (rangesAreValid) {
            for (const auto& part : parts) {
                validatePerformerInactiveContent(performer, part, ranges);
            }
        }
    }
}

void SemanticValidator::validatePerformerInactiveContent(const mnx::Performer& performer, const mnx::Part& part, const std::vector<ActiveRange>& ranges)
{
    const std::string partId = part.id_or("");
    const auto anyActiveRange = [&](const auto& predicate) {
        return std::any_of(ranges.begin(), ranges.end(), [&](const ActiveRange& range) {
            return range.partId == partId && predicate(range);
        });
    };
    const auto addInactiveError = [&](std::string_view what, const Base& location) {
        addError(std::string(what) + " in part \"" + partId + "\" is outside the ranges in which performer \""
            + performer.id_or(performer.name_or("<no-id>")) + "\" plays that part.", location);
    };
    const auto checkPoint = [&](std::string_view what, const TimelinePosition& position, const Base& location) {
        if (!anyActiveRange([&](const ActiveRange& range) { return !(position < range.start) && position < range.end; })) {
            addInactiveError(what, location);
        }
    };
    // The end has no grace index, so a span may end exactly where a range does. This also allows a grace note
    // there, which trails the part's last event.
    const auto checkSpan = [&](std::string_view what, const TimelinePosition& start, size_t endMeasure, FractionValue endTime,
        const Base& location) {
        const TimelinePosition end{ endMeasure, endTime, std::nullopt };
        if (!anyActiveRange([&](const ActiveRange& range) { return !(start < range.start) && !(range.end < end); })) {
            addInactiveError(what, location);
        }
    };
    const auto checkSpanTo = [&](std::string_view what, const TimelinePosition& start, const MeasureRhythmicPosition& end,
        const Base& location) {
        if (const auto endMeasure = entities->tryGet<mnx::global::Measure>(end.measure())) {
            checkSpan(what, start, endMeasure->calcArrayIndex(), end.position().fraction(), location);
        }
    };

    const size_t measureCount = document.global().measures().size();
    for (const auto measure : part.measures()) {
        const size_t measureIndex = measure.calcArrayIndex();
        if (measureIndex >= measureCount) {
            break; // reported by validateParts
        }
        if (const auto texts = measure.text()) {
            for (const auto text : texts.value()) {
                checkPoint("Text", TimelinePosition::fromRhythmicPosition(measureIndex, text.position()), text);
            }
        }
        if (const auto dynamics = measure.dynamics()) {
            for (const auto dynamic : dynamics.value()) {
                const auto start = TimelinePosition::fromRhythmicPosition(measureIndex, dynamic.position());
                if (dynamic.type() == part::DynamicGradual::ContentTypeValue) {
                    checkSpanTo("Dynamic", start, dynamic.get<part::DynamicGradual>().end(), dynamic);
                } else {
                    checkPoint("Dynamic", start, dynamic);
                }
            }
        }
        if (const auto ottavas = measure.ottavas()) {
            for (const auto ottava : ottavas.value()) {
                checkSpanTo("Ottava", TimelinePosition::fromRhythmicPosition(measureIndex, ottava.position()), ottava.end(), ottava);
            }
        }
        const auto measureStart = TimelinePosition::measureStart(measureIndex);
        if (const auto measureRepeat = measure.measureRepeat()) {
            const size_t count = static_cast<size_t>((std::max)(measureRepeat->number(), 1));
            const size_t endMeasure = (std::min)(measureIndex + count, measureCount); // validateParts reports any excess
            checkSpan("Measure repeat", measureStart, endMeasure, FractionValue(0), measureRepeat.value());
        }

        const auto nextMeasureStart = TimelinePosition::measureStart(measureIndex + 1);
        if (anyActiveRange([&](const ActiveRange& range) { return !(measureStart < range.start) && !(range.end < nextMeasureStart); })) {
            continue; // the part is active for the whole measure, so its events need no check
        }
        for (const auto sequence : measure.sequences()) {
            // A tuplet or tremolo that contains a note is checked as a whole.
            size_t groupDepth = 0;
            bool groupHasNote = false;
            const auto isGroup = [](const sequence::SequenceContentObject& item) {
                return item.type() == sequence::Tuplet::ContentTypeValue || item.type() == sequence::MultiNoteTremolo::ContentTypeValue;
            };
            util::SequenceWalkHooks hooks;
            hooks.onItem = [&](const sequence::SequenceContentObject& item, const FractionValue&, const FractionValue&,
                util::SequenceWalkContext&) {
                if (isGroup(item) && groupDepth++ == 0) {
                    groupHasNote = false;
                }
                return util::SequenceWalkControl::Continue;
            };
            hooks.onEvent = [&](const sequence::Event& event, const FractionValue& start, const FractionValue& duration,
                util::SequenceWalkContext& ctx) {
                if (!event.rest()) {
                    groupHasNote = true;
                    if (groupDepth == 0) {
                        checkSpan("Event", TimelinePosition{ measureIndex, start, ctx.graceIndex }, measureIndex, start + duration, event);
                    }
                }
                return true;
            };
            hooks.onAfterItem = [&](const sequence::SequenceContentObject& item, const FractionValue& start, const FractionValue&,
                util::SequenceWalkContext& ctx) {
                if (isGroup(item) && --groupDepth == 0 && groupHasNote) {
                    checkSpan(item.type() == sequence::Tuplet::ContentTypeValue ? "Tuplet" : "Tremolo",
                        TimelinePosition{ measureIndex, start, 0u }, measureIndex, ctx.elapsedTime, item);
                }
            };
            util::SequenceWalkContext ctx;
            ctx.stateIndex = states.get();
            util::walkSequenceContent(sequence, hooks, &ctx);
        }
    }
}

void SemanticValidator::validateLabelRef(const std::optional<mnx::layout::LabelRef>& labelRef)
{
    if (labelRef) {
        if (const auto target = labelRef->target()) {
            if (!entities->exists<mnx::Performer>(target.value())) {
                tryGetValue<mnx::Part>(target.value(), labelRef.value()); // adds error if part not found.
            }
        }
    }
}

void SemanticValidator::validateStaffSources(const mnx::Array<mnx::layout::StaffSource>& sources, const Base& owner,
    const std::string& ownerDescription, const std::string& staffNumberDescription)
{
    bool hasEmptyPartId = false;
    for (const auto source : sources) {
        if (source.part().empty()) {
            addError(ownerDescription + " has empty part id in source.", source);
            hasEmptyPartId = true;
            continue;
        }
        if (const auto part = tryGetValue<mnx::Part>(source.part(), source)) {
            int staffNum = source.staff();
            int numStaves = part.value().staves();
            if (staffNum > numStaves || staffNum < 1) {
                addError(staffNumberDescription + " has invalid staff number ("
                    + std::to_string(staffNum) + ") for part " + source.part(), source);
            }
        }
        validateLabelRef(source.labelRef());
        /// @todo validate "voice"?
    }
    if (!hasEmptyPartId && !util::analyzeLayoutStaffVoices(sources)) {
        addError(ownerDescription + " has one or more part voices specified multiple times.", owner);
    }
}

void SemanticValidator::validateLayouts()
{
    if (auto layouts = document.layouts()) {  // layouts are *not* required in MNX
        for (const auto layout : layouts.value()) {
            auto validateContent = [&](auto&& self, const mnx::ContentArray<mnx::layout::LayoutContentObject>& content) -> void {
                for (const auto element : content) {
                    if (element.type() == mnx::layout::Group::ContentTypeValue) {
                        auto group = element.get<mnx::layout::Group>();
                        if (group.content().empty()) {
                            addError("Layout group contains no content.", group);
                        }
                        validateLabelRef(group.labelRef());
                        self(self, group.content());
                    } else if (element.type() == mnx::layout::Staff::ContentTypeValue) {
                        auto staff = element.get<mnx::layout::Staff>();
                        validateLabelRef(staff.labelRef());
                        validateStaffSources(staff.sources(), staff,
                            "Layout staff \"" + staff.id_or("<no-id>") + "\"",
                            "Layout \"" + layout.id_or("<no-id>") + "\"");
                    } else {
                        addError("Unknown content type \"" + element.type() + "\" encounterd in layout.", element);
                    }
                }
            };
            validateContent(validateContent, layout.content());
        }
    }
}

void SemanticValidator::validateStaffChange(const mnx::score::StaffChange& staffChange, const std::optional<std::string>& layoutId,
    size_t systemStartIndex, size_t systemEndIndex)
{
    const std::string description = "Staff change \"" + staffChange.id_or("<no-id>") + "\"";

    if (const auto staff = tryGetValue<mnx::layout::Staff>(staffChange.staff(), staffChange)) { // adds error if index not found.
        if (!layoutId) {
            addError(description + " is in a system that has no layout.", staffChange);
        } else {
            const auto staffLayout = staff->getEnclosingElement<mnx::Layout>();
            if (!staffLayout || staffLayout->id_or("") != layoutId.value()) {
                addError(description + " references staff \"" + staffChange.staff()
                    + "\", which is not in the system's layout \"" + layoutId.value() + "\".", staffChange);
            }
        }
    }

    struct ResolvedPosition
    {
        size_t measureIndex;
        FractionValue position;
    };
    const auto resolvePosition = [&](const mnx::MeasureRhythmicPosition& location, std::string_view name, bool isExclusiveEnd)
        -> std::optional<ResolvedPosition> {
        const auto globalMeasure = tryGetValue<mnx::global::Measure>(location.measure(), staffChange); // adds error if index not found.
        if (!globalMeasure) {
            return std::nullopt;
        }
        const size_t measureIndex = globalMeasure->calcArrayIndex();
        const FractionValue position = location.position().fraction();
        const FractionValue measureLength = states->calcMeasureDuration(measureIndex);
        if (!isPositionInMeasure(location.position(), measureLength, isExclusiveEnd)) {
            addError(description + " " + std::string(name) + " is past the end of measure \"" + location.measure() + "\".", staffChange);
        }
        if (measureIndex < systemStartIndex || measureIndex >= systemEndIndex) {
            addError(description + " " + std::string(name) + " is outside its system.", staffChange);
        }
        return ResolvedPosition{ measureIndex, position };
    };

    const auto start = resolvePosition(staffChange.start(), "start", false);
    if (const auto endLocation = staffChange.end()) {
        const auto end = resolvePosition(endLocation.value(), "end", true);
        if (start && end) {
            const bool endIsAfterStart = end->measureIndex > start->measureIndex
                || (end->measureIndex == start->measureIndex && end->position > start->position);
            if (!endIsAfterStart) {
                addError(description + " ends at or before its start.", staffChange);
            }
        }
    }

    validateStaffSources(staffChange.sources(), staffChange, description, description);
}

void SemanticValidator::validateScores()
{
    if (const auto scores = document.scores()) {  // scores are *not* required in MNX
        for (const auto score : scores.value()) {
            if (const auto layout = score.layout()) {
                tryGetValue<mnx::Layout>(layout.value(), score); // adds error if index not found.
            }
            if (const auto multimeasureRests = score.multimeasureRests()) {
                std::vector<std::pair<size_t, size_t>> priorMmRests; // [start, end) measure indices
                for (const auto mmRest : multimeasureRests.value()) {
                    if (const auto measure = tryGetValue<mnx::global::Measure>(mmRest.start(), mmRest)) {
                        const size_t index = measure.value().calcArrayIndex();
                        const size_t endIndex = index + mmRest.duration();
                        if (endIndex > document.global().measures().size()) {
                            addError("Multimeasure rest at measure \"" + mmRest.start() + "\" in score \""
                                + score.name() + "\" spans non-existent measures", mmRest);
                        }
                        if (std::any_of(priorMmRests.begin(), priorMmRests.end(), [&](const auto& prior) {
                                return index < prior.second && prior.first < endIndex;
                            })) {
                            addError("Multimeasure rest at measure \"" + mmRest.start() + "\" in score \""
                                + score.name() + "\" overlaps another multimeasure rest", mmRest);
                        }
                        priorMmRests.emplace_back(index, endIndex);
                    }
                }
            }
            std::optional<size_t> lastSystemMeasure;
            bool isFirstSystem = true;
            bool hasSystem = false;
            bool skipScore = false;
            struct SystemInfo
            {
                mnx::score::System system;
                std::optional<std::string> layoutId;
                size_t startIndex;
            };
            std::vector<SystemInfo> systemInfos;
            if (auto pages = score.pages()) {
                for (const auto page : pages.value()) {
                    if (const auto layout = page.layout()) {
                        tryGetValue<mnx::Layout>(layout.value(), page); // adds error if index not found.
                    }
                    for (const auto system : page.systems()) {
                        hasSystem = true;
                        if (const auto layout = system.layout()) {
                            tryGetValue<mnx::Layout>(layout.value(), system); // adds error if index not found.
                        }
                        std::optional<size_t> currentSystemMeasureIndex;
                        if (const auto currentSystemMeasure = tryGetValue<mnx::global::Measure>(system.measure(), system)) {
                            currentSystemMeasureIndex = currentSystemMeasure.value().calcArrayIndex();
                            if (isFirstSystem && currentSystemMeasureIndex.value() > 0) {
                                addError("The first system in score \"" + score.name()
                                    + "\" starts after the first measure", system);
                            }
                        } else {
                            addError("Score \"" + score.name()
                                + "\" references missing measure \"" + system.measure() + "\"", system);
                            skipScore = true;
                            break;
                        }
                        isFirstSystem = false;
                        if (lastSystemMeasure && currentSystemMeasureIndex && currentSystemMeasureIndex.value() <= lastSystemMeasure) {
                            std::string msg = currentSystemMeasureIndex.value() < lastSystemMeasure.value()
                                ? "starts before"
                                : "starts on the same measure as";
                            addError("Score \"" + score.name() + "\" contains system that " + msg + " previous system", system);
                        }
                        lastSystemMeasure = currentSystemMeasureIndex;
                        std::optional<std::string> effectiveLayout = system.layout();
                        if (!effectiveLayout) {
                            effectiveLayout = page.layout();
                        }
                        if (!effectiveLayout) {
                            effectiveLayout = score.layout();
                        }
                        systemInfos.push_back({ system, std::move(effectiveLayout), currentSystemMeasureIndex.value() });
                    }
                    if (skipScore) {
                        break;
                    }
                }
                if (!skipScore && !hasSystem) {
                    addError("Score \"" + score.name() + "\" has pages but no systems", score);
                }
                if (!skipScore) {
                    const size_t measureCount = document.global().measures().size();
                    for (size_t i = 0; i < systemInfos.size(); ++i) {
                        const auto& info = systemInfos[i];
                        const auto staffChanges = info.system.staffChanges();
                        if (!staffChanges) {
                            continue;
                        }
                        // Out-of-order systems are reported above; fall back to the end of the document.
                        const size_t endIndex = (i + 1 < systemInfos.size() && systemInfos[i + 1].startIndex > info.startIndex)
                            ? systemInfos[i + 1].startIndex
                            : measureCount;
                        for (const auto staffChange : staffChanges.value()) {
                            validateStaffChange(staffChange, info.layoutId, info.startIndex, endIndex);
                        }
                    }
                }
            }
        }
    }
}

#endif // DOXYGEN_SHOULD_IGNORE_THIS

SemanticValidationResult semanticValidate(const Document& document, const DocumentIdIndex& ids)
{
    SemanticValidator validator(document);
    validator.buildEntities(ids);

    // these calls are order-dependent
    validator.validateGlobal();
    validator.validateNavigation();
    validator.validateParts();
    validator.validatePerformers();
    validator.validateLayouts();
    validator.validateScores();

    return validator.result;
}

namespace {
// allowed root-level items defined here
constexpr auto allowedItems = std::to_array<std::string_view>({
    "global",
    "layouts",
    "mnx",
    "parts",
    "performers",
    "scores",
    "_c",
    "_x",
    "id"
});

constexpr bool allowedItemsContains(std::string_view key)
{
    for (auto v : allowedItems) {
        if (v == key) {
            return true;
        }
    }
    return false;
}
} // namespace

bool hasValidDocumentRoot(const Document& document)
{
    // required items found here
    bool foundGlobal = false;
    bool foundParts = false;
    bool foundMnx = false;

    const auto& root = document.root();
    for (const auto& [key, value] : root.items()) {
        if (!allowedItemsContains(key)) {
            return false;
        }
        if (key == "global") {
            foundGlobal = true;
        }
        if (key == "parts") {
            foundParts = true;
        }
        if (key == "mnx") {
            const auto mnx = root.at("mnx");
            if (!mnx["version"].empty()) {
                foundMnx = true;
            }
        }
    }

    return foundGlobal && foundParts && foundMnx;
}
} // namespace validation
} // namespace mnx
