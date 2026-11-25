#include "MM6ScreenOverlays.h"

#include <array>
#include <cassert>
#include <utility>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"

#include "Library/Geometry/Point.h"
#include "Library/Geometry/Rect.h"

#include "Utility/Math/TrigLut.h"

namespace mm6 {

namespace {

enum class SparkleTargets {
    SPARKLE_NONE,
    SPARKLE_ALL, // Every character.
    SPARKLE_TARGET, // The character the spell was cast on.
    SPARKLE_ALL_ABOVE_NOVICE, // The target at Normal, everyone above.
    SPARKLE_ALL_AT_MASTER, // Everyone at Master, the target below.
};
using enum SparkleTargets;

struct PortraitIcon {
    CharacterBuff buff;
    int overlayId;
    std::array<Pointi, 4> centers; // By character.
};

struct ViewIcon {
    int overlayId;
    Pointi center;
};

} // namespace

/**
 * Portrait icons of the five buffs MM6.exe shows on a portrait, in the order of its overlay position codes 310 to 350.
 * MM6.exe keeps them in its overlay list while the buff lasts.
 */
static constexpr std::array<PortraitIcon, 5> portraitIcons = {{
    {CHARACTER_BUFF_BLESS, 10000, {{{19, 456}, {132, 456}, {245, 456}, {357, 456}}}},
    {CHARACTER_BUFF_HEROISM, 10001, {{{31, 468}, {144, 468}, {257, 468}, {369, 468}}}},
    {CHARACTER_BUFF_HASTE, 10002, {{{50, 472}, {163, 472}, {276, 472}, {388, 472}}}},
    {CHARACTER_BUFF_SHIELD, 10003, {{{69, 468}, {182, 468}, {295, 468}, {407, 468}}}},
    {CHARACTER_BUFF_STONESKIN, 10004, {{{82, 469}, {195, 469}, {308, 469}, {420, 469}}}},
}};

static constexpr std::array<Pointi, 4> portraitSparkleCenters = {{{51, 422}, {163, 422}, {276, 422}, {388, 422}}}; // Position codes 100 to 103.

static constexpr ViewIcon waterWalkIcon = {10005, {40, 326}}; // Position code 201.
static constexpr ViewIcon guardianAngelIcon = {10007, {23, 24}}; // Position code 202.
static constexpr ViewIcon flyIcon = {10008, {447, 17}}; // Position code 203.

static constexpr PartyBuff PARTY_BUFF_GUARDIAN_ANGEL = static_cast<PartyBuff>(8); // MM6 buffs keep their original slots.

/**
 * Animation clocks of the Fly and Water Walk icons. MM6.exe runs them only while the party flies or stands on water, so
 * a stopped icon keeps its frame.
 */
struct ViewIconClocks {
    Duration fly;
    Duration waterWalk;
};

static ViewIconClocks viewIconClocks;

static int overlayTableIndex(int overlayId) {
    for (size_t i = 0; i < pOverlayTable->overlays.size(); i++)
        if (pOverlayTable->overlays[i].uOverlayID == overlayId)
            return i;
    return 0;
}

static int overlaySpriteSet(int tableIndex) {
    return pOverlayTable->overlays[tableIndex].uSpriteFramesetID;
}

/**
 * Draws a sprite frame the way MM6.exe draws an overlay of type 0, centred on a point.
 *
 * @offset 0x4918E0
 * @param spriteSet                     Index into the sprite frame table.
 * @param time                          Time into the animation.
 * @param center                        Point the sprite is centred on.
 */
static void drawOverlaySprite(int spriteSet, Duration time, Pointi center) {
    SpriteFrame *frame = pSpriteFrameTable->GetFrame(spriteSet, time);
    GraphicsImage *sprite = frame->sprites[0];
    if (!sprite)
        return;
    const Sizei size = sprite->size();
    const int bottom = center.y + size.h / 2;
    render->DrawImage(sprite, Recti({center.x - size.w / 2 + 1, bottom - size.h + 1}, size), frame->paletteId);
}

static SparkleTargets spellSparkleTargets(int spell) {
    switch (spell) {
        case 3: case 12: case 14: case 16: case 19: case 21: case 23: case 25: case 27: case 36: case 54: case 69: case 77: case 83:
        case 85: case 88: case 94: case 96:
            return SPARKLE_ALL;
        case 5: case 17: case 38: case 46: case 51:
            return SPARKLE_ALL_ABOVE_NOVICE;
        case 48: case 56: case 59: case 73: case 75:
            return SPARKLE_ALL_AT_MASTER;
        case 40: case 47: case 49: case 53: case 55: case 57: case 60: case 64: case 67: case 68: case 71: case 72: case 74:
            return SPARKLE_TARGET;
        default:
            return SPARKLE_NONE;
    }
}

static int spellSparkleOverlay(int spell, Mastery mastery) {
    if (spell == 40)
        return 2050; // Stone to Flesh sparkles like Shield.
    if (spell == 75 && mastery == MASTERY_MASTER)
        return 6030;
    return 1000 * ((spell - 1) / 11 + 1) + 10 * ((spell - 1) % 11);
}

void sparklePortrait(int overlayId, int characterIndex) {
    assert(characterIndex >= 0 && characterIndex < portraitSparkleCenters.size());
    for (ActiveOverlay &overlay : pActiveOverlayList->pOverlays) {
        if (overlay.animLength > 0)
            continue;
        overlay.Reset();
        overlay.indexToOverlayTable = overlayTableIndex(overlayId);
        overlay.animLength = pSpriteFrameTable->pSpriteSFrames[overlaySpriteSet(overlay.indexToOverlayTable)].animationLength.ticks();
        overlay.screenSpaceX = portraitSparkleCenters[characterIndex].x;
        overlay.screenSpaceY = portraitSparkleCenters[characterIndex].y;
        return;
    }
}

void sparklePotionPortrait(ItemId potion, int characterIndex) {
    switch (std::to_underlying(potion)) {
        case 174: sparklePortrait(5060, characterIndex); break; // Heroism.
        case 175: sparklePortrait(1040, characterIndex); break; // Haste.
        case 176: sparklePortrait(4040, characterIndex); break; // Stone Skin.
        case 177: sparklePortrait(5010, characterIndex); break; // Bless.
        default: break;
    }
}

void sparkleSpellPortraits(SpellId spell, Mastery mastery, int targetCharacterIndex) {
    const int number = std::to_underlying(spell);
    const SparkleTargets targets = spellSparkleTargets(number);
    if (targets == SPARKLE_NONE)
        return;
    const bool all = targets == SPARKLE_ALL || (targets == SPARKLE_ALL_ABOVE_NOVICE && mastery != MASTERY_NOVICE) ||
                     (targets == SPARKLE_ALL_AT_MASTER && mastery == MASTERY_MASTER);
    const int overlayId = spellSparkleOverlay(number, mastery);
    for (int i = 0; i < pParty->pCharacters.size(); i++)
        if (all || i == targetCharacterIndex)
            sparklePortrait(overlayId, i);
}

/**
 * @param overlayId                     Overlay id in `doverlay.bin`.
 * @return                              Whether MM6.exe adds the overlay over a hit monster at full scale and circling,
 *                                      the elemental splashes 900 to 903 and 908 and 909 (`0x432A0E` onwards).
 */
static bool isCirclingSplash(int overlayId) {
    return (overlayId >= 900 && overlayId <= 903) || overlayId == 908 || overlayId == 909;
}

/**
 * Draws a splash over a hit monster, centred at 0.8 of the monster's height and scaled with the distance.
 *
 * @offset 0x4363B3
 * @param overlay                       Overlay with an actor pid.
 * @param slot                          Overlay's index in the list, which sets where a circling splash starts.
 */
static void drawActorOverlay(const ActiveOverlay &overlay, int slot) {
    const Actor &actor = pActors[overlay.pid.id()];
    const Vec3f center = actor.pos + Vec3f(0, 0, actor.height * 0.8f);
    const Vec3f view = pCamera3D->ViewTransform(&center);
    if (view.x < 4 || view.x > pCamera3D->GetFarClip() || std::abs(view.y) > view.x)
        return;
    const int overlayId = pOverlayTable->overlays[overlay.indexToOverlayTable].uOverlayID;
    const float perspective = pCamera3D->ViewPlaneDistPixels / view.x;
    Vec2f screen = pCamera3D->Project(view);
    float scale = overlay.fpDamageMod / 65536.0f;
    if (isCirclingSplash(overlayId)) { // The shared recording passes zero for MM6's scale and circling flag.
        scale = 1.0f;
        const int angle = overlay.spriteFrameTime * TrigLUT.uIntegerHalfPi / 2 + slot * TrigLUT.uIntegerPi;
        screen += Vec2f(TrigLUT.cos(angle), TrigLUT.sin(angle)) * 32 * perspective;
    }
    SpriteFrame *frame = pSpriteFrameTable->GetFrame(overlaySpriteSet(overlay.indexToOverlayTable), Duration::fromTicks(overlay.spriteFrameTime));
    GraphicsImage *sprite = frame->sprites[0];
    if (!sprite)
        return;
    const Sizei size(sprite->width() * frame->scale * scale * perspective, sprite->height() * frame->scale * scale * perspective);
    if (size.w <= 0 || size.h <= 0)
        return;
    render->DrawImage(sprite, Recti(Pointi(screen.x - size.w / 2, screen.y - size.h / 2), size), frame->paletteId);
}

static void drawViewIcon(const ViewIcon &icon, Duration time) {
    drawOverlaySprite(overlaySpriteSet(overlayTableIndex(icon.overlayId)), time, icon.center);
}

void drawScreenOverlays() {
    for (int i = 0; i < pParty->pCharacters.size(); i++)
        for (const PortraitIcon &icon : portraitIcons)
            if (pParty->pCharacters[i].pCharacterBuffs[icon.buff].Active())
                drawOverlaySprite(overlaySpriteSet(overlayTableIndex(icon.overlayId)), 0_ticks, icon.centers[i]);

    const Duration dt = gameTimer->dt();
    if (!pParty->FlyActive())
        viewIconClocks.fly = 0_ticks;
    if (!pParty->WaterWalkActive())
        viewIconClocks.waterWalk = 0_ticks;
    if (current_screen_type == SCREEN_GAME) {
        if (pParty->WaterWalkActive())
            drawViewIcon(waterWalkIcon, viewIconClocks.waterWalk);
        if (pParty->pPartyBuffs[PARTY_BUFF_GUARDIAN_ANGEL].Active())
            drawViewIcon(guardianAngelIcon, 0_ticks);
        if (pParty->FlyActive())
            drawViewIcon(flyIcon, viewIconClocks.fly);
    }
    if (pParty->FlyActive() && pParty->bFlying)
        viewIconClocks.fly += dt;
    if (pParty->WaterWalkActive() && (pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER))
        viewIconClocks.waterWalk += dt;

    for (const ActiveOverlay &overlay : pActiveOverlayList->pOverlays)
        if (overlay.animLength > 0 && !overlay.pid)
            drawOverlaySprite(overlaySpriteSet(overlay.indexToOverlayTable), Duration::fromTicks(overlay.spriteFrameTime),
                              Pointi(overlay.screenSpaceX, overlay.screenSpaceY));

    if (current_screen_type == SCREEN_GAME) {
        render->SetUIClipRect(pViewport);
        for (int slot = 0; slot < pActiveOverlayList->pOverlays.size(); slot++) {
            const ActiveOverlay &overlay = pActiveOverlayList->pOverlays[slot];
            if (overlay.animLength > 0 && overlay.pid.type() == OBJECT_Actor)
                drawActorOverlay(overlay, slot);
        }
        render->ResetUIClipRect();
    }

    for (ActiveOverlay &overlay : pActiveOverlayList->pOverlays) { // 0x4367A3.
        if (overlay.animLength <= 0)
            continue;
        overlay.spriteFrameTime += dt.ticks();
        if (overlay.spriteFrameTime >= overlay.animLength)
            overlay.Reset();
    }
}

void createTrailDot(Vec3f pos, ObjectDescFlags flags, Color color) {
    if (!(flags & OBJECT_DESC_TRAIL_PARTICLE))
        return;
    Particle_sw particle;
    particle.type = ParticleType_Bitmap | ParticleType_Ascending;
    particle.x = pos.x;
    particle.y = pos.y;
    particle.z = pos.z;
    particle.uDiffuse = color;
    particle.timeToLive = Duration::fromTicks(256 + vrng->random(64));
    particle.texture = assets->getMM6ParticleDot();
    particle.particle_size = 0.25f; // MM6 plots one pixel, about this size a thousand units away.
    engine->particle_engine->AddParticle(&particle);
}

} // namespace mm6
