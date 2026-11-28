#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Mods/MinotaurItemArt.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/ItemGrid.h"

#include "Io/Mouse.h"
#include "GUI/UI/UIGame.h"

#include "Library/Image/Png.h"
#include "Library/Json/Json.h"

#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"
#include "Utility/Sha256.h"
#include "Utility/Streams/FileOutputStream.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Encoding.h"
#include "Utility/System/Path.h"

namespace {

void check(bool condition, std::string message) {
    if (!condition)
        throw std::runtime_error(std::move(message));
}

std::string familyName(int cls) {
    return cls == 58 ? "Light Minotaur-Lord" : "Native Champion (Minotaur race)";
}

bool requiresSkill(const ItemData &item) {
    return item.type != ITEM_TYPE_RING && item.skill != SKILL_MISC && item.skill != SKILL_CLUB;
}

bool forbidden(const ItemData &item) {
    return item.type == ITEM_TYPE_HELMET || item.type == ITEM_TYPE_BOOTS || item.type == ITEM_TYPE_SHIELD;
}

void fixture(Character &character, int face, int cls) {
    character.inventory.clear();
    character.classType = static_cast<Class>(cls);
    character.uCurrentFace = face;
    character.uPrevFace = face;
    character.uVoiceID = face - 25;
    character.conditions.resetAll();
    character.pActiveSkills.fill(CombinedSkillValue::none());
    character.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
    character.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
    // A normally promoted/trained Light fixture: never inject skills this class cannot learn.
    for (Skill skill : allVisibleSkills()) {
        const Mastery cap = character.maxSkillMastery(skill);
        if (cap != MASTERY_NONE)
            character.setSkillValue(skill, CombinedSkillValue(10, cap));
    }
}

bool classAllows(Character &character, ItemId id) {
    const ItemData &item = pItemTable->items[id];
    return !forbidden(item) && (!requiresSkill(item) || character.maxSkillMastery(item.skill) != MASTERY_NONE);
}

// Independent Light/Minotaur eligibility oracle: a production rule regression must fail the audit.
bool expectedRaceAlignment(const Character &character, ItemId id) {
    if (forbidden(pItemTable->items[id]))
        return false;
    switch (id) {
    case ITEM_RELIC_ETHRICS_STAFF:
    case ITEM_RELIC_OLD_NICK:
    case ITEM_RELIC_TWILIGHT:
    case ITEM_ARTIFACT_MINDS_EYE:
    case ITEM_ARTIFACT_ELVEN_CHAINMAIL: return false;
    case ITEM_RELIC_JUSTICE:
    case ITEM_ARTIFACT_ELFBANE:
    case ITEM_ARTIFACT_FORGE_GAUNTLETS: return true;
    case ITEM_ARTIFACT_HEROS_BELT: return character.IsMale();
    case ITEM_ARTIFACT_LADYS_ESCORT: return character.IsFemale();
    default: return true;
    }
}

std::string nativeDenial(ItemId id) {
    switch (id) {
    case ITEM_RELIC_ETHRICS_STAFF:
    case ITEM_RELIC_OLD_NICK:
    case ITEM_RELIC_TWILIGHT: return "native-Evil-alignment-required; Light-fixture-rejects";
    case ITEM_RELIC_TALEDONS_HELM:
    case ITEM_RELIC_JUSTICE: return "native-Good-alignment-required";
    case ITEM_ARTIFACT_MINDS_EYE: return "native-Human-only-artifact; Minotaur-race-rejects";
    case ITEM_ARTIFACT_ELVEN_CHAINMAIL: return "native-Elf-only-artifact; Minotaur-race-rejects";
    case ITEM_ARTIFACT_HEROS_BELT: return "native-male-only-artifact";
    case ITEM_ARTIFACT_LADYS_ESCORT: return "native-female-only-artifact";
    default: return "native-race-or-alignment-restriction";
    }
}

void begin(EngineController &game) {
    game.startNewGame();
    pParty->alignment = PartyAlignment_Good;
    pParty->_questBits.set(QBIT_LIGHT_PATH, true);
    pParty->_questBits.set(QBIT_DARK_PATH, false);
    game.runGameRoutine([] {
        fixture(pParty->pCharacters[0], 25, 58);
        fixture(pParty->pCharacters[1], 26, 58);
        GameUI_LoadPlayerPortraitsAndVoices();
    });
    game.goToInventory(0);
}

struct Case {
    int face;
    int cls;
    ItemId item;
    ItemSlot slot;
    std::string kind = "single";
    std::vector<std::pair<ItemId, ItemSlot>> prior;
};

std::vector<ItemId> equipment() {
    std::vector<ItemId> result;
    for (ItemId id : pItemTable->items.indices()) {
        const ItemData &item = pItemTable->items[id];
        if (!item.iconName.empty() && item.type >= ITEM_TYPE_SINGLE_HANDED && item.type <= ITEM_TYPE_WAND)
            result.push_back(id);
    }
    check(!result.empty() && result.size() < 450, "Unexpected populated MM7 equipment catalogue size");
    check(std::ranges::find(result, ITEM_ARTIFACT_ARCHITECTS_RING) != result.end(), "Missing Architect ring definition");
    return result;
}

std::vector<ItemSlot> slots(const ItemData &item, const Character &character) {
    if (item.type == ITEM_TYPE_RING)
        return {ITEM_SLOT_RING1, ITEM_SLOT_RING2, ITEM_SLOT_RING3, ITEM_SLOT_RING4, ITEM_SLOT_RING5, ITEM_SLOT_RING6};
    if (item.type == ITEM_TYPE_SINGLE_HANDED || item.type == ITEM_TYPE_TWO_HANDED || item.type == ITEM_TYPE_WAND) {
        const Mastery mastery = character.getSkillValue(item.skill).mastery();
        if (item.type != ITEM_TYPE_TWO_HANDED &&
            ((item.skill == SKILL_SWORD && mastery >= MASTERY_MASTER) ||
             (item.skill == SKILL_DAGGER && mastery >= MASTERY_EXPERT)))
            return {ITEM_SLOT_MAIN_HAND, ITEM_SLOT_OFF_HAND};
        return {ITEM_SLOT_MAIN_HAND};
    }
    return {itemSlotsForItemType(item.type)[0]};
}

std::vector<Case> cases(const std::vector<ItemId> &items) {
    std::vector<Case> result;
    for (int face : {25, 26}) {
        for (ItemId id : items) {
            // Both classes cover each native ID, including intentional rejection controls.
            for (int cls : {58, 2}) {
                fixture(pParty->pCharacters[0], face, cls);
                for (ItemSlot slot : slots(pItemTable->items[id], pParty->pCharacters[0]))
                    result.push_back({face, cls, id, slot});
            }
        }
        // Every eligible armor in both native Axe poses, with the exact class/race/path rules preserved.
        for (int cls : {58, 2}) {
            Character &character = pParty->pCharacters[0];
            fixture(character, face, cls);
            ItemId oneHandedAxe = ITEM_NULL, twoHandedAxe = ITEM_NULL;
            for (ItemId id : items) {
                const ItemData &item = pItemTable->items[id];
                if (item.skill != SKILL_AXE || item.rarity != RARITY_COMMON ||
                    !classAllows(character, id) || !expectedRaceAlignment(character, id))
                    continue;
                if (oneHandedAxe == ITEM_NULL && item.type == ITEM_TYPE_SINGLE_HANDED)
                    oneHandedAxe = id;
                if (twoHandedAxe == ITEM_NULL && item.type == ITEM_TYPE_TWO_HANDED)
                    twoHandedAxe = id;
            }
            check(oneHandedAxe != ITEM_NULL && twoHandedAxe != ITEM_NULL,
                  "Promoted class needs legitimate native one-handed and two-handed Axe fixtures");
            for (ItemId armor : items) {
                if (armor == ITEM_QUEST_WETSUIT || pItemTable->items[armor].type != ITEM_TYPE_ARMOUR ||
                    !classAllows(character, armor) || !expectedRaceAlignment(character, armor))
                    continue;
                for (ItemId axe : {oneHandedAxe, twoHandedAxe})
                    result.push_back({face, cls, axe, ITEM_SLOT_MAIN_HAND, "armor-and-weapon", {{armor, ITEM_SLOT_ARMOUR}}});
            }
        }
        Character &champion = pParty->pCharacters[0];
        fixture(champion, face, 2);
        std::map<Skill, ItemId> representatives;
        ItemId staff = ITEM_NULL;
        for (ItemId id : items) {
            const ItemData &item = pItemTable->items[id];
            if (item.rarity != RARITY_COMMON || !classAllows(champion, id) || !expectedRaceAlignment(champion, id))
                continue;
            if (item.type == ITEM_TYPE_SINGLE_HANDED)
                representatives.try_emplace(item.skill, id);
            if (staff == ITEM_NULL && item.type == ITEM_TYPE_TWO_HANDED && item.skill == SKILL_STAFF)
                staff = id;
        }
        check(representatives.contains(SKILL_SWORD) && representatives.contains(SKILL_DAGGER) && staff != ITEM_NULL,
              "Native Champion needs learnable dual-wield and two-handed Staff controls");
        const ItemId dagger = representatives.at(SKILL_DAGGER);
        for (auto [skill, weapon] : representatives)
            result.push_back({face, 2, dagger, ITEM_SLOT_OFF_HAND, "native-weapon-plus-offhand", {{weapon, ITEM_SLOT_MAIN_HAND}}});
        // Native MM7 swaps the displaced weapon onto the cursor in both orders; it does not retain both slots.
        result.push_back({face, 2, staff, ITEM_SLOT_MAIN_HAND, "two-hand-after-offhand", {{dagger, ITEM_SLOT_OFF_HAND}}});
        result.push_back({face, 2, dagger, ITEM_SLOT_OFF_HAND, "offhand-after-two-hand", {{staff, ITEM_SLOT_MAIN_HAND}}});
    }
    check(result.size() < 2300, "Equipment matrix exceeded its explicit bounded case count");
    return result;
}

// Preserve source rule metadata across both lazy mapping and real UI/render routes.
Json sourceRules(ItemId id) {
    const ItemData &d = pItemTable->items[id];
    Json weights = Json::array();
    for (int weight : d.uChanceByTreasureLvl)
        weights.push_back(weight);
    return {{"source_item_id", static_cast<int>(id)}, {"icon", d.iconName}, {"name_bytes_sha256", sha256(d.name)},
        {"unidentified_name_bytes_sha256", sha256(d.unidentifiedName)}, {"description_bytes_sha256", sha256(d.description)}, {"base_value", d.baseValue},
        {"sprite", static_cast<int>(d.spriteId)}, {"type", static_cast<int>(d.type)}, {"skill", static_cast<int>(d.skill)},
        {"dice", d.damageDice}, {"roll", d.damageRoll}, {"modifier", d.damageMod}, {"reagent_power", d.reagentPower},
        {"rarity", static_cast<int>(d.rarity)}, {"special", static_cast<int>(d.specialEnchantment)},
        {"standard", d.standardEnchantment ? static_cast<int>(*d.standardEnchantment) : -1},
        {"strength", d.standardEnchantmentStrength}, {"identify_repair", d.identifyAndRepairDifficulty},
        {"anchor_x", d.paperdollAnchorOffset.x}, {"anchor_y", d.paperdollAnchorOffset.y}, {"treasure_weights", weights}};
}

void showEquipmentDetail(EngineController &game, bool wanted) {
    if (ringscreenactive() != wanted) {
        game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_DetalizBtn->rect.center());
        game.tick();
    }
    check(ringscreenactive() == wanted, "Detail toggle did not reach expected state");
}

void put(EngineController &game, ItemId id, ItemSlot requested) {
    Item item(id);
    item.SetIdentified();
    pParty->setHoldingItem(item);
    game.pressAndReleaseButton(BUTTON_LEFT, requested == ITEM_SLOT_OFF_HAND ? Pointi(600, 180) : Pointi(535, 180));
    game.tick();
}

std::multiset<int> inventoryIds(const Character &character) {
    std::multiset<int> result;
    for (InventoryConstEntry entry : character.inventory.entries())
        result.insert(static_cast<int>(entry->itemId));
    if (pParty->pPickedItem.itemId != ITEM_NULL)
        result.insert(static_cast<int>(pParty->pPickedItem.itemId));
    return result;
}

// Mouse dispatch stops at the first matching normal button, including overlap at x476.
bool clickRoutesTo(Pointi point, UIMessageType message) {
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
        if (button->uButtonType == BUTTON_TYPE_NORMAL && button->Contains(point))
            return button->msg == message;
    return false;
}

void selectCharacterTab(EngineController &game, UIMessageType message, WindowType expected) {
    check(current_screen_type == SCREEN_CHARACTERS, "Character tab capture requires the visible character screen");
    GUIButton *tab = nullptr;
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
        if (button->uButtonType == BUTTON_TYPE_NORMAL && button->msg == message) {
            tab = button;
            break;
        }
    check(tab && tab->rect.w > 0 && tab->rect.h > 0, "Missing visible native character tab button");
    const Pointi point = tab->rect.center();
    check(Recti(0, 0, 640, 480).contains(point) && clickRoutesTo(point, message),
          "Native character tab button is not reachable through the actual mouse route");
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick(2);
    check(current_screen_type == SCREEN_CHARACTERS && current_character_screen_window == expected,
          "Actual character tab click did not reach the requested skills/stats screen");
}

void storeHeldThroughUi(EngineController &game) {
    Character &character = pParty->pCharacters[0];
    const ItemId heldId = pParty->pPickedItem.itemId;
    const Sizei icon = engine->resources()->iconSize(pParty->pPickedItem.GetIconName());
    const Pointi iconOffset(itemOffset(icon.w), itemOffset(icon.h));
    for (int y = 0; y < character.inventory.gridSize().h; ++y) {
        for (int x = 0; x < character.inventory.gridSize().w; ++x) {
            const Pointi grid(x, y);
            if (!character.inventory.canAdd(grid, pParty->pPickedItem))
                continue;
            // Invert native mapToInventoryGrid: the +16 snap lands in this exact free cell.
            const Pointi point = mapFromInventoryGrid(grid, {14, 17}) + iconOffset - mouse->pickedItemOffset;
            check(mapToInventoryGrid(point + mouse->pickedItemOffset, {14, 17}, &pParty->pPickedItem) == grid,
                  "Fixture click does not target its chosen free inventory cell");
            if (!clickRoutesTo(point, UIMSG_InventoryLeftClick))
                continue;
            game.pressAndReleaseButton(BUTTON_LEFT, point);
            game.tick();
            check(pParty->pPickedItem.itemId == ITEM_NULL && character.inventory.entry(grid) &&
                  character.inventory.entry(grid)->itemId == heldId,
                  "Native UI failed to place held item at a verified free in-bounds backpack target");
            return;
        }
    }
    throw std::runtime_error("Fixture backpack has no item-sized free cell with a reachable inventory click target");
}

Json exercise(EngineController &game, const Case &entry, ItemId ordinaryRing, bool missingSkill = false) {
    Character &character = pParty->pCharacters[0];
    pParty->takeHoldingItem();
    const bool changedFace = character.uCurrentFace != entry.face;
    fixture(character, entry.face, entry.cls);
    if (changedFace)
        game.runGameRoutine([] { GameUI_LoadPlayerPortraitsAndVoices(); });
    game.goToGame();
    game.goToInventory(0);
    showEquipmentDetail(game, false);
    const Json before = sourceRules(entry.item);
    const ItemData &item = pItemTable->items[entry.item];
    Json row = {{"face", entry.face}, {"class_id", entry.cls}, {"class_name", familyName(entry.cls)},
                {"item_id", static_cast<int>(entry.item)}, {"item_name", txt::encodedToUtf8(item.name, ENCODING_WINDOWS_1252)}, {"icon", item.iconName}, {"item_type", static_cast<int>(item.type)},
                {"skill", static_cast<int>(item.skill)}, {"requested_slot", static_cast<int>(entry.slot)}, {"kind", entry.kind},
                {"missing_skill_control", missingSkill}, {"prior_items", Json::array()}};
    std::multiset<int> expected;
    for (auto [id, slot] : entry.prior) {
        check(classAllows(character, id) && expectedRaceAlignment(character, id),
              "Combination prerequisite must satisfy its native class, race and Light-path eligibility");
        put(game, id, slot);
        check(character.inventory.entry(slot) && character.inventory.entry(slot)->itemId == id,
              "Combination prerequisite did not equip through the UI");
        expected.insert(static_cast<int>(id));
        row["prior_items"].push_back({{"item_id", static_cast<int>(id)}, {"slot", static_cast<int>(slot)}});
    }
    if (item.type == ITEM_TYPE_RING) {
        for (ItemSlot slot : allRingSlots()) {
            if (slot == entry.slot)
                break;
            put(game, ordinaryRing, slot); // Real first-free-slot ring routing, with common nonunique prefills.
            check(character.inventory.entry(slot) && character.inventory.entry(slot)->itemId == ordinaryRing,
                  "Native first-free ring routing failed");
            expected.insert(static_cast<int>(ordinaryRing));
        }
    }
    if (entry.item == ITEM_QUEST_WETSUIT) {
        row["expected_allowed"] = false;
        row["skipped"] = true;
        row["reason"] = "native-MM7-underwater-suit-uses-separate-body-renderer; requires-dedicated-underwater-acceptance";
        row["source_rules"] = before;
        return row;
    }
    const bool raceAlignmentAllowed = expectedRaceAlignment(character, entry.item);
    check(character.CanEquip_RaceAndAlignmentCheck(entry.item) == raceAlignmentAllowed,
          "Native Minotaur race/Light alignment eligibility changed");
    const bool allowed = classAllows(character, entry.item) && raceAlignmentAllowed && !missingSkill;
    if (missingSkill)
        character.setSkillValue(item.skill, CombinedSkillValue::none());
    ItemSlot expectedSlot = entry.kind == "offhand-after-two-hand" ? ITEM_SLOT_MAIN_HAND : entry.slot;
    expected.insert(static_cast<int>(entry.item));
    put(game, entry.item, entry.slot);
    row["expected_allowed"] = allowed;
    row["expected_slot"] = static_cast<int>(expectedSlot);
    row["reason"] = forbidden(item) ? "intentional-minotaur-restriction" : missingSkill ? "unlearned-skill" :
        !classAllows(character, entry.item) ? "class-cannot-learn-skill" :
        !raceAlignmentAllowed ? nativeDenial(entry.item) : "native-class-and-trained-skill";
    row["party_alignment"] = "Light";
    row["race"] = static_cast<int>(character.GetRace());
    row["male"] = character.IsMale();
    row["native_race_alignment_allowed"] = raceAlignmentAllowed;
    if (allowed) {
        check(character.inventory.entry(expectedSlot) && character.inventory.entry(expectedSlot)->itemId == entry.item,
              "Expected legal item did not reach the intended equipment slot");
    } else {
        check(pParty->pPickedItem.itemId == entry.item, "Rejected item must remain held");
        check(!character.inventory.find(entry.item), "Rejected item unexpectedly entered the inventory");
    }
    if (entry.kind == "armor-and-weapon") {
        for (auto [id, slot] : entry.prior)
            check(character.inventory.entry(slot) && character.inventory.entry(slot)->itemId == id,
                  "Equipping an Axe displaced the prerequisite body armor");
    }
    check(inventoryIds(character) == expected, "Equipment routing lost or duplicated an item");
    const InventoryConstEntry offHand = character.inventory.entry(ITEM_SLOT_OFF_HAND);
    check(!character.inventory.entry(ITEM_SLOT_HELMET) && !character.inventory.entry(ITEM_SLOT_BOOTS) &&
          (!offHand || !offHand->isShield()), "Forbidden Minotaur equipment was admitted");
    const InventoryConstEntry main = character.inventory.entry(ITEM_SLOT_MAIN_HAND);
    check(!(main && main->type() == ITEM_TYPE_TWO_HANDED && character.inventory.entry(ITEM_SLOT_OFF_HAND)),
          "Two-handed weapon and offhand item coexist");
    if (pParty->pPickedItem.itemId != ITEM_NULL) {
        // Preserve rejected/swapped items using the real backpack placement route, so the capture has no held-item overlay.
        storeHeldThroughUi(game);
        check(inventoryIds(character) == expected, "Backpack placement lost or duplicated an item");
    }
    game.moveMouse(Pointi(450, 342));
    game.tick();
    check(sourceRules(entry.item) == before, "UI equipment path mutated title-native item rules");
    row["source_rules"] = before;
    return row;
}

ItemId commonRing(const std::vector<ItemId> &items) {
    for (ItemId id : items)
        if (pItemTable->items[id].type == ITEM_TYPE_RING && pItemTable->items[id].rarity == RARITY_COMMON)
            return id;
    throw std::runtime_error("No ordinary native ring available for nonunique first-free-slot controls");
}

std::filesystem::path outputRoot() {
    const char *value = std::getenv("MM7_EQUIPMENT_AUDIT_ROOT");
    check(value && *value, "Set MM7_EQUIPMENT_AUDIT_ROOT to a fresh owner-only directory under /private/tmp");
    const std::filesystem::path path(value);
    check(path.is_absolute() && path.lexically_normal() == path && std::string(value).starts_with("/private/tmp/mm7-equipment-audit/"),
          "Equipment captures must remain under /private/tmp/mm7-equipment-audit/");
    check(!std::filesystem::is_symlink(path) && std::filesystem::canonical(path) == path, "Capture output must be a real directory");
    const auto status = std::filesystem::status(path);
    check(std::filesystem::is_directory(status) && (status.permissions() &
          (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) == std::filesystem::perms::none,
          "Capture directory must have owner-only permissions");
    check(std::filesystem::is_empty(path), "Never overwrite an earlier equipment capture run");
    return path;
}

void jsonFile(const std::filesystem::path &path, const Json &value) {
    const std::string serialized = value.dump(2) + "\n";
    FileOutputStream output{Path(path.string())};
    output.write(serialized);
    output.close();
}

class Captures {
 public:
    Captures(EngineController &game, std::filesystem::path root) : _game(game), _root(std::move(root)) {}
    std::string save(RgbaImage image, std::string label) {
        check(++_calls <= 3000, "Screenshot capture-call count exceeded its declared bound");
        check(image.width() > 0 && image.height() > 0, "Unreadable/empty captured image");
        std::set<uint32_t> colors;
        for (Color color : image.pixels())
            colors.insert(color.c32());
        check(colors.size() > 8, "Blank or unreadable image");
        const Blob bytes = png::encode(image);
        const std::string digest = sha256(bytes.str());
        auto &candidates = _byDigest[digest];
        for (const std::string &canonical : candidates) {
            // The hash only narrows the lookup. Re-read the stored PNG and require exact bytes before aliasing it.
            const Blob existing = Blob::fromFile(Path((_root / canonical).string()));
            if (existing.size() == bytes.size() && existing.str() == bytes.str()) {
                ++_aliases;
                return canonical;
            }
        }
        constexpr size_t byteLimit = 1536 * 1024 * 1024;
        check(bytes.size() <= byteLimit - _bytes, "Capture run exceeded1536MiB of unique PNG write budget");
        constexpr auto minimumFreeBytes = 10ull * 1024 * 1024 * 1024;
        const auto space = std::filesystem::space(_root);
        check(space.available != static_cast<decltype(space.available)>(-1) &&
              space.available >= minimumFreeBytes + bytes.size(), "Capture would leave less than10GiB free");
        // Reserve before writing: even a failed/partial write consumes budget and must never allow the run to grow
        // beyond its declared storage bound. The admitted call number also avoids reusing a failed write's path.
        _bytes += bytes.size();
        const std::string filename = fmt::format("{:04}-{}.png", _calls - 1, label);
        FileOutputStream output{Path((_root / filename).string())};
        output.write(bytes);
        output.close();
        candidates.push_back(filename);
        ++_unique;
        return filename;
    }
    std::string screen(std::string label, bool creation = false) {
        check(!window->isVisible() && dynamic_cast<NullRenderer *>(render) == nullptr, "Capture requires a hidden real GL window");
        RgbaImage image;
        _game.runGameRoutine([&] {
            render->ClearTarget(Color(0, 0, 0));
            if (creation) {
                pGUIWindow_CurrentMenu->Update();
            } else {
                engine->drawWorld();
                engine->drawHUD();
            }
            render->flushAndScale();
            if (!creation)
                engine->drawOverlay();
            image = render->MakeFullScreenshot();
            for (Color &pixel : image.pixels())
                pixel.a = 255;
        });
        check(!window->isVisible() && !window->grabsMouse() && !window->isMouseRelative(),
              "Hidden GL window became visible or captured owner input");
        check(image.size() == Sizei(640, 480), "Capture must use native640x480 resolution");
        return save(std::move(image), std::move(label));
    }

    Json statistics() const {
        return {{"capture_calls", _calls}, {"unique_pngs", _unique}, {"exact_png_aliases", _aliases}, {"png_write_budget_bytes", _bytes}};
    }

 private:
    EngineController &_game;
    std::filesystem::path _root;
    unsigned _calls = 0;
    unsigned _unique = 0;
    unsigned _aliases = 0;
    size_t _bytes = 0;
    std::map<std::string, std::vector<std::string>> _byDigest;
};

void removeThroughUi(EngineController &game, const Case &entry, const Json &row) {
    if (row.value("skipped", false) || !row["expected_allowed"].get<bool>())
        return;
    Character &character = pParty->pCharacters[0];
    const ItemSlot slot = static_cast<ItemSlot>(row["expected_slot"].get<int>());
    const InventoryConstEntry equipped = character.inventory.entry(slot);
    check(equipped && equipped->itemId == entry.item, "Cannot remove missing equipped item");
    Pointi point(-1, -1);
    const ItemType type = pItemTable->items[entry.item].type;
    if (type == ITEM_TYPE_RING || type == ITEM_TYPE_AMULET || type == ITEM_TYPE_GAUNTLETS) {
        showEquipmentDetail(game, true);
        if (type == ITEM_TYPE_RING) {
            const int index = static_cast<int>(slot) - static_cast<int>(ITEM_SLOT_RING1);
            static constexpr std::array positions = {490, 538, 584};
            point = {positions[index % 3] + 16, (index < 3 ? 202 : 250) + 16};
        } else {
            point = type == ITEM_TYPE_AMULET ? Pointi(509, 107) : Pointi(602, 104);
        }
    } else {
        showEquipmentDetail(game, false);
        game.tick();
        bool hasVisibleHitPixel = false;
        for (int y = 0; y < 345 && point.x < 0; ++y)
            for (int x = 467; x < 640; ++x)
                if (equipmentHitMap.query({x, y}, -1) == equipped.index()) {
                    hasVisibleHitPixel = true;
                    if (!clickRoutesTo({x, y}, UIMSG_ClickPaperdoll))
                        continue;
                    point = {x, y};
                    break;
                }
        check(point.x >= 0, hasVisibleHitPixel ?
              "Equipped sprite has visible hit pixels but none route to the interactive paperdoll" :
              "Equipped item has no visible paperdoll hit pixels");
    }
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
    check(!character.inventory.entry(slot) && pParty->pPickedItem.itemId == entry.item,
          "Real equipment removal click failed or selected another overlapping item");
    pParty->takeHoldingItem(); // Discard only this isolated test fixture, never an owner profile.
}

Json modelContract(ItemId id, std::map<std::pair<int, int>, int> *uniqueOwners) {
    const ItemData &source = pItemTable->items[id];
    const auto art = minotaur::itemArt(GameTitle::MM7, id);
    const bool specialSuit = id == ITEM_QUEST_WETSUIT;
    const bool needsModel = !forbidden(source) && !arcomage::isChampionshipRing(GameTitle::MM7, id) && !specialSuit;
    if (!art) {
        const bool blaster = source.skill == SKILL_BLASTER;
        check(!needsModel || blaster, "Required native MM8 weapon/armor family has no explicit render mapping");
        return {{"mode", blaster ? "declared-no-MM8-blaster-family-native-image" : specialSuit ?
            "native-MM7-underwater-suit-renderer-not-Minotaur-model" : "native-ring-or-intentionally-forbidden-image"}};
    }
    check(art->type == source.type, "Render mapping changed the native weapon/equipment type");
    check(art->skill == source.skill || (source.skill == SKILL_CLUB && art->skill == SKILL_MACE),
          "Render model belongs to the wrong weapon/armor skill family");
    if (needsModel && source.rarity != RARITY_COMMON) {
        check(art->unique, "Unique native item was assigned an ordinary MM8 model");
        const int native = static_cast<int>(art->nativeItemId);
        const auto [where, inserted] = uniqueOwners->try_emplace(std::pair(native, art->paletteVariant), static_cast<int>(id));
        check(inserted || where->second == static_cast<int>(id), "Different unique native items share one MM8 artifact model");
    }
    return {{"mode", "explicit-MM8-render-only-mapping"}, {"native_item_id", static_cast<int>(art->nativeItemId)},
            {"type", static_cast<int>(art->type)}, {"skill", static_cast<int>(art->skill)},
            {"icon", art->iconName}, {"anchor_x", art->paperdollAnchorOffset.x}, {"anchor_y", art->paperdollAnchorOffset.y},
            {"unique", art->unique}, {"native_artifact", art->nativeArtifact}, {"palette_variant", art->paletteVariant},
            {"body_image", art->bodyImage}, {"fitted_index", art->fittedIndex},
            {"body_x", art->bodyOffset.x}, {"body_y", art->bodyOffset.y}, {"back_image", art->backImage},
            {"collar_image", art->collarImage}, {"collar_extra_image", art->collarExtraImage}};
}

bool paperdollModelTexture(std::string_view texture) {
    // HUD portrait aliases share the MM8 namespace but are outside the paperdoll scene.
    return (texture.find("mm8-minotaur") != std::string_view::npos &&
            texture.find("/pc21-") == std::string_view::npos && texture.find("/pc22-") == std::string_view::npos) ||
        texture.find("mm7-minotaur-offhand/") != std::string_view::npos;
}

Recti opaqueQuadBounds(const DrawnQuad &quad) {
    const RgbaImage image = engine->resources()->icon(quad.texture);
    check(image.width() > 0 && image.height() > 0, "Drawn paperdoll texture is unreadable");
    int left = image.width(), top = image.height(), right = 0, bottom = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image[y][x].a) {
                left = std::min(left, x);
                top = std::min(top, y);
                right = std::max(right, x + 1);
                bottom = std::max(bottom, y + 1);
            }
    check(right > left && bottom > top, "Drawn paperdoll texture has no visible pixels");
    return Recti(quad.position + Pointi(left, top), Sizei(right - left, bottom - top));
}

bool quadHasPaperdollPixels(const DrawnQuad &quad) {
    const RgbaImage image = engine->resources()->icon(quad.texture);
    const Recti overlap = Recti(quad.position, image.size()) & Recti(467, 0, 173, 345);
    if (overlap.isEmpty())
        return false;
    for (int y = overlap.y; y < overlap.y + overlap.h; ++y)
        for (int x = overlap.x; x < overlap.x + overlap.w; ++x)
            if (image[y - quad.position.y][x - quad.position.x].a)
                return true;
    return false;
}

void inspectQuads(const Case &entry, const Json &row, const std::vector<DrawnQuad> &quads) {
    const std::string body = fmt::format("mm8-minotaur/pc{}bod", entry.face - 4);
    check(std::ranges::any_of(quads, [&](const DrawnQuad &quad) {
        return quad.texture.find(body) != std::string::npos && quadHasPaperdollPixels(quad);
    }), "Minotaur body is missing");
    const RgbaImage bodyPixels = engine->resources()->icon(body);
    check(std::ranges::count_if(bodyPixels.pixels(), [](Color color) { return color.a > 0; }) > 1000,
          "Minotaur body image is blank or unreadable");
    const ItemData &item = pItemTable->items[entry.item];
    const auto model = minotaur::itemArt(GameTitle::MM7, entry.item);
    const bool allowed = row["expected_allowed"];
    if (!allowed) {
        check(std::ranges::any_of(quads, [&](const DrawnQuad &quad) {
            return ascii::noCaseEquals(quad.texture, item.iconName) && quad.position.x < 467;
        }), "Backpack item must retain its original campaign icon and grid geometry");
    }
    const bool detailOnly = item.type == ITEM_TYPE_RING || item.type == ITEM_TYPE_AMULET || item.type == ITEM_TYPE_GAUNTLETS;
    if (allowed && model && !detailOnly) {
        const std::string expectedModel = ascii::toLower(!model->bodyImage.empty() ? model->bodyImage :
            !model->backImage.empty() ? model->backImage : model->iconName);
        check(std::ranges::any_of(quads, [&](const DrawnQuad &quad) {
            // Preserve the full model/skin alias inside any fitted/offhand wrapper, and test actual pixel overlap.
            return ascii::toLower(quad.texture).find(expectedModel) != std::string::npos && quadHasPaperdollPixels(quad);
        }), "Equipped item did not draw its declared MM8 rendering model");
    }
    if (entry.kind == "armor-and-weapon") {
        for (auto [id, slot] : entry.prior) {
            const auto armorModel = minotaur::itemArt(GameTitle::MM7, id);
            check(armorModel && !armorModel->bodyImage.empty(), "Combination armor lacks a fitted native Minotaur model");
            const std::string expectedArmor = ascii::toLower(armorModel->bodyImage);
            check(std::ranges::any_of(quads, [&](const DrawnQuad &quad) {
                return ascii::toLower(quad.texture).find(expectedArmor) != std::string::npos && quadHasPaperdollPixels(quad);
            }), "Combination frame lost its equipped armor model");
        }
    }
    for (const DrawnQuad &quad : quads) {
        const std::string texture = ascii::toLower(quad.texture);
        const std::string sourceIcon = ascii::toLower(item.iconName);
        const bool ownIcon = texture == sourceIcon || texture.ends_with("/" + sourceIcon) ||
            (item.skill == SKILL_BLASTER && texture.find("item64v1") != std::string::npos);
        if (forbidden(item) && ownIcon)
            check(!quadHasPaperdollPixels(quad), "Forbidden equipment icon appeared on the paperdoll");
        if (paperdollModelTexture(quad.texture) || (ownIcon && quadHasPaperdollPixels(quad))) {
            // Ignore transparent margins while keeping all actual body/gear pixels above the HUD and on-screen.
            check(Recti(0, 0, 640, 345).contains(opaqueQuadBounds(quad)),
                  "Visible Minotaur/equipment pixels exceed the paperdoll scene bounds");
        }
    }
    if (allowed && !model && !detailOnly) {
        const std::string source = ascii::toLower(item.iconName);
        check(std::ranges::any_of(quads, [&](const DrawnQuad &quad) {
            const std::string texture = ascii::toLower(quad.texture);
            const bool nativeBlaster = item.skill == SKILL_BLASTER && texture.find("item64v1") != std::string::npos;
            return (texture.find(source) != std::string::npos || nativeBlaster) && quadHasPaperdollPixels(quad);
        }), "Equipped native fallback model is missing");
    }
}

} // namespace

GAME_TEST(MM7MinotaurEquipmentAudit, ExhaustiveLegalUiCatalogue) {
    if (!minotaur::ready(GameTitle::MM7))
        GTEST_SKIP() << "Requires configured native MM8 Minotaur resources and ENROTH_MM7_MINOTAUR_CLERIC=1";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    begin(game);
    auto quads = tapes.hudQuads();
    test.startTaping();
    const std::vector<ItemId> items = equipment();
    const ItemId ring = commonRing(items);
    const std::vector<Case> matrix = cases(items);
    unsigned errors = 0;
    std::map<std::pair<int, int>, int> uniqueModels;
    for (ItemId id : items) {
        try {
            const Json before = sourceRules(id);
            (void) modelContract(id, &uniqueModels);
            check(sourceRules(id) == before, "Lazy render mapping mutated source rules");
        } catch (const std::exception &error) {
            ++errors;
            ADD_FAILURE() << "item=" << static_cast<int>(id) << ": " << error.what();
        }
    }
    for (const Case &entry : matrix) {
        SCOPED_TRACE(fmt::format("face={} class={} item={} slot={} case={}", entry.face, entry.cls,
                     static_cast<int>(entry.item), static_cast<int>(entry.slot), entry.kind));
        try {
            const Json row = exercise(game, entry, ring);
            if (!row.value("skipped", false))
                inspectQuads(entry, row, std::vector<DrawnQuad>(quads.back().begin(), quads.back().end()));
            removeThroughUi(game, entry, row);
            if (entry.kind == "single" && requiresSkill(pItemTable->items[entry.item]) && !forbidden(pItemTable->items[entry.item])) {
                fixture(pParty->pCharacters[0], entry.face, entry.cls);
                if (classAllows(pParty->pCharacters[0], entry.item))
                    (void) exercise(game, entry, ring, true);
            }
        } catch (const std::exception &error) {
            ++errors;
            ADD_FAILURE() << error.what();
        }
    }
    EXPECT_EQ(errors, 0u);
}

GAME_TEST(MM7MinotaurEquipmentAudit, DISABLED_HiddenGlItemAndPortraitCatalogue) {
    if (!minotaur::ready(GameTitle::MM7))
        GTEST_SKIP() << "Requires configured native MM8 Minotaur resources and ENROTH_MM7_MINOTAUR_CLERIC=1";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    ASSERT_EQ(ufs->displayPath(""), "ramfs://");
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_FALSE(window->isMouseRelative());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::filesystem::path root = outputRoot();
    Captures capture(game, root);
    Json manifest = {{"game", "MM7"}, {"hidden_gl", true}, {"complete", false}, {"passed", false},
        {"case_limit", 2300}, {"image_limit", 3000}, {"byte_limit", 1536 * 1024 * 1024}, {"cases", Json::array()},
        {"capture_policy", {{"deduplication", "exact encoded PNG bytes only"},
            {"lookup", "SHA256, then Blob::fromFile and exact stored-byte comparison; hash collisions never alias"},
            {"canonical_path", "first successfully written PNG with identical bytes"},
            {"image_limit_scope", "all capture calls, including aliases and failed attempts"},
            {"byte_limit_scope", "PNG write budget after deduplication; partial/failed writes reserve their full size"},
            {"minimum_free_bytes", 10ull * 1024 * 1024 * 1024}, {"similarity_matching", false}}},
        {"portraits", Json::array()}, {"boundary", "Real UI with ordinary promoted Light class caps and invested rank10. "
            "Native Champion controls preserve Minotaur racial bans. Explicit rejected/unsupported items are not legal visual coverage. "
            "No combat, underwater-suit, campaign-completion or human hand-fit acceptance claim."}};
    begin(game);
    auto quads = tapes.hudQuads();
    test.startTaping();
    const std::vector<ItemId> items = equipment();
    const std::vector<Case> matrix = cases(items);
    const ItemId ring = commonRing(items);
    manifest["catalogue_items"] = Json::array();
    for (ItemId id : items)
        manifest["catalogue_items"].push_back(static_cast<int>(id));
    manifest["planned_case_count"] = matrix.size();
    manifest["capture_statistics"] = capture.statistics();
    jsonFile(root / "manifest.json", manifest);
    unsigned errors = 0;
    std::map<std::pair<int, int>, int> uniqueModels;
    for (const Case &entry : matrix) {
        Json row = {{"face", entry.face}, {"class_id", entry.cls}, {"item_id", static_cast<int>(entry.item)},
                    {"requested_slot", static_cast<int>(entry.slot)}, {"kind", entry.kind}};
        try {
            row = exercise(game, entry, ring);
            row["image"] = capture.screen(fmt::format("face{}-class{}-item{}-slot{}-{}", entry.face, entry.cls,
                static_cast<int>(entry.item), static_cast<int>(entry.slot), entry.kind));
            const std::vector<DrawnQuad> drawn(quads.back().begin(), quads.back().end());
            row["observed_models"] = Json::array();
            for (const DrawnQuad &quad : drawn) {
                const std::string texture = ascii::toLower(quad.texture);
                const std::string source = ascii::toLower(pItemTable->items[entry.item].iconName);
                const bool sourceIcon = texture == source || texture.ends_with("/" + source) ||
                    (pItemTable->items[entry.item].skill == SKILL_BLASTER && texture.find("item64v1") != std::string::npos);
                if ((paperdollModelTexture(quad.texture) || sourceIcon) && quadHasPaperdollPixels(quad)) {
                    const Recti opaque = opaqueQuadBounds(quad);
                    row["observed_models"].push_back({{"texture", quad.texture}, {"x", quad.position.x}, {"y", quad.position.y},
                        {"opaque_x", opaque.x}, {"opaque_y", opaque.y}, {"opaque_width", opaque.w}, {"opaque_height", opaque.h}});
                }
            }
            row["required_model_skill_family"] = static_cast<int>(pItemTable->items[entry.item].skill);
            row["model_contract"] = modelContract(entry.item, &uniqueModels);
            if (!row.value("skipped", false))
                inspectQuads(entry, row, drawn);
            const ItemType type = pItemTable->items[entry.item].type;
            const bool hasMappedModel = minotaur::itemArt(GameTitle::MM7, entry.item).has_value();
            row["paperdoll_mode"] = (type == ITEM_TYPE_RING || type == ITEM_TYPE_AMULET || type == ITEM_TYPE_GAUNTLETS) ?
                "accessory-detail-only-no-fitted-body-layer" : (type == ITEM_TYPE_BELT || type == ITEM_TYPE_CLOAK || type == ITEM_TYPE_BOW) ?
                (hasMappedModel ? "borrowed-native-MM8-layer-or-model" : "native-inventory-icon-fallback") : "body-layer-or-weapon";
            if (row["expected_allowed"].get<bool>() && (type == ITEM_TYPE_RING || type == ITEM_TYPE_AMULET || type == ITEM_TYPE_GAUNTLETS)) {
                showEquipmentDetail(game, true);
                row["detail_image"] = capture.screen(fmt::format("face{}-item{}-slot{}-detail", entry.face,
                    static_cast<int>(entry.item), static_cast<int>(entry.slot)));
                const auto accessoryModel = minotaur::itemArt(GameTitle::MM7, entry.item);
                const std::string accessoryIcon = accessoryModel ? accessoryModel->iconName : pItemTable->items[entry.item].iconName;
                check(std::ranges::any_of(quads.back(), [&](const DrawnQuad &quad) {
                    return ascii::noCaseEquals(quad.texture, accessoryIcon) && quad.position.x >= 467;
                }), "Equipped accessory is absent from the native detail screen");
            }
            check(sourceRules(entry.item) == row["source_rules"], "Mapping/render mutated source item rules");
            removeThroughUi(game, entry, row);
            row["ui_removal_verified"] = row["expected_allowed"].get<bool>();
        } catch (const std::exception &error) {
            ++errors;
            row["error"] = error.what();
            ADD_FAILURE() << "face=" << entry.face << " class=" << entry.cls << " item=" << static_cast<int>(entry.item) << ": " << error.what();
        }
        manifest["cases"].push_back(std::move(row));
        if (manifest["cases"].size() % 16 == 0 || manifest["cases"].back().contains("error")) {
            manifest["capture_statistics"] = capture.statistics();
            jsonFile(root / "manifest.json", manifest);
        }
    }
    for (int face : {25, 26}) {
        game.runGameRoutine([&] {
            fixture(pParty->pCharacters[0], face, 58);
            GameUI_LoadPlayerPortraitsAndVoices();
        });
        game.goToGame();
        game.goToInventory(0);
        manifest[fmt::format("face{}-inventory", face)] = capture.screen(fmt::format("face{}-inventory", face));
        selectCharacterTab(game, UIMSG_ClickSkillsBtn, WINDOW_CHARACTER_SKILLS);
        manifest[fmt::format("face{}-skills", face)] = capture.screen(fmt::format("face{}-skills", face));
        selectCharacterTab(game, UIMSG_ClickStatsBtn, WINDOW_CHARACTER_STATS);
        manifest[fmt::format("face{}-stats", face)] = capture.screen(fmt::format("face{}-stats", face));
        const std::string resource = fmt::format("mm8-minotaur/pc{}-01", face - 4);
        manifest["portraits"].push_back({{"face", face}, {"frame", 1}, {"resource", resource},
            {"kind", "normal-native-portrait-resource-plus-live-stats-context"},
            {"image", capture.save(engine->resources()->icon(resource), fmt::format("face{}-portrait01", face))}});
    }

    manifest["complete"] = true;
    manifest["passed"] = errors == 0;
    manifest["errors"] = errors;
    manifest["capture_statistics"] = capture.statistics();
    jsonFile(root / "manifest.json", manifest);
    EXPECT_EQ(errors, 0u);
}
