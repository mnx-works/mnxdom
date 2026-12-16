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

## Tablature fret spacing and example pitches

Both `string-info.pitch` ("the sounded pitch of this string") and note pitches
are sounding pitches. Semantic validation checks that an explicit `tab.fret`
produces the note's pitch: the open string's pitch plus `fret` semitones should
be enharmonically equal to the note's pitch.

MNX does not specify fret spacing, so this check assumes semitone frets. Some
instruments have other spacing (for example, the Appalachian dulcimer has
diatonic frets), which a document could describe only in vendor (`_x`) data.
A mismatch is therefore reported as a warning, not an error. If MNX adds a way
to specify fret spacing, the check could use it and become an error again.

The upstream `tablature.json` example does not match semitone frets. Its
strings use standard guitar tuning (E4 down to E2), but its notes are an
octave higher than their string and fret produce. For example, a C4 note sits
on string 5 (A2) at fret 3, which sounds C3. The example appears to encode
written guitar pitches rather than sounding pitches. It passes semantic
validation with warnings until upstream corrects it.

## Tablature clefs

MNX has no clef sign for tablature, so a tablature staff has no clef it can
state at its start. Semantic validation requires every staff to start with a
clef, but a part whose string config is in effect at the start of its first
measure may start without one. This is a temporary allowance: once MNX has a
tablature clef, a tablature part should state it like any other clef.
