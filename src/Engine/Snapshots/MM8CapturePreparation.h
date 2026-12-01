#pragma once

#include <memory>

struct Party;

/**
 * Copies an MM8 Party retaining at least its original fifty records and prepares floating coordinates for the
 * integer native save model. All inactive and additional characters' beacon positions are included.
 * Party/beacon positions round halfway away from zero. All three velocity components truncate toward zero.
 * Nonfinite or out-of-signed32 coordinates refuse before any result is published. Live state stays unchanged.
 *
 * This is the port's save-boundary policy, not arithmetic performed by MM8's original integer-memory writer.
 * Other owners, including standing-facet validation against the prepared position and beacon preview resources,
 * still require complete session staging. No fresh backing, RNG, physics, lifecycle cleanup or save admission occurs.
 */
std::unique_ptr<Party> prepareMM8CaptureCoordinates(const Party &source);
