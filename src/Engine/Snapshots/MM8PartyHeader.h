#pragma once

#include <cstdint>

struct Party;
class MM8PartyRecord;

/** First44 native bytes. Widened values allow checked replacement, with two opaque words kept separately. */
struct MM8PartyHeader {
    uint64_t opaqueFirst = 0;
    int64_t height = 0;
    int64_t defaultHeight = 0;
    int64_t eyeLevel = 0;
    int64_t defaultEyeLevel = 0;
    int64_t radius = 0;
    int64_t yawGranularity = 0;
    int64_t walkSpeed = 0;
    int64_t yawRotationSpeed = 0;
    int64_t jumpStrength = 0;
    uint64_t opaqueLast = 0;

    bool operator==(const MM8PartyHeader &) const = default;
};

MM8PartyHeader readMM8PartyHeader(const MM8PartyRecord &record);
void replaceMM8PartyHeader(const MM8PartyHeader &fields, MM8PartyRecord *record);

/**
 * Detached nine-field projection. Default height/eye have separate runtime owners and never mutate configuration.
 * Signed native fields retain their full width. Physics/resource admission is a separate complete-session gate.
 */
void applyMM8PartyHeader(const MM8PartyRecord &record, Party *party);

/** Captures current and default owners over original backing, retaining both opaque words and every other byte. */
void captureMM8PartyHeader(const Party &party, const MM8PartyRecord &original, MM8PartyRecord *record);
