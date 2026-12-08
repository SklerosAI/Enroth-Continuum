#pragma once

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

#include "Engine/GameTitle.h"
#include "Engine/Resources/GameResourceArchive.h"
#include "Engine/Tables/ResourceMaskTable.h"

#include "Utility/Memory/Blob.h"

#include "Library/Geometry/Size.h"
#include "Library/Image/Image.h"
#include "Library/Image/Palette.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFont.h"
#include "Library/LodFormats/LodImage.h"

class TileGenerator;
class TileTable;
struct DecorationTable;
struct SpriteFrameTable;
namespace mm8 {
struct ArenaTorch;
}

/**
 * This class provides access to everything in `/data` folder.
 */
class ResourceManager {
 public:
    ResourceManager();
    ~ResourceManager();

    /**
     * Opens the LODs in `data` and loads the mask table.
     *
     * @param saturation                Saturation multiplier for the bitmaps and palettes this class returns.
     * @param lightness                 Lightness multiplier for the bitmaps and palettes this class returns.
     * @param gameTitle                 Title whose archives are opened.
     * @param mm6DataFixes               Whether recognized original MM6 event data receives the title's fixes.
     * @param mm8JuggernautRadius        Apply the recognized MM8 Juggernaut radius correction.
     * @param mm8TrashPerception         Apply recognized MM8 trash-heap Perception/message corrections.
     * @param mm8HeartDepartureRewards   Apply recognized native Heart departure rewards.
     * @param mm8GuardReload             Apply only the independently identified guard reload/calm corrections.
     * @param mm8DragonTopic             Restore the recognized native Dragon Hunting topic binding.
     * @param mm8CauriRescue            Apply the recognized Cauri rescue and promotion repair.
     * @param mm8DysonRecruitment       Apply the recognized Dyson recruitment repair.
     * @param mm8EntranceFacing         Apply the recognized Ogre Raiding Fort and Uplifted Library arrival facing.
     * @param mm8SecretPerception       Apply the recognized outdoor secret stash Perception checks.
     * @param mm8BlackmailWererats      Apply the recognized Blackmail hand-in that calms the Smuggler's Cove guards.
     * @param mm8GuardCalm              Let the recognized Necromancers' Guild and Temple of the Sun guards calm down
     *                                  after two months.
     * @param mm8RavenshoreEvents       Apply the recognized Ravenshore pirate invasion delay and Vault of Time repair.
     * @param mm8SilverDustCargo        Make the recognized Silver Dust of the Sea purchase set its own cargo quest bits.
     * @param mm8CargoRefusal           Make a recognized trade cargo topic that refuses a party short of gold leave its
     *                                  quest bits alone.
     * @param mm8TempleProphecies       Make the recognized Abandoned Temple find the Prophecies of the Snake in any pack.
     * @param mm8TrollHomeClearing      Make the recognized Ancient Troll Home count as found only once it is cleared.
     * @param mm8WyvernHornPrice        Make the recognized Wyvern Horn buyer pay the 1500 gold its topic promises.
     * @param mm8VoltylBorder           Remove the black frame around the recognized original `voltylX` bitmap.
     * @param mm8ScoreBackground        Remove the pale fringe from the recognized original `scoreBG` icon.
     * @param mm8MonsterPalettes        Recolour the MM8 monster variants whose original palettes are recognized, see
     *                                  `mm8::monsterPalettes()`.
     * @param mm8EventSkills            Whether MM8 event scripts can check Perception. The trash-heap and secret stash
     *                                  corrections apply only when they can.
     * @param mm8ArenaTorches           Borrow MM7's wall torch for the MM8 Arena from the MM7 installation that
     *                                  `ENROTH_MM8_MM7_DATA` names, see `mm8::loadArenaTorch()`.
     * @param worldTextureScale         Resolution multiple of the world bitmaps, 1, 2, 4 or 8. Bitmaps embedded in the
     *                                  build are enlarged by it to match a replacement world artwork pack.
     */
    void open(float saturation = 1.0f, float lightness = 1.0f, GameTitle gameTitle = GameTitle::MM7, bool mm6DataFixes = true,
              bool mm8JuggernautRadius = true, bool mm8TrashPerception = true,
              bool mm8HeartDepartureRewards = true, bool mm8GuardReload = true, bool mm8DragonTopic = true,
              bool mm8CauriRescue = true, bool mm8DysonRecruitment = true, bool mm8EntranceFacing = true,
              bool mm8SecretPerception = true, bool mm8BlackmailWererats = true, bool mm8GuardCalm = true,
              bool mm8RavenshoreEvents = true, bool mm8SilverDustCargo = true, bool mm8CargoRefusal = true,
              bool mm8TempleProphecies = true, bool mm8TrollHomeClearing = true, bool mm8WyvernHornPrice = true,
              bool mm8VoltylBorder = true, bool mm8ScoreBackground = true, bool mm8MonsterPalettes = true,
              bool mm8EventSkills = true, bool mm8ArenaTorches = true, int worldTextureScale = 1);

    Blob eventsData(std::string_view filename);

    /**
     * @param filename                  Name of an image in `icons.lod`, case-insensitive.
     * @return                          The icon, or an empty image if there is no such icon.
     */
    RgbaImage icon(std::string_view filename);

    /**
     * @param filename                  Name of an image in `icons.lod`, case-insensitive.
     * @return                          The icon's size, read without decoding it, or an empty size if there is no
     *                                  such icon.
     */
    Sizei iconSize(std::string_view filename);

    bool hasArchiveIcon(std::string_view name) const { return _iconsLodReader.exists(name); }

    /** Explicit MM8 EnglishD image source. Never searches icons.lod for a missing localized image. */
    RgbaImage localizedIcon(std::string_view filename);
    Sizei localizedIconSize(std::string_view filename);
    bool hasLocalizedIcon(std::string_view name) const { return _gameTitle == GameTitle::MM8 && _localizedLodReader.exists(name); }

    /** Whether the explicitly supplied vanilla MM8 archive has both optional MM6 Minotaur appearances. */
    bool hasMinotaurArt() const { return _minotaurIcons.isOpen(); }

    /** Whether the explicitly supplied original MM7 archive has the MM6 minigame artwork. */
    bool hasArcomageArt() const { return _arcomageIcons.isOpen(); }

    /** Whether the explicitly supplied original MM7 installation has the torch for the MM8 Arena. */
    bool hasMM8ArenaTorch() const { return _mm8ArenaTorch != nullptr; }

    /**
     * Appends the borrowed MM7 torch to MM8's tables, see `mm8::addArenaTorch()`. Does nothing without it.
     *
     * @param decorations               Decoration table to add the torch to.
     * @param frames                    Sprite frame table to add its animation to.
     */
    void addMM8ArenaTorch(DecorationTable *decorations, SpriteFrameTable *frames) const;

    /**
     * @param filename                  Name of a bitmap in `bitmaps.lod` or an embedded MM8 map bitmap, case-insensitive.
     * @return                          The desaturated bitmap, or an empty image if there is no such bitmap.
     */
    RgbaImage bitmap(std::string_view filename);

    /**
     * @param filename                  Name of a bitmap in `bitmaps.lod` or an embedded MM8 map bitmap, case-insensitive.
     * @return                          The bitmap's size, read without decoding it, or an empty size if there is no
     *                                  such bitmap.
     */
    Sizei bitmapSize(std::string_view filename);
    bool hasArchiveBitmap(std::string_view name) const { return _bitmapsLodReader.exists(name); }

    /**
     * @param filename                  Name of a generated transition tile, as `addGeneratedTiles()` put it into the
     *                                  tile table. The tile is generated on first use.
     * @return                          The desaturated tile.
     */
    RgbaImage generated(std::string_view filename);

    /**
     * @return                          Size of the generated transition tiles, known without generating them.
     */
    Sizei generatedSize() const;

    // TODO(captainurist): maybe return the generated tile data and let the caller add it to the table?
    /**
     * Adds the generated transition tiles to the tile table. Their images are only generated once `generated()` asks
     * for them.
     *
     * @param table                     Tile table to add the generated tiles to.
     */
    void addGeneratedTiles(TileTable *table);

    /**
     * @param filename                  Name of an image in `icons.lod`, case-insensitive.
     * @return                          The icon as stored in the LOD, unmasked, or an empty image if there is no
     *                                  such icon.
     */
    LodImage rawIcon(std::string_view filename);

    /**
     * @param filename                  Name of an image in `bitmaps.lod`, case-insensitive.
     * @return                          The bitmap as stored in the LOD, unmasked and not desaturated, or an empty
     *                                  image if there is no such bitmap.
     */
    LodImage rawBitmap(std::string_view filename);

    /**
     * @param filename                  Name of a font in `icons.lod`, case-insensitive.
     * @return                          The font.
     * @throws Exception                If there is no such font.
     */
    LodFont font(std::string_view filename);

    /**
     * @param paletteId                 Palette id, the `NNN` in the `palNNN` image in `bitmaps.lod`.
     * @return                          The palette adjusted per `open()`, or a grayscale one if `bitmaps.lod` has no
     *                                  such palette.
     *                                  Most ids are unused, so a missing palette isn't logged.
     */
    Palette palette(int paletteId);

    /**
     * @param filename                  Name of a sprite in `sprites.lod`, case-insensitive.
     * @return                          The sprite with its palette indices in the red channel, or an empty image if
     *                                  there is no such sprite.
     */
    RgbaImage sprite(std::string_view filename);

    /** Native palette indices, with zero denoting transparency. No RGBA expansion. */
    GrayscaleImage spriteIndices(std::string_view filename);

    /**
     * @param filename                  Name of a sprite in `sprites.lod`, case-insensitive.
     * @return                          The sprite's size, read without decoding it, or an empty size if there is no
     *                                  such sprite.
     */
    Sizei spriteSize(std::string_view filename);

    /**
     * @param filename                  Name of a sprite in `sprites.lod`, case-insensitive.
     * @return                          Whether `sprites.lod` has the sprite.
     */
    bool hasSprite(std::string_view filename);

 private:
    void desaturate(std::span<Color> colors) const;
    RgbaImage embeddedBitmap(std::string_view path) const;
    RgbaImage readIcon(const GameResourceArchive &archive, std::string_view filename);
    Sizei readIconSize(const GameResourceArchive &archive, std::string_view filename);

    /**
     * @param name                      Name of a sprite. Comes back lowercased, and without
     *                                  `mm8::arenaTorchSpritePrefix` when the borrowed MM7 archive serves it.
     * @return                          The sprites.lod that holds the sprite.
     */
    const LodReader &spriteArchive(std::string *name) const;

 private:
    GameResourceArchive _eventsLodReader;
    GameResourceArchive _iconsLodReader;
    GameResourceArchive _localizedLodReader;
    LodReader _minotaurIcons;
    LodReader _arcomageIcons;
    std::unique_ptr<mm8::ArenaTorch> _mm8ArenaTorch;
    LodReader _bitmapsLodReader;
    LodReader _spritesLodReader;
    ResourceMaskTable _masks;
    float _saturation = 1.0f;
    float _lightness = 1.0f;
    GameTitle _gameTitle = GameTitle::MM7;
    bool _mm6DataFixes = true;
    bool _mm8JuggernautRadius = true;
    bool _mm8TrashPerception = true;
    bool _mm8HeartDepartureRewards = true;
    bool _mm8GuardReload = true;
    bool _mm8DragonTopic = true;
    bool _mm8CauriRescue = true;
    bool _mm8DysonRecruitment = true;
    bool _mm8EntranceFacing = true;
    bool _mm8SecretPerception = true;
    bool _mm8BlackmailWererats = true;
    bool _mm8GuardCalm = true;
    bool _mm8RavenshoreEvents = true;
    bool _mm8SilverDustCargo = true;
    bool _mm8CargoRefusal = true;
    bool _mm8TempleProphecies = true;
    bool _mm8TrollHomeClearing = true;
    bool _mm8WyvernHornPrice = true;
    bool _mm8VoltylBorder = true;
    bool _mm8ScoreBackground = true;
    int _worldTextureScale = 1;
    std::unordered_map<int, Palette> _mm8MonsterPalettes;
    std::unique_ptr<TileGenerator> _tileGenerator;
};
