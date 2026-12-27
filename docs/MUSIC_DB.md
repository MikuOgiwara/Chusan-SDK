# Music database — song metadata

Where song title / artist / level / BPM live, and how to find them on any
build. Derived from the game's own `Music.xml` boost::serialization code
(field names are embedded strings).

## Music record (one per song)

| Field | Offset | Notes |
|---|---|---|
| releaseTagName | +0x00 | version gate |
| disableFlag | +0x34 | bool |
| exType | +0x38 | |
| name | +0x3C | song title |
| sortName | +0x70 | |
| artistName | +0x88 | |
| genreNames | +0xBC | |
| worksName | +0xC8 | |
| labelName | +0xFC | |
| jaketFile | +0x130 | jacket image |
| firstLock / enableUltima / isGiftMusic | +0x148/49/4A | bools |
| releaseDate | +0x14C | |
| priority | +0x150 | |
| cueFileName | +0x154 | audio |
| worldsEndTagName | +0x188 | |
| starDifType | +0x1BC | |
| stageName | +0x1C0 | |
| fumens | +0x1F4 | vector, one record per difficulty |
| dataName | +0x200 | |

## Fumen record (one per difficulty)

| Field | Offset | Type |
|---|---|---|
| type | +0x00 | u8 difficulty |
| enable | +0x01 | bool |
| file | +0x04 | string — chart file path |
| level | +0x1C | int |
| levelDecimal | +0x20 | decimal part ("15.5" = 15 + 5) |
| notesDesigner | +0x24 | string |
| defaultBpm | +0x3C | |

## Finding the record from a musicId

The table is keyed by musicId (not stored in the record itself). On 2.50 the
lookup walks a sorted vector (stride `0x34`, first dword = id) inside the
`Music.xml` load path (VA `0x9433xx` region). Robust discovery on a new
build: locate the serialize() functions via their unique field-name strings
(`jaketFile` for the music record, `notesDesigner` for the fumen record),
then walk xrefs to the table owner. Do not hardcode the table address.

## Pairing with a live selection

Once you have the selected `musicId` and difficulty: table lookup, then the
full metadata. The SDK has no function that gives the song under the cursor.
Note counts and note density are **not** in these records — they come from
the chart file (fumen `file` path) parsed by `projFumen::*`.
