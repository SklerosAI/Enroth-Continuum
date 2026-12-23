#include "Engine/Objects/Chest.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Engine/AssetsManager.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Random/Random.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/RefillArtifacts.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Party.h"
#include "Engine/MM6/MM6ArtifactCollection.h"
#include "Engine/MM6/MM6ChestOpenOwnerTransaction.h"
#include "Engine/MM6/MM6ChestReroll.h"
#include "Engine/MM6/MM6ChestSeedAndOwnership.h"
#include "Engine/MM6/MM6ChestTrap.h"
#include "Engine/MM8/MM8ChestRules.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ChestTable.h"

#include "Library/Random/MersenneTwisterRandomEngine.h"

#include "GUI/UI/UIChest.h"
#include "GUI/UI/Houses/MM6Arcomage.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/ItemGrid.h"

#include "Io/Mouse.h"
#include "Io/KeyboardInputHandler.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Logger/Logger.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/Exception.h"

std::vector<Chest> vChests;

namespace {

bool bindMm6Chests(mm6::ChestLiveBinding *binding, MM6IndoorSnapshot *indoorBase) {
    binding->title = GameTitle::MM6;
    binding->levelType = uCurrentlyLoadedLevelType;
    binding->chests = &vChests;
    binding->titleState = &mm6::chestTitleState();
    binding->collectedArtifactFlags = mm6::collectedArtifactExclusion();
    binding->overflow = engine->config->gameplay.FixChestOverflow.value() ? mm6::ChestOverflow::Paged : mm6::ChestOverflow::Hidden;
    binding->questItemsFirst = engine->config->gameplay.FixChestQuestItemsFirst.value();
    if (binding->levelType == LEVEL_OUTDOOR && pOutdoor) {
        binding->deltaBytes = &pOutdoor->mm6DeltaBytes;
    } else if (binding->levelType == LEVEL_INDOOR && pIndoor &&
               pIndoor->doorsData.size() <= std::numeric_limits<std::size_t>::max() / 2) {
        binding->deltaBytes = &pIndoor->mm6DeltaBytes;
        indoorBase->doorDataBytes = pIndoor->doorsData.size() * 2;
        indoorBase->sections.push_back({MM6IndoorSectionKind::DoorSlots, Blob(), 200});
        binding->indoorBase = indoorBase;
    } else {
        return false;
    }
    return true;
}

std::optional<mm6::ChestIconSize> mm6ChestIconSize(int id) {
    if (!pItemTable || id < 1 || id > 580)
        return std::nullopt;
    const auto &iconName = pItemTable->items[static_cast<ItemId>(id)].iconName;
    if (iconName.empty())
        return std::nullopt;
    const auto icon = engine->resources()->icon(iconName);
    if (icon.width() <= 0 || icon.height() <= 0)
        return std::nullopt;
    return mm6::ChestIconSize{icon.width(), icon.height()};
}

/**
 * Sets off an MM6 chest trap. It hurts the party once its sprite runs out its lifetime, see `mm6::explodeChestTrap`.
 *
 * @param sprite                        Trap sprite.
 * @param object                        Decoration or face that the chest was clicked through.
 */
void fireMm6ChestTrap(SpriteId sprite, Pid object) {
    Vec3f objectPos;
    if (object.type() == OBJECT_Decoration) {
        const LevelDecoration &decoration = pLevelDecorations[object.id()];
        objectPos = decoration.vPosition + Vec3f(0, 0, pDecorationTable->decoration(decoration.uDecorationDescID)->uDecorationHeight / 2);
    } else {
        const BBoxf &box = uCurrentlyLoadedLevelType == LEVEL_OUTDOOR ? pOutdoor->face(object).boundingBox : pIndoor->faces[object.id()].boundingBox;
        objectPos = Vec3f(std::floor((box.x1 + box.x2) / 2), std::floor((box.y1 + box.y2) / 2), std::floor((box.z1 + box.z2) / 2));
    }

    const Vec3f toParty = pParty->pos + Vec3f(0, 0, pParty->eyeLevel) - objectPos;
    const float length = toParty.length();
    int yaw = 0;
    int pitch = 0;
    if (length > 1) {
        yaw = TrigLUT.atan2(static_cast<int>(toParty.x), static_cast<int>(toParty.y));
        pitch = TrigLUT.atan2(static_cast<int>(toParty.xy().length()), static_cast<int>(toParty.z));
    }
    const int depth = length < 256 ? static_cast<int>(length) / 4 : 256;
    SpriteObject::dropItemAt(sprite, objectPos + Vec3f::fromPolar(depth, yaw, pitch), 0, 1, false, SPRITE_NO_Z_BUFFER);
    pAudioPlayer->playUISound(SOUND_fireBall);
}

bool openMm6Chest(int chestId, Pid objectPid) {
    mm6::ChestLiveBinding binding;
    MM6IndoorSnapshot indoorBase;
    if (!bindMm6Chests(&binding, &indoorBase))
        return false;

    const Blob dchest = engine->resources()->eventsData("dchest.bin");
    const auto rawTypes = std::span(static_cast<const std::uint8_t *>(dchest.data()), dchest.size());
    const auto layout = mm6::chestTypeLayout(GameTitle::MM6, vChests[chestId].chestTypeId, rawTypes);
    if (!layout)
        return false;
    const auto background = engine->resources()->icon(layout->iconName);
    if (background.width() <= 0 || background.height() <= 0)
        return false;

    mm6::ChestTrapCheck trapCheck;
    trapCheck.activeCharacter = pParty->hasActiveCharacter();
    if (engine->_currentLoadedMapId != MAP_INVALID)
        trapCheck.mapDifficulty = pMapTable->pInfos[engine->_currentLoadedMapId].disarmDifficulty;
    if (trapCheck.activeCharacter)
        trapCheck.disarmScore = mm6::chestDisarmScore(pParty->activeCharacter());
    trapCheck.clickedObject = objectPid.type() == OBJECT_Decoration || objectPid.type() == OBJECT_Face;
    std::optional<mm6::DeferredChestLoot> deferredLoot;
    const bool hasMarkers = std::ranges::any_of(vChests[chestId].inventory.entries(), [](auto entry) { return isRandomItem(entry->itemId); });
    if (hasMarkers) {
        if (!trapCheck.activeCharacter)
            return false;
        const auto owned = mm6::scanPartyOwnedChestArtifacts(GameTitle::MM6, *pParty);
        if (!owned)
            return false;
        deferredLoot = mm6::DeferredChestLoot{pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel, *owned};
    }
    auto staged = mm6::stageChestOpenOwner(binding, chestId, rawTypes, mm6ChestIconSize,
                                           mm6::ChestInteractionAction::OpenOnly, {}, trapCheck, 0, 0, {}, {}, {}, deferredLoot);
    if (!staged)
        return false;

    // Construct the GUI before changing chest, sidecar or RNG owners. Its
    // constructor can allocate; the remaining owner publication cannot throw.
    std::unique_ptr<GUIWindow_Chest> chestWindow;
    if (pParty->hasActiveCharacter() && !staged->trapFired)
        chestWindow = std::make_unique<GUIWindow_Chest>(chestId);
    binding.chests->swap(staged->chests);
    binding.deltaBytes->swap(staged->deltaBytes);
    binding.titleState->lcgState = staged->nextLcgState;
    binding.titleState->generatedArtifactFlags = staged->generatedArtifactFlags;
    if (staged->trapFired) {
        fireMm6ChestTrap(static_cast<SpriteId>(staged->trap->spriteId), objectPid);
        pParty->setDelayedReaction(SPEECH_TRAP_EXPLODED, pParty->activeCharacterIndex());
        return false;
    }
    if (!chestWindow)
        return false;
    pGUIWindow_CurrentChest = std::move(chestWindow);
    keyboardInputHandler->consumeInteractionKeyPress();
    pAudioPlayer->playUISound(INTERFACE_SOUND_OPEN_CHEST);
    if (staged->trap && staged->trap->disarmed)
        pParty->activeCharacter().playReaction(SPEECH_TRAP_DISARMED);
    OpenedTelekinesis = false;
    return true;
}

bool takeMm6ChestItem(int chestId, Pointi mousePos, std::optional<int> requestedPage = std::nullopt) {
    mm6::ChestLiveBinding binding;
    MM6IndoorSnapshot indoorBase;
    if (pParty->pPickedItem.itemId != ITEM_NULL || !bindMm6Chests(&binding, &indoorBase))
        return false;
    const Blob dchest = engine->resources()->eventsData("dchest.bin");
    const auto rawTypes = std::span(static_cast<const std::uint8_t *>(dchest.data()), dchest.size());
    const auto layout = mm6::chestTypeLayout(GameTitle::MM6, vChests[chestId].chestTypeId, rawTypes);
    if (!layout)
        return false;
    const Pointi inGrid = mousePos - Pointi(layout->offsetX, layout->offsetY);
    if (inGrid.x < 0 || inGrid.y < 0)
        return false;
    const Pointi gridPoint = inGrid / 32;
    const int page = requestedPage.value_or(pGUIWindow_CurrentChest->page());
    const InventoryEntry source = mm6::chestPageEntry(vChests[chestId], page, gridPoint);
    Pointi anchor = gridPoint;
    if (source) {
        if (page == 0) {
            anchor = source.geometry().topLeft();
        } else {
            for (const mm6::ChestPageItem &item : vChests[chestId].mm6Pages)
                if (item.page == page && item.slot == source.index())
                    anchor = {item.cell % 9, item.cell / 9};
        }
    }
    std::optional<FoundGold> found;
    if (InventoryEntry entry = mm6::chestPageEntry(vChests[chestId], page, gridPoint); entry && entry->isGold())
        found = pParty->foundGold(entry->goldAmount, GOLD_RECEIVE_SHARE);
    auto staged = mm6::stageChestOpenOwner(binding, chestId, rawTypes, mm6ChestIconSize, mm6::ChestInteractionAction::TakeGridItem,
                                           gridPoint, std::nullopt, page, pParty->GetGold(),
                                           found ? std::optional(found->gold - found->hirelingShare) : std::nullopt);
    if (!staged)
        return false;

    binding.chests->swap(staged->chests);
    binding.deltaBytes->swap(staged->deltaBytes);
    mm6::chestRerollLayouts().erase({pMapTable->pInfos[engine->_currentLoadedMapId].fileName, chestId});
    if (found) {
        pParty->SetGold(staged->partyGold);
        engine->_statusBar->setEvent(found->status);
        return true;
    }

    Pointi offset = inGrid - anchor * 32;
    GraphicsImage *icon = assets->getIcon(staged->heldItem.GetIconName());
    offset -= Pointi(itemOffset(icon->width()), itemOffset(icon->height()));
    pParty->setHoldingItem(staged->heldItem, -offset);
    return true;
}

void grabMm6ChestItems(bool all) {
    if (pParty->pPickedItem.itemId != ITEM_NULL || !pParty->hasActiveCharacter())
        return;
    const int chestId = pGUIWindow_CurrentChest->chestId();
    int taken = 0;
    for (int attempt = 0; attempt < 140; ++attempt) {
        const Chest &chest = vChests[chestId];
        int page = pGUIWindow_CurrentChest->page();
        std::optional<Pointi> cell;
        for (InventoryConstEntry entry : chest.inventory.entries()) {
            if (entry.zone() == INVENTORY_ZONE_GRID && (all || page == 0)) {
                page = 0;
                cell = entry.geometry().topLeft();
                break;
            }
        }
        if (!cell) {
            for (const mm6::ChestPageItem &item : chest.mm6Pages) {
                if (all || item.page == page) {
                    page = item.page;
                    cell = Pointi(item.cell % 9, item.cell / 9);
                    break;
                }
            }
        }
        if (!cell || !takeMm6ChestItem(chestId, chestTable[chest.chestTypeId].inventoryOffset + *cell * 32 + Pointi(16, 16), page))
            break;
        ++taken;
        if (pParty->pPickedItem.itemId != ITEM_NULL) {
            Character &character = pParty->activeCharacter();
            const auto position = character.inventory.findSpace(pParty->pPickedItem);
            if (!position) {
                character.playReaction(SPEECH_NO_ROOM);
                break; // The item remains on the cursor, as in the shared grab action.
            }
            Item item = pParty->takeHoldingItem();
            character.inventory.add(*position, item);
            pParty->recordArtifactAcquisition(item);
            engine->_statusBar->setEvent(LSTR_YOU_FOUND_AN_ITEM_S, pItemTable->items[item.itemId].unidentifiedName);
        }
        if (!all)
            break;
    }
    if (!taken)
        engine->_statusBar->setEvent(LSTR_NOTHING_HERE);
}

const mm6::ChestRerollLayout *mm6ChestRerollLayout(int chestId) {
    if (!mm6::mods::chestRerollEnabled(engine->gameTitle()) || engine->_currentLoadedMapId == MAP_INVALID)
        return nullptr;
    const auto layout = mm6::chestRerollLayouts().find({pMapTable->pInfos[engine->_currentLoadedMapId].fileName, chestId});
    return layout == mm6::chestRerollLayouts().end() ? nullptr : &layout->second;
}

bool rerollMm6Chest(int chestId) {
    const mm6::ChestRerollLayout *layout = mm6ChestRerollLayout(chestId);
    mm6::ChestLiveBinding binding;
    MM6IndoorSnapshot indoorBase;
    if (!layout || current_screen_type != SCREEN_CHEST || pParty->pPickedItem.itemId != ITEM_NULL ||
        !bindMm6Chests(&binding, &indoorBase))
        return false;
    binding.collectedArtifactFlags = mm6::collectedArtifactExclusion();
    const Blob dchest = engine->resources()->eventsData("dchest.bin");
    const auto owned = mm6::scanPartyOwnedChestArtifacts(GameTitle::MM6, *pParty);
    if (!owned)
        return false;
    auto staged = mm6::stageChestReroll(binding, chestId, *layout, pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel,
                                        *pItemTable, std::span(static_cast<const std::uint8_t *>(dchest.data()), dchest.size()),
                                        mm6ChestIconSize, *owned);
    if (!staged) {
        MM_WARNING("MM6 chest {} doesn't match its loot layout and can't be rerolled", chestId);
        mm6::chestRerollLayouts().erase({pMapTable->pInfos[engine->_currentLoadedMapId].fileName, chestId});
        return false;
    }
    binding.chests->swap(staged->chests);
    binding.deltaBytes->swap(staged->deltaBytes);
    binding.titleState->lcgState = staged->nextLcgState;
    binding.titleState->generatedArtifactFlags = staged->generatedArtifactFlags;
    return true;
}

constexpr uint8_t kRerollMarker = 255;

bool unresolvedChestMarker(InventoryConstEntry entry) {
    return isRandomItem(entry->itemId) && entry->chestRerollSource != kRerollMarker;
}

void generateMarkerLoot(Chest &chest, InventoryEntry marker, ItemTreasureLevel level, uint8_t source) {
    auto place = [&](Item item) {
        if (item.itemId == ITEM_NULL)
            return;
        item.chestRerollSource = source;
        if (marker && source == 0) {
            *marker = item;
            marker = {};
        } else if (source == 0) {
            chest.inventory.stash(item);
        } else {
            chest.inventory.tryStash(item);
        }
    };

    if (level == ITEM_TREASURE_LEVEL_7) {
        Item item;
        if (item.GenerateArtifact())
            place(item);
    } else {
        int itemCount = grng->randomInSegment(1, 5);
        for (int k = 0; k < itemCount; ++k) {
            Item item;
            int choice = grng->random(100);
            if (choice < 20) {
                continue;
            } else if (choice < 60) {
                item.generateGold(level);
            } else {
                pItemTable->generateItem(level, RANDOM_ITEM_ANY, &item);
            }
            place(item);
        }
    }
    if (marker && source == 0)
        chest.inventory.take(marker);
}

void generateMM7ChestItems(Chest &chest, MapTreasureLevel mapLevel) {
    for (InventoryEntry entry : chest.inventory.entries()) {
        if (!unresolvedChestMarker(entry))
            continue;

        const bool reroll = mm7::mods::chestRerollEnabled(GameTitle::MM7);
        if (reroll) {
            Item source = chest.inventory.take(entry);
            source.chestRerollSource = kRerollMarker;
            entry = chest.inventory.stash(source);
        }
        const ItemTreasureLevel level = grng->randomSample(RemapTreasureLevel(randomItemTreasureLevel(entry->itemId), mapLevel));
        generateMarkerLoot(chest, entry, level, reroll ? static_cast<uint8_t>(entry.index() + 1) : 0);
    }
}

void claimChestReroll(Chest &chest) {
    if (engine->gameTitle() == GameTitle::MM8 && engine->_currentLoadedMapId != MAP_INVALID) {
        for (size_t i = 0; i < vChests.size(); ++i)
            if (&vChests[i] == &chest)
                pParty->mm8Fortune.chests.erase(fmt::format("{}:chest:{}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName, i));
        return;
    }
    std::vector<InventoryEntry> markers;
    for (InventoryEntry entry : chest.inventory.entries()) {
        if (entry->chestRerollSource == kRerollMarker && isRandomItem(entry->itemId))
            markers.push_back(entry);
    }
    if (markers.empty())
        return;
    for (InventoryEntry entry : chest.inventory.entries())
        if (entry->chestRerollSource != kRerollMarker || !isRandomItem(entry->itemId))
            entry->chestRerollSource = 0;
    for (InventoryEntry marker : markers)
        chest.inventory.take(marker);
}

} // namespace

bool mm6::commitChestItemInspection(int chestId, int slot, const Item &inspected) {
    mm6::ChestLiveBinding binding;
    MM6IndoorSnapshot indoorBase;
    if (engine->gameTitle() != GameTitle::MM6 || !bindMm6Chests(&binding, &indoorBase))
        return false;
    const Blob dchest = engine->resources()->eventsData("dchest.bin");
    auto staged = mm6::stageChestOpenOwner(binding, chestId,
        std::span(static_cast<const std::uint8_t *>(dchest.data()), dchest.size()), mm6ChestIconSize,
        mm6::ChestInteractionAction::OpenOnly, {}, std::nullopt, 0, 0, std::nullopt, std::pair(slot, inspected));
    if (!staged)
        return false;
    binding.chests->swap(staged->chests);
    binding.deltaBytes->swap(staged->deltaBytes);
    return true;
}

/**
 * Clears `ITEM_UNSEEN_CHEST_ARTIFACT` from every item that is on the open chest's grid or on one of its pages.
 *
 * @param[in,out] chest                 MM8 chest whose items are laid out.
 */
static void unmarkSeenMM8ChestArtifacts(Chest &chest) {
    std::vector<int> seen;
    for (InventoryConstEntry entry : chest.inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID)
            seen.push_back(entry.index());
    for (const mm6::ChestPageItem &item : mm8::chestPages(chest))
        seen.push_back(item.slot);
    for (int index : seen)
        chest.inventory.entry(index)->flags &= ~ITEM_UNSEEN_CHEST_ARTIFACT;
}

static bool resolveChestLootOnOpen(int chestId);

bool Chest::open(int uChestID, Pid objectPid) {
    double dir_x;
    double dir_y;
    double length_vector;
    int pDepth;
    bool flag_shout;
    SpriteId pSpriteID[4];
    Vec3f pOut;
    int yawAngle = 0;
    int pitchAngle = 0;
    SpriteObject pSpellObject;

    if (uChestID < 0 || uChestID >= static_cast<int>(vChests.size()))
        return false;
    if (engine->gameTitle() == GameTitle::MM6)
        return openMm6Chest(uChestID, objectPid);
    Chest *chest = &vChests[uChestID];

    if (!resolveChestLootOnOpen(uChestID))
        return false;
    if (!chest->Initialized() || engine->config->gameplay.ChestTryPlaceItems.value() == 1)
        Chest::PlaceItems(uChestID);
    arcomage::prepareArchitectReward(uChestID);
    mm8::prepareWarlordReward(uChestID);

    if (!pParty->hasActiveCharacter())
        return false;
    flag_shout = false;
    if (chest->Trapped() && engine->_currentLoadedMapId != MAP_INVALID) {
        if (pParty->activeCharacter().GetDisarmTrap() < 2 * pMapTable->pInfos[engine->_currentLoadedMapId].disarmDifficulty) {
            pSpriteID[0] = SPRITE_TRAP_FIRE;
            pSpriteID[1] = SPRITE_TRAP_LIGHTNING;
            pSpriteID[2] = SPRITE_TRAP_COLD;
            pSpriteID[3] = SPRITE_TRAP_BODY;
            int pRandom = grng->random(4); // Not sure if this should be grng or vrng, so we'd rather err on the side of safety.
            int objId = objectPid.id();

            Vec3f objectPos;
            if (chest->position) {
                objectPos = *chest->position;
            } else if (objectPid.type() == OBJECT_Decoration) {
                objectPos = pLevelDecorations[objId].vPosition +
                    Vec3f(0, 0, pDecorationTable->decoration(pLevelDecorations[objId].uDecorationDescID)->uDecorationHeight / 2);
            } else if (objectPid.type() == OBJECT_Face) {
                if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
                    objectPos = pOutdoor->face(objectPid).boundingBox.center();
                } else {
                    objectPos = pIndoor->faces[objId].boundingBox.center();
                }
            }

            dir_x = (double)pParty->pos.x - (double)objectPos.x;
            dir_y = (double)pParty->pos.y - (double)objectPos.y;
            length_vector = std::sqrt(dir_x * dir_x + dir_y * dir_y);
            if (length_vector <= 1.0) {
                yawAngle = 0;
                pitchAngle = 0;
            } else {
                // sprite should be rotated towards the party and moved slightly forward
                yawAngle = TrigLUT.atan2(dir_x, dir_y);
                pitchAngle = 256;
            }

            pDepth = 96;
            if (length_vector < pDepth) {
                pDepth = length_vector;
            }
            pOut = objectPos + Vec3f::fromPolar(pDepth, yawAngle, pitchAngle);

            pSpellObject.containing_item.Reset();
            pSpellObject.spell_skill = MASTERY_NONE;
            pSpellObject.spell_level = 0;
            pSpellObject.uSpellID = SPELL_NONE;
            pSpellObject.field_54 = 0;
            pSpellObject.spriteId = pSpriteID[pRandom];
            pSpellObject.uObjectDescID = pObjectTable->ObjectIDByItemID(pSpellObject.spriteId);

            // adjust height to account for different sprite sizes and offset
            SpriteFrame *frame = pSpellObject.spriteFrame();
            const int height = frame->sprites[0]->height() / engine->config->graphics.SpriteScale.value();
            if (frame->flags & SPRITE_FRAME_CENTER) {
                // centering
                pOut += Vec3f(0, 0, height / 4);
            } else {
                pOut -= Vec3f(0, 0, (height - 64) / 2);
            }
            pSpellObject.vPosition = pOut;

            pSpellObject.uAttributes = SPRITE_IGNORE_RANGE | SPRITE_NO_Z_BUFFER;
            pSpellObject.uSectorID = pIndoor->GetSector(pSpellObject.vPosition);
            pSpellObject.timeSinceCreated = 0_ticks;
            pSpellObject.spell_caster_pid = Pid();
            pSpellObject.spell_target_pid = Pid();
            pSpellObject.uFacing = 0;
            pSpellObject.Create(0, 0, 0, 0);
            // TODO(Nik-RE-dev): chest is originator in this case
            pAudioPlayer->playSound(SOUND_fireBall, SOUND_MODE_UI);
            pSpellObject.explosionTraps();
            chest->flags &= ~CHEST_TRAPPED;
            if (pParty->hasActiveCharacter() && !OpenedTelekinesis) {
                pParty->setDelayedReaction(SPEECH_TRAP_EXPLODED, pParty->activeCharacterIndex());
            }
            OpenedTelekinesis = false;
            return false;
        }
        chest->flags &= ~CHEST_TRAPPED;
        flag_shout = true;
    }
    pAudioPlayer->playUISound(INTERFACE_SOUND_OPEN_CHEST);
    if (flag_shout == true) {
        if (!OpenedTelekinesis) {
            pParty->activeCharacter().playReaction(SPEECH_TRAP_DISARMED);
        }
    }
    OpenedTelekinesis = false;

    if (engine->gameTitle() == GameTitle::MM8)
        unmarkSeenMM8ChestArtifacts(*chest);
    pGUIWindow_CurrentChest = std::make_unique<GUIWindow_Chest>(uChestID);

    return true;
}

bool Chest::ChestUI_WritePointedObjectStatusString() {
    Chest *chest = &vChests[pGUIWindow_CurrentChest->chestId()];

    Pointi mousePos = mouse->position();
    // TODO(captainurist): need to use mouse->pickedItemOffset here?
    Pointi inventoryPos = mapToInventoryGrid(mousePos, chestTable[chest->chestTypeId].inventoryOffset);

    InventoryEntry entry = engine->gameTitle() == GameTitle::MM6 ? mm6::chestPageEntry(*chest, pGUIWindow_CurrentChest->page(), inventoryPos)
                         : engine->gameTitle() == GameTitle::MM8 ? mm8::chestPageEntry(*chest, pGUIWindow_CurrentChest->page(), inventoryPos)
                                                                  : chest->inventory.entry(inventoryPos);
    if (entry) {
        engine->_statusBar->setPermanent(entry->GetDisplayName());
        uLastPointedObjectID = Pid::dummy();
        return 1;
    } else {
        return 0;
    }
}

/**
 * @param itemId                        Chest item.
 * @return                              Whether the item is in the artifact, quest item and message scroll part of
 *                                      MM7's and MM8's `items.txt`, which starts at 500. Scripts ask for items from
 *                                      all three parts.
 */
static bool isChestQuestItem(ItemId itemId) {
    return std::to_underlying(itemId) >= std::to_underlying(ITEM_FIRST_ARTIFACT);
}

/**
 * @param inventory                     Chest inventory.
 * @param cells                         Grid cells, in the order to try them.
 * @param size                          Item size in cells.
 * @return                              First of `cells` where an item of that size can go, if any.
 */
static std::optional<Pointi> firstFreeChestCell(const ChestInventory &inventory, std::span<const char> cells, Sizei size) {
    const int width = inventory.gridSize().w;
    for (char cell : cells) {
        const Pointi position(cell % width, cell / width);
        if (inventory.canAdd(position, size))
            return position;
    }
    return std::nullopt;
}

/**
 * @param inventory                     Chest inventory.
 * @param order                         Indices of stashed items, in the order to lay them out.
 * @param cells                         Grid cells, in the order to try them.
 * @return                              Whether every quest item in `order` gets a cell when laid out in that order.
 */
static bool questItemsFitInOrder(const ChestInventory &inventory, const std::vector<int> &order, std::span<const char> cells) {
    ChestInventory trial = inventory;
    for (int index : order) {
        InventoryEntry entry = trial.entry(index);
        const std::optional<Pointi> position = firstFreeChestCell(trial, cells, entry->inventorySize());
        if (position)
            trial.add(*position, trial.take(entry));
        else if (isChestQuestItem(entry->itemId))
            return false;
    }
    return true;
}

/**
 * @param inventory                     Chest with the items still in their original records.
 * @param order                         Stashed item indices, in placement order.
 * @param cells                         Candidate anchors, in scan order.
 * @return                              Whether each item in `order` fits, in the same order.
 */
static std::vector<bool> planChestPlacement(ChestInventory inventory, const std::vector<int> &order, std::span<const char> cells) {
    std::vector<bool> placed;
    for (int index : order) {
        InventoryEntry entry = inventory.entry(index);
        const auto position = firstFreeChestCell(inventory, cells, entry->inventorySize());
        placed.push_back(position.has_value());
        if (position)
            inventory.add(*position, inventory.take(entry));
    }
    return placed;
}

void Chest::PlaceItems(int uChestID, bool rerollOnly) {
    Chest &chest = vChests[uChestID];

    char chest_cells_map[144];   // [sp+Ch] [bp-A0h]@1

    int uChestArea = chestTable[chest.chestTypeId].size.w * chestTable[chest.chestTypeId].size.h;
    memset(chest_cells_map, 0, 144);
    // fill cell map at random positions
    for (int items_counter = 0; items_counter < uChestArea; ++items_counter) {
        // get random position in chest
        int random_chest_pos = 0;
        do {
            random_chest_pos = grng->random(256);
        } while (random_chest_pos >= uChestArea);
        // if this pos occupied move to next
        while (chest_cells_map[random_chest_pos]) {
            ++random_chest_pos;
            if (random_chest_pos == uChestArea) random_chest_pos = 0;
        }
        chest_cells_map[random_chest_pos] = items_counter;
    }

    std::vector<int> order;
    for (InventoryEntry entry : chest.inventory.entries()) {
        if (entry.zone() != INVENTORY_ZONE_STASH)
            continue;
        if (entry->chestRerollSource == kRerollMarker && isRandomItem(entry->itemId))
            continue;
        if (rerollOnly && entry->chestRerollSource == 0)
            continue;

        assert(!isRandomItem(entry->itemId) && "Checking that generated items are valid");
        order.push_back(entry.index());
    }

    const std::span<const char> cells(chest_cells_map, uChestArea);
    if (engine->config->gameplay.FixChestQuestItemsFirst.value() || !questItemsFitInOrder(chest.inventory, order, cells))
        std::ranges::stable_partition(order, [&](int index) { return isChestQuestItem(chest.inventory.entry(index)->itemId); });

    std::array<char, 144> compactCells;
    std::span<const char> placementCells = cells;
    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixChestPacking.value() && !chest.Initialized() && !rerollOnly) {
        const auto original = planChestPlacement(chest.inventory, order, cells);
        if (std::ranges::contains(original, false)) {
            std::ranges::stable_sort(order, std::greater(), [&](int index) {
                InventoryConstEntry entry = chest.inventory.entry(index);
                return std::pair(isChestQuestItem(entry->itemId), entry->isGold() ? entry->goldAmount : entry->GetValue());
            });
            std::iota(compactCells.begin(), compactCells.end(), 0);
            const auto compactOrder = std::span(compactCells).first(uChestArea);
            const auto sorted = planChestPlacement(chest.inventory, order, cells);
            const auto packed = planChestPlacement(chest.inventory, order, compactOrder);
            if (sorted < packed)
                placementCells = compactOrder;
        }
    }

    for (int index : order) {
        InventoryEntry entry = chest.inventory.entry(index);
        Sizei itemSize = entry->inventorySize();
        if (std::optional<Pointi> pos = firstFreeChestCell(chest.inventory, placementCells, itemSize)) {
            // TODO(captainurist): this is a weird place to call postGenerate, and we won't call it for items that
            //                     end up buried. But it's here b/c we don't want to break the traces, at least now.
            //                     Redo this properly and write a small test.
            entry->postGenerate(ITEM_SOURCE_CHEST);
            if (chest.flags & CHEST_OPENED)
                entry->SetIdentified();
            if (engine->gameTitle() == GameTitle::MM8) {
                Item item = chest.inventory.take(entry);
                entry = chest.inventory.tryRestoreAt(index, *pos, item, {item.itemId, itemSize});
                if (!entry)
                    throw Exception("MM8 chest could not retain its native physical item owner");
            } else {
                entry = chest.inventory.add(*pos, chest.inventory.take(entry));
            }
        }

        if (entry.zone() == INVENTORY_ZONE_STASH)
            MM_TRACE("Cannot place item with id {} in the chest!", std::to_underlying(entry->itemId));
    }

    chest.SetInitialized(true);
    if (engine->gameTitle() == GameTitle::MM8)
        chest.flags &= ~CHEST_OPENED; // 0x41FFE2 clears 0x4 once the items are placed.
}

/**
 * Puts the held item into an MM8 chest without an explicit grid position. The cell
 * under the cursor plays no part.
 *
 * @param chest                         Open chest.
 * @return                              Whether the held item moved into the chest.
 */
static bool putHeldItemIntoMM8Chest(Chest *chest) {
    const Sizei size = chest->inventory.gridSize();
    const int cells = size.w * size.h;
    int record = 0;
    while (record < cells && chest->inventory.entry(record))
        record++;
    if (record == cells)
        return false; // 0x41FB4D looks for an empty record among the first width x height only, and says nothing.

    const Sizei footprint = pParty->pPickedItem.inventorySize();
    const bool vertical = engine->config->gameplay.FixChestVerticalPlacement.value();
    for (int cell = 0; cell < cells; ++cell) {
        const Pointi position = vertical ? Pointi(cell / size.h, cell % size.h) : Pointi(cell % size.w, cell / size.w);
        if (chest->inventory.canAdd(position, footprint)) {
            chest->inventory.add(position, pParty->takeHoldingItem());
            return true;
        }
    }
    if (pParty->hasActiveCharacter())
        pParty->activeCharacter().playReaction(SPEECH_NO_ROOM); // Native reaction 15 at 0x41FC22.
    return false;
}

void Chest::toggleFlag(int uChestID, ChestFlag uFlag, bool bValue) {
    if (uChestID >= 0 && uChestID <= 19) {
        if (bValue) {
            vChests[uChestID].flags |= uFlag;
        } else {
            vChests[uChestID].flags &= ~uFlag;
        }
    }
}

void Chest::OnChestLeftClick() {
    if (mm6::isArcomageRewardChest(pGUIWindow_CurrentChest->chestId())) {
        mm6::takeArcomageReward(false, mouse->position());
        return;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        const int chestId = pGUIWindow_CurrentChest->chestId();
        if (pParty->pPickedItem.itemId == ITEM_NULL) {
            takeMm6ChestItem(chestId, mouse->position());
        } else {
            mm6::ChestLiveBinding binding;
            MM6IndoorSnapshot indoorBase;
            if (!bindMm6Chests(&binding, &indoorBase))
                return;
            const Blob dchest = engine->resources()->eventsData("dchest.bin");
            const auto rawTypes = std::span(static_cast<const std::uint8_t *>(dchest.data()), dchest.size());
            const Pointi cell = mapToInventoryGrid(mouse->position() + mouse->pickedItemOffset,
                chestTable[vChests[chestId].chestTypeId].inventoryOffset, &pParty->pPickedItem);
            auto staged = mm6::stageChestOpenOwner(binding, chestId, rawTypes, mm6ChestIconSize,
                mm6::ChestInteractionAction::PlaceHeldGridItem, cell, std::nullopt, pGUIWindow_CurrentChest->page(),
                pParty->GetGold(), std::nullopt, std::nullopt, pParty->pPickedItem);
            if (!staged) {
                pAudioPlayer->playUISound(SOUND_error);
                return;
            }
            binding.chests->swap(staged->chests);
            binding.deltaBytes->swap(staged->deltaBytes);
            mm6::chestRerollLayouts().erase({pMapTable->pInfos[engine->_currentLoadedMapId].fileName, chestId});
            pParty->takeHoldingItem();
            claimChestReroll(vChests[chestId]);
        }
        return;
    }
    int uChestID = pGUIWindow_CurrentChest->chestId();
    Chest *chest = &vChests[uChestID];

    Pointi mousePos = mouse->position();
    Pointi inventoryPos = mapToInventoryGrid(mousePos + mouse->pickedItemOffset, chestTable[chest->chestTypeId].inventoryOffset, &pParty->pPickedItem);

    if (pParty->pPickedItem.itemId != ITEM_NULL && engine->gameTitle() == GameTitle::MM8) {
        if (putHeldItemIntoMM8Chest(chest))
            claimChestReroll(*chest);
    } else if (pParty->pPickedItem.itemId != ITEM_NULL) {  // item held
        std::optional<Pointi> pos;
        if (chest->inventory.canAdd(inventoryPos, pParty->pPickedItem)) {
            pos = inventoryPos;
        } else {
            pos = chest->inventory.findSpace(pParty->pPickedItem);
        }

        if (pos) {
            chest->inventory.add(*pos, pParty->takeHoldingItem());
            claimChestReroll(*chest);
        }
    } else {
        InventoryEntry entry = engine->gameTitle() == GameTitle::MM8 ? mm8::chestPageEntry(*chest, pGUIWindow_CurrentChest->page(), inventoryPos)
                                                                      : chest->inventory.entry(inventoryPos);
        if (entry) {
            Item item = chest->inventory.take(entry);
            item.chestRerollSource = 0;
            claimChestReroll(*chest);

            if (item.isGold()) {
                pParty->partyFindsGold(item.goldAmount, GOLD_RECEIVE_SHARE);
            } else {
                Pointi offset = mousePos + mouse->pickedItemOffset - chestTable[chest->chestTypeId].inventoryOffset - (inventoryPos * 32);

                GraphicsImage *tex = assets->getIcon(item.GetIconName());
                offset -= Pointi(itemOffset(tex->width()), itemOffset(tex->height()));

                pParty->setHoldingItem(item, -offset);
            }

            if (engine->config->gameplay.ChestTryPlaceItems.value() == 2)
                Chest::PlaceItems(uChestID);
        }
    }
}

void Chest::GrabItem(bool all) {  // new function to grab items from chest using spacebar
    if (mm6::isArcomageRewardChest(pGUIWindow_CurrentChest->chestId())) {
        mm6::takeArcomageReward(true);
        return;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        grabMm6ChestItems(all);
        return;
    }
    if (pParty->pPickedItem.itemId != ITEM_NULL || !pParty->hasActiveCharacter()) {
        return;
    }

    int InventSlot;
    int grabcount = 0;
    int goldcount = 0;
    int goldamount = 0;
    uint32_t nativeGoldAmount = 0;
    bool claimed = false;

    int chestId = pGUIWindow_CurrentChest->chestId();
    Chest *chest = &vChests[chestId];

    for (InventoryEntry entry : chest->inventory.entries()) {
        if (entry->chestRerollSource == kRerollMarker && isRandomItem(entry->itemId))
            continue;
        if (entry->isGold()) {
            pParty->partyFindsGold(entry->goldAmount, GOLD_RECEIVE_SHARE);
            if (engine->gameTitle() == GameTitle::MM8)
                nativeGoldAmount += mm8::currencyBits(entry->goldAmount);
            else
                goldamount += entry->goldAmount;
            goldcount++;
        } else {  // this should add item to invetory of active char - if that fails set as holding item and break
            std::optional<Pointi> pos;
            if (pParty->hasActiveCharacter())
                pos = pParty->activeCharacter().inventory.findSpace(*entry);

            if (pos) {  // can place
                Item item = *entry;
                item.chestRerollSource = 0;
                pParty->activeCharacter().inventory.add(*pos, item);
                pParty->recordArtifactAcquisition(item);
                grabcount++;
                engine->_statusBar->setEvent(LSTR_YOU_FOUND_AN_ITEM_S, pItemTable->items[entry->itemId].unidentifiedName);
            } else {  // no room so set as holding item
                Item item = *entry;
                item.chestRerollSource = 0;
                pParty->setHoldingItem(item);
                chest->inventory.take(entry);
                claimed = true;
                pParty->activeCharacter().playReaction(SPEECH_NO_ROOM);
                break;
            }
        }
        chest->inventory.take(entry);
        claimed = true;
        if (all == false)  // only grab 1 item
            break;
    }

    if (claimed)
        claimChestReroll(*chest);

    if (engine->config->gameplay.ChestTryPlaceItems.value() == 2)
        Chest::PlaceItems(chestId);

    if (grabcount > 1 || goldcount > 1) {  // found items
        engine->_statusBar->setEvent(fmt::format("You found {} item(s) and {} Gold!", grabcount, engine->gameTitle() == GameTitle::MM8 ? int64_t{nativeGoldAmount} : goldamount));
    }
    if (grabcount == 0 && goldcount == 0) {
        engine->_statusBar->setEvent(LSTR_NOTHING_HERE);
    }
}

bool deferPotentialArtifactChestLoot() {
    return engine->config->gameplay.FixPotentialArtifactMinimap.value() && allArtifactsModEnabled();
}

ChestArtifactMarkers unresolvedChestArtifactMarkers(const Chest &chest) {
    if (engine->_currentLoadedMapId == MAP_INVALID)
        return {};
    const GameTitle title = engine->gameTitle();
    const MapTreasureLevel mapLevel = pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel;
    ChestArtifactMarkers result;
    for (InventoryConstEntry entry : chest.inventory.entries()) {
        if (!unresolvedChestMarker(entry) || (entry->itemId != ITEM_RANDOM_LEVEL_6 && entry->itemId != ITEM_RANDOM_LEVEL_7))
            continue;
        ItemTreasureLevel tier;
        if (title == GameTitle::MM6) {
            const auto range = mm6::chestTreasureLevelRangeForMarker(std::to_underlying(entry->itemId), mapLevel);
            if (!range)
                continue;
            tier = range->back();
        } else if (title == GameTitle::MM8) {
            tier = static_cast<ItemTreasureLevel>(mm8::chestTreasureRange(std::to_underlying(entry->itemId), std::to_underlying(mapLevel)).back());
        } else {
            tier = RemapTreasureLevel(randomItemTreasureLevel(entry->itemId), mapLevel).back();
        }
        result.possible |= tier == ITEM_TREASURE_LEVEL_6;
        result.guaranteed |= tier == ITEM_TREASURE_LEVEL_7;
    }
    return result;
}

void GenerateItemsInChest() {
    const MapTreasureLevel mapLevel = pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel;
    const bool defer = deferPotentialArtifactChestLoot();
    for (Chest &chest : vChests)
        if (!defer || !unresolvedChestArtifactMarkers(chest).possible)
            generateMM7ChestItems(chest, mapLevel);
}

/**
 * Marks an item that a chest's generation rolled with `ITEM_UNSEEN_CHEST_ARTIFACT` if it's an artifact the generation
 * found, while `fix_unopened_chest_artifacts` is on.
 *
 * @param[in,out] item                  Rolled item.
 * @param foundBefore                   Found artifacts before the generation.
 */
static void markUnseenMM8ChestArtifact(Item *item, const std::array<bool, 43> &foundBefore) {
    const int id = std::to_underlying(item->itemId);
    if (engine->config->gameplay.FixUnopenedChestArtifacts.value() && id >= 500 && id <= 542 && !foundBefore[id - 500])
        item->flags |= ITEM_UNSEEN_CHEST_ARTIFACT;
}

static void generateMM8ChestItems(Chest &chest, int mapLevel, int *lastLootChoice) {
    for (int index = 0; index < Inventory::MAX_ITEMS; ++index) {
        InventoryEntry marker = chest.inventory.entry(index);
        if (!marker || !isRandomItem(marker->itemId))
            continue;
        const auto foundBefore = pParty->mm8GeneratedArtifacts;
        const int count = grng->random(5) + 1;
        const auto range = mm8::chestTreasureRange(std::to_underlying(marker->itemId), mapLevel);
        const auto level = static_cast<ItemTreasureLevel>(grng->randomSample(range));
        if (level == ITEM_TREASURE_LEVEL_7) {
            Item artifact = *marker;
            if (!artifact.GenerateArtifact()) {
                artifact.Reset();
                // Native 0x44EF8E requests the fourth-argument enchantment mode after artifact exhaustion.
                pItemTable->generateMM8ItemWithForcedEnchantment(ITEM_TREASURE_LEVEL_6, RANDOM_ITEM_ANY, &artifact);
            }
            markUnseenMM8ChestArtifact(&artifact, foundBefore);
            *marker = artifact;
            continue;
        }
        auto loot = [level](int choice, bool identifyGold, const Item &seed) {
            Item item = seed;
            if (choice >= 60) {
                pItemTable->generateItem(level, RANDOM_ITEM_ANY, &item);
            } else if (choice >= 20) {
                item.generateGold(level);
                if (!identifyGold)
                    item.flags &= ~ITEM_IDENTIFIED;
            } else {
                item.Reset();
            }
            return item;
        };
        Item first = loot(*lastLootChoice, true, *marker);
        markUnseenMM8ChestArtifact(&first, foundBefore);
        if (first.itemId != ITEM_NULL)
            *marker = first;
        else
            chest.inventory.take(marker);
        int freeIndex = 0;
        for (int extra = 1; extra < count; ++extra) {
            while (freeIndex < Inventory::MAX_ITEMS && chest.inventory.entry(freeIndex))
                ++freeIndex;
            if (freeIndex == Inventory::MAX_ITEMS)
                break;
            *lastLootChoice = grng->random(100);
            Item item = loot(*lastLootChoice, false, chest.inventory.vacantItem(freeIndex));
            markUnseenMM8ChestArtifact(&item, foundBefore);
            if (item.itemId != ITEM_NULL)
                chest.inventory.stash(item);
        }
    }
}

static std::string mm8ChestFortuneKey(int chestId) {
    return fmt::format("{}:chest:{}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName, chestId);
}

static void generateMM8ChestAndReceipt(int chestId, int *lastLootChoice) {
    const MapTreasureLevel mapLevel = pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel;
    Chest &chest = vChests[chestId];
    mm8::FortuneChest receipt;
    receipt.mapName = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    receipt.chest = chestId;
    receipt.identifiesLoot = chest.flags & CHEST_OPENED;
    for (InventoryConstEntry entry : chest.inventory.entries()) {
        if (isRandomItem(entry->itemId))
            receipt.markers.push_back({static_cast<uint32_t>(entry.index()), captureMM8WorldItem(*entry, MM8InventoryContext({}))});
        else
            receipt.fixedSlots.push_back(entry.index());
    }
    if (!receipt.markers.empty()) {
        const auto key = mm8ChestFortuneKey(chestId);
        pParty->mm8Fortune.chests.erase(key);
        if (mm8::mods::chestRerollEnabled(GameTitle::MM8))
            pParty->mm8Fortune.chests.emplace(key, std::move(receipt));
    }
    generateMM8ChestItems(chest, std::to_underlying(mapLevel), lastLootChoice);
}

void GenerateMM8ItemsInChest() {
    // Native 0x44EC9D carries the latest extra choice across subsequent markers and chests.
    int lastLootChoice = grng->random(100);
    const bool defer = deferPotentialArtifactChestLoot();
    for (int chestId = 0; chestId < static_cast<int>(vChests.size()); ++chestId) {
        if (defer && unresolvedChestArtifactMarkers(vChests[chestId]).possible) {
            pParty->mm8Fortune.chests.erase(mm8ChestFortuneKey(chestId));
            continue;
        }
        generateMM8ChestAndReceipt(chestId, &lastLootChoice);
    }
}

static bool resolveChestLootOnOpen(int chestId) {
    Chest &chest = vChests[chestId];
    if (!std::ranges::any_of(std::as_const(chest.inventory).entries(), unresolvedChestMarker))
        return true;
    if (!pParty->hasActiveCharacter())
        return false;
    if (engine->gameTitle() == GameTitle::MM8) {
        int lastLootChoice = grng->random(100);
        generateMM8ChestAndReceipt(chestId, &lastLootChoice);
    } else {
        generateMM7ChestItems(chest, pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel);
    }
    return true;
}

static bool rerollMM8Chest(int chestId) {
    const auto found = pParty->mm8Fortune.chests.find(mm8ChestFortuneKey(chestId));
    if (found == pParty->mm8Fortune.chests.end())
        return false;
    const auto &receipt = found->second;
    Chest &chest = vChests[chestId];
    Chest original = chest;
    const auto artifacts = pParty->mm8GeneratedArtifacts;
    auto *random = application->component<EngineRandomComponent>();
    const auto rng = random->captureGameplayState();
    try {
        std::vector<int> discarded;
        for (InventoryConstEntry entry : chest.inventory.entries()) {
            const int id = std::to_underlying(entry->itemId);
            if (std::ranges::find(receipt.fixedSlots, static_cast<uint32_t>(entry.index())) == receipt.fixedSlots.end() &&
                (id < 500 || id > 542))
                discarded.push_back(entry.index());
        }
        for (int index : discarded)
            chest.inventory.take(chest.inventory.entry(index));
        struct MovedArtifact {
            Item item;
            std::optional<Recti> geometry; // Empty for an artifact on a later page.
        };
        std::vector<MovedArtifact> moved; // Rolled artifacts stay. One in a marker's record moves to a free record.
        for (const auto &marker : receipt.markers) {
            if (InventoryEntry artifact = chest.inventory.entry(marker.slot)) {
                const std::optional<Recti> geometry = artifact.zone() == INVENTORY_ZONE_GRID ? std::optional(artifact.geometry()) : std::nullopt;
                moved.push_back({chest.inventory.take(artifact), geometry});
            }
            Item item;
            applyMM8WorldItem(marker.original, MM8InventoryContext({}), &item);
            if (!chest.inventory.tryRestoreStashAt(marker.slot, item))
                throw Exception("MM8 Fortune chest marker cannot replace its original physical owner");
        }
        for (const MovedArtifact &artifact : moved) {
            const bool kept = artifact.geometry ?
                static_cast<bool>(chest.inventory.tryAdd(artifact.geometry->topLeft(), artifact.item, {artifact.item.itemId, artifact.geometry->size()})) :
                static_cast<bool>(chest.inventory.tryStash(artifact.item));
            if (!kept)
                throw Exception("MM8 Fortune chest has no record left for a rolled artifact");
        }
        int lastLootChoice = grng->random(100);
        generateMM8ChestItems(chest, std::to_underlying(pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel), &lastLootChoice);
        if (receipt.identifiesLoot)
            chest.flags |= CHEST_OPENED; // PlaceItems identifies what it lays out and clears the flag again.
        Chest::PlaceItems(chestId);
        unmarkSeenMM8ChestArtifacts(chest);
    } catch (...) {
        chest = std::move(original);
        pParty->mm8GeneratedArtifacts = artifacts;
        random->restoreGameplayState(rng);
        throw;
    }
    return true;
}

bool Chest::canReroll(int chestId) {
    if (engine && engine->gameTitle() == GameTitle::MM8)
        return mm8::mods::chestRerollEnabled(GameTitle::MM8) && engine->config->gameplay.MM8OtherLootRerollInGame.value() &&
            engine->_currentLoadedMapId != MAP_INVALID && chestId >= 0 && chestId < static_cast<int>(vChests.size()) &&
            !mm8::isArcomageRewardChest(static_cast<int>(engine->_currentLoadedMapId), chestId, engine->_localEventMap) &&
            pParty->mm8Fortune.chests.contains(mm8ChestFortuneKey(chestId));
    if (!engine || (engine->gameTitle() == GameTitle::MM6 && !engine->config->gameplay.MM6OtherLootRerollInGame.value()) ||
        (engine->gameTitle() == GameTitle::MM7 && !engine->config->gameplay.OtherLootRerollInGame.value()))
        return false;
    if (mm6::isArcomageRewardChest(chestId))
        return false;
    if (engine && engine->gameTitle() == GameTitle::MM6)
        return mm6ChestRerollLayout(chestId) != nullptr;
    if (!engine || !mm7::mods::chestRerollEnabled(engine->gameTitle()) ||
        chestId < 0 || chestId >= static_cast<int>(vChests.size()))
        return false;
    for (InventoryConstEntry entry : vChests[chestId].inventory.entries())
        if (entry->chestRerollSource == kRerollMarker && isRandomItem(entry->itemId))
            return true;
    return false;
}

bool Chest::reroll(int chestId) {
    if (!canReroll(chestId))
        return false;
    if (engine->gameTitle() == GameTitle::MM6)
        return rerollMm6Chest(chestId);
    if (current_screen_type != SCREEN_CHEST ||
        pParty->pPickedItem.itemId != ITEM_NULL || engine->_currentLoadedMapId == MAP_INVALID)
        return false;

    if (engine->gameTitle() == GameTitle::MM8)
        return rerollMM8Chest(chestId);

    Chest before = vChests[chestId];
    auto ledgerBefore = pParty->isArtifactGenerated;
    MersenneTwisterRandomEngine seeded;
    seeded.seed(grng->random(INT_MAX) + 1);
    RandomEngine *previous = grng;
    grng = &seeded;
    try {
        Chest &chest = vChests[chestId];
        std::vector<InventoryEntry> markers;
        for (InventoryEntry entry : chest.inventory.entries())
            if (entry->chestRerollSource == kRerollMarker && isRandomItem(entry->itemId))
                markers.push_back(entry);
        for (InventoryEntry marker : markers) {
            const uint8_t source = static_cast<uint8_t>(marker.index() + 1);
            std::vector<InventoryEntry> generated;
            for (InventoryEntry entry : chest.inventory.entries())
                if (entry->chestRerollSource == source && !isSpawnableArtifact(entry->itemId))
                    generated.push_back(entry);
            for (InventoryEntry entry : generated)
                chest.inventory.take(entry);
            ItemTreasureLevel level = grng->randomSample(RemapTreasureLevel(
                randomItemTreasureLevel(marker->itemId),
                pMapTable->pInfos[engine->_currentLoadedMapId].mapTreasureLevel));
            generateMarkerLoot(chest, marker, level, source);
        }
        PlaceItems(chestId, true);
    } catch (...) {
        grng = previous;
        vChests[chestId] = std::move(before);
        pParty->isArtifactGenerated = ledgerBefore;
        throw;
    }
    grng = previous;
    return true;
}

mm6::ChestGenerationRoute mm6::chestGenerationRoute(GameTitle title) {
    return title == GameTitle::MM7 ? ChestGenerationRoute::InheritedMM7 : ChestGenerationRoute::Blocked;
}

std::optional<Segment<ItemTreasureLevel>> mm6::chestTreasureLevelRangeForMarker(
    int markerId, MapTreasureLevel mapTreasureLevel) {
    // Original MM6 table at VA 0x4c03a8 in the accepted F3 executable.
    // Columns use the zero-based map treasure level from MM6 mapstats.txt.
    static constexpr std::array<std::array<Segment<int>, 7>, 7> ranges = {{
        {{{1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}}},
        {{{1, 1}, {1, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}}},
        {{{1, 2}, {2, 2}, {2, 3}, {3, 3}, {3, 3}, {3, 3}, {3, 3}}},
        {{{2, 2}, {2, 3}, {3, 3}, {3, 4}, {4, 4}, {4, 4}, {4, 4}}},
        {{{2, 3}, {3, 3}, {3, 4}, {4, 4}, {4, 5}, {5, 5}, {5, 5}}},
        {{{3, 3}, {3, 4}, {4, 4}, {4, 5}, {5, 5}, {5, 6}, {6, 6}}},
        {{{7, 7}, {7, 7}, {7, 7}, {7, 7}, {7, 7}, {7, 7}, {7, 7}}}
    }};

    const int markerLevel = -markerId;
    const int mapLevel = std::to_underlying(mapTreasureLevel);
    if (markerLevel < 1 || markerLevel > 7 || mapLevel < 0 || mapLevel > 6)
        return std::nullopt;
    Segment<int> range = ranges[markerLevel - 1][mapLevel];
    return Segment{static_cast<ItemTreasureLevel>(range.front()),
                   static_cast<ItemTreasureLevel>(range.back())};
}

void mm6::generateChestItemsForTitle(GameTitle title) {
    if (chestGenerationRoute(title) != ChestGenerationRoute::InheritedMM7)
        throw std::runtime_error("MM6 chest random-item generation is not implemented");
    GenerateItemsInChest();
}

/**
 * @param cells                         Taken cells of one page, in rows of the grid's width.
 * @param grid                          Chest grid size.
 * @param size                          Item size in cells.
 * @return                              First top left cell in row order where the item fits, if any.
 */
static std::optional<Pointi> firstFreePageCell(const std::vector<bool> &cells, Sizei grid, Sizei size) {
    for (int y = 0; y + size.h <= grid.h; y++) {
        for (int x = 0; x + size.w <= grid.w; x++) {
            bool fits = true;
            for (int cy = y; cy < y + size.h && fits; cy++)
                for (int cx = x; cx < x + size.w && fits; cx++)
                    fits = !cells[cy * grid.w + cx];
            if (fits)
                return Pointi(x, y);
        }
    }
    return std::nullopt;
}

std::vector<mm6::ChestPageItem> mm8::chestPages(const Chest &chest) {
    std::vector<mm6::ChestPageItem> result;
    if (engine->gameTitle() != GameTitle::MM8 || !engine->config->gameplay.FixChestOverflow.value())
        return result;
    const Sizei grid = chest.inventory.gridSize();
    std::vector<std::vector<bool>> pages;
    for (InventoryConstEntry entry : chest.inventory.entries()) {
        const Sizei size = entry->inventorySize();
        if (entry.zone() != INVENTORY_ZONE_STASH || isRandomItem(entry->itemId) || size.w > grid.w || size.h > grid.h)
            continue;
        for (size_t page = 0;; page++) {
            if (page == pages.size())
                pages.emplace_back(grid.w * grid.h, false);
            const std::optional<Pointi> cell = firstFreePageCell(pages[page], grid, size);
            if (!cell)
                continue;
            for (int y = cell->y; y < cell->y + size.h; y++)
                for (int x = cell->x; x < cell->x + size.w; x++)
                    pages[page][y * grid.w + x] = true;
            result.push_back({static_cast<int>(page) + 1, entry.index(), cell->y * grid.w + cell->x});
            break;
        }
    }
    return result;
}

InventoryEntry mm8::chestPageEntry(Chest &chest, int page, Pointi cell) {
    if (page == 0)
        return chest.inventory.entry(cell);
    const int width = chest.inventory.gridSize().w;
    for (const mm6::ChestPageItem &item : chestPages(chest)) {
        InventoryEntry entry = chest.inventory.entry(item.slot);
        if (item.page == page && Recti(Pointi(item.cell % width, item.cell / width), entry->inventorySize()).contains(cell))
            return entry;
    }
    return {};
}

void mm8::refundUnseenChestArtifacts(std::span<const Chest_MM7> chests) {
    for (const Chest_MM7 &chest : chests)
        for (const Item_MM7 &item : chest.items)
            if ((item.flags & std::to_underlying(ITEM_UNSEEN_CHEST_ARTIFACT)) && item.itemId >= 500 && item.itemId <= 542)
                pParty->mm8GeneratedArtifacts[item.itemId - 500] = false;
}

void UpdateChestPositions() {
    std::unordered_map<int, std::vector<Vec3f>> pointsByChestId;

    auto processEvent = [&](int eventId, const Vec3f &position) {
        // Can there be two EVENT_OpenChest in a single script, with different chests? If no, then we can
        // break out of the loop below early. If yes... Well. This should work.
        if (engine->_localEventMap.hasEvent(eventId))
            for (const EvtInstruction &event : engine->_localEventMap.function(eventId))
                if (event.opcode == EVENT_OpenChest)
                    pointsByChestId[event.data.chest_id].push_back(position);
    };

    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        for (const BLVFace &face : pOutdoor->faces)
            if (face.eventId)
                processEvent(face.eventId, face.boundingBox.center());
    } else {
        for (const BLVFace &face : pIndoor->faces)
            if (int eventId = face.eventId)
                processEvent(eventId, face.boundingBox.center());
    }

    for (const auto &[chestId, points] : pointsByChestId) {
        Vec3f center = std::accumulate(points.begin(), points.end(), Vec3f()) / points.size();

        bool isChestLike = true;
        for (const Vec3f &point : points) {
            if ((point - center).lengthSqr() > 256 * 256) {
                // Wormhole chest detected. 256 is half the size of the ODM tile.
                isChestLike = false;
                break;
            }
        }

        if (isChestLike)
            vChests[chestId].position = center;
    }
}
