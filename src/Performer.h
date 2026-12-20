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

#include <optional>
#include <string>
#include <vector>

#include "BaseTypes.h"
#include "CommonClasses.h"
#include "Part.h"

namespace mnx {

/**
 * @namespace mnx::performer
 * @brief classes related to the root performers array
 */
namespace performer {

/**
 * @class InstrumentChange
 * @brief Marks the point at which a performer starts playing one of its parts.
 *
 * Any visible text for the change, such as "To Piccolo", is ordinary part measure text.
 */
class InstrumentChange : public ArrayElementObject
{
public:
    /// @brief initializer class for #InstrumentChange
    struct Required
    {
        std::string partId;                         ///< the id of the part that becomes active
        MeasureRhythmicPosition::Required location; ///< the position where the change takes effect
    };

    /// @brief Constructor for existing instrument changes
    InstrumentChange(const DocumentDataPtr& root, json_pointer pointer)
        : ArrayElementObject(root, pointer)
    {
    }

    /// @brief Creates a new InstrumentChange class as a child of a JSON element
    /// @param parent The parent class instance
    /// @param key The JSON key to use for embedding in parent.
    /// @param partId The id of the part that becomes active
    /// @param location The position where the change takes effect
    InstrumentChange(Base& parent, std::string_view key, const std::string& partId, const MeasureRhythmicPosition::Required& location)
        : ArrayElementObject(parent, key)
    {
        set_part(partId);
        create_location(location.measureId, location.position);
    }

    /// @brief Implicit conversion back to Required.
    operator Required() const { return { part(), location() }; }

    /// @brief Create a Required instance for #InstrumentChange.
    static Required make(const std::string& partId, const MeasureRhythmicPosition::Required& location)
    { return { partId, location }; }

    MNX_REQUIRED_CHILD(MeasureRhythmicPosition, location,
        (const std::string&, measureId), (const FractionValue&, position)); ///< The position at which the change takes effect.
    MNX_REQUIRED_PROPERTY(std::string, part);       ///< The id of the part that becomes active. It must be one of the performer's parts.

    inline static constexpr std::string_view JsonSchemaTypeName = "instrument-change";     ///< required for mapping
};

} // namespace performer

/**
 * @class Performer
 * @brief Lists several parts played by one person, such as a flutist doubling piccolo.
 *
 * If `instrumentChanges` is present, the performer plays one part at a time: only the active part has content other
 * than rests, clefs, staff configs and string configs. Otherwise the parts may sound at the same time.
 */
class Performer : public ArrayElementObject
{
public:
    /// @brief Constructor for existing performers
    Performer(const DocumentDataPtr& root, json_pointer pointer)
        : ArrayElementObject(root, pointer)
    {
    }

    /// @brief Creates a new Performer class as a child of a JSON element
    /// @details The parts array is created empty. Add at least two part ids before schema validation.
    /// @param parent The parent class instance
    /// @param key The JSON key to use for embedding in parent.
    Performer(Base& parent, std::string_view key)
        : ArrayElementObject(parent, key)
    {
        create_parts();
    }

    /// @brief Which part is active, and where the performer switches parts, in order (at least two if present).
    ///
    /// The first change is at the beginning of the piece and gives the starting part. A part may become active more than once.
    MNX_OPTIONAL_CHILD(Array<performer::InstrumentChange>, instrumentChanges);
    MNX_OPTIONAL_PROPERTY(std::string, name);               ///< The performer's name, such as "Flute 2 / Piccolo".
    /// @brief The ids of the parts this performer plays, in any order (at least two).
    ///
    /// A part may belong to several performers, unless one of them has `instrumentChanges`.
    MNX_REQUIRED_CHILD(UniqueArray<std::string>, parts);
    MNX_OPTIONAL_PROPERTY(std::string, shortName);          ///< The performer's abbreviated name, such as "Perc. 1".

    inline static constexpr std::string_view JsonSchemaTypeName = "performer";     ///< required for mapping
};

/// @brief The part that a performer plays from: either a single MNX part or all the parts of a performer whose parts
/// share the same staves.
///
/// A performer's parts can share staves only if the performer specifies `instrumentChanges`, which guarantees that the
/// parts are played one at a time. Most performer parts are a single part with no mnx::Performer.
///
/// This is not an MNX object. It is calculated by Document::calcPerformerParts.
struct PerformerPart
{
    std::vector<Part> parts;            ///< The parts, never empty, in no particular order.
    /// @brief The index in #parts of the part that determines the number of staves, the place in score order, and the
    /// label if the performer has none. No other part may have more staves.
    size_t referencePartIndex{};
    std::optional<Performer> performer; ///< The performer whose parts these are, if they were combined.

    /// @brief Returns the part at #referencePartIndex.
    [[nodiscard]] const Part& referencePart() const { return parts.at(referencePartIndex); }
};

} // namespace mnx
