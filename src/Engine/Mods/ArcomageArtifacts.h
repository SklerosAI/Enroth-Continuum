#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "Engine/GameTitle.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/ItemEnums.h"

class Character;
struct Chest_MM7;
struct ItemTable;

namespace arcomage {

inline constexpr std::string_view magisterIdentity = "enroth.arcomage.magister";
inline constexpr std::string_view warlordIdentity = "enroth.arcomage.warlord";
inline constexpr std::string_view magisterIcon = "images/arcomage-magister.png";
inline constexpr std::string_view warlordIcon = "images/arcomage-warlord.png";

inline constexpr std::string_view architectIdentity = "enroth.arcomage.architect";
inline constexpr std::string_view architectIcon = "images/arcomage-architect.png";

bool isMagisterRing(GameTitle title, ItemId item);
bool isWarlordRing(GameTitle title, ItemId item);
bool isChampionshipRing(GameTitle title, ItemId item);
bool isArchitectRing(GameTitle title, ItemId item);
bool wearsArchitectRing(const Character &character);
bool isUtilitySkill(Skill skill);
/**
 * Installs the three championship rings in their reserved item rows. Does not implement character transfers.
 *
 * @param table                         Item table loaded from the game's data.
 * @param title                         Game the table belongs to, which picks the reserved rows.
 * @throws Exception                    If a reserved row holds anything but the empty row the game ships there.
 */
void initializeArtifacts(ItemTable *table, GameTitle title);
/** Temporary equipment projection. Trained skills and normal class caps are never changed. */
CombinedSkillValue applySkillEffects(const Character &character, Skill skill, CombinedSkillValue natural);
/** Adds the ring to the original championship chest after Gina's hand-in, without replacing any contents. */
void prepareArchitectReward(int chestId);

/** A claimed Architect's Ring in its Erathia reward chest. */
struct StoredArchitectRing {
    int chestId = -1;
    Item ring;
};

/**
 * Finds a claimed Architect's Ring that the party put back into its reward chest. A timed refill of Erathia rebuilds
 * the chests from the shipped map, which has no ring.
 *
 * @param chests                        Erathia's chests before the refill.
 * @return                              The ring and its chest, or `std::nullopt`.
 */
std::optional<StoredArchitectRing> storedArchitectRing(std::span<const Chest_MM7> chests);

/**
 * Puts a ring found by `storedArchitectRing` into the refilled chest, on its grid or else on a later page.
 *
 * @param stored                        The ring and its chest.
 */
void restoreStoredArchitectRing(const StoredArchitectRing &stored);

} // namespace arcomage
