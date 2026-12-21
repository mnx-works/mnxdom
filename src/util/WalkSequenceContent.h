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
#pragma once

#include <functional>

#include "../Document.h"
#include "../Part.h"
#include "StateIndex.h"

namespace mnx::util {

/// @brief Traversal context passed through walkSequenceContent.
struct SequenceWalkContext
{
    FractionValue elapsedTime { 0 };    ///< current elapsed time.
    FractionValue timeRatio { 1 };      ///< accumulated tuplet time ratio.
    bool inGrace { false };             ///< true while descending through grace note content
    unsigned graceIndex { 0 };          ///< grace index of the current event within its grace item (0 for primary events)
    /// @brief The state index to read. If null, the walker uses the document's index during the walk, if there is
    /// one, and restores null when the walk ends, so a context never keeps a pointer to an index that may be rebuilt.
    /// The walker never builds an index; it needs one only for full-measure rests (to get the measure's duration).
    const StateIndex* stateIndex { nullptr };
    size_t measureIndex { 0 };          ///< global measure index of the sequence being walked

    /// @brief The current position, for state lookups such as `ctx.stateIndex->clefAt(partIndex, staff, ctx.position())`.
    /// In onEvent and onFullMeasure it is the position of that event or rest.
    [[nodiscard]] TimelinePosition position() const { return TimelinePosition{ measureIndex, elapsedTime, graceIndex }; }
};

/// @brief Control flow returned by hooks invoked during walkSequenceContent.
enum class SequenceWalkControl
{
    Continue,       ///< Continue traversal normally.
    SkipChildren,   ///< Do not recurse into this item's children (if any).
    Stop            ///< Stop traversal immediately; walkSequenceContent returns false.
};

/// @brief Hook set for walkSequenceContent.
struct SequenceWalkHooks
{
    /// @brief Called for every content object before recursion or time advancement.
    /// @p expectedActualDuration is the time the item should take, with enclosing tuplets applied (see
    /// sequence::SequenceContentObject::calcDuration). The actual duration of grace notes is zero.
    std::function<SequenceWalkControl(const sequence::SequenceContentObject& item,
                                      const FractionValue& startDuration,
                                      const FractionValue& expectedActualDuration,
                                      SequenceWalkContext& ctx)> onItem;

    /// @brief Called for events with computed timing.
    std::function<bool(const sequence::Event& event,
                       const FractionValue& startDuration,
                       const FractionValue& actualDuration,
                       SequenceWalkContext& ctx)> onEvent;

    /// @brief Called when the sequence is a full-measure rest.
    std::function<bool(const Sequence& sequence,
                       const sequence::FullMeasureRest& fullMeasure,
                       const FractionValue& startDuration,
                       const FractionValue& actualDuration,
                       SequenceWalkContext& ctx)> onFullMeasure;

    /// @brief Called for every content object after recursion / time advancement.
    /// @p actualDuration is the time the item took in the walk, so that @p startDuration + @p actualDuration is
    /// `ctx.elapsedTime`. It is the same as onItem's @p expectedActualDuration unless a tuplet's content does not add up to its outer amount.
    std::function<void(const sequence::SequenceContentObject& item,
                       const FractionValue& startDuration,
                       const FractionValue& actualDuration,
                       SequenceWalkContext& ctx)> onAfterItem;
};

/// @brief Walk an MNX sequence content tree, applying canonical timing semantics.
/// @param sequence The sequence traverse.
/// @param hooks Optional callbacks to observe/handle items.
/// @param ctx Optional in/out context (elapsed time and time ratio).
/// @return true if traversal completed; false if aborted by a hook.
/// @throws std::invalid_argument if the sequence holds content of a type that is not known (see
/// sequence::SequenceContentObject::calcDuration).
inline bool walkSequenceContent(Sequence sequence,
                                const SequenceWalkHooks& hooks,
                                SequenceWalkContext* ctx = nullptr)
{
    SequenceWalkContext localCtx;
    SequenceWalkContext& c = ctx ? *ctx : localCtx;

    // Restore the caller's index on every return, so the document's index is only borrowed for this walk.
    struct RestoreStateIndex
    {
        SequenceWalkContext* context; // a pointer, not a reference, so the struct stays assignable (MSVC /W4)
        const StateIndex* callerStateIndex;
        ~RestoreStateIndex() { context->stateIndex = callerStateIndex; }
    } restoreStateIndex{ &c, c.stateIndex };

    const auto measure = sequence.getEnclosingElement<part::Measure>();
    c.measureIndex = measure ? measure->calcArrayIndex() : 0;
    if (measure && !c.stateIndex) {
        if (const auto document = sequence.document(); document.hasStateIndex()) {
            c.stateIndex = &document.getStateIndex();
        }
    }

    if (const auto fullMeasure = sequence.fullMeasure()) {
        FractionValue fullMeasureDuration { 1, 1 };
        if (measure) {
            MNX_ASSERT_IF(!c.stateIndex) {
                throw std::logic_error("A full-measure rest requires a state index. Call Document::buildStateIndex or pass SequenceWalkContext::stateIndex.");
            }
            fullMeasureDuration = c.stateIndex->calcMeasureDuration(c.measureIndex);
        }
        const auto start = c.elapsedTime;
        if (hooks.onFullMeasure) {
            if (!hooks.onFullMeasure(sequence, fullMeasure.value(), start, fullMeasureDuration, c)) {
                return false;
            }
        }
        c.elapsedTime += fullMeasureDuration;
    }

    auto walkImpl = [&](sequence::SequenceContent current,
                        SequenceWalkContext& ctxRef,
                        auto&& self) -> bool
    {
        unsigned graceRunRemaining = 0; // grace events left in the current run of adjacent grace items
        for (size_t itemIndex = 0; itemIndex < current.size(); ++itemIndex) {
            const auto item = current[itemIndex];
            const FractionValue start = ctxRef.elapsedTime;
            const FractionValue expectedActualDuration = item.calcDuration() * ctxRef.timeRatio;
            bool allowChildren = true;

            if (hooks.onItem) {
                const SequenceWalkControl control = hooks.onItem(item, start, expectedActualDuration, ctxRef);
                if (control == SequenceWalkControl::Stop) {
                    return false;
                }
                if (control == SequenceWalkControl::SkipChildren) {
                    allowChildren = false;
                }
            }

            if (item.type() == sequence::Event::ContentTypeValue) {
                const auto event = item.get<sequence::Event>();
                if (hooks.onEvent) {
                    if (!hooks.onEvent(event, start, expectedActualDuration, ctxRef)) {
                        return false;
                    }
                }
                ctxRef.elapsedTime += expectedActualDuration;
                if (ctxRef.graceIndex > 0) {
                    --ctxRef.graceIndex;
                }
            } else if (item.type() == sequence::Grace::ContentTypeValue) {
                const auto grace = item.get<sequence::Grace>();
                if (graceRunRemaining == 0) {
                    // MNX numbers every grace note before the primary event, so adjacent grace items form one run.
                    for (size_t runIndex = itemIndex; runIndex < current.size()
                         && current[runIndex].type() == sequence::Grace::ContentTypeValue; ++runIndex) {
                        graceRunRemaining += static_cast<unsigned>(current[runIndex].get<sequence::Grace>().content().size());
                    }
                }
                const auto graceEventCount = static_cast<unsigned>(grace.content().size()); // grace content holds only events
                if (allowChildren) {
                    SequenceWalkContext child = ctxRef;
                    child.timeRatio = 0;
                    child.inGrace = true;
                    child.graceIndex = graceRunRemaining;
                    if (!self(grace.content(), child, self)) {
                        return false;
                    }
                    // Grace is time-neutral: elapsedTime does not change.
                }
                graceRunRemaining -= graceEventCount;
            } else if (item.type() == sequence::Tuplet::ContentTypeValue) {
                const auto tuplet = item.get<sequence::Tuplet>();
                if (allowChildren) {
                    SequenceWalkContext child = ctxRef;
                    child.timeRatio = ctxRef.timeRatio * tuplet.ratio();
                    if (!self(tuplet.content(), child, self)) {
                        return false;
                    }
                    // Propagate elapsedTime back to the parent context.
                    ctxRef.elapsedTime = child.elapsedTime;
                } else {
                    // Children skipped: assume well-formed tuplet content.
                    ctxRef.elapsedTime += expectedActualDuration;
                }
            } else if (item.type() == sequence::MultiNoteTremolo::ContentTypeValue) {
                const auto tremolo = item.get<sequence::MultiNoteTremolo>();
                const auto multiple = tremolo.outer().multiple();
                if (allowChildren && multiple > 0) {
                    SequenceWalkContext child = ctxRef;
                    child.timeRatio = mnx::FractionValue(1, multiple) * ctxRef.timeRatio;
                    if (!self(tremolo.content(), child, self)) {
                        return false;
                    }
                    // If the content does not add up to the outer amount, the outer amount wins.
                    // Ultimately, we will have to revisit this if (when) MNX revises tremolos.
                }
                ctxRef.elapsedTime = start + expectedActualDuration;
            } else if (item.type() == sequence::Space::ContentTypeValue) {
                ctxRef.elapsedTime += expectedActualDuration;
            }

            if (hooks.onAfterItem) {
                hooks.onAfterItem(item, start, ctxRef.elapsedTime - start, ctxRef);
            }
        }

        return true;
    };

    return walkImpl(sequence.content(), c, walkImpl);
}

/// @brief Iterate all the events in a sequence content tree in order as they come.
/// @param sequence The sequence to traverse.
/// @param iterator Callback function invoked for each event.
///     The callback must have signature:
///     `bool(sequence::Event event,
///           FractionValue startDuration,
///           FractionValue actualDuration)`.
///     - `event`: the current event in the sequence.
///     - `startDuration`: total elapsed metric time before this event.
///     - `actualDuration`: the event’s real performed duration.
///     - return @c true to continue iterating.
/// @return true if iteration completed without interruption; false if it exited early.
/// @todo Multi-note tremolos are currently treated as a span whose outer()
///       value advances time. Inner tremolo notes have zero actual duration until
///       the MNX spec clarifies how their durations should be distributed.
inline bool iterateSequenceEvents(Sequence sequence,
                                  std::function<bool(const sequence::Event& event,
                                                     const FractionValue& startDuration,
                                                     const FractionValue& actualDuration)> iterator)
{
    SequenceWalkHooks hooks;
    hooks.onEvent = [&](const sequence::Event& event,
                        const FractionValue& startDuration,
                        const FractionValue& actualDuration,
                        SequenceWalkContext&) -> bool
    {
        // Preserve the public callback signature: pass Event by value.
        return iterator(event, startDuration, actualDuration);
    };

    return walkSequenceContent(sequence, hooks);
}

} // namespace mnx::util
