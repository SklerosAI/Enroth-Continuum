#pragma once

#include <array>
#include <string>
#include <vector>

#include "MM8CharacterBeacons.h"
#include "MM8SaveEnvelope.h"

class MM8PartyRecord;
class PartyCharacters;

/** Original zero-based roster/slot filename. Native bounds do not allocate or encode future custom identities. */
std::string mm8NativeBeaconImageName(int nativeRosterIndex, int slot);

/**
 * Captures present native beacons' current CPU pixels as PCX resources, without renderer calls or party mutation.
 * PCX stores opaque RGB, following the existing native preview encoding. Missing/wrong-sized previews refuse.
 */
std::vector<MM8SaveEnvelopeFile> captureMM8BeaconResources(const PartyCharacters &characters);

/**
 * Decodes every present native beacon's archive PCX before returning copied stable-identity preview bindings.
 * Retained-PCX lazy image loaders avoid GPU creation during detached staging. Absent previews remain optional
 * unknown archive entries. Missing, malformed or wrong-sized required images refuse before publication.
 */
std::array<MM8BeaconPreviews, 50> decodeMM8BeaconResources(const MM8PartyRecord &party, const MM8SaveEnvelope &envelope);
