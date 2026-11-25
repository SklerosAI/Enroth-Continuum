#include "MM6ItemUse.h"

#include <cassert>
#include <utility>

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6Executable.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/MM6/MM6ScreenOverlays.h"
#include "Engine/MM6/MM6SpellEffectGuard.h"
#include "Engine/MM6/MM6SpellItems.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Spells/CastSpellInfo.h"

#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"

namespace mm6 {

static constexpr int kScrollTargetsReader = 0x100; // Bit of the queued scroll request, the spell lands on the reader.

bool refuseUnadmittedSpell(SpellId spell) {
    if (!shouldRefusePlayerSpell(spell))
        return false;
    engine->_statusBar->setEvent("This Might & Magic VI spell is not available yet");
    pAudioPlayer->playUISound(SOUND_error);
    return true;
}

void useHeldScroll(int readerIndex, bool isPortraitClick) {
    Character &reader = pParty->pCharacters[readerIndex];
    const ItemId scroll = pParty->pPickedItem.itemId;
    const SpellId spell = mm6::spellForScroll(scroll);
    const bool fix = engine->config->gameplay.FixInfiniteScrolls.value();

    if (current_screen_type == SCREEN_CASTING)
        return;
    if (!reader.CanAct()) {
        engine->_statusBar->setEvent(LSTR_THAT_PLAYER_IS_S, localization->characterConditionName(reader.GetMajorConditionIdx()));
        pAudioPlayer->playUISound(SOUND_error);
        return;
    }
    const bool hasTurn = !pParty->bTurnBasedModeOn || (pParty->hasActiveCharacter() && pParty->activeCharacterIndex() == readerIndex);
    if (fix && (reader.timeToRecovery || !hasTurn)) {
        engine->_statusBar->setEvent(LSTR_PLAYER_IS_NOT_ACTIVE);
        pAudioPlayer->playUISound(SOUND_error);
        return;
    }
    if (refuseUnadmittedSpell(spell))
        return;

    if (isItemTargetSpell(spell)) {
        pParty->takeHoldingItem(); // The item screen needs a free cursor.
        pGUIWindow_CurrentMenu = nullptr;
        current_screen_type = SCREEN_GAME;
        pushSpellOrRangedAttack(spell, readerIndex, SCROLL_OR_NPC_SPELL_SKILL_VALUE, ON_CAST_CastViaScroll);
        return;
    }

    engine->_messageQueue->addMessageNextFrame(UIMSG_SpellScrollUse, std::to_underlying(scroll),
                                               readerIndex | (isPortraitClick && !fix ? kScrollTargetsReader : 0));
    if (current_screen_type != SCREEN_GAME && pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType != WINDOW_NULL)
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
}

void castHeldScroll(ItemId scroll, int request) {
    const int readerIndex = request & ~kScrollTargetsReader;
    SpellCastFlags flags = ON_CAST_CastViaScroll;
    if (request & kScrollTargetsReader)
        flags |= ON_CAST_TargetIsParty;

    if (engine->config->gameplay.FixInfiniteScrolls.value())
        pParty->takeHoldingItem();
    pushSpellOrRangedAttack(mm6::spellForScroll(scroll), readerIndex, SCROLL_OR_NPC_SPELL_SKILL_VALUE, flags);
    if (pParty->pPickedItem.itemId == scroll) // Otherwise a cast that asks for a target has put the scroll back into the backpack.
        pParty->takeHoldingItem();
}

SpellId wandSpell(ItemId wand) {
    assert(std::to_underlying(wand) >= 135 && std::to_underlying(wand) <= 159);
    return static_cast<SpellId>(executable().i32(0x4BE0CC + 4 * std::to_underlying(wand)));
}

void castHirelingBuff(SpellId spell) {
    assert(spell == SPELL_BLESS || spell == SPELL_HEROISM);
    const CharacterBuff buff = spell == SPELL_BLESS ? CHARACTER_BUFF_BLESS : CHARACTER_BUFF_HEROISM;
    for (Character &character : pParty->pCharacters) {
        character.pCharacterBuffs[buff].Apply(pParty->GetPlayingTime() + Duration::fromHours(2), MASTERY_MASTER, 5, 0, -1);
        sparklePortrait(spell == SPELL_BLESS ? 5010 : 5060, character.characterIndex());
    }
    pAudioPlayer->playSpellSound(spell, false, SOUND_MODE_UI);
}

} // namespace mm6
