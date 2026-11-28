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
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/MM6/MM6CreationRules.h"
#include "Engine/MM6/MM6CustomItemIds.h"
#include "Engine/MM6/MM6ScopedNewGameSave.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Mods/MinotaurItemArt.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/ItemGrid.h"

#include "Io/Mouse.h"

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
    static constexpr std::array names = {"Knight", "Cleric", "Sorcerer", "Paladin", "Archer", "Druid", "Minotaur-Cleric"};
    return names.at(cls / 3);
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
    character.uVoiceID = face - 12;
    character.conditions.resetAll();
    character.pActiveSkills.fill(CombinedSkillValue::none());
    character.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
    character.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
    // This represents ordinary post-training MM6 investment. Never inject a skill this class cannot learn.
    for (Skill skill : allVisibleSkills())
        if (mm6::classLearnsSkill(character, skill))
            character.setSkillValue(skill, CombinedSkillValue(8, MASTERY_MASTER));
}

bool classAllows(Character &character, ItemId id) {
    const ItemData &item = pItemTable->items[id];
    return !forbidden(item) && (!requiresSkill(item) || mm6::classLearnsSkill(character, item.skill));
}

void clickFaceNext(EngineController &game, int character) {
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons) {
        if (button->msg == UIMSG_PlayerCreation_FaceNext && button->msg_param == character) {
            game.pressAndReleaseButton(BUTTON_LEFT, button->rect.center());
            game.tick();
            return;
        }
    }
    throw std::runtime_error("Missing native creation face-next button");
}

void begin(EngineController &game, const std::function<void()> &creation = {}) {
    std::unique_ptr<mm6::ScopedChestMapLoadOptIn> optIn;
    mm6::testing::setNewGameSaveOverride([] {
        auto map = mm6::prepareNewGameMM6FromLoadedMaps();
        pMapDeltas.swap(map.session.staged.worldAndVisuals.world.mapDeltas);
        mm6::chestTitleState() = map.session.staged.worldAndVisuals.chestTitle;
    });
    MM_AT_SCOPE_EXIT(mm6::testing::setNewGameSaveOverride({}));
    game.runGameRoutine([&] { optIn = std::make_unique<mm6::ScopedChestMapLoadOptIn>(); });
    MM_AT_SCOPE_EXIT(game.runGameRoutine([&] { optIn.reset(); }));
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Class18");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    game.pressGuiButton("PartyCreation_Class18");
    game.tick();
    clickFaceNext(game, 1);
    check(pParty->pCharacters.size() == 4 && pParty->pCharacters[0].uCurrentFace == 12 &&
          pParty->pCharacters[1].uCurrentFace == 13, "Creation must retain four members and both Minotaur appearances");
    if (creation)
        creation();
    game.runGameRoutine([] {
        for (Character &character : pParty->pCharacters) {
            for (int order = 4; order <= 12 && character.GetSkillIdxByOrder(3) == SKILL_INVALID; ++order) {
                Skill skill = character.GetSkillIdxByOrder(order);
                if (skill != SKILL_INVALID && !character.getSkillValue(skill))
                    character.setSkillValue(skill, CombinedSkillValue::novice());
            }
            check(character.GetSkillIdxByOrder(3) != SKILL_INVALID, "Creation requires four ordinary skills");
        }
        for (int pass = 0; pass < 100 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++pass)
            for (Character &character : pParty->pCharacters)
                for (Attribute attribute : allStatAttributes())
                    character.IncreaseAttribute(attribute);
        check(CharacterCreation_GetUnspentAttributePointCount() == 0, "Native creation budget could not be spent");
    });
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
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
        if (!mm6::isNativeOrCustomItemId(static_cast<unsigned>(id)))
            continue;
        const ItemData &item = pItemTable->items[id];
        if (!item.iconName.empty() && item.type >= ITEM_TYPE_SINGLE_HANDED && item.type <= ITEM_TYPE_WAND)
            result.push_back(id);
    }
    check(!result.empty() && result.size() < 400, "Unexpected native equipment catalogue size");
    for (int id : {299, 399, 581})
        check(std::ranges::find(result, static_cast<ItemId>(id)) != result.end(), "Missing custom trilogy ring definition");
    return result;
}

std::vector<ItemSlot> slots(const ItemData &item, bool legalClass) {
    if (item.type == ITEM_TYPE_RING)
        return {ITEM_SLOT_RING1, ITEM_SLOT_RING2, ITEM_SLOT_RING3, ITEM_SLOT_RING4, ITEM_SLOT_RING5, ITEM_SLOT_RING6};
    if (item.type == ITEM_TYPE_SINGLE_HANDED || item.type == ITEM_TYPE_TWO_HANDED || item.type == ITEM_TYPE_WAND) {
        if (legalClass && item.type != ITEM_TYPE_TWO_HANDED && (item.skill == SKILL_SWORD || item.skill == SKILL_DAGGER))
            return {ITEM_SLOT_MAIN_HAND, ITEM_SLOT_OFF_HAND};
        return {ITEM_SLOT_MAIN_HAND};
    }
    return {itemSlotsForItemType(item.type)[0]};
}

std::vector<Case> cases(const std::vector<ItemId> &items) {
    std::vector<Case> result;
    Character &character = pParty->pCharacters[0];
    for (int face : {12, 13}) {
        for (ItemId id : items) {
            std::vector<int> classes = {18, 0};
            bool anyLegal = false;
            for (int cls : classes) {
                fixture(character, face, cls);
                anyLegal |= classAllows(character, id);
            }
            if (!anyLegal && !forbidden(pItemTable->items[id])) {
                for (int cls : {3, 6, 9, 12, 15}) {
                    fixture(character, face, cls);
                    if (classAllows(character, id)) {
                        classes.push_back(cls);
                        anyLegal = true;
                        break;
                    }
                }
                check(anyLegal, "A native equipment item has no legal native class fixture");
            }
            for (int cls : classes) {
                fixture(character, face, cls);
                for (ItemSlot slot : slots(pItemTable->items[id], classAllows(character, id)))
                    result.push_back({face, cls, id, slot});
            }
        }
        // Every body armor sees both the one-handed and two-handed poses when the class can legitimately learn them.
        for (int cls : {18, 0}) {
            fixture(character, face, cls);
            ItemId one = ITEM_NULL;
            ItemId two = ITEM_NULL;
            for (ItemId id : items) {
                const ItemData &item = pItemTable->items[id];
                if (!classAllows(character, id))
                    continue;
                if (one == ITEM_NULL && item.type == ITEM_TYPE_SINGLE_HANDED &&
                    item.skill != SKILL_SWORD && item.skill != SKILL_DAGGER)
                    one = id;
                if (two == ITEM_NULL && item.type == ITEM_TYPE_TWO_HANDED)
                    two = id;
            }
            for (ItemId armor : items) {
                if (pItemTable->items[armor].type != ITEM_TYPE_ARMOUR || !classAllows(character, armor))
                    continue;
                for (ItemId weapon : {one, two})
                    if (weapon != ITEM_NULL)
                        result.push_back({face, cls, weapon, ITEM_SLOT_MAIN_HAND, "armor-and-weapon", {{armor, ITEM_SLOT_ARMOUR}}});
            }
        }
        fixture(character, face, 0);
        std::map<Skill, ItemId> representatives;
        for (ItemId id : items)
            if (classAllows(character, id) && pItemTable->items[id].type <= ITEM_TYPE_TWO_HANDED)
                representatives.try_emplace(pItemTable->items[id].skill, id);
        check(representatives.contains(SKILL_SWORD) && representatives.contains(SKILL_DAGGER) &&
              representatives.contains(SKILL_STAFF), "Native Knight needs legitimate dual-wield and two-hand controls");
        const ItemId dagger = representatives.at(SKILL_DAGGER);
        const ItemId staff = representatives.at(SKILL_STAFF);
        for (auto [skill, weapon] : representatives) {
            if (pItemTable->items[weapon].type != ITEM_TYPE_TWO_HANDED)
                result.push_back({face, 0, dagger, ITEM_SLOT_OFF_HAND, "native-weapon-plus-offhand", {{weapon, ITEM_SLOT_MAIN_HAND}}});
        }
        result.push_back({face, 0, staff, ITEM_SLOT_MAIN_HAND, "two-hand-after-offhand", {{dagger, ITEM_SLOT_OFF_HAND}}});
        result.push_back({face, 0, dagger, ITEM_SLOT_OFF_HAND, "offhand-after-two-hand", {{staff, ITEM_SLOT_MAIN_HAND}}});
        fixture(character, face, 18);
        const ItemId axe = representatives.at(SKILL_AXE);
        check(classAllows(character, axe) && classAllows(character, dagger) &&
              classAllows(character, representatives.at(SKILL_SWORD)), "Minotaur-Cleric needs learnable Axe, Dagger and Sword");
        for (ItemId offhand : {dagger, representatives.at(SKILL_SWORD)})
            result.push_back({face, 18, offhand, ITEM_SLOT_OFF_HAND, "minotaur-axe-plus-offhand", {{axe, ITEM_SLOT_MAIN_HAND}}});
    }
    check(result.size() < 2200, "Equipment matrix exceeds its explicit bounded case count");
    return result;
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
    fixture(character, entry.face, entry.cls);
    game.runGameRoutine([] { GameUI_LoadPlayerPortraitsAndVoices(); });
    game.goToGame();
    game.goToInventory(0);
    showEquipmentDetail(game, false);
    const ItemData &item = pItemTable->items[entry.item];
    Json row = {{"face", entry.face}, {"class_id", entry.cls}, {"class_name", familyName(entry.cls)},
                {"item_id", static_cast<int>(entry.item)}, {"item_name", txt::encodedToUtf8(item.name, ENCODING_WINDOWS_1252)}, {"icon", item.iconName}, {"item_type", static_cast<int>(item.type)},
                {"skill", static_cast<int>(item.skill)}, {"requested_slot", static_cast<int>(entry.slot)}, {"kind", entry.kind},
                {"missing_skill_control", missingSkill}, {"prior_items", Json::array()}};
    std::multiset<int> expected;
    for (auto [id, slot] : entry.prior) {
        check(classAllows(character, id), "Combination prerequisite is not legitimately learnable by its class");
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
    const bool allowed = classAllows(character, entry.item) && !missingSkill && entry.kind != "two-hand-after-offhand";
    if (missingSkill)
        character.setSkillValue(item.skill, CombinedSkillValue::none());
    ItemSlot expectedSlot = entry.kind == "offhand-after-two-hand" ? ITEM_SLOT_MAIN_HAND : entry.slot;
    expected.insert(static_cast<int>(entry.item));
    put(game, entry.item, entry.slot);
    row["expected_allowed"] = allowed;
    row["expected_slot"] = static_cast<int>(expectedSlot);
    row["reason"] = forbidden(item) ? "intentional-minotaur-restriction" : missingSkill ? "unlearned-skill" :
        !classAllows(character, entry.item) ? "class-cannot-learn-skill" : entry.kind == "two-hand-after-offhand" ?
        "two-hand-offhand-conflict" : "native-class-and-trained-skill";
    if (allowed) {
        check(character.inventory.entry(expectedSlot) && character.inventory.entry(expectedSlot)->itemId == entry.item,
              "Expected legal item did not reach the intended equipment slot");
    } else {
        check(pParty->pPickedItem.itemId == entry.item, "Rejected item must remain held");
        check(!character.inventory.find(entry.item), "Rejected item unexpectedly entered the inventory");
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
    return row;
}

ItemId commonRing(const std::vector<ItemId> &items) {
    for (ItemId id : items)
        if (pItemTable->items[id].type == ITEM_TYPE_RING && pItemTable->items[id].rarity == RARITY_COMMON)
            return id;
    throw std::runtime_error("No ordinary native ring available for nonunique first-free-slot controls");
}

std::filesystem::path outputRoot() {
    const char *value = std::getenv("MM6_EQUIPMENT_AUDIT_ROOT");
    check(value && *value, "Set MM6_EQUIPMENT_AUDIT_ROOT to a fresh owner-only directory under /private/tmp");
    const std::filesystem::path path(value);
    check(path.is_absolute() && path.lexically_normal() == path && std::string(value).starts_with("/private/tmp/mm6-equipment-audit/"),
          "Equipment captures must remain under /private/tmp/mm6-equipment-audit/");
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
        check(++_calls <= 2400, "Screenshot capture-call count exceeded its declared bound");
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
        constexpr size_t byteLimit = 1024 * 1024 * 1024;
        check(bytes.size() <= byteLimit - _bytes, "Capture run exceeded1GiB of unique PNG write budget");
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
        });
        check(!window->isVisible(), "Hidden GL window became visible");
        check(image.size() == Sizei(640, 480), "Capture must use native640x480 resolution");
        for (Color &pixel : image.pixels())
            pixel.a = 255;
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
    if (!row["expected_allowed"].get<bool>())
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
    const auto art = minotaur::itemArt(GameTitle::MM6, id);
    const bool needsModel = source.type == ITEM_TYPE_SINGLE_HANDED || source.type == ITEM_TYPE_TWO_HANDED ||
        source.type == ITEM_TYPE_WAND || source.type == ITEM_TYPE_ARMOUR;
    if (!art) {
        const bool blaster = source.skill == SKILL_BLASTER;
        check(!needsModel || blaster, "Required native MM8 weapon/armor family has no explicit render mapping");
        return {{"mode", blaster ? "declared-no-MM8-blaster-family-native-image" : "native-accessory-or-rejected-image"}};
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
            {"body_image", art->bodyImage}, {"fitted_index", art->fittedIndex}};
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
    const std::string body = fmt::format("mm8-minotaur/pc{}bod", entry.face + 9);
    check(std::ranges::any_of(quads, [&](const DrawnQuad &quad) {
        return quad.texture.find(body) != std::string::npos && quadHasPaperdollPixels(quad);
    }), "Minotaur body is missing");
    const RgbaImage bodyPixels = engine->resources()->icon(body);
    check(std::ranges::count_if(bodyPixels.pixels(), [](Color color) { return color.a > 0; }) > 1000,
          "Minotaur body image is blank or unreadable");
    const ItemData &item = pItemTable->items[entry.item];
    const auto model = minotaur::itemArt(GameTitle::MM6, entry.item);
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

GAME_TEST(MM6MinotaurEquipment, ExhaustiveLegalUiCatalogue) {
    if (!minotaur::ready(GameTitle::MM6))
        GTEST_SKIP() << "Requires configured native MM8 Minotaur resources and ENROTH_MM6_MINOTAUR_CLERIC=1";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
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
            (void) modelContract(id, &uniqueModels);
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

GAME_TEST(MM6MinotaurEquipment, DISABLED_HiddenGlItemAndPortraitCatalogue) {
    if (!minotaur::ready(GameTitle::MM6))
        GTEST_SKIP() << "Requires configured native MM8 Minotaur resources and ENROTH_MM6_MINOTAUR_CLERIC=1";
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::filesystem::path root = outputRoot();
    Captures capture(game, root);
    Json manifest = {{"game", "MM6"}, {"hidden_gl", true}, {"complete", false}, {"passed", false},
        {"case_limit", 2200}, {"image_limit", 2400}, {"byte_limit", 1024 * 1024 * 1024}, {"cases", Json::array()},
        {"capture_policy", {{"deduplication", "exact encoded PNG bytes only"},
            {"lookup", "SHA256, then Blob::fromFile and exact stored-byte comparison; hash collisions never alias"},
            {"canonical_path", "first successfully written PNG with identical bytes"},
            {"image_limit_scope", "all capture calls, including aliases and failed attempts"},
            {"byte_limit_scope", "PNG write budget after deduplication; partial/failed writes reserve their full size"},
            {"minimum_free_bytes", 10ull * 1024 * 1024 * 1024}, {"similarity_matching", false}}},
        {"portraits", Json::array()}, {"boundary", "Equipment uses real UI routes and only class-learnable Master8 fixtures. "
            "Native Knight Minotaur appearances cover weapons denied to Minotaur-Cleric. "
            "No combat, campaign completion or human visual acceptance claim."}};
    manifest["capture_statistics"] = capture.statistics();
    jsonFile(root / "manifest.json", manifest);
    begin(game, [&] { manifest["creation"] = capture.screen("both-minotaurs-creation", true); });
    auto quads = tapes.hudQuads();
    test.startTaping();
    const std::vector<ItemId> items = equipment();
    const std::vector<Case> matrix = cases(items);
    const ItemId ring = commonRing(items);
    manifest["catalogue_items"] = Json::array();
    for (ItemId id : items)
        manifest["catalogue_items"].push_back(static_cast<int>(id));
    manifest["planned_case_count"] = matrix.size();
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
            inspectQuads(entry, row, drawn);
            const ItemType type = pItemTable->items[entry.item].type;
            const bool hasMappedModel = minotaur::itemArt(GameTitle::MM6, entry.item).has_value();
            row["paperdoll_mode"] = (type == ITEM_TYPE_RING || type == ITEM_TYPE_AMULET || type == ITEM_TYPE_GAUNTLETS) ?
                "accessory-detail-only-no-fitted-body-layer" : (type == ITEM_TYPE_BELT || type == ITEM_TYPE_CLOAK || type == ITEM_TYPE_BOW) ?
                (hasMappedModel ? "borrowed-native-MM8-layer-or-model" : "native-inventory-icon-fallback") : "body-layer-or-weapon";
            if (row["expected_allowed"].get<bool>() && (type == ITEM_TYPE_RING || type == ITEM_TYPE_AMULET || type == ITEM_TYPE_GAUNTLETS)) {
                showEquipmentDetail(game, true);
                row["detail_image"] = capture.screen(fmt::format("face{}-item{}-slot{}-detail", entry.face,
                    static_cast<int>(entry.item), static_cast<int>(entry.slot)));
                const auto accessoryModel = minotaur::itemArt(GameTitle::MM6, entry.item);
                const std::string accessoryIcon = accessoryModel ? accessoryModel->iconName : pItemTable->items[entry.item].iconName;
                check(std::ranges::any_of(quads.back(), [&](const DrawnQuad &quad) {
                    return ascii::noCaseEquals(quad.texture, accessoryIcon) && quad.position.x >= 467;
                }), "Equipped accessory is absent from the native detail screen");
            }
            removeThroughUi(game, entry, row);
            row["ui_removal_verified"] = true;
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
    for (int face : {12, 13}) {
        game.runGameRoutine([&] {
            fixture(pParty->pCharacters[0], face, 18);
            GameUI_LoadPlayerPortraitsAndVoices();
        });
        game.goToGame();
        game.goToInventory(0);
        manifest[fmt::format("face{}-inventory", face)] = capture.screen(fmt::format("face{}-inventory", face));
        selectCharacterTab(game, UIMSG_ClickSkillsBtn, WINDOW_CHARACTER_SKILLS);
        manifest[fmt::format("face{}-skills", face)] = capture.screen(fmt::format("face{}-skills", face));
        selectCharacterTab(game, UIMSG_ClickStatsBtn, WINDOW_CHARACTER_STATS);
        manifest[fmt::format("face{}-stats", face)] = capture.screen(fmt::format("face{}-stats", face));
        for (int frame = 1; frame <= 53; ++frame) {
            const std::string resource = fmt::format("mm8-minotaur/pc{}-{:02}", face + 9, frame);
            manifest["portraits"].push_back({{"face", face}, {"frame", frame}, {"resource", resource},
                {"kind", "real-framed-native-resource-not-live-expression-playback"},
                {"image", capture.save(engine->resources()->icon(resource), fmt::format("face{}-portrait{:02}", face, frame))}});
        }
    }
    manifest["complete"] = true;
    manifest["passed"] = errors == 0;
    manifest["errors"] = errors;
    manifest["capture_statistics"] = capture.statistics();
    jsonFile(root / "manifest.json", manifest);
    EXPECT_EQ(errors, 0u);
}
