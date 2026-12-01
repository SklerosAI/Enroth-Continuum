#pragma once

struct IndoorLocation_MM8;
struct IndoorDelta_MM8;

/**
 * Checks detached MM8 indoor geometry before reconstruction creates spans or publishes live owners. Validates
 * consumed face/sector/light/outline/door links and reachable BSP trees. Unused backing values remain opaque.
 * Resource-table bindings and actor/sprite/item admission are separate staged-session responsibilities.
 */
void validateMM8IndoorGeometry(const IndoorLocation_MM8 &base, const IndoorDelta_MM8 &delta);
