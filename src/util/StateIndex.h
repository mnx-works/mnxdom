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
#pragma once

#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

#include "../BaseTypes.h"
#include "../CommonClasses.h"
#include "../Global.h"
#include "../Part.h"

namespace mnx {
class Document;
} // namespace mnx

namespace mnx::util {

/**
 * @brief An index of the state that stays in effect until it changes: time, key, clef, staff config and string config.
 *
 * Each kind of state has its own ordered map of changes: one for time, one for key, one per staff for clefs and
 * staff configs, and one per part for string configs. A map holds only the changes, keyed by position. The value
 * in effect at a position is the last change at or before it; before the first change (or in an empty map) there
 * is none. When two changes have the same position, the one later in its JSON array wins.
 *
 * The index is a snapshot: rebuild it after structural edits. It uses global measure and part indices, so it needs
 * no ids. It stores JSON locations, not DOM wrappers, and builds values on demand from the document's shared data,
 * which it holds weakly.
 *
 * Staff numbers outside a part's staves and part measures past the last global measure are ignored, and
 * positions past the end of a measure are still indexed. Semantic validation reports these problems.
 */
class StateIndex
{
public:
    using Changes = std::map<TimelinePosition, json_pointer>; ///< changes of one kind of state: position -> location of the value

    /// @brief Builds the index for a document in one walk of its measures. The index is not installed in the document.
    /// @see Document::buildStateIndex to build and install it.
    [[nodiscard]] static std::shared_ptr<StateIndex> build(const Document& document);

    /// @brief Returns the number of global measures the index covers.
    [[nodiscard]] size_t measureCount() const { return m_measureCount; }

    /// @brief Returns the time signature in effect in a measure, if any.
    [[nodiscard]] std::optional<TimeSignature> timeAt(size_t measureIndex) const
    { return valueAt<TimeSignature>(m_times, TimelinePosition::measureStart(measureIndex)); }

    /// @brief Returns the key signature in effect in a measure, if any.
    [[nodiscard]] std::optional<KeySignature> keyAt(size_t measureIndex) const
    { return valueAt<KeySignature>(m_keys, TimelinePosition::measureStart(measureIndex)); }

    /// @brief Returns the clef in effect on a staff, if any.
    [[nodiscard]] std::optional<part::Clef> clefAt(size_t partIndex, int staff, const TimelinePosition& position) const
    { return valueAt<part::Clef>(clefChanges(partIndex, staff), position); }

    /// @brief Returns the staff config in effect on a staff, if any.
    [[nodiscard]] std::optional<StaffConfig> staffConfigAt(size_t partIndex, int staff, const TimelinePosition& position) const
    { return valueAt<StaffConfig>(staffConfigChanges(partIndex, staff), position); }

    /// @brief Returns the string config (tuning) in effect in a part, if any.
    [[nodiscard]] std::optional<part::StringConfig> stringConfigAt(size_t partIndex, const TimelinePosition& position) const
    { return valueAt<part::StringConfig>(stringConfigChanges(partIndex), position); }

    /// @brief Returns the duration of a measure: its time signature, or 1/1 (4/4) if there is none.
    [[nodiscard]] FractionValue calcMeasureDuration(size_t measureIndex) const
    {
        const auto time = timeAt(measureIndex);
        return time ? static_cast<FractionValue>(time.value()) : FractionValue(1, 1);
    }

    /// @brief Returns the fields of the key in effect in a measure, or a key with no accidentals if there is none.
    [[nodiscard]] KeySignature::Required calcKeyFields(size_t measureIndex) const
    {
        const auto key = keyAt(measureIndex);
        return key ? KeySignature::Required(key.value()) : KeySignature::make(0);
    }

    /// @brief The time signature changes.
    [[nodiscard]] const Changes& timeChanges() const { return m_times; }

    /// @brief The key signature changes.
    [[nodiscard]] const Changes& keyChanges() const { return m_keys; }

    /// @brief The clef changes of a staff (empty if the part or staff is out of range).
    [[nodiscard]] const Changes& clefChanges(size_t partIndex, int staff) const
    { return staffChanges(&PartChanges::clefs, partIndex, staff); }

    /// @brief The staff config changes of a staff (empty if the part or staff is out of range).
    [[nodiscard]] const Changes& staffConfigChanges(size_t partIndex, int staff) const
    { return staffChanges(&PartChanges::staffConfigs, partIndex, staff); }

    /// @brief The string config changes of a part (empty if the part is out of range).
    [[nodiscard]] const Changes& stringConfigChanges(size_t partIndex) const
    { return partIndex < m_parts.size() ? m_parts[partIndex].stringConfigs : none(); }

private:
    /// @brief Creates an empty index for a document. Only #build creates indices, so every index is built.
    explicit StateIndex(const DocumentDataPtr& documentData) : m_data(documentData) {}

    struct PartChanges
    {
        std::vector<Changes> clefs;         ///< [staff - 1]
        std::vector<Changes> staffConfigs;  ///< [staff - 1]
        Changes stringConfigs;
    };

    [[nodiscard]] static const Changes& none()
    {
        static const Changes result;
        return result;
    }

    [[nodiscard]] const Changes& staffChanges(std::vector<Changes> PartChanges::* kind, size_t partIndex, int staff) const
    {
        if (partIndex >= m_parts.size() || staff < 1) {
            return none();
        }
        const auto& staves = m_parts[partIndex].*kind;
        return static_cast<size_t>(staff) <= staves.size() ? staves[static_cast<size_t>(staff - 1)] : none();
    }

    template <typename T>
    [[nodiscard]] std::optional<T> valueAt(const Changes& changes, const TimelinePosition& position) const
    {
        const auto it = changes.upper_bound(position);
        if (it == changes.begin()) {
            return std::nullopt;
        }
        return T(documentData(), std::prev(it)->second);
    }

    [[nodiscard]] DocumentDataPtr documentData() const
    {
        DocumentDataPtr result = m_data.lock();
        MNX_ASSERT_IF(!result) {
            throw std::runtime_error("State index is invalid because the document was destroyed.");
        }
        return result;
    }

    std::weak_ptr<DocumentData> m_data;
    size_t m_measureCount{};
    Changes m_times;
    Changes m_keys;
    std::vector<PartChanges> m_parts;
};

} // namespace mnx::util
