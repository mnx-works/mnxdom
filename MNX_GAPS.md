# MNX/mnxdom Gaps

This document records known gaps between the MNX specification and the
mnxdom API. It is intentionally limited to items that require either an API
design decision or clarification from the MNX community.

## Defaults for default children

`MNX_OPTIONAL_PROPERTY_WITH_DEFAULT` expresses defaults for scalar and enum
properties while preserving omission in serialized JSON. The current macro
system has no corresponding mechanism for an optional child object whose
default is itself a child value.

For example, `Tempo::location` is an optional `RhythmicPosition` child, but
MNX specifies that an omitted location means position zero. `mnxdom` cannot
represent that effective child default with the existing property macro
without deciding how a default wrapper for a child that is absent from the
JSON should behave. Until that API design is settled, callers must interpret
an absent default child according to the MNX specification.

## Legacy validator support for Draft 2020-12

The default json-schema-cpp backend enforces the vendored MNX schema's
`unevaluatedProperties` rules and the notehead custom-shape/glyph dependency.
Builds using `MNXDOM_USE_LEGACY_SCHEMA_VALIDATOR` use the Draft 7 validator. It
ignores `unevaluatedProperties` and `dependentSchemas`, so a stray property or a
custom notehead shape without a glyph can pass schema validation in those
builds.

## Strum arrows

MNX has no marking for a strum arrow, the straight up or down arrow drawn
beside a chord to show which way to strum it. The `arpeggio` object is not a
substitute: it draws a wavy line, and its `direction` is the order in which the
pitches sound, while conventions differ on which way a strum arrow points for a
downstroke. MusicXML writes these as `<technical><arrow>`. MNX needs a strum or
arrow marking, with the direction the arrow points, before `mnxdom` can expose
one.

## Tablature string configurations

MNX schema version 63 adds `part-measure.stringConfigs`, an array of
`positioned-string-config` objects whose `config.pitches` is an array of bare
`pitch` objects. `mnxdom` does not model `stringConfigs` yet. The data is
preserved in the JSON and passes schema validation, but there are no accessors.

The obstacle is `pitch` itself. Everywhere else, `sequence::Pitch` is a single
child (`note.pitch`), so it derives from `Object`. Using it as an array element
requires `ArrayElementObject` helpers such as `calcArrayIndex()`, which are not
meaningful for `note.pitch`. A second C++ class for the same schema type would
break the entity map's type checks, which resolve IDs by schema type name.

A possible upstream change is to wrap each string in its own object, for
example `strings: [{"pitch": {...}}]`. That would give each array element a
dedicated schema type and leave room for per-string data.

`note.tab` is modeled (`sequence::NoteTablature`), but semantic validation that
depends on the active string config is deferred until string configs are
modeled. That validation covers a note with `tab` requiring an active config,
`tab.string` not exceeding the number of strings, and `fret` agreeing with the
note's pitch.

The specification also does not say whether string-config pitches are written
or sounding. The upstream `tablature.json` example implies sounding pitch: the
lowest string is E2, and a note written as C4 is placed on string 5 (A2) at
fret 3, which sounds C3, yet the part has no octave transposition.
