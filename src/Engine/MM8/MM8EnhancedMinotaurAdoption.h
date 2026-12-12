#pragma once

#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/Objects/ItemEnums.h"

struct Party;
class PartyCharacters;
class MM8InventoryContext;
struct MM8SessionResources;

namespace mm8 {

/** Built-in class policy, independent of native/registered body appearance. Other registered forms remain independent. */
bool enhancedMinotaurAllowsItemType(const ClassFormIdentity &identity, ItemType type) noexcept;

/** Read-only check over every retained equipped owner, including inactive and additional bodies. */
void validateEnhancedMinotaurEquipment(const Party &party, const MM8InventoryContext &items);

/**
 * Complete fallible preflight precedes allocation-free form swaps. Native8/9 adopt the requested default path,
 * existing built-ins retain their exact path, and unrelated registered forms are not converted. Scalar, inventory,
 * spell/skill, membership and instance/definition owners are preserved. Incompatible learned magic/equipment refuses.
 */
void adoptEnhancedMinotaurRoster(PartyCharacters *characters, const ClassFormCatalog &forms,
    const MM8InventoryContext &items, EnhancedMinotaurPath path);
void adoptEnhancedMinotaurRoster(PartyCharacters *characters, const MM8SessionResources &resources);
void adoptEnhancedMinotaurs(Party *party, const ClassFormCatalog &forms, const MM8InventoryContext &items, EnhancedMinotaurPath path);

/** The immutable resource selection supplies the option/default path. No live setting/global lookup during staging. */
void adoptEnhancedMinotaurs(Party *party, const MM8SessionResources &resources);

} // namespace mm8
