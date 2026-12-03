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

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>

#include "../BaseTypes.h"
#include "../Global.h"
#include "../Layout.h"
#include "../Part.h"
#include "../Score.h"
#include "../Sequence.h"

namespace mnx::util {

class StateIndex;

namespace detail {
#ifndef DOXYGEN_SHOULD_IGNORE_THIS

template <typename T>
struct JsonSchemaTypeNames
{
    static constexpr std::array<std::string_view, 1> value{ T::JsonSchemaTypeName };
};

template <>
struct JsonSchemaTypeNames<sequence::NoteBase>
{
    static constexpr std::array<std::string_view, 2> value{
        sequence::Note::JsonSchemaTypeName,
        sequence::KitNote::JsonSchemaTypeName
    };
};

template <>
struct JsonSchemaTypeNames<sequence::SequenceContentObject>
{
    static constexpr std::array<std::string_view, 5> value{
        sequence::Event::JsonSchemaTypeName,
        sequence::Grace::JsonSchemaTypeName,
        sequence::Tuplet::JsonSchemaTypeName,
        sequence::Space::JsonSchemaTypeName,
        sequence::MultiNoteTremolo::JsonSchemaTypeName
    };
};

template <>
struct JsonSchemaTypeNames<layout::LayoutContentObject>
{
    static constexpr std::array<std::string_view, 2> value{
        layout::Staff::JsonSchemaTypeName,
        layout::Group::JsonSchemaTypeName
    };
};

template <>
struct JsonSchemaTypeNames<text::TextContentObject>
{
    static constexpr std::array<std::string_view, 2> value{
        text::Text::JsonSchemaTypeName,
        text::Smufl::JsonSchemaTypeName
    };
};

template <>
struct JsonSchemaTypeNames<part::ArpeggioBase>
{
    static constexpr std::array<std::string_view, 2> value{
        part::Arpeggio::JsonSchemaTypeName,
        part::NonArpeggio::JsonSchemaTypeName
    };
};

template <>
struct JsonSchemaTypeNames<part::DynamicGroupBase>
{
    static constexpr std::array<std::string_view, 4> value{
        part::DynamicImmediate::JsonSchemaTypeName,
        part::DynamicGradual::JsonSchemaTypeName,
        part::DynamicRelative::JsonSchemaTypeName,
        part::DynamicAccent::JsonSchemaTypeName
    };
};

template <typename T>
bool matchesTypeName(std::string_view typeName)
{
    for (const auto name : JsonSchemaTypeNames<T>::value) {
        if (name == typeName) {
            return true;
        }
    }
    return false;
}

template <typename T>
std::string typeNamesExpectationString()
{
    std::ostringstream oss;
    const auto& names = JsonSchemaTypeNames<T>::value;
    const auto count = names.size();
    if (count > 1) {
        oss << "expected one of ";
    } else {
        oss << "expected ";
    }
    for (size_t i = 0; i < count; ++i) {
        if (i > 0) {
            oss << ", ";
        }
        oss << "\"" << names[i] << "\"";
    }
    return oss.str();
}

#endif // DOXYGEN_SHOULD_IGNORE_THIS
} // namespace detail

/// @brief base class for mapping error exceptions
class mapping_error : public std::runtime_error
{
    using runtime_error::runtime_error;
};

/**
 * @class EntityMap
 * @brief Provides type-safe ID-based lookup for elements in an MNX document.
 *
 * Uses the document's ID snapshot for typed lookup via each DOM class's
 * `JsonSchemaTypeName` and for untyped lookup of any ID in the snapshot.
 */
class EntityMap
{
public:
    /// @brief Canonical position value used by EntityMap for measure-relative comparisons and caches.
    struct MappedPosition
    {
        std::string measureId;                  ///< the measure id of the measure
        FractionValue fraction;                 ///< the rhythmic position within the measure
        std::optional<unsigned> graceIndex;     ///< the grace index of the event, if any

        /// @brief Constructor function
        MappedPosition(const std::string& measureId, const FractionValue& fraction,
                       std::optional<unsigned> graceIndex = std::nullopt)
            : measureId(measureId), fraction(fraction), graceIndex(graceIndex)
        {
        }

        /// @brief Constructor function from @ref MeasureRhythmicPosition.
        MappedPosition(const MeasureRhythmicPosition& position)
            : measureId(position.measure()), fraction(position.position().fraction()), graceIndex(position.position().graceIndex())
        {
        }
    };

    /// @brief Cached metric timing, independent of consumer ottava policies.
    /// Rebuild the entity map after document edits. Times are fractions of a whole note.
    struct EventInfo
    {
        sequence::Event event;               ///< Document-backed event wrapper
        size_t measureIndex;                ///< Global measure index, independent of IDs
        FractionValue elapsedTime;           ///< Elapsed metric time within the measure
        FractionValue actualDuration;        ///< Duration after tuplet and tremolo scaling; zero for grace notes
        std::optional<unsigned> graceIndex;  ///< Canonical grace position

        /// @brief The event's position, for lookups in the document's StateIndex. An event that is not a grace
        /// note is the primary event, grace index 0 (no grace index in a TimelinePosition means its first grace position).
        [[nodiscard]] TimelinePosition position() const { return TimelinePosition{ measureIndex, elapsedTime, graceIndex.value_or(0) }; }
    };

    /// @brief Where an id lives in the document and what kind of object carries it.
    struct IdEntry
    {
        json_pointer location;      ///< location of the object carrying the id
        std::string typeName;       ///< MNX schema `$defs` name of the object, or empty if it could not be classified
    };

    /// @brief Placeholder used in messages for an id whose object type could not be classified.
    static constexpr std::string_view UNKNOWN_TYPE_NAME = "<unknown>";

private:
    /// @brief Adds an id to the mapping. If there is no error handler, it throws @ref mapping_error if there is a duplicate id.
    /// @param id The id to add.
    /// @param location The location of the object that carries the id.
    /// @param typeName The schema `$defs` name of the object, or empty if unknown.
    /// @throws mapping_error if the id is a duplicate and there is no error handler.
    void add(const std::string& id, const json_pointer& location, std::string typeName)
    {
        auto result = m_objectMap.emplace(id, IdEntry{ location, std::move(typeName) });
        if (!result.second) {
            mapping_error err("ID " + formatKeyString(id) + " already exists for type \"" + displayTypeName(result.first->second.typeName)
                + "\" at " + result.first->second.location.to_string());
            if (m_errorHandler) {
                m_errorHandler.value()(err.what(), Object(documentData(), location));
            } else {
                throw err;
            }
        }
    }
    
    /// @brief Map an event's id to its beam
    /// @param eventId The id of the event to map.
    /// @param beam The beam that includes the event.
    void addEventToBeam(const std::string& eventId, const part::Beam& beam)
    {
        auto result = m_eventsInBeams.emplace(eventId, BeamMappingEntry{ MappedLocation{ beam.pointer(), part::Beam::JsonSchemaTypeName }, 0 });
        if (!result.second) {
            mapping_error err("ID " + formatKeyString(eventId) + " already exists in beam "
                + result.first->second.location.location.to_string());
            if (m_errorHandler) {
                m_errorHandler.value()(err.what(), beam);
            } else {
                throw err;
            }
        }
    }

    /// @brief Record (or lower) the beam depth that starts at an event.
    void setEventBeamStartLevel(const std::string& eventId, int level)
    {
        auto it = m_eventsInBeams.find(eventId);
        if (it == m_eventsInBeams.end()) {
            throw std::logic_error("Attempted to assign a beam start level to unmapped event " + eventId);
        }
        if (it->second.startLevel == 0) {
            it->second.startLevel = level;
        } else {
            it->second.startLevel = std::min(it->second.startLevel, level);
        }
    }

    /// @brief Cache the ottava shift for a specific event pointer.
    void setEventOttavaShift(const std::string& eventPointer, int shift)
    {
        m_eventOttavaShift[eventPointer] = shift;
    }

    /// @brief Cache canonical timing for an event pointer.
    /// @details Only the timing is stored. The event wrapper is recreated on lookup, because a stored
    ///          wrapper would own the document data that owns this map.
    void setEventInfo(const EventInfo& info)
    {
        m_eventInfo.insert_or_assign(info.event.pointer().to_string(),
            StoredEventInfo{ info.measureIndex, info.elapsedTime, info.actualDuration, info.graceIndex });
    }

    /// @brief Builds a complete entity map for a document without installing it in the document.
    /// @param document The document to map.
    /// @param ids Snapshot from this document, current for its IDs, locations and types.
    /// @param states State index for this document, current with it. It supplies measure durations.
    /// @param policies Controls construction of supplemental mappings such as ottavas.
    /// @param errorHandler Optional handler for mapping errors. It is kept by the map for later lookups.
    /// @throws mapping_error on duplicate keys when no handler is supplied.
    [[nodiscard]] static std::shared_ptr<EntityMap> build(const Document& document, const DocumentIdIndex& ids,
                                                          const std::shared_ptr<const StateIndex>& states,
                                                          EntityMapPolicies policies,
                                                          const std::optional<ErrorHandler>& errorHandler);

    friend class mnx::Document;
    friend class mnx::validation::SemanticValidator;

public:

    /**
     * @brief Constructs the index for a given document.
     * @param documentData The document's shared data. The map holds it weakly.
     * @param errorHandler A optional callback function for handling errors.
     */
    explicit EntityMap(const DocumentDataPtr& documentData, const std::optional<ErrorHandler>& errorHandler = std::nullopt)
        : m_data(documentData), m_errorHandler(errorHandler) {}
        
    /**
     * @brief Attempts to look up an object by string ID.
     * @tparam T The expected type (e.g., mnx::Part, mnx::Layout, mnx::sequence::Note).
     * @param id The ID to search for.
     * @return An instance of T if the ID has a matching type; std::nullopt if the ID
     *         is missing or has a different or unknown type.
     *
     * @note Lookup failures never invoke the error handler or throw. Document lifetime,
     *       allocation, and wrapper-construction failures may still throw.
     */
    template <typename T>
    std::optional<T> tryGet(const std::string& id) const
    {
        const auto it = m_objectMap.find(id);
        if (it == m_objectMap.end() || !detail::matchesTypeName<T>(it->second.typeName)) {
            return std::nullopt;
        }
        return T(documentData(), it->second.location);
    }

    /**
     * @brief Looks up an object by string ID.
     * @tparam T The expected type (e.g., mnx::Part, mnx::Layout, mnx::sequence::Note).
     * @param id The ID to search for.
     * @param errorLocation The location in the document for error reporting purposes.
     * @return An instance of T if found.
     * @throws mapping_error if the ID is missing or has a different or unknown type.
     */
    template <typename T>
    T get(const std::string& id, const std::optional<Base>& errorLocation = std::nullopt) const
    {
        const auto it = m_objectMap.find(id);
        if (it != m_objectMap.end() && detail::matchesTypeName<T>(it->second.typeName)) {
            return T(documentData(), it->second.location);
        }
        mapping_error err(it == m_objectMap.end()
            ? "ID " + formatKeyString(id) + " not found in ID mapping"
            : "ID " + formatKeyString(id) + " has " + (it->second.typeName.empty() ? "unknown type" : "type \"" + it->second.typeName + "\"")
                + ", but " + detail::typeNamesExpectationString<T>() + ".");
        if (m_errorHandler) {
            m_errorHandler.value()(err.what(), errorLocation.value_or(Document(documentData())));
        }
        throw err;
    }

    /// @brief Returns the array index of an object identified by ID.
    ///
    /// Looks up an object of type @p T by its ID and returns the index of that
    /// object within its owning array. This is equivalent to calling #get<T>()
    /// followed by #ArrayElementObject::calcArrayIndex().
    ///
    /// @tparam T The expected object type. Must derive from ArrayElementObject.
    /// @param id The ID of the object to locate.
    /// @param errorLocation Optional document location used for error reporting.
    /// @return The zero-based array index of the object.
    /// @throws mapping_error if the ID is not found or does not refer to an object of type @p T.
    template <typename T>
    size_t getIndexOf(const std::string& id, const std::optional<Base>& errorLocation = std::nullopt) const
    {
        static_assert(std::is_base_of_v<ArrayElementObject, T>,
                    "getIndexOf<T> requires T to derive from ArrayElementObject");

        auto v = get<T>(id, errorLocation);
        return v.calcArrayIndex();
    }


    /// @brief Returns whether the specified ID exists in the mapping with type @p T.
    template <typename T>
    bool exists(const std::string& id) const
    {
        const auto it = m_objectMap.find(id);
        if (it == m_objectMap.end()) {
            return false;
        }
        return detail::matchesTypeName<T>(it->second.typeName);
    }

    /// @brief Looks up an id without regard to type.
    /// @param id The id to search for.
    /// @return The entry if the id exists in the document; std::nullopt otherwise.
    [[nodiscard]] std::optional<IdEntry> tryFind(const std::string& id) const
    {
        const auto it = m_objectMap.find(id);
        if (it == m_objectMap.end()) {
            return std::nullopt;
        }
        return it->second;
    }

    /// @brief Returns the number of ids in the mapping.
    [[nodiscard]] size_t idCount() const { return m_objectMap.size(); }

    /// @brief Calls @p callback for every id in the mapping (in no particular order).
    /// @param callback A callable accepting `(const std::string& id, const IdEntry& entry)`.
    template <typename F>
    void forEachId(F&& callback) const
    {
        for (const auto& [id, entry] : m_objectMap) {
            callback(id, entry);
        }
    }

    /// @brief Get the beam for an event, if it is mapped.
    /// @param event The event to search for.
    /// @return The beam or std::nullopt if not found.
    std::optional<part::Beam> tryGetBeam(const sequence::Event& event) const
    {
        if (const auto& eventId = event.id()) {
            const auto it = m_eventsInBeams.find(eventId.value());
            if (it != m_eventsInBeams.end()) {
                MNX_ASSERT_IF(it->second.location.typeName != part::Beam::JsonSchemaTypeName) {
                    mapping_error err(
                        "The beam mapping for eventId " + formatKeyString(eventId.value())
                        + " was mapped to an object of type \"" + std::string(it->second.location.typeName) + "\"."
                    );
                    if (m_errorHandler) {
                        m_errorHandler.value()(err.what(), event);
                    }
                    throw err;
                }
                return part::Beam(documentData(), it->second.location.location);
            }
        }
        return std::nullopt;
    }

    /// @brief Return the secondary beam depth that starts at an event ID, if any.
    [[nodiscard]] std::optional<int> tryGetBeamStartLevel(const std::string& eventId) const
    {
        const auto it = m_eventsInBeams.find(eventId);
        if (it == m_eventsInBeams.end()) {
            return std::nullopt;
        }
        return it->second.startLevel;
    }

    /// @brief Return the beam start level for an event ID or 0 if none.
    [[nodiscard]] int getBeamStartLevel(const std::string& eventId) const
    {
        if (const auto level = tryGetBeamStartLevel(eventId)) {
            return *level;
        }
        return 0;
    }

    /// @brief Clears all mapped items.
    void clear()
    {
        m_objectMap.clear();
        m_eventsInBeams.clear();
        m_eventInfo.clear();
        m_eventOttavaShift.clear();
        m_lyricLineOrder.clear();
    }

    /// @brief Retrieve the ottava shift for an event (if known).
    [[nodiscard]] std::optional<int> tryGetOttavaShift(const sequence::Event& event) const
    {
        const auto it = m_eventOttavaShift.find(event.pointer().to_string());
        if (it == m_eventOttavaShift.end()) {
            return std::nullopt;
        }
        return -it->second;
    }

    /// @brief Retrieve the ottava shift for an event. Returns 0 if not cached.
    [[nodiscard]] int getOttavaShift(const sequence::Event& event) const
    {
        if (auto shift = tryGetOttavaShift(event)) {
            return shift.value();
        }
        return 0;
    }

    /// @brief Retrieve canonical timing for an event in this document, including events without IDs.
    [[nodiscard]] std::optional<EventInfo> tryGetEventInfo(const sequence::Event& event) const
    {
        const auto it = m_eventInfo.find(event.pointer().to_string());
        if (it == m_eventInfo.end()) {
            return std::nullopt;
        }
        return EventInfo{ sequence::Event(documentData(), event.pointer()), it->second.measureIndex,
                          it->second.elapsedTime, it->second.actualDuration, it->second.graceIndex };
    }

    /// @brief Retrieve canonical timing by ID; returns std::nullopt for missing or incorrect ID types.
    [[nodiscard]] std::optional<EventInfo> tryGetEventInfo(const std::string& id) const
    {
        if (auto event = tryGet<sequence::Event>(id)) {
            return tryGetEventInfo(*event);
        }
        return std::nullopt;
    }

    /// @brief Retrieve canonical timing or throw if the event is not cached.
    [[nodiscard]] EventInfo getEventInfo(const sequence::Event& event) const
    {
        if (auto info = tryGetEventInfo(event)) {
            return *info;
        }
        throw std::logic_error("No timing cached for event at " + event.pointer().to_string());
    }

    /// @brief Retrieve canonical timing by ID; throws on missing or incorrect IDs.
    [[nodiscard]] EventInfo getEventInfo(const std::string& id) const
    {
        return getEventInfo(get<sequence::Event>(id));
    }

    /// @brief Compare canonical event onsets, including grace order, without requiring measure IDs.
    [[nodiscard]] int compareEventPositions(const EventInfo& lhs, const EventInfo& rhs) const
    {
        if (lhs.measureIndex != rhs.measureIndex) {
            return lhs.measureIndex < rhs.measureIndex ? -1 : 1;
        }
        RhythmicPosition left(lhs.elapsedTime);
        RhythmicPosition right(rhs.elapsedTime);
        if (lhs.graceIndex) {
            left.set_graceIndex(*lhs.graceIndex);
        }
        if (rhs.graceIndex) {
            right.set_graceIndex(*rhs.graceIndex);
        }
        return RhythmicPosition::compare(left, right);
    }

    /// @brief Retrieve the canonical mapped position for an event (if known).
    [[nodiscard]] std::optional<MappedPosition> tryGetEventPosition(const sequence::Event& event) const
    {
        if (auto info = tryGetEventInfo(event)) {
            const auto measure = event.getEnclosingElement<part::Measure>()->getGlobalMeasure();
            return MappedPosition(measure.id_or(""), info->elapsedTime, info->graceIndex);
        }
        return std::nullopt;
    }

    /// @brief Retrieve the cached mapped position for an event.
    [[nodiscard]] MappedPosition getEventPosition(const sequence::Event& event) const
    {
        if (auto position = tryGetEventPosition(event)) {
            return *std::move(position);
        }
        throw std::logic_error("No mapped position cached for event at " + event.pointer().to_string());
    }

    /// @brief Compare two mapped positions using global measure order and grace-note targeting.
    /// @details The inputs may be native MappedPosition values or regular document-backed
    ///          MeasureRhythmicPosition objects converted implicitly to MappedPosition,
    ///          provided their `measureId` values refer to global measure IDs already present
    ///          in this EntityMap.
    /// @param lhs The left-hand position to compare.
    /// @param rhs The right-hand position to compare.
    /// @param rhsIncludesTrailingGrace When true, a right-hand position with
    ///        `graceIndex == 0` is treated as also including trailing grace notes
    ///        at the same fractional position, so those grace positions compare
    ///        equal to @p rhs rather than later than it.
    /// @return -1 if @p lhs is earlier, 1 if later, or 0 if equivalent for the requested policy.
    [[nodiscard]] int comparePositions(const MappedPosition& lhs,
                                       const MappedPosition& rhs,
                                       bool rhsIncludesTrailingGrace = false) const;

    /// @brief Retrieve the lyric line order.
    [[nodiscard]] const std::vector<std::string>& getLyricLineOrder() const
    { return m_lyricLineOrder; }

private:
    std::weak_ptr<DocumentData> m_data;
    std::optional<ErrorHandler> m_errorHandler;

    DocumentDataPtr documentData() const
    {
        DocumentDataPtr result = m_data.lock();
        MNX_ASSERT_IF(!result) {
            throw std::runtime_error("ID mapping is invalid because the document was destroyed.");
        }
        return result;
    }

    using MappedLocation = struct
    {
        json_pointer location;          ///< location of instance in JSON
        std::string_view typeName;      ///< schema name of type for this instance
    };
    std::unordered_map<std::string, IdEntry> m_objectMap;
    struct BeamMappingEntry
    {
        MappedLocation location;
        int startLevel{0};
    };
    std::unordered_map<std::string, BeamMappingEntry> m_eventsInBeams;
    /// @brief EventInfo without the event wrapper (see #setEventInfo).
    struct StoredEventInfo
    {
        size_t measureIndex;
        FractionValue elapsedTime;
        FractionValue actualDuration;
        std::optional<unsigned> graceIndex;
    };
    std::unordered_map<std::string, StoredEventInfo> m_eventInfo;
    std::unordered_map<std::string, int> m_eventOttavaShift;
    std::vector<std::string> m_lyricLineOrder;

    static std::string formatKeyString(const std::string& key) {
        return "\"" + key + "\"";
    }

    static std::string displayTypeName(const std::string& typeName) {
        return typeName.empty() ? std::string(UNKNOWN_TYPE_NAME) : typeName;
    }
};
} // namespace mnx::util

namespace mnx {

template <typename T>
void Document::assignId(T& object, const std::string& id)
{
    static_assert(std::is_base_of_v<Object, T>, "assignId requires an object with the MNX global attributes.");
    if (object.document().documentData() != documentData()) {
        throw std::invalid_argument("assignId requires an object in this document.");
    }
    ensureEntityMap().add(id, object.pointer(), std::string(T::JsonSchemaTypeName)); // throws before the id is set
    root()[object.pointer() / "id"] = id;
}

} // namespace mnx
