#pragma once

#include <string>
#include <algorithm>
#include <utility>
#include <memory>
#include <vector>

#include "Engine/Graphics/Renderer/RendererEnums.h"
#include "Engine/Graphics/Renderer/WorldTextureSettings.h"

#include "Core/Serialization/PlatformKeySerialization.h"
#include "Core/Serialization/PlatformWindowModeSerialization.h"

#include "Library/Config/Config.h"
#include "Library/Color/Color.h"

#include "Engine/Random/RandomEnums.h"
#include "Library/Logger/LogEnums.h"

#include "KeyConfigEntry.h"

#ifdef __ANDROID__
#   define ConfigRenderer RENDERER_OPENGL_ES
#   define ConfigWindowMode WINDOW_MODE_FULLSCREEN_BORDERLESS
#else
#   define ConfigRenderer RENDERER_OPENGL
#   define ConfigWindowMode WINDOW_MODE_WINDOWED
#endif

// TODO(captainurist): apply codestyle here.

class GameConfig : public Config {
 public:
    GameConfig();
    ~GameConfig();

    using Bool = ConfigEntry<bool>;
    using Int = ConfigEntry<int>;
    using Float = ConfigEntry<float>;
    using String = ConfigEntry<std::string>;
    using Key = KeyConfigEntry;
    using ColorEntry = ConfigEntry<Color>;

    class Audio : public ConfigSection {
     public:
        explicit Audio(GameConfig *config) : ConfigSection(config, "audio") {}

        Bool DisableHRTF = {this, "disable_hrtf", true, "Disable HRTF for headphones."};
    };

    Audio audio{this};

    class Debug : public ConfigSection {
     public:
        explicit Debug(GameConfig *config) : ConfigSection(config, "debug") {}

        Bool AllMagic = {this, "all_magic", false,
            "Enable all available spells for each character in spellbook bypassing all class restrictions. "
            "Currently also all skills will behave like they are on GM level."};

        Bool InfiniteFood = {this, "infinite_food", false,
            "Enable unlimited food, using food won't spend it."};

        Bool InfiniteGold = {this, "infinite_gold", false,
            "Enable unlimited gold, paying in shops won't spend it."};

        Bool LightmapDecals = {this, "lightmap_decals", false,
            "Draw lightmap and decals outlines."};

        Bool PortalOutlines = {this, "portal_outlines", false,
            "Draw BLV portal outlines."};

        Bool Terrain = {this, "terrain", false,
            "Draw terrain as wireframe."};

        Bool TownPortal = {this, "town_portal", false,
            "Make all game locations reachable via town portal spell without requiring to visit them first."};

        Bool TurboSpeed = {this, "turbo_speed", false,
            "Increase party movement speed by 12x. Most likely you want to use that option with "
            "no_damage option enabled as collision physics often will shoot you in the air."};

        Bool WizardEye = {this, "wizard_eye", false,
            "Activate wizard eye spell that never expires."};

        Bool ShowFPS = {this, "show_fps", false,
            "Show debug HUD with FPS and other debug information."};

        Bool ShowPickedFace = {this, "show_picked_face", false,
            "Face pointed with mouse will flash with red for buildings or green for dungeons."};

        Bool NoIntro = {this, "no_intro", false,
            "Skip intro movie on startup."};

        Bool NoLogo = {this, "no_logo", false,
            "Skip 3do logo on startup."};

        // TODO(captainurist): Move to [audio]?
        Bool NoSound = {this, "no_sound", false,
            "Don't play any sounds. Currently in-house movies are not affected."};

        Bool NoVideo = {this, "no_video", false,
            "Don't play any movies."};

        Bool NoActors = {this, "no_actors", false,
            "Disable all actors."};

        Bool NoDamage = {this, "no_damage", false,
            "Disable all incoming damage to party."};

        Bool NoDecorations = {this, "no_decorations", false,
            "Disable all decorations."};

        Bool NoMargaret = {this, "no_margareth", false,
            "Disable Margaret's tour messages on Emerald Island."};

        Bool CollisionOutlines = {this, "collision_outlines", false,
            "Draw actor and decoration collision cylinders for debugging."};

        ConfigEntry<::LogLevel> LogLevel = {this, "log_level", LOG_INFO,
            "Default log level. One of 'none', 'trace', 'debug', 'info', 'warning', 'error' and 'critical'."};

        // TODO(captainurist): move all Trace* options into a separate section.

        Int TraceFrameTimeMs = {this, "trace_frame_time_ms", 100, &ValidateFrameTime,
            "Number of milliseconds per frame when recording game traces."};

        ConfigEntry<RandomEngineType> TraceRandomEngine = {this, "trace_random_engine", RANDOM_ENGINE_MERSENNE_TWISTER,
            "Random engine to use for trace recording, 'sequential' or 'mersenne_twister'."};

        Bool TraceNoVideo = {this, "trace_no_video", true,
            "Don't play movies when recording traces."};

        Bool TraceNoPartyActorCollisions = {this, "trace_no_party_actor_collisions", false,
            "Disable collisions between the party and monsters on the map when recording traces."};

        Bool FullMonsterID = {this, "full_monster_id", false,
            "Full monster info on popup."};

        Bool OverrideBuiltInResources = {this, "override_built_in_resources", false,
            "Allow overriding built-in game resources (shaders and scripts) with files in game data folder."};

        Int FloorChecksEps = { this, "floor_checks_eps", 3, &ValidateFloorChecksEps,
            "Maximum allowed slack for point-inside-a-polygon checks when calculating floor z level. "
            "This is needed because there are actual holes in level geometry sometimes, up to several units wide." };

        Bool NoPartyActorCollisions = { this, "no_party_actor_collisions", false,
            "Disable collisions between the party and monsters on the map. Mainly useful for debugging and tests." };

     private:
        static int ValidateFrameTime(int frameTime) {
            return std::max(frameTime, 1);
        }
        static int ValidateFloorChecksEps(int eps) {
            return std::clamp(eps, 0, 10);
        }
    };

    Debug debug{this};

    class Gameplay : public ConfigSection {
     public:
        explicit Gameplay(GameConfig *config): ConfigSection(config, "gameplay") {}

        Bool AlternativeConditionPriorities = {this, "alternative_condition_priorities", true,
            "Use condition priorities from Grayface patches (e.g. Zombie has the lowest priority)."};

        Bool FixMutedMusicResume = {this, "fix_muted_music_resume", true,
            "All three titles. Keep a muted music track paused when focus returns or a dialog closes."};

        Bool FixCreationPointBudget = {this, "fix_creation_point_budget", true,
            "All three titles. Honor the optional Atlas creation point pool for new characters."};

        Int ArtifactLimit = {this, "artifact_limit", 13, &ValidateArtifactLimit,
            "Max number of artifacts that the game can generate as loot in any one playthrough. Use 0 for unlimited."};

        Int ChestTryPlaceItems = {this, "chest_try_place_items", 2,
            "Fix problems with item loss in high-level chests. "
            "Use 0 for vanilla behaviour, items that don't fit will be lost. "
            "Use 1 to try to place items that didn't fit every time the chest is opened again. "
            "Use 2 to try to place items that didn't fit every time an item is picked up from the chest."};

        Bool MonsterLootRerollInGame = {this, "mm7_monster_loot_reroll_in_game", true,
            "In-game monster loot checkbox for the opt-in MM7 Fortune's Turn reroll mod."};

        Bool OtherLootRerollInGame = {this, "mm7_other_loot_reroll_in_game", true,
            "In-game checkbox for MM7 chest and other non-monster Fortune's Turn rerolls."};

        Bool MM6MonsterLootRerollInGame = {this, "mm6_monster_loot_reroll_in_game", true,
            "In-game monster loot checkbox for the opt-in MM6 Fortune's Turn reroll mod."};

        Bool MM6OtherLootRerollInGame = {this, "mm6_other_loot_reroll_in_game", true,
            "In-game checkbox for MM6 chest and other non-monster Fortune's Turn rerolls."};

        Bool MM8MonsterLootRerollInGame = {this, "mm8_monster_loot_reroll_in_game", true,
            "In-game monster loot checkbox for the opt-in MM8 Fortune's Turn reroll mod."};

        Bool MM8OtherLootRerollInGame = {this, "mm8_other_loot_reroll_in_game", true,
            "In-game checkbox for MM8 chest and other non-monster Fortune's Turn rerolls."};

        Int Gravity = {this, "gravity", 5,
            "Gravity strength, the higher the more gravity, 0 disables gravity completely."};

        Int KeyboardInteractionDepth = {this, "keyboard_interaction_depth", 512, &ValidateInteractionDepth,
            "Maximum range for item pickup / opening chests / activating levers / etc "
            "with a keyboard (by pressing the interaction key, see keybindings.event_trigger)."};

        Int MouseInteractionDepth = {this, "mouse_interaction_depth", 512, &ValidateInteractionDepth,
            "Maximum range for item pickup / opening chests / activating levers / etc with a mouse."};

        Bool FixSpaceWallCandidates = {this, "fix_space_wall_candidates", true,
            "MM7 and MM8 only. Space skips a face whose pick ray hits another face first, so it can use the next visible object."};

        Bool FixDecorationInteractionObstruction = {this, "fix_decoration_interaction_obstruction", true,
            "MM7 and MM8 only. Scenery cannot mask a face from Space or take a viewport click. Decorations with an event "
            "or an intrinsic interaction can still be used."};

        Bool FixStationaryLightSpam = {this, "fix_stationary_light_spam", true,
            "All three titles. Skip warnings for each stationary light beyond the 400-light limit. Disable to log every rejected light."};

        Int MouseInfoDepthIndoor = {this, "mouse_info_depth_indoor", 16192, &ValidateInteractionDepth,
            "Maximum range at which right clicking on a monster produces a popup indoors. "
            "Status bar tips on mouse over use the same depth."};

        Int MouseInfoDepthOutdoor = {this, "mouse_info_depth_outdoor", 12800, &ValidateInteractionDepth,
            "Maximum range at which right clicking on a monster produces a popup outdoors. "
            "Default value is 12800 = 25 * 512, 25 map cells. "
            "Status bar tips on mouse over use the same depth."};

        Int RangedAttackDepth = {this, "ranged_attack_depth", 5120, &ValidateRangedAttackDepth,
            "Max depth for ranged attacks and ranged spells. "
            "It's impossible to target monsters that are further away than this value."};

        Int MassSpellDepth = {this, "mass_spell_depth", 4096, &ValidateRangedAttackDepth,
            "Max depth for mass spells, the ones that hit every monster in the viewport - Inferno, Turn Undead, "
            "Mass Fear, Dispel Magic, Prismatic Light and Souldrinker. Vanilla used 4096 for all of them except "
            "Souldrinker, which reached to the mouse info depth of 12800 outdoors and 16192 indoors. "
            "MM8 Souldrinker follows fix_mm8_souldrinker_range instead."};

        Int MinRecoveryMelee = {this, "minimum_recovery_melee", 30, &ValidateRecovery,
            "Minimum recovery time for melee weapons. Was 30 in vanilla."};

        Int MinRecoveryRanged = {this, "minimum_recovery_ranged", 5, &ValidateRecovery,
            "Minimum recovery time for ranged weapons. Was 0 in vanilla, 5 in GrayFace patches."};

        Int MinRecoveryBlasters = {this, "minimum_recovery_blasters", 5, &ValidateRecovery,
            "Minimum recovery time for blasters. Was 0 in vanilla, 5 in Grayface patches."};

        Int MaxFlightHeight = {this, "max_flight_height", 4000, &ValidateMaxFlightHeight,
            "Maximum height for the fly spell."};

        Int NewGameFood = {this, "new_game_food", 7,
            "Starting food."};

        Int NewGameGold = {this, "new_game_gold", 200,
            "Starting gold."};

        Int PartyEyeLevel = {this, "party_eye_level", 160,
            "Party eye level."};

        Int PartyHeight = {this, "party_height", 192,
            "Party height."};

        Int PartyWalkSpeed = {this, "party_walk_speed", 384,
            "Party walk speed."};

        Int AoeDamageDistance = {this, "aoe_damage_distance", 512, &ValidateAoeDistance,
            "Distance from point of impact of harmful AOE spell. "
            "Characters and monsters will suffer damage if they are close to point of impact by this value."};

        Int ShrinkRayAoeDistance = {this, "shrink_ray_aoe_distance", 256, &ValidateAoeDistance,
            "Distance from point of impact of Shrinking Ray cast at GM mastery. "
            "Monsters will be affected by this spell if they are close to point of impact by this value."};

        Bool ShowUndentifiedItem = {this, "show_unidentified_item", true,
            "Show unidentified items with a green tint in inventory. "
            "Disable for shop tint and, when fix_right_click_inventory_tint is enabled, tint while right click is held."};

        Bool FixRightClickInventoryTint = {this, "fix_right_click_inventory_tint", true,
            "MM8 only. Tint unidentified backpack items green while the right mouse button is held, as the GrayFace patch does."};

        Bool FixRightClickHints = {this, "fix_right_click_hints", true,
            "MM8 only. Show the current hover hint while the right mouse button is held. Restore any unexpired status message on release."};

        Bool FixRightClickDialogExit = {this, "fix_right_click_dialog_exit", true,
            "MM8 only. Allow the optional right-click shortcut for leaving conversations, as the GrayFace patch does."};

        Bool ExitDialogsWithRightButton = {this, "exit_dialogs_with_right_button", false,
            "When fix_right_click_dialog_exit is enabled, right click acts like Escape in conversations and entrance prompts. "
            "Typed questions still use their keyboard controls."};

        Bool TreatClubAsMace = {this, "treat_club_as_mace", false,
            "Treat clubs as maces. "
            "In vanilla clubs are using a separate hidden skill and can be equipped without learning the mace skill."};

        Bool FixWaterWalkManaDrain = {this, "fix_water_walk_mana_drain", true,
            "MM6, MM7 and MM8. Change Water Walk mana drain interval to 20 minutes. "
            "Spell description says that mana is drained every 20 minutes, but in vanilla, it was every 5 minutes."};

        Bool FixIndoorRampPlates = {this, "fix_indoor_ramp_plates", true,
            "MM6, MM7 and MM8. Activate indoor ramp pressure plates when the party's collision sphere touches the ramp."};

        Bool FixIndoorGroundSlope = {this, "fix_indoor_ground_slope", true,
            "MM6, MM7 and MM8. Count contact with indoor ramps up to 10 degrees as grounded."};

        Bool FixStrongerShorterBuff = {this, "fix_stronger_shorter_buff", true,
            "Let a stronger buff replace a weaker one of the same kind even when it ends sooner, as the GrayFace patch does. "
            "In vanilla MM6 and MM8 a buff that would end sooner was refused whatever its power. MM6 and MM8 only."};

        Bool FixInventoryCharacterCycle = {this, "fix_inventory_character_cycle", true,
            "MM6 only. Let Tab select recovering members on the character screen, as the GrayFace patch does. "
            "In vanilla, only recovered members could be selected by Tab."};

        Bool FixInactivePartyEvents = {this, "fix_inactive_party_events", true,
            "MM6 and MM8 only. With nobody selected, run an uninterrupted event for one member who can act, picked once. "
            "In vanilla, every command of the event picked its own random member, so a check could read one member and "
            "a reward land on another, and a fountain could be drunk more than once."};

        Bool FixMM6RandomEventTargets = {this, "fix_mm6_random_event_targets", true,
            "MM6 only. An event step for a random party member picks one who can act, or any member when nobody can. "
            "Disable to draw from all occupied members every time."};

        Bool FixMM8ArtifactDamageRanges = {this, "fix_mm8_artifact_damage_ranges", true,
            "MM8 only. Include the intended upper endpoint of artifact bonus-damage rolls, as GrayFace does. "
            "Disable to restore native 10..19, 6..11 and 4..9 ranges."};

        Bool FixMM8ElderaxeDamage = {this, "fix_mm8_elderaxe_damage", true,
            "MM8 only. Elderaxe deals Water bonus damage, as GrayFace does. Disable for native Fire damage."};

        Bool FixMM8ArtifactSkillStacking = {this, "fix_mm8_artifact_skill_stacking", true,
            "MM8 only. Keep the native item517 Disarm and Armsmaster artifact delta independent of the largest ordinary skill bonus, "
            "as GrayFace does. Disable for the native equipment-order fold into the ordinary maximum. Native ordinary skill "
            "enchantments still use their maximum and native item517 still grants its own bonuses."};

        Bool FixMM8MonsterCorpseAttack = {this, "fix_mm8_monster_corpse_attack", true,
            "MM8 only. Leave one frame after completing a melee blow against another monster before making the next attack "
            "decision, as GrayFace does. Disable for native same-frame decisions before deferred melee damage resolves."};

        Bool FixMM8HeraldBoots = {this, "fix_mm8_herald_boots", true,
            "MM8 only. Herald's Boots provide Swift attack recovery without stacking with Swift weapons, as GrayFace does. "
            "Disable to restore the native omission for worn boots."};

        Bool FixMM8OutdoorLiquidFloor = {this, "fix_mm8_outdoor_liquid_floor", true,
            "MM8 only. Use the native party floor on water and burning terrain, including flat tiles. "
            "The floor is 60 units lower, or 20 units higher under Levitate. Water Walk suppresses the initial "
            "non-burning water adjustment. Off retains the port's unadjusted terrain floor."};

        Bool FixSteepSlopeClimbing = {this, "fix_steep_slope_climbing", true,
            "MM7 and MM8 only. Reduce the downhill push on steep outdoor terrain, as GrayFace's ClimbBetter does."};

        Bool FixMM8FeatherFall = {this, "fix_mm8_feather_fall", true,
            "MM8 only. Respect Feather Falling equipment after outdoor collision, as GrayFace does. "
            "Disable to restore the native omission on that landing path. Native initial-landing and falling-speech protection remain."};

        Bool FixMM8ProtectionFromMagicPoison = {this, "fix_mm8_protection_from_magic_poison", true,
            "MM8 only. Protection from Magic blocks poison after consuming its charge, as GrayFace does. "
            "Disable for native charge consumption followed by equipment checks and possible poisoning."};

        Bool FixMM8AcidBurst = {this, "fix_mm8_acid_burst", true,
            "MM8 only. Load Acid Burst's original 'none' damage-school tag as Water, as the GrayFace patch does. "
            "Disable to retain native Physical damage. Other explicit damage-school tags are unchanged. "
            "This option takes effect when the spell table is loaded."};

        Bool FixMM8TurnBasedHiring = {this, "fix_mm8_turn_based_hiring", true,
            "MM8 only. A recruit joining in turn-based mode ends turn-based mode first, as GrayFace does. "
            "Disable to restore the native refusal. Native Inn, event and NPC hiring share this rule. Dismissal is unchanged."};

        Bool FixMM8PsychicShock = {this, "fix_mm8_psychic_shock", true,
            "MM8 only. Correct Psychic Shock to deal twelve plus one twelve-sided die per Mind skill point, as the Mok patch does. "
            "Disable for the native one-sided dice. Custom numeric spell banks keep their own rules. "
            "This option takes effect when the numeric spell table is loaded."};

        Bool FixMM8AcidEnchantment = {this, "fix_mm8_acid_enchantment", true,
            "MM8 only. The of Acid weapon enchantment deals Body damage, as GrayFace does. "
            "Disable to retain the native Water damage. The fixed twelve-point amount and other enchantments are unchanged."};

        Bool FixMM8MarkerlessBorderArrival = {this, "fix_mm8_markerless_border_arrival", true,
            "MM8 only. A border crossing whose arrival side has no start marker on the next map puts the party just inside "
            "that edge, on dry level ground nearest the edge's middle, facing into the map. Disable for the native arrival "
            "at the map's origin."};

        Bool FixMM8VampireMindImmunity = {this, "fix_mm8_vampire_mind_immunity", true,
            "MM8 only. Native Vampires and Nosferatu negate Mind damage at their racial immunity sentinel, as GrayFace fixes. "
            "Disable to retain native resistance rolls. Lich policy, other damage schools and registered forms are unchanged."};

        Bool FixMM8EmptyEventTargets = {this, "fix_mm8_empty_event_targets", true,
            "MM8 only. Fixed event targets for unoccupied party slots have no character to compare or change. "
            "Without this fix, an empty fixed slot targets native roster record 0, even when that character is inactive."};

        Bool FixMM8RandomEventTargets = {this, "fix_mm8_random_event_targets", true,
            "MM8 only. An event step for a random party member prefers the first occupied party member if able to act. "
            "Otherwise pick among members who can act, or all occupied members when nobody can. "
            "Disable to draw from all occupied members every time."};

        Bool FixStandingRunRecovery = {this, "fix_standing_run_recovery", true,
            "MM6 and MM7 only. Recovery is halved only while the party runs, as MM8 does. "
            "In vanilla it was halved whenever the run toggle was on, even for a party standing still."};

        Bool FixWastedBlackPotion = {this, "fix_wasted_black_potion", true,
            "MM6 and MM8 only. A repeated Essence or pure-stat potion stays in the hand with an error sound, as the GrayFace patch does. "
            "In vanilla it was used up and did nothing."};

        Bool FixMM8HardenArtifacts = {this, "fix_mm8_harden_artifacts", true,
            "MM8 only. Let Hardening affect eligible artifact templates below native item600, as the GrayFace patch does. "
            "Disable to restore the native500 cutoff. Broken items and non-equipment remain ineligible."};

        Bool FixMM8WastedItemPotions = {this, "fix_mm8_wasted_item_potions", true,
            "MM8 only. Preserve Hardening and weapon-enchanting potions rejected by an improper item, as the GrayFace patch does. "
            "Disable to restore native consumption on those refusals. Recharging a proper wand can lower its charges in either mode."};

        Bool FixInfiniteScrolls = {this, "fix_infinite_scrolls", true,
            "MM6 only. A spell scroll is used up when it is read, a character who is recovering or waits for a turn can't read one, "
            "and a scroll used on a portrait asks for its target, as the GrayFace patch does. "
            "In vanilla a scroll whose spell asked for a target went back into the backpack."};

        Bool FixMM8WaterDamage = {this, "fix_mm8_water_damage", true,
            "MM8 only. Drowning uses Water resistance, as the GrayFace patch does. "
            "Disable to restore the original Fire damage type. The hazard amount and timer remain native."};

        Bool FixMM8AlchemyHardenedItems = {this, "fix_mm8_alchemy_hardened_items", true,
            "MM8 only. Potion explosions check the selected item's hardening, as the GrayFace patch does. "
            "Disable to restore the original sequential-candidate guard and its random-target quirk. "
            "The native break-all case protects hardened items in both modes."};

        Bool FixMM8SpearReplacement = {this, "fix_mm8_spear_replacement", true,
            "MM8 only. Let a sword or dagger replace a low-mastery spear in the main hand, as the GrayFace patch does. "
            "Offhand additions still need Master Spear. Disable to retain the original replacement refusal."};

        Bool FixMM8NativePaperdoll = {this, "fix_mm8_native_paperdoll", true,
            "MM8 only. Character records use a scaled native canvas. Native paperdolls use item-specific artifact fits, "
            "native jewelry placement and the correct two-handed pose."};

        Bool FixMM8TrollPlateArmor = {this, "fix_mm8_troll_plate_armor", true,
            "MM8 only. Troll bodies cannot equip plate armor. Loading moves previously equipped plate to the wearer's backpack."};

        Bool FixMM8DecorationIdInteraction = {this, "fix_mm8_decoration_id_interaction", true,
            "MM8 only. A decoration ID alone does not make it an interaction target, as the GrayFace patch does. "
            "Native events and interactive decorations still work. Disable to restore ID-only selection."};

        Bool FixMM8DecorationSeason = {this, "fix_mm8_decoration_season", true,
            "MM8 only. Keep each outdoor decoration's native sprite across seasons."};

        Bool FixMM8DecorationLights = {this, "fix_mm8_decoration_lights", true,
            "MM8 only. Use native decoration lights without applying MM7's additional-light decoration table."};

        Bool FixMM8IndoorFov = {this, "fix_mm8_indoor_fov", true,
            "MM8 only. Indoors the view widens with the shape of the 3D view, as the GrayFace patch does, 76.2 degrees across "
            "the classic 640x480 view. Disable for vanilla's narrower 60 degrees."};

        Bool FixMM8BowProjectile = {this, "fix_mm8_bow_projectile", true,
            "MM8 only. Use the bow projectile when a character wears the native mace that shares MM7 Ulysses' item number."};

        Bool FixMM8MonsterPortraitOffset = {this, "fix_mm8_monster_portrait_offset", true,
            "MM8 only. Frame monster inspection portraits using native offsets for MM8 monster types."};

        Bool FixMM8PickRay = {this, "fix_mm8_pick_ray", true,
            "MM8 only. The mouse picks along the exact ray through the pointed pixel, as the GrayFace patch does. "
            "In vanilla the ray tilted away from it off the center of the view, so the bottoms of sprites took no clicks."};

        Bool FixMM8ArtifactShopServices = {this, "fix_mm8_artifact_shop_services", true,
            "MM8 only. Let shops identify, repair and trade special artifacts, as the GrayFace patch does. "
            "Shops still refuse zero-value sales. Disable to restore MM8's original special-artifact cutoff."};

        Bool FixShopsBuyingBlasters = {this, "fix_shops_buying_blasters", true,
            "MM6 only. Shops refuse to buy an item with no value, a blaster, as the GrayFace patch does. "
            "In vanilla a weapon shop or the general store bought a blaster for 1 gold."};

        Bool FixIncapacitatedSkillIdentify = {this, "fix_incapacitated_skill_identify", true,
            "MM6/MM8. An item info box doesn't let an active character who can't act identify or repair the item with his "
            "skills, as the GrayFace patch does. In vanilla an unconscious or dead character still did."};

        Bool FixMM8CheckItemsCount = {this, "fix_mm8_check_items_count", true,
            "MM8 only. CheckItemsCount counts occupied equipment even when broken, as the GrayFace patch does. "
            "Off retains the native functional-equipment check. Its native first-ID comparison remains unchanged."};

        Bool FixMM8EventSkills = {this, "fix_mm8_event_skills", true,
            "MM8 only. Enable Compare, Set, Add and Subtract for Perception, Regeneration, Disarm Traps, Dodge, "
            "Unarmed and Identify Monster event selectors, as the GrayFace patch does. Disable to retain the "
            "original unhandled-selector no-op and false comparison."};

        Bool FixMM8ScriptlessFaceFeedback = {this, "fix_mm8_scriptless_face_feedback", true,
            "MM8 only. Show a temporary status line when a click reaches a face whose assigned local event has no script."};

        Bool FixDoorStateSwitch = {this, "fix_door_state_switch", true,
            "MM6 and MM8 only. Event scripts can pass door action 3 to switch a door even while it's moving, as the GrayFace patch does. "
            "In vanilla action 3 did nothing. No shipped script uses it, it is there for modded scripts."};

        Bool FixConditionSpells = {this, "fix_condition_spells", true,
            "Let Awaken, Remove Fear, Cure Paralysis, Cure Insanity and Cure Weakness cure a condition up to 1 hour per skill point old at Expert and 1 day at Master, "
            "as their descriptions say and the GrayFace patch does. In vanilla MM6 they took 3 hours and 3 days. MM6 only."};

        Bool FixStarburst = {this, "fix_starburst", true,
            "MM6 only. Meteor Shower and Starburst fall 2048 units ahead of the party when the monster under the cursor is farther than 5120 units, "
            "as the GrayFace patch does. In vanilla MM6 they fell on a monster at any distance."};

        Bool FixTurnBasedTurnTime = {this, "fix_turn_based_turn_time", true,
            "MM6 only. Advance the clock by 50 game seconds per turn-based round, as the GrayFace patch does. "
            "In vanilla MM6 a round took 100 game seconds, so buffs and other timed effects ran out in half the rounds."};

        Bool FixRecoveryEnchant = {this, "fix_recovery_enchant", true,
            "MM6 only. Make the 'Increases rate of Recovery' enchantment shorten every recovery by 10%, in real time and "
            "in turn-based mode, as the GrayFace patch does. Without it recovery runs 50% faster in real time only, as MM6.exe's "
            "own code and MM7 have it."};

        Bool FixBonusDamageResistance = {this, "fix_bonus_damage_resistance", true,
            "MM6 only. Send the elemental extra damage of weapon enchantments and of the relics Hades, Ares and Artemis "
            "through the monster's resistance, "
            "and keep it off a stoned monster, as the GrayFace patch does. In vanilla it ignored both."};

        Bool FixFingerDeathBug = {this, "fix_finger_death_bug", true,
            "MM6 only. Award monster experience when Finger of Death kills, as GrayFace C9 does. Vanilla awards none."};

        Bool FixMonsterParalyze = {this, "fix_monster_paralyze", true,
            "MM6 only. Let a monster's Paralyze spell try to paralyze the character it picks, as the GrayFace patch does. "
            "In vanilla the spell flew at the party and did nothing."};

        Bool FixValeriaShield = {this, "fix_valeria_shield", true,
            "MM6 only. Let the shield Valeria halve the arrows that hit its bearer, as its description says. In vanilla MM6.exe "
            "looked for it in the armor slot, where a shield can't go, so it never did. The GrayFace patch doesn't fix it."};

        Bool FixExpertBlaster = {this, "fix_expert_blaster", true,
            "MM6 only. Add the blaster skill to attack twice at Expert, as its description says. In vanilla MM6.exe "
            "added it once at Novice and Expert and three times at Master. The GrayFace patch doesn't fix it."};

        Bool FixWeaponSkillHirelings = {this, "fix_weapon_skill_hirelings", true,
            "MM6 only. Let the weapon skill points of a hired Arms Master, Weapons Master or Squire also shorten the "
            "recovery of Expert Sword, Axe and Bow, as the GrayFace patch does. In vanilla they counted for attack, damage and shooting only."};

        Bool FixNewDayAtMonthStart = {this, "fix_new_day_at_month_start", true,
            "MM6 only. Start a new day when time jumps past 3 am into the next month, as the GrayFace patch does. "
            "In vanilla, pressing Esc during \"Wait until Dawn\" on the last day of a month skipped the New Day effects."};

        Bool FixSunriseLight = {this, "fix_sunrise_light", true,
            "MM6 and MM8 only. Move the outdoor sunlight to sunrise at 5:00 AM, as the GrayFace patch does. "
            "In vanilla, the first minute after 5:00 AM could keep the light of an earlier daytime hour."};

        Bool FixBuffDurationText = {this, "fix_buff_duration_text", true,
            "MM6 only. Show the two largest units of a buff's remaining time, as the GrayFace patch does. "
            "In vanilla, a buff with a day and some minutes left showed only the day."};

        Bool FixMM8TransportLeaveEvent = {this, "fix_mm8_transport_leave_event", true,
            "MM8 only. Run the source map's leave events after the paid cross-map transport autosave and before travel healing, "
            "as the GrayFace patch does. Same-map travel does not leave the map. Disable to restore native omitted callbacks."};

        Bool FixMM8BuffDurationText = {this, "fix_mm8_buff_duration_text", true,
            "MM8 only. Show the two largest nonzero units of buff time, as the GrayFace patch does. "
            "Disable to restore the native display, which omits minutes when days remain."};

        Bool FixMM8CompositeEnchantmentDamage = {this, "fix_mm8_composite_enchantment_damage", true,
            "MM8 only. Give Assassins' the Poison bonus and Barbarians' the Frost bonus damage, as the GrayFace patch does. "
            "Disable to restore native zero added damage; their Disarm and AC bonuses are unchanged."};

        Bool FixStatsScreenCondition = {this, "fix_stats_screen_condition", true,
            "MM6 only. Show the condition that sets the stats on the stats screen, as the GrayFace patch does. Without it the "
            "stats screen shows the most severe condition of alternative_condition_priorities, as the portraits do."};

        Bool FixMapTimers = {this, "fix_map_timers", true,
            "MM6 and MM8 only. Keep calendar refill timers counting from their last firing while the party is away, and "
            "start a daily timer today when its time hasn't come yet, as the GrayFace patch does. Alternate half-minute "
            "timers keep their native behavior. The option is selected when a map's timer bank is registered."};

        Bool FixEventTriggerHeaders = {this, "fix_event_trigger_headers", true,
            "MM6 and MM7 only. Continue to the next step when a running event reaches a trigger header, as the original games do. "
            "Disable to restore the port's early stop at that header."};

        Bool FixMM8QuarantineDamagedSaves = {this, "fix_mm8_quarantine_damaged_saves", true,
            "MM8 only. Move malformed native save containers aside without deleting them when the Load menu opens."};
        Bool FixMM8LocalizedQuicksaveName = {this, "fix_mm8_localized_quicksave_name", true,
            "MM8 only. Use the current game's localized quicksave label when writing and listing quicksaves."};
        Bool FixMM8SilentNpcGreetingSaves = {this, "fix_mm8_silent_npc_greeting_saves", true,
            "MM8 only. Accept explicitly defined silent NPC greetings when saving and loading. "
            "Disable to use the port's text-only greeting definitions."};
        Bool FixCrashAutosaveOnAbort = {this, "fix_crash_autosave_on_abort", true,
            "MM6, MM7 and MM8. Attempt the dedicated crash autosave on fatal exits, with a five-second process deadline."};
        Bool FixTravelAutosave = {this, "fix_travel_autosave", true,
            "MM6 and MM8 only. Write the coach, stable and boat autosave before the fare is paid, as the GrayFace patch "
            "does. In vanilla, the autosave was written after, so loading it lost the fare without the trip. In MM6 the "
            "trip's days also passed before the autosave."};

        Bool FixMM8FarMonstersAppearGreen = {this, "fix_mm8_far_monsters_appear_green", true,
            "MM8 only. Mark a hostile monster hit from beyond the active radius as hostile, so its minimap dot turns red, "
            "as the GrayFace patch does. Disable to keep its dot green until it comes close, as in vanilla."};

        Bool FixMM8Obelisks = {this, "fix_mm8_obelisks", true,
            "MM8 only. The Unicorn King of Murmurwoods comes on midsummer day only once the party has visited every "
            "obelisk, and never again after his corpse was looted, as the GrayFace patch does. In vanilla he came every "
            "midsummer day, obelisks or not."};

        Bool FixMM8MonsterJumpDown = {this, "fix_mm8_monster_jump_down", true,
            "MM8 only. Indoors, a monster that doesn't fly never moves onto a floor more than 500 below the one it stands on, "
            "as the GrayFace patch does. In vanilla only a monster walking on the ground stopped at a ledge, so a monster "
            "knocked back by a hit fell off any ledge."};

        Bool FixMM8MonstersBlockingShots = {this, "fix_mm8_monsters_blocking_shots", false,
            "MM8 only. Indoors, let a monster's shot pass through every monster that isn't hostile to the shooter, as the "
            "GrayFace patch's optional fix does. In vanilla, only monsters of exactly the shooter's kind let it through, and "
            "the shot stopped in mid-air at any other ally."};

        Bool FixMM8InactivePlayersActing = {this, "fix_mm8_inactive_players_acting", true,
            "MM8 only. Allow selecting a recovering member who can act, and let Attack pick a ready member, as the GrayFace patch does. "
            "Disable to retain the original recovering-portrait refusal and attack dispatch."};

        Bool FixMM8InactiveScrollReaders = {this, "fix_mm8_inactive_scroll_readers", true,
            "MM8 only. A member who is recovering, or waits for another member's turn in turn-based mode, can't read a spell "
            "scroll, as the GrayFace patch does. Disable to let them read one, as in vanilla."};

        Bool FixMM8DeadDisplayInventory = {this, "fix_mm8_dead_display_inventory", true,
            "MM8 only. Let a member who can't act move items on a shop's Display Inventory screen, as the GrayFace patch "
            "does. Disable to refuse the click with an error sound, as in vanilla."};

        Bool FixMM8BiographyLineBreaks = {this, "fix_mm8_biography_line_breaks", true,
            "MM8 only. Show each Windows line ending in a retained biography as one line break."};

        Bool FixMM8WeaponSkillRecovery = {this, "fix_mm8_weapon_skill_recovery", true,
            "MM8 only. Include equipped skill bonuses in Expert-or-better Sword, Axe and Bow recovery, as the GrayFace patch does. "
            "Disable to use the native stored weapon rank for this recovery term only; damage still uses effective skill."};

        Bool FixMM8RestEncounterInput = {this, "fix_mm8_rest_encounter_input", true,
            "MM8 only. Clear already queued current-frame input after an accepted rest encounter before its one exit message, "
            "as the GrayFace patch does. Disable to retain native queued R/Escape input."};

        Bool FixMM8RestOnWater = {this, "fix_mm8_rest_on_water", true,
            "MM8 only. Allow opening Rest while safely supported over water. Airborne parties and active water or fire hazards still prevent rest."};

        Bool FixNumericReputation = {this, "fix_numeric_reputation", true,
            "MM8 only. Show the numeric reputation alongside its adjective in Quick Reference, as the GrayFace patch does. Positive numbers indicate good reputation."};

        Bool FixMM8StolenItemRecovery = {this, "fix_mm8_stolen_item_recovery", true,
            "MM8 only. Suppress theft feedback when both monster slots are full, report its first recovered stolen item, "
            "and prevent cursor recovery alone from enabling repeated corpse loot, as the GrayFace patch does."};

        Bool FixMM8WorldMapFrame = {this, "fix_mm8_world_map_frame", true,
            "MM8 only. Show the Map Book's world map inside the WORMAP compass frame. Disable for the full-screen map."};
        Bool FixMM8MinimapCentering = {this, "fix_mm8_minimap_centering", true,
            "MM8 only. Center the minimap in its frame using the GrayFace draw bounds."};

        Bool FixMM8RememberSaveSlots = {this, "fix_mm8_remember_save_slots", true,
            "MM8 only. Keep the selected Save and Load rows when closing the menus without saving or loading."};
        Bool FixMM8SaveMenuHover = {this, "fix_mm8_save_menu_hover", true,
            "MM8 only. Highlight the Save and Load panel buttons and scroll arrows under the pointer."};
        Bool FixMM8TitleMenuButtons = {this, "fix_mm8_title_menu_buttons", true,
            "MM8 only. Use the original title button positions and normal-state art."};
        Bool FixMM8InnButtonHover = {this, "fix_mm8_inn_button_hover", true,
            "MM8 only. Highlight the Adventurers' Inn exit, hire and roster scroll buttons under the pointer."};

        Bool FixMM8EndingCertificateOrder = {this, "fix_mm8_ending_certificate_order", true,
            "MM8 only. Draw and save the winner certificate after the ending movie. Disable to prepare it during the map transition."};

        Bool FixMM8MinimapHintCenter = {this, "fix_mm8_minimap_hint_center", true,
            "MM8 only. Center minimap click hints on the drawn minimap. Disable for the original origin two pixels to the left."};
        Bool FixMM8BrokenItemTint = {this, "fix_mm8_broken_item_tint", true,
            "MM8 only. Show broken unidentified items in red in a house inventory, as the GrayFace patch does. "
            "Disable to retain the native unidentified-green priority in that context only."};

        Bool FixMM8LostSideQuestItems = {this, "fix_mm8_lost_side_quest_items", true,
            "MM8 only. Let the Seer return a lost False Report, Puzzle Box, Vial of Grave Earth, Drum of Victory, "
            "Anointed Herb Potion or Bone of Doom while its quest is open, and exclude the Dagger Wound delivery. "
            "Disable to retain the native quest item list."};

        Bool FixMM8SeerQuestItemOwnership = {this, "fix_mm8_seer_quest_item_ownership", true,
            "MM8 only. The Seer checks retained recruits, Storage and visited maps before replacing a native quest item."};

        Bool FixMM8TownPortalAutosave = {this, "fix_mm8_town_portal_autosave", true,
            "MM8 only. Save a cross-map Town Portal departure with zero caster recovery, then restore live recovery, as the GrayFace patch does. "
            "This does not change spell-point payment or the independent dialog-recovery option."};

        Bool FixMM8AdditionalMonsterProjectiles = {this, "fix_mm8_additional_monster_projectiles", true,
            "MM8 only. Let monsters cast Fire Spike, Deadly Swarm and Flying Fist through the projectile path, as the GrayFace patch does. "
            "Disable to restore the native no-effect return after their ordinary casting windup."};

        Bool FixMM8TownPortalRecovery = {this, "fix_mm8_town_portal_recovery", true,
            "MM8 only. Set Town Portal recovery only after a destination is chosen, as the GrayFace patch does. "
            "Closing its book costs no turn. Disable to charge recovery when a successful cast opens the book, "
            "as in the original, without charging another recovery at the destination."};

        Bool FixTravelSpells = {this, "fix_travel_spells", true,
            "MM6 only. Master Town Portal autosaves only when it changes the map and sets the caster's recovery once a town "
            "is picked. Its town screen pauses the game, as the GrayFace patch does. In vanilla, Town Portal autosaved within "
            "the same map, cost a turn even when the town screen was closed, and did not pause the game. Lloyd's Beacon "
            "autosaves before taking SP and recovery, instead of after taking them as in vanilla."};

        Bool FixTravelSpeechDelay = {this, "fix_travel_speech_delay", true,
            "MM6 and MM8. Leave by coach or boat when the proprietor's farewell ends. Without a farewell, use "
            "the original delay of 1.5 seconds by coach or 2.5 by boat. MM6 caps the wait at the original delay "
            "and MM8 allows up to half a second more."};

        Bool FixFlyingBorderOffer = {this, "fix_flying_border_offer", true,
            "MM6 only. Don't offer the trip to the next map while the party flies, as the GrayFace patch does. In vanilla, "
            "flying low over the map edge offered the trip, and accepting it did nothing."};

        Bool FixBorderAutosave = {this, "fix_border_autosave", true,
            "MM6 only. Write the autosave of a walk to the next map with the party standing inside the edge it crossed, in "
            "the middle of the nearest terrain tile it can stand on. In vanilla, the autosave held the party past the edge, "
            "so loading it offered the trip again at once."};

        Bool FixKnockedOutBorderOffer = {this, "fix_knocked_out_border_offer", true,
            "MM6 only. Don't offer the trip to the next map when no character can act, so a party knocked out as it walks "
            "over the map edge dies there. In vanilla, a fall that knocked out the whole party as it landed past the edge "
            "still offered the trip, the trip's rest woke the party, and the trip's autosave held the knocked-out party, "
            "which died as soon as it was loaded."};

        Bool FixSpellsCost = {this, "fix_spells_cost", true,
            "MM6 only. Take every spell's cost from spells.txt, as the GrayFace patch does. In vanilla the costs came from a "
            "table in MM6.exe, where Expert Static Charge costs 2 spell points and its description says 1."};

        Bool FixItemGeneration = {this, "fix_item_generation", true,
            "MM6 and MM8 only. Correct the first-candidate bias in random item selection. MM8 applies this to typed "
            "items. Its ANY-item and standard-enchantment choices keep their native odds but never pick a candidate "
            "with zero weight. With this off, the first candidate gains one chance and the last loses one, including "
            "zero-weight matches. MM8 typed zero-total pools and special-enchantment choices keep their native rules "
            "in either setting."};

        Bool FixMM8ClubsGeneration = {this, "fix_mm8_clubs_generation", true,
            "MM8 only. Club treasure is picked from the items tagged as clubs, as the GrayFace patch does. "
            "In vanilla no item matched a Club treasure request, so monsters meant to drop clubs dropped a Longsword."};

        Bool FixPersistentArtifactLoot = {this, "fix_persistent_artifact_loot", true,
            "MM6, MM7 and MM8. Keep the corpse of a monster whose treasure can be an artifact through refills until it is looted, so its loot is "
            "still rolled or rerolled when the party opens it. Also keep corpses carrying artifacts and exclude preplaced "
            "artifacts from random drops. An artifact that a map's treasure spot placed on the floor stays through refills "
            "until the party takes it, and the spot never places another. A refill brings back an artifact, relic or "
            "special item that the map places on its floor or in its chests only while that item is still on the map. "
            "In vanilla the spot rolled a new artifact on every refill, and a taken floor or chest item came back as a "
            "second copy. In MM8 a floor item the party picks up is also cleared from the map, where in vanilla one that "
            "went to the cursor lay on the floor again when the party came back. In MM7 Telepathy and stealing leave a "
            "monster's random treasure to be rolled when its corpse is opened, as the GrayFace patch does, where in "
            "vanilla the corpse skipped the treasure that Telepathy had rolled."};

        Bool FixUnopenedChestArtifacts = {this, "fix_unopened_chest_artifacts", true,
            "MM6 and MM8 only. When a map respawns, artifacts its chests rolled that the party never saw can be found again, "
            "as the GrayFace patch does. In vanilla they stayed on the found list, so the respawned chests and every chest "
            "after them rolled something else."};
        Bool FixPotentialArtifactMinimap = {this, "fix_potential_artifact_minimap", true,
            "All three titles. With All Artifacts on, defer chest loot that can roll a tier-six artifact until first open. "
            "Wizard Eye marks unresolved artifact-capable chests and unlooted artifact-capable corpses in lilac."};
        Bool FixChestOverflow = {this, "fix_chest_overflow", true,
            "MM6 and MM8 only. Show the items that don't fit on a chest's grid on further pages, which a button on the chest "
            "screen turns. In MM6, a chest whose items don't all fit on first opening also places the most valuable first and "
            "packs them into rows when that shows more of them, as the GrayFace patch does. In vanilla, an item that didn't fit "
            "was never shown."};

        Bool FixChestPacking = {this, "fix_chest_packing", true,
            "MM8 only. When chest loot does not all fit, place more valuable loot first and try compact placement, as the GrayFace patch does."};

        Bool FixChestQuestItemsFirst = {this, "fix_chest_quest_items_first", true,
            "All three titles. Lay out quest items before ordinary chest loot even when every item could fit, independently of chest overflow."};

        Bool FixChestVerticalPlacement = {this, "fix_chest_vertical_placement", true,
            "MM8 only. Look down columns first when automatically placing a held item into a chest."};

        Bool FixMM8HeartDepartureRewards = {this, "fix_mm8_heart_departure_rewards", true,
            "MM8 only. Recognized original Castle of Air/Fire departures award the native Heart experience once, "
            "including magical departure. Modified scripts remain as supplied. Read at resource initialization."};
        Bool FixMM8GuardHostilityReload = {this, "fix_mm8_guard_hostility_reload", true,
            "MM8 only. Apply independently identified guard reload/calm-bookkeeping corrections to recognized originals. "
            "The two-month calm-down and Dyson's recruitment are separate options. Read at resource initialization."};
        Bool FixMM8GuardCalmDown = {this, "fix_mm8_guard_calm_down", true,
            "MM8 only. Necromancers' Guild and Temple of the Sun guards in recognized original scripts calm down two months "
            "after the party angered them, as the GrayFace patch does. In vanilla the Temple's never did, and the Guild's "
            "turned hostile again when the party left. Modified scripts remain as supplied. Read at resource initialization."};
        Bool FixMM8CauriRescue = {this, "fix_mm8_cauri_rescue", true,
            "MM8 only. Apply the recognized Cauri rescue, relocation and promotion-dialogue data repair."};
        Bool FixMM8DysonRecruitment = {this, "fix_mm8_dyson_recruitment", true,
            "MM8 only. Apply the recognized Dyson quest-eligibility recruitment data repair."};
        Bool FixMM8DragonHuntingTopic = {this, "fix_mm8_dragon_hunting_topic", true,
            "MM8 only. Recognized original Dragon Hunter Camp departure binds the native Dragon Hunting topic. "
            "Modified scripts remain as supplied. Read at resource initialization."};
        Bool FixMM8EntranceFacing = {this, "fix_mm8_entrance_facing", true,
            "MM8 only. Recognized original Ogre Raiding Fort and Uplifted Library entrances face the party the way the "
            "GrayFace patch does. Modified scripts remain as supplied. Read at resource initialization."};
        Bool FixMM8SecretPerception = {this, "fix_mm8_secret_perception", true,
            "MM8 only. Recognized original outdoor secret stashes check Perception rather than Repair, and the stash "
            "that marked another one as found marks itself, as the GrayFace patch does. Takes effect only with "
            "fix_mm8_event_skills on, otherwise the stashes stay as shipped. Modified scripts remain as supplied. Read "
            "at resource initialization."};
        Bool FixMM8BlackmailWererats = {this, "fix_mm8_blackmail_wererats", true,
            "MM8 only. Handing the Blackmail letter to Arion Hunter in a recognized original script forgives the guards "
            "of Smuggler's Cove, as the GrayFace patch does. In vanilla, a grudge from an earlier visit kept them "
            "hostile. Modified scripts remain as supplied. Read at resource initialization."};
        Bool FixMM8RavenshoreEvents = {this, "fix_mm8_ravenshore_events", true,
            "MM8 only. In recognized original Ravenshore scripts the pirate invasion waits for its two-month timer, and the "
            "Vault of Time stays in place and opens again once its key has been used, as the GrayFace patch does. In vanilla "
            "the pirates came at once and the vault vanished. Modified scripts remain as supplied. Read at resource "
            "initialization."};
        Bool FixMM8SilverDustCargo = {this, "fix_mm8_silver_dust_cargo", true,
            "MM8 only. Buying Silver Dust of the Sea from Journey in a recognized original global script marks that cargo "
            "bought and withdraws the offer, as every other trade cargo does. In vanilla it marked Heartwood of Jadame "
            "instead, so Journey kept selling the dust at full price. Modified scripts remain as supplied. Read at resource "
            "initialization."};
        Bool FixMM8CargoRefusal = {this, "fix_mm8_cargo_refusal", true,
            "MM8 only. Trade cargo topics in the recognized original global script leave quest bits alone when the party "
            "is short of gold. A successful purchase clears the quest bit that reopened the offer. Modified scripts "
            "remain as supplied. Read at resource initialization."};
        Bool FixMM8TempleProphecies = {this, "fix_mm8_temple_prophecies", true,
            "MM8 only. Walking out of the Abandoned Temple in a recognized original script marks the Prophecies of the "
            "Snake found when any party member carries them. In vanilla only the active member's pack counted. Modified "
            "scripts remain as supplied. Read at resource initialization."};
        Bool FixMM8TrollHomeClearing = {this, "fix_mm8_troll_home_clearing", true,
            "MM8 only. The Ancient Troll Home in a recognized original Murmurwoods script counts as found once the party "
            "walks out with every Thunder Lizard in it dead, as its own leave script says. In vanilla the entrance marked "
            "it found before the party went in. Modified scripts remain as supplied. Read at resource initialization."};
        Bool FixMM8TwoMapHunts = {this, "fix_mm8_two_map_hunts", true,
            "MM8 only. The four regional monster hunts require both maps to be cleared. The hunt checks the other map's "
            "saved actors and never plants a hidden monster."};
        Bool FixMM8WyvernHornPrice = {this, "fix_mm8_wyvern_horn_price", true,
            "MM8 only. The Wyvern Horn buyer in a recognized original global script pays the 1500 gold per horn that "
            "its topic promises. In vanilla the script paid 500. Modified scripts remain as supplied. Read at resource "
            "initialization."};

        Bool FixMM8JuggernautRadius = {this, "fix_mm8_juggernaut_radius", true,
            "MM8 only. Apply the recognized original Juggernaut radius correction so it can fit native doorways. "
            "Modified data remains as supplied. Read at resource initialization."};
        Bool FixMM8TrashPerception = {this, "fix_mm8_trash_perception", true,
            "MM8 only. Recognized original trash heaps check Perception and share the existing failure message. "
            "Takes effect only with fix_mm8_event_skills on, otherwise the heaps keep checking Repair. Modified event "
            "data remains as supplied. Read at resource initialization."};
        Bool FixMM8VoltylBorder = {this, "fix_mm8_voltyl_border", true,
            "MM8 only. Remove the black frame around the recognized original voltylX terrain bitmap, which drew a grid "
            "over every tile of it, as the GrayFace patch does. Modified bitmaps remain as supplied. Read at resource "
            "initialization."};
        Bool FixMM8ScoreBackground = {this, "fix_mm8_score_background", true,
            "MM8 only. Remove the pale fringe that the recognized original scoreBG icon draws along the right edge of the "
            "food basket in the top bar, as the GrayFace patch does. Modified icons remain as supplied. Read at resource "
            "initialization."};
        Bool FixMM8InterfaceResources = {this, "fix_mm8_interface_resources", true,
            "MM8 only. Use the localized MM8 exit button in shared interface windows and skip the unused hireling "
            "arrows. Read when the interface loads."};
        Bool FixMM8MonsterPalettes = {this, "fix_mm8_monster_palettes", true,
            "MM8 only. Give the A, B and C variants of 20 monster families colours that tell them apart, green, blue and "
            "purple from weakest to strongest, with a six-step ladder for Wimpy Dragons and Dragons. The colours are "
            "derived from the recognized original palettes. Modified palettes remain as supplied. Read at resource "
            "initialization."};
        Bool FixMM8LostChestArtifact = {this, "fix_mm8_lost_chest_artifact", true,
            "MM8 only. The chest in the recognized original Prison of the Lord of Water that no face opens holds level 5 "
            "random items, as the GrayFace patch does. In vanilla it took an artifact that the party could never reach. "
            "Modified maps remain as supplied. Read when the map archive opens."};
        Bool FixMM8DuplicateChests = {this, "fix_mm8_duplicate_chests", true,
            "MM8 only. In the recognized original Plane of Earth and Abandoned Pirate Keep, each chest that opened "
            "another chest opens its own, and a floor in the Plane of Earth no longer opens a chest, as the "
            "GrayFace patch does. The Pirate Keep chest holds loot of its own. Modified maps remain as supplied. Read "
            "when the map archive opens."};
        Bool FixMM8ChestFrontClick = {this, "fix_mm8_chest_front_click", true,
            "MM8 only. Clicking the front of the chest in the recognized original Church of Eep opens it, as the "
            "GrayFace patch does. In vanilla the front didn't react to the mouse. Modified maps remain as supplied. Read "
            "when the map archive opens."};
        Bool FixMM8NecromancersGuildSlit = {this, "fix_mm8_necromancers_guild_slit", true,
            "MM8 only. Draw the slit over the north stair alcove of the recognized original Necromancers' Guild with a "
            "plaster texture of our own. In vanilla its floor and ceiling had no texture and showed the missing-texture "
            "pattern. Modified maps remain as supplied. Read when the map loads."};
        Bool FixMM8ArenaTorches = {this, "fix_mm8_arena_torches", true,
            "MM8 only. The 31 wall torches of the recognized original Arena are walk-through and use MM7's torch01 "
            "art and orange light. The art is read in place from the MM7 installation the launcher names. Without "
            "MM7 data the torches stay hidden. Read at resource initialization."};
        Bool FixMM8NecromancersGuildFurniture = {this, "fix_mm8_necromancers_guild_furniture", true,
            "MM8 only. Draw the twelve bare dormitory furniture faces in the Necromancers' Guild with a "
            "procedural wood texture. Read when the map loads."};

        Bool FixDataFiles = {this, "fix_data_files", true,
            "MM6 only. Apply recognized script and table corrections when loading original game data. "
            "Modified or unrecognized files are left as supplied."};

        Bool FixUnimplementedMonsterSpells = {this, "fix_unimplemented_monster_spells", true,
            "MM7 and MM8 only. Monsters don't pick Implosion or Mass Distortion, nor Paralyze in MM8, as the GrayFace patch does. "
            "In vanilla a monster that picked one of them lost its turn and nothing happened. A monster's Paralyze in MM7 "
            "casts Dispel Magic and isn't affected."};

        Bool FixMonsterMissiles = {this, "fix_monster_missiles", true,
            "MM8 only. Read the FireAr missile of monsters.txt as a flaming arrow and Rock as an Earth bolt, as the GrayFace "
            "patch does. In vanilla neither was read, so those monsters shot nothing. Takes effect when the game data loads."};

        Bool FixHasteDeadWeakMembers = {this, "fix_haste_dead_weak_members", true,
            "MM8 only. Let Haste ignore a weak member who is dead or eradicated, as the GrayFace patch does. In vanilla "
            "such a member made Haste fail."};
        Bool FixHalfHeightSpellAim = {this, "fix_half_height_spell_aim", true,
            "MM8 only. Aim Dragon attacks, Acid Burst, Blades, Flying Fist, Toxic Cloud and Shrapmetal from half the party's height, "
            "where they fly from, as the GrayFace patch does. In vanilla they were aimed from a third of it, so they flew over small monsters."};

        Bool FixMM8ArmageddonDamage = {this, "fix_mm8_armageddon_damage", true,
            "MM8 only. Armageddon deals Dark damage to monsters and the party, as the GrayFace patch does. "
            "In vanilla it used the unresistable Magic damage type. Native party damage still uses Luck, not stored Dark resistance."};

        Bool FixMM8SouldrinkerRange = {this, "fix_mm8_souldrinker_range", true,
            "MM8 only. Souldrinker drains monsters only within the ranged attack depth, as the GrayFace patch does. "
            "In vanilla it reached to the mouse info depth."};

        Bool FixMM8LightBoltUndead = {this, "fix_mm8_light_bolt_undead", true,
            "MM8 only. Light Bolt doubles its rolled damage against undead before resistance, as the GrayFace patch does. "
            "In vanilla it dealt the same damage to undead as to other monsters."};

        Bool FixMM8ClubSound = {this, "fix_mm8_club_sound", true,
            "MM8 only. Clubs request the mace swing sound, as the GrayFace patch does. In vanilla they swung silently."};

        Bool FixMM8BreakAndStealSound = {this, "fix_mm8_break_and_steal_sound", true,
            "MM8 only. A monster that breaks or steals a party item plays star2. Turning this off restores the metal clash."};

        Bool FixMM8VolumePreviewSounds = {this, "fix_mm8_volume_preview_sounds", true,
            "MM8 only. Play the original MM8 preview cues when changing the Controls volume sliders."};

        Bool FixMM8CalendarResources = {this, "fix_mm8_calendar_resources", true,
            "MM8 only. Use the MM8 book background, Calendar title and localized close button for the calendar."};

        Bool FixMM8MissingPortraitFallbacks = {this, "fix_mm8_missing_portrait_fallbacks", true,
            "MM8 only. Use the native placeholder directly for NPCs with no portrait and the two empty party face sets."};

        Bool FixOutdoorModelWalkSound = {this, "fix_outdoor_model_walk_sound", true,
            "All three titles. Use walking footsteps when walking on outdoor model floors. Turning this off plays the running cue there."};

        Bool FixMM8LloydDepartureSave = {this, "fix_mm8_lloyd_departure_save", true,
            "MM8 only. Cross-map Lloyd recalls save the departure before its spell-point charge and recovery, as the "
            "GrayFace patch does. Live payment and action order stay unchanged; off saves their native paid values."};

        Bool FixMM8ShieldSpell = {this, "fix_mm8_shield_spell", true,
            "MM8 only. The Shield spell halves damage from incoming missiles, as its description says. It is the same "
            "layer as the Shield potion, so both together still halve. In vanilla only the potion's personal buff "
            "halved missiles and the spell did nothing."};

        Bool FixMM8TelepathyLoot = {this, "fix_mm8_telepathy_loot", true,
            "MM8 only. Inspecting a monster defers random treasure until its corpse is looted, as the GrayFace patch does. "
            "Cached gold is still paid once. In vanilla inspection generated treasure that corpse looting then skipped."};

        Bool FixMM8TemporaryResistance = {this, "fix_mm8_temporary_resistance", true,
            "MM8 only. Add the unsigned temporary resistance word once to the seven native combat resistance getters, "
            "as the GrayFace patch does. Native racial immunity returns first. Off preserves the ignored temporary words."};

        Bool FixMM8DefeatLeaveEvent = {this, "fix_mm8_defeat_leave_event", true,
            "MM8 only. Run map-leave events on cross-map defeat after revival and placement, as the GrayFace patch does. "
            "Keep their valid source-map changes with the original pre-week visit timestamp. Same-map defeat does not leave."};

        Bool FixMM8NotesPageFit = {this, "fix_mm8_notes_page_fit", true,
            "MM8 only. Move a note paragraph that would cross the paper edge intact to the next page. "
            "Off preserves the native draw-before-fit overflow."};

        Bool FixMM8BookTabs = {this, "fix_mm8_book_tabs", true,
            "MM8 only. Display the four animated side tabs for maps, quests, history and notes. Disabled retains key-only book switching."};

        Bool FixMM8StatusTextWidth = {this, "fix_mm8_status_text_width", true,
            "MM8 only. Fit regular and forced status text to the native single-line 450-pixel field."};
        Bool FixMM8ItemPopupBounds = {this, "fix_mm8_item_popup_bounds", true,
            "MM8 only. Keep the item tooltip on the cursor's row near the canvas edge instead of dropping it below the cursor."};

        Bool FixCreditsScrollRate = {this, "fix_credits_scroll_rate", true,
            "MM8 only. Scroll credits at 15 pixels per second. Disabled advances the credits by one pixel per rendered frame."};

        Bool FixMM8FluteSound = {this, "fix_mm8_flute_sound", true,
            "MM8 only. The Flute plays its own sound when used, as the GrayFace patch does. In vanilla it played the Heal sound."};

        Bool FixMM8OriginalSaveImport = {this, "fix_mm8_original_save_import", true,
            "MM8 only. Load original .dod files from the profile saves folder and continue in a new .mm8 slot."};

        Bool FixMM8SaveScreenshots = {this, "fix_mm8_save_screenshots", true,
            "MM8 only. A save's screenshot shows the middle of the view at its true proportions, as the GrayFace patch "
            "does. In vanilla the whole wide view was squeezed into it, so it looked shrunk horizontally."};

        Float SpellFailureRecoveryMod = {this, "spell_failure_recovery_mod", 0.5f, &ValidateSpellFailureRecoveryMod,
            "Recovery time modifier when spell casting ended in failure for the reason where spell cannot be cast at all in current context. "
            "Context include situation where outdoor spell is casted indoor or targeted spell is casted with no characters on screen."};

        Int QuickSavesCount = {this, "quick_saves_count", 4, &ValidateQuickSaveCount,
            "How many quick saves have currently been used."
            "This will rotate back to 0 when 5 saves has been reached."};

        Bool NoIndoorFallDamage = {this, "no_indoor_fall_damage", false,
            "Disable fall damage for indoor maps."};

        Float SpawnCountMultiplier = {this, "spawn_count_multiplier", 1.0f,
            "Multiplication factor for how many enemies are spawned over original."};

        Int MaxActors = {this, "max_actors", 500, &ValidateMaxActors,
            "Limit to how many total actors are possible on a map."};

        Int MaxActiveAIActors = {this, "max_active_ai_actors", 30, &ValidateMaxActiveAIActors,
            "Limit to how many actors can be in full AI state at once."};

        Bool RegenStacking = {this, "regen_stacking", true,
            "Disable for vanilla like mode where only one item will trigger HP/SP regeneration."};

        Bool DestroyDischargedWands = { this, "destroy_discharged_wands", false,
            "Destroy wands when they reach 0 charges." };

        Bool ShowProtectionMagicPower = {this, "show_prot_magic_power", true, "Display the remaining power of Protection from Magic in the Party Buffs popup."};

        Bool NoPotionsForEradicated = {this, "no_potions_for_eradicated", true,
            "Don't let eradicated characters drink potions. In vanilla a potion dropped on an eradicated "
            "character's portrait is drunk normally."};

        Bool TurnBasedFocusSkipsIncapacitated = {this, "turn_based_focus_skips_incapacitated", true,
            "In turn-based mode move the focus off the active character as soon as it can no longer act. "
            "In vanilla this check only runs on a turn tick, so a character incapacitated during the movement "
            "phase keeps the focus until the next turn starts."};

        Bool AttackPreferencesIncludePromotions = {this, "attack_preferences_include_promotions", true,
            "Monster attack preferences for a class also match its promotions, so a monster that hunts clerics "
            "also hunts priests. In vanilla only the base class matches."};

        Bool RegenKeepsOverflow = {this, "regen_keeps_overflow", true,
            "Regeneration never lowers HP or SP that is above the maximum, it only stops adding. "
            "In vanilla the next regeneration tick snaps such values down to the maximum."};

     private:
        static int ValidateMaxFlightHeight(int max_flight_height) {
            if (max_flight_height <= 0 || max_flight_height > 16192)
                return 4000;

            return max_flight_height;
        }
        static int ValidateArtifactLimit(int artifact_limit) {
            if (artifact_limit < 0)
                return 0;

            return artifact_limit;
        }
        static int ValidateInteractionDepth(int depth) {
            return std::clamp(depth, 64, 16192);
        }
        static int ValidateRangedAttackDepth(int depth) {
            return std::clamp(depth, 64, 16192);
        }
        static int ValidateAoeDistance(int depth) {
            return std::clamp(depth, 64, 16192);
        }
        static float ValidateSpellFailureRecoveryMod(float mod) {
            return std::clamp(mod, 0.0f, 1.0f);
        }
        static int ValidateRecovery(int recovery) {
            if (recovery < 0)
                return 0;

            return recovery;
        }
        static int ValidateQuickSaveCount(int num) {
            return std::clamp(num, 0, 4);
        }
        static int ValidateMaxActors(int num) {
            return std::clamp(num, 500, 5000);
        }
        static int ValidateMaxActiveAIActors(int num) {
            return std::clamp(num, 30, 500);
        }
    };

    Gameplay gameplay{this };

    class Gamepad : public ConfigSection {
     public:
        explicit Gamepad(GameConfig *config) : ConfigSection(config, "gamepad") {}

        Key AlwaysRun = {this, INPUT_ACTION_TOGGLE_ALWAYS_RUN, "always_run", PlatformKey::KEY_GAMEPAD_L3, "Always run toggle key."};
        Key Attack = {this, INPUT_ACTION_ATTACK, "attack", PlatformKey::KEY_GAMEPAD_L1, "Attack key."};
        Key AutoNotes = {this, INPUT_ACTION_OPEN_AUTONOTES, "auto_notes", PlatformKey::KEY_GAMEPAD_UP, "Open autonotes key."};
        Key Backward = {this, INPUT_ACTION_MOVE_BACKWARDS, "backward", PlatformKey::KEY_GAMEPAD_LEFTSTICK_DOWN, "Walk backwards key."};
        Key Cast = {this, INPUT_ACTION_OPEN_SPELLBOOK, "cast", PlatformKey::KEY_GAMEPAD_DOWN, "Cast a spell from spellbook key."};
        Key CastReady = {this, INPUT_ACTION_QUICK_CAST, "cast_ready", PlatformKey::KEY_GAMEPAD_R1, "Cast a quick spell key."};
        Key CenterView = {this, INPUT_ACTION_CENTER_VIEW, "center_view", PlatformKey::KEY_NONE, "Center view key."};
        Key CharCycle = {this, INPUT_ACTION_NEXT_CHAR, "char_cycle", PlatformKey::KEY_NONE, "Switch between characters key."};
        Key Combat = {this, INPUT_ACTION_TOGGLE_TURN_BASED, "combat", PlatformKey::KEY_GAMEPAD_START, "Switch between realtime and turn-based modes key."};
        Key EventTrigger = {this, INPUT_ACTION_INTERACT, "event_trigger", PlatformKey::KEY_GAMEPAD_A, "Interaction key."};
        Key FlyDown = {this, INPUT_ACTION_FLY_DOWN, "fly_down", PlatformKey::KEY_GAMEPAD_L2, "Fly down key."};
        Key FlyUp = {this, INPUT_ACTION_FLY_UP, "fly_up", PlatformKey::KEY_GAMEPAD_R2, "Fly up key."};
        Key Forward = {this, INPUT_ACTION_MOVE_FORWARD, "forward", PlatformKey::KEY_GAMEPAD_LEFTSTICK_UP, "Move forward key."};
        Key Jump = {this, INPUT_ACTION_JUMP, "jump", PlatformKey::KEY_GAMEPAD_Y, "Jump key."};
        Key Land = {this, INPUT_ACTION_FLY_LAND, "land", PlatformKey::KEY_GAMEPAD_R3, "Land key."};
        Key Left = {this, INPUT_ACTION_TURN_LEFT, "left", PlatformKey::KEY_GAMEPAD_RIGHTSTICK_LEFT, "Turn left key."};
        Key LookDown = {this, INPUT_ACTION_LOOK_DOWN, "look_down", PlatformKey::KEY_GAMEPAD_RIGHTSTICK_DOWN, "Look down key."};
        Key LookUp = {this, INPUT_ACTION_LOOK_UP, "look_up", PlatformKey::KEY_GAMEPAD_RIGHTSTICK_UP, "Look up key."};
        Key MapBook = {this, INPUT_ACTION_OPEN_MAP, "map_book", PlatformKey::KEY_GAMEPAD_LEFT, "Open map key."};
        Key Pass = {this, INPUT_ACTION_PASS, "pass", PlatformKey::KEY_GAMEPAD_GUIDE, "Pass turn key."};
        Key Quest = {this, INPUT_ACTION_OPEN_QUESTS, "quest", PlatformKey::KEY_GAMEPAD_RIGHT, "Open quest book key."};
        Key QuickReference = {this, INPUT_ACTION_OPEN_QUICK_REFERENCE, "quick_reference", PlatformKey::KEY_NONE, "Open quick reference menu key."};
        Key Rest = {this, INPUT_ACTION_REST, "rest", PlatformKey::KEY_GAMEPAD_BACK, "Rest key."};
        Key Right = {this, INPUT_ACTION_TURN_RIGHT, "right", PlatformKey::KEY_GAMEPAD_RIGHTSTICK_RIGHT, "Turn right key."};
        Key StepLeft = {this, INPUT_ACTION_STRAFE_LEFT, "step_left", PlatformKey::KEY_GAMEPAD_LEFTSTICK_LEFT, "Strafe left key."};
        Key StepRight = {this, INPUT_ACTION_STRAFE_RIGHT, "step_right", PlatformKey::KEY_GAMEPAD_LEFTSTICK_RIGHT, "Strafe right key."};
        Key TimeCalendar = {this, INPUT_ACTION_OPEN_CALENDAR, "time_calendar", PlatformKey::KEY_NONE, "Open calendar key."};
        Key Yell = {this, INPUT_ACTION_YELL, "yell", PlatformKey::KEY_GAMEPAD_X, "Yell key."};
        Key ZoomIn = {this, INPUT_ACTION_ZOOM_IN, "zoom_in", PlatformKey::KEY_NONE, "Zoom in automap key."};
        Key ZoomOut = {this, INPUT_ACTION_ZOOM_OUT, "zoom_out", PlatformKey::KEY_NONE, "Zoom out automap key."};
        Key QuickSave = {this, INPUT_ACTION_QUICK_SAVE, "quick_save", PlatformKey::KEY_NONE, "Quick save key."};
        Key QuickLoad = {this, INPUT_ACTION_QUICK_LOAD, "quick_load", PlatformKey::KEY_NONE, "Quick load key."};
        Key History = {this, INPUT_ACTION_OPEN_HISTORY, "history", PlatformKey::KEY_NONE, "History book key."};
        Key Stats = {this, INPUT_ACTION_OPEN_STATS, "stats", PlatformKey::KEY_GAMEPAD_A, "Stats tab key."};
        Key Skills = {this, INPUT_ACTION_OPEN_SKILLS, "skills", PlatformKey::KEY_GAMEPAD_X, "Skills tab key."};
        Key Inventory = {this, INPUT_ACTION_OPEN_INVENTORY, "inventory", PlatformKey::KEY_GAMEPAD_Y, "Inventory tab key."};
        Key Awards = {this, INPUT_ACTION_OPEN_AWARDS, "awards", PlatformKey::KEY_GAMEPAD_L1, "Stats tab key."};
        Key NewGame = {this, INPUT_ACTION_NEW_GAME, "new_game", PlatformKey::KEY_GAMEPAD_A, "New Game menu key."};
        Key SaveGame = {this, INPUT_ACTION_SAVE_GAME, "save_game", PlatformKey::KEY_GAMEPAD_Y, "Save Game menu key."};
        Key LoadGame = {this, INPUT_ACTION_LOAD_GAME, "load_game", PlatformKey::KEY_GAMEPAD_X, "Load Game menu key."};
        Key ExitGame = {this, INPUT_ACTION_EXIT_GAME, "exit_game", PlatformKey::KEY_GAMEPAD_B, "Exit Game key."};
        Key ReturnToGame = {this, INPUT_ACTION_BACK_TO_GAME, "return_to_game", PlatformKey::KEY_GAMEPAD_B, "Return to Game mode key."};
        Key Controls = {this, INPUT_ACTION_OPEN_CONTROLS, "controls", PlatformKey::KEY_GAMEPAD_L1, "Controls change menu key."};
        Key Options = {this, INPUT_ACTION_OPEN_OPTIONS, "options", PlatformKey::KEY_GAMEPAD_R1, "Options menu key."};
        Key Credits = {this, INPUT_ACTION_SHOW_CREDITS, "credits", PlatformKey::KEY_GAMEPAD_Y, "Credits menu key."};
        Key Clear = {this, INPUT_ACTION_PARTY_CREATION_CLEAR, "clear", PlatformKey::KEY_GAMEPAD_Y, "Clear button in New Party Creation menu."};
        Key Return = {this, INPUT_ACTION_PARTY_CREATION_DONE, "return", PlatformKey::KEY_GAMEPAD_A, "Ok button in New Party Creation menu."};
        Key Minus = {this, INPUT_ACTION_PARTY_CREATION_DEC, "minus", PlatformKey::KEY_GAMEPAD_L1, "Minus button in New Party Creation menu."};
        Key Plus = {this, INPUT_ACTION_PARTY_CREATION_INC, "plus", PlatformKey::KEY_GAMEPAD_R1, "Plus button in New Party Creation menu."};
        Key Yes = {this, INPUT_ACTION_TRANSITION_YES, "yes", PlatformKey::KEY_GAMEPAD_A, "Yes answer key."};
        Key No = {this, INPUT_ACTION_TRANSITION_NO, "no", PlatformKey::KEY_GAMEPAD_B, "No answer key."};
        Key Rest8Hours = {this, INPUT_ACTION_REST_HEAL, "rest_8_hours", PlatformKey::KEY_GAMEPAD_BACK, "Rest for 8 hours key in Rest menu."};
        Key WaitTillDawn = {this, INPUT_ACTION_REST_WAIT_TILL_DAWN, "wait_till_dawn", PlatformKey::KEY_GAMEPAD_Y, "Wait till dawn key in Rest menu."};
        Key WaitHour = {this, INPUT_ACTION_REST_WAIT_1_HOUR, "wait_hour", PlatformKey::KEY_GAMEPAD_X, "Wait one hour key in Rest menu."};
        Key Wait5Minutes = {this, INPUT_ACTION_REST_WAIT_5_MINUTES, "wait_5_minutes", PlatformKey::KEY_GAMEPAD_A, "Wait 5 minutes key in Rest menu."};
        Key Screenshot = {this, INPUT_ACTION_TAKE_SCREENSHOT, "screenshot", PlatformKey::KEY_NONE, "Make screenshot key."};
        Key Console = {this, INPUT_ACTION_OPEN_CONSOLE, "console", PlatformKey::KEY_NONE, "Show/Hide overlays key."};
        Key SelectChar1 = {this, INPUT_ACTION_SELECT_CHAR_1, "select_char_1", PlatformKey::KEY_NONE, "Select 1 character key."};
        Key SelectChar2 = {this, INPUT_ACTION_SELECT_CHAR_2, "select_char_2", PlatformKey::KEY_NONE, "Select 2 character key."};
        Key SelectChar3 = {this, INPUT_ACTION_SELECT_CHAR_3, "select_char_3", PlatformKey::KEY_NONE, "Select 3 character key."};
        Key SelectChar4 = {this, INPUT_ACTION_SELECT_CHAR_4, "select_char_4", PlatformKey::KEY_NONE, "Select 4 character key."};
        Key SelectChar5 = {this, INPUT_ACTION_SELECT_CHAR_5, "select_char_5", PlatformKey::KEY_NONE, "Select fifth character in MM8. MM6/MM7 keep key 5 for the first hireling."};
        Key SelectNPC1 = {this, INPUT_ACTION_SELECT_NPC_1, "select_npc_1", PlatformKey::KEY_NONE, "Select 1 hireling key."};
        Key SelectNPC2 = {this, INPUT_ACTION_SELECT_NPC_2, "select_npc_2", PlatformKey::KEY_NONE, "Select 2 hireling key."};
        Key DialogUp = {this, INPUT_ACTION_DIALOG_UP, "dialog_up", PlatformKey::KEY_GAMEPAD_UP, "Dialog up key."};
        Key DialogDown = {this, INPUT_ACTION_DIALOG_DOWN, "dialog_down", PlatformKey::KEY_GAMEPAD_DOWN, "Dialog down key."};
        Key DialogLeft = {this, INPUT_ACTION_DIALOG_LEFT, "dialog_left", PlatformKey::KEY_GAMEPAD_LEFT, "Dialog left key."};
        Key DialogRight = {this, INPUT_ACTION_DIALOG_RIGHT, "dialog_right", PlatformKey::KEY_GAMEPAD_RIGHT, "Dialog right key."};
        Key DialogSelect = {this, INPUT_ACTION_DIALOG_PRESS, "dialog_select", PlatformKey::KEY_GAMEPAD_A, "Dialog select key."};
        Key Escape = {this, INPUT_ACTION_ESCAPE, "escape", PlatformKey::KEY_GAMEPAD_B, "Escape key."};
        Key ToggleWindowMode = {this, INPUT_ACTION_TOGGLE_WINDOW_MODE, "toggle_window_mode", PlatformKey::KEY_NONE, "Toggle window mode key."};
    };

    Gamepad gamepad{this};

    class Graphics : public ConfigSection {
     public:
        explicit Graphics(GameConfig *config): ConfigSection(config, "graphics") {}

        ConfigEntry<RendererType> Renderer = {this, "renderer", ConfigRenderer, "Renderer to use, 'OpenGL' or 'OpenGLES'."};

        Bool BloodSplats = {this, "bloodsplats", true, "Enable bloodsplats under corpses."};

        Float BloodSplatsMultiplier = {this, "bloodsplats_multiplier", 1.0f, "Bloodsplats radius multiplier."};

        Bool BloodSplatsFade = {this, "bloodsplats_fade", true, "Enable bloodsplats fading."};

        Float ClipFarDistance = {this, "clip_far_distance", 16192.0f, "Far clip distance."};
        Float ClipNearDistance = {this, "clip_near_distance", 32.0f, "Near clip distance."};

        Bool ColoredLights = {this, "colored_lights", true, "Enable colored lights."};

        Bool Fog = {this, "fog", true, "Enable fog effect. Used at far clip and in foggy weather."};

        Int FogHorizon = {this, "fog_horizon", 39, "Fog height for bottom sky horizon."};

        Float FogDepthRatio = {this, "fog_ratio", 0.75f, "Starting depth ratio of distance fog."};

        Int FPSLimit = {this, "fps_limit", 60, "FPS limit. Use 0 for unlimited."};

        Int Gamma = {this, "gamma", 4, &ValidateGamma, "Gamma level, can be used to adjust brightness."};

        Int HouseMovieX1 = {this, "house_movie_x1", 8, "Viewport top-left offset for in-house movies."};
        Int HouseMovieY1 = {this, "house_movie_y1", 8, "Viewport top-left offset for in-house movies."};

        Int HouseMovieX2 = {this, "house_movie_x2", 172, "Viewport bottom-right offset for in-house movies."};
        Int HouseMovieY2 = {this, "house_movie_y2", 128, "Viewport bottom-right offset for in-house movies."};

        Int MaxVisibleSectors = {this, "maxvisiblesectors", 10, &ValidateMaxSectors, "Max number of BSP sectors to display."};

        Bool SeasonsChange = {this, "seasons_change", true,
                              "Allow changing trees/ground depending on current season (originally was only used in MM6)."};

        Bool Snow = {this, "snow", false,
                     "Snow effect from MM6 (where it was activated by events). Currently it shows every third day in winter."};

        Bool Tinting = {this, "tinting", false,
                        "Enable vanilla's monster coloring method from hardware mode. "
                        "Where monsters look as if a bucket of paint was thrown at them."};

        Int TorchlightDistance = {this, "torchlight_distance", 800, &ValidateTorchlight,
                                  "Torchlight distance per power level. Use 0 to disable torchlight."};

        Int TorchlightFlicker = {this, "torchlight_flicker", 0, &ValidateTorchlight,
                                 "Torchlight lighting flicker effect distance. Use 0 to disable flicker."};

        Bool VSync = {this, "vsync", false, "Enable synchronization of framerate with monitor vertical refresh rate."};

        Int ViewPortX1 = {this, "viewport_x1", 8, "Viewport top-left offset."};
        Int ViewPortY1 = {this, "viewport_y1", 8, "Viewport top-left offset."};

        Int ViewPortX2 = {this, "viewport_x2", 172, "Viewport bottom-right offset."};
        Int ViewPortY2 = {this, "viewport_y2", 128, "Viewport bottom-right offset."};

        Int RenderWidth = {this, "render_width", 640, &ValidateRenderWidth, "Internal rendered resolution width"};
        Int RenderHeight = {this, "render_height", 480, &ValidateRenderHeight, "Internal rendered resolution height"};

        // TODO(captainurist): #enum, will need to support cycleIncrement for enums entries.
        Int RenderFilter = {this, "render_filter", 2, &ValidateRenderFilter,
                            "Filtering method when scaling rendered framebuffer to window dimensions if they differ."
                            " 0 - disabled (render dimensions will always match window dimensions), 1 - linear filter, 2 - nearest filter"};

        Bool CompactSprites = {this, "compact_sprites", true,
            "Keep sprites as one byte per pixel on the CPU and two channels on the GPU instead of RGBA. Restart to apply."};
        Bool CompressWorldTextures = {this, "compress_world_textures", true,
            "Store terrain, building and dungeon textures of 256px and larger with lossy DXT5 compression on desktop "
            "OpenGL when the driver supports it. Restart to apply."};
        Bool WorldMipmaps = {this, "world_texture_mipmaps", true,
            "Use mipmap filtering for terrain, building and dungeon textures. Restart to apply."};
        Int WorldTextureAnisotropy = {this, "world_texture_anisotropy", world_texture::MAX_ANISOTROPY,
            &world_texture::validateAnisotropy,
            "Anisotropic filtering level 1-16 for mipmapped world textures, limited to what the device supports. "
            "Restart to apply."};
        Int WorldTextureScale = {this, "world_texture_scale", 1, &world_texture::validateScale,
            "Resolution multiple 1, 2, 4 or 8 of a complete replacement world bitmap pack drawn over original map UVs. "
            "1 for original bitmaps. Restart to apply."};

        Int SpriteScale = {this, "sprite_scale", 1, &world_texture::validateScale,
            "Resolution multiple 1, 2, 4 or 8 of replacement sprites. Independent of world bitmap resolution."};

        Float Saturation = {this, "saturation", 0.65f, "Colour saturation multiplier for textures and palettes"};
        Float Lightness = {this, "lightness", 1.1f, "Colour lightness multiplier for textures and palettes"};

        Bool AlwaysCustomCursor = {this, "always_custom_cursor", false,
            "Always draw a custom cursor using the graphics API and hide the system cursor, even if it's the default mouse arrow cursor."};

        Bool GenerateTiles = {this, "generate_tiles", true,
            "Auto-generate missing tiles on startup and use them where appropriate. MM7 missed some tile transitions, this option fixes this issue."};

        ColorEntry DefaultLightColor = {this, "default_light_color", Color(185, 185, 185), "Some light sources have black color. Use this color for such lights instead."};
        Bool AddMoreLights = {this, "add_more_lights", true, "add light sources to pedestals/cauldrons/etc (as in MM8)"};
        Int DefaultLightRadius = {this, "default_light_radius", 172, "Light radius of the additional lights."};

     private:
        static int ValidateGamma(int level) {
            return std::clamp(level, 0, 9);
        }
        static int ValidateMaxSectors(int sectors) {
            return std::clamp(sectors, 1, 150);
        }
        static int ValidateTorchlight(int distance) {
            if (distance < 0)
                return 0;

            return distance;
        }
        static int ValidateRenderWidth(int dimension) {
            if (dimension < 640)
                return 640;

            return dimension;
        }
        static int ValidateRenderHeight(int dimension) {
            if (dimension < 480)
                return 480;

            return dimension;
        }
        static int ValidateRenderFilter(int filter) {
            return std::clamp(filter, 0, 2);
        }
    };

    Graphics graphics{this};

    class Keybindings : public ConfigSection {
     public:
        explicit Keybindings(GameConfig *config) : ConfigSection(config, "keybindings") {}

        Key AlwaysRun = {this, INPUT_ACTION_TOGGLE_ALWAYS_RUN, "always_run", PlatformKey::KEY_U, "Always run toggle key."};
        Key Attack = {this, INPUT_ACTION_ATTACK, "attack", PlatformKey::KEY_A, "Attack key."};
        Key AutoNotes = {this, INPUT_ACTION_OPEN_AUTONOTES, "auto_notes", PlatformKey::KEY_N, "Open autonotes key."};
        Key Backward = {this, INPUT_ACTION_MOVE_BACKWARDS, "backward", PlatformKey::KEY_DOWN, "Walk backwards key."};
        Key Cast = {this, INPUT_ACTION_OPEN_SPELLBOOK, "cast", PlatformKey::KEY_C, "Cast a spell from spellbook key."};
        Key CastReady = {this, INPUT_ACTION_QUICK_CAST, "cast_ready", PlatformKey::KEY_S, "Cast a quick spell key."};
        Key CenterView = {this, INPUT_ACTION_CENTER_VIEW, "center_view", PlatformKey::KEY_END, "Center view key."};
        Key CharCycle = {this, INPUT_ACTION_NEXT_CHAR, "char_cycle", PlatformKey::KEY_TAB, "Switch between characters key."};
        Key Combat = {this, INPUT_ACTION_TOGGLE_TURN_BASED, "combat", PlatformKey::KEY_RETURN, "Switch between realtime and turn-based modes key."};
        Key EventTrigger = {this, INPUT_ACTION_INTERACT, "event_trigger", PlatformKey::KEY_SPACE, "Interaction key."};
        Key FlyDown = {this, INPUT_ACTION_FLY_DOWN, "fly_down", PlatformKey::KEY_INSERT, "Fly down key."};
        Key FlyUp = {this, INPUT_ACTION_FLY_UP, "fly_up", PlatformKey::KEY_PAGEUP, "Fly up key."};
        Key Forward = {this, INPUT_ACTION_MOVE_FORWARD, "forward", PlatformKey::KEY_UP, "Move forward key."};
        Key Jump = {this, INPUT_ACTION_JUMP, "jump", PlatformKey::KEY_X, "Jump key."};
        Key Land = {this, INPUT_ACTION_FLY_LAND, "land", PlatformKey::KEY_HOME, "Land key."};
        Key Left = {this, INPUT_ACTION_TURN_LEFT, "left", PlatformKey::KEY_LEFT, "Turn left key."};
        Key LookDown = {this, INPUT_ACTION_LOOK_DOWN, "look_down", PlatformKey::KEY_DELETE, "Look down key."};
        Key LookUp = {this, INPUT_ACTION_LOOK_UP, "look_up", PlatformKey::KEY_PAGEDOWN, "Look up key."};
        Key MapBook = {this, INPUT_ACTION_OPEN_MAP, "map_book", PlatformKey::KEY_M, "Open map key."};
        Key Pass = {this, INPUT_ACTION_PASS, "pass", PlatformKey::KEY_B, "Pass turn key."};
        Key Quest = {this, INPUT_ACTION_OPEN_QUESTS, "quest", PlatformKey::KEY_Q, "Open quest book key."};
        Key QuickReference = {this, INPUT_ACTION_OPEN_QUICK_REFERENCE, "quick_reference", PlatformKey::KEY_Z, "Open quick reference menu key."};
        Key Rest = {this, INPUT_ACTION_REST, "rest", PlatformKey::KEY_R, "Rest key."};
        Key Right = {this, INPUT_ACTION_TURN_RIGHT, "right", PlatformKey::KEY_RIGHT, "Turn right key."};
        Key StepLeft = {this, INPUT_ACTION_STRAFE_LEFT, "step_left", PlatformKey::KEY_LEFTBRACKET, "Strafe left key."};
        Key StepRight = {this, INPUT_ACTION_STRAFE_RIGHT, "step_right", PlatformKey::KEY_RIGHTBRACKET, "Strafe right key."};
        Key TimeCalendar = {this, INPUT_ACTION_OPEN_CALENDAR, "time_calendar", PlatformKey::KEY_T, "Open calendar key."};
        Key Yell = {this, INPUT_ACTION_YELL, "yell", PlatformKey::KEY_Y, "Yell key."};
        Key ZoomIn = {this, INPUT_ACTION_ZOOM_IN, "zoom_in", PlatformKey::KEY_ADD, "Zoom in automap key."};
        Key ZoomOut = {this, INPUT_ACTION_ZOOM_OUT, "zoom_out", PlatformKey::KEY_SUBTRACT, "Zoom out automap key."};
        Key QuickSave = {this, INPUT_ACTION_QUICK_SAVE, "quick_save", PlatformKey::KEY_F5, "Quick save key."};
        Key QuickLoad = {this, INPUT_ACTION_QUICK_LOAD, "quick_load", PlatformKey::KEY_F9, "Quick load key."};
        Key History = {this, INPUT_ACTION_OPEN_HISTORY, "history", PlatformKey::KEY_H, "History book key."};
        Key Stats = {this, INPUT_ACTION_OPEN_STATS, "stats", PlatformKey::KEY_C, "Stats tab key."};
        Key Skills = {this, INPUT_ACTION_OPEN_SKILLS, "skills", PlatformKey::KEY_S, "Skills tab key."};
        Key Inventory = {this, INPUT_ACTION_OPEN_INVENTORY, "inventory", PlatformKey::KEY_I, "Inventory tab key."};
        Key Awards = {this, INPUT_ACTION_OPEN_AWARDS, "awards", PlatformKey::KEY_A, "Stats tab key."};
        Key NewGame = {this, INPUT_ACTION_NEW_GAME, "new_game", PlatformKey::KEY_N, "New Game menu key."};
        Key SaveGame = {this, INPUT_ACTION_SAVE_GAME, "save_game", PlatformKey::KEY_S, "Save Game menu key."};
        Key LoadGame = {this, INPUT_ACTION_LOAD_GAME, "load_game", PlatformKey::KEY_L, "Load Game menu key."};
        Key ExitGame = {this, INPUT_ACTION_EXIT_GAME, "exit_game", PlatformKey::KEY_Q, "Exit Game key."};
        Key ReturnToGame = {this, INPUT_ACTION_BACK_TO_GAME, "return_to_game", PlatformKey::KEY_R, "Return to Game mode key."};
        Key Controls = {this, INPUT_ACTION_OPEN_CONTROLS, "controls", PlatformKey::KEY_C, "Controls change menu key."};
        Key Options = {this, INPUT_ACTION_OPEN_OPTIONS, "options", PlatformKey::KEY_O, "Options menu key."};
        Key Credits = {this, INPUT_ACTION_SHOW_CREDITS, "credits", PlatformKey::KEY_C, "Credits menu key."};
        Key Clear = {this, INPUT_ACTION_PARTY_CREATION_CLEAR, "clear", PlatformKey::KEY_C, "Clear button in New Party Creation menu."};
        Key Return = {this, INPUT_ACTION_PARTY_CREATION_DONE, "return", PlatformKey::KEY_RETURN, "Ok button in New Party Creation menu."};
        Key Minus = {this, INPUT_ACTION_PARTY_CREATION_DEC, "minus", PlatformKey::KEY_SUBTRACT, "Minus button in New Party Creation menu."};
        Key Plus = {this, INPUT_ACTION_PARTY_CREATION_INC, "plus", PlatformKey::KEY_ADD, "Plus button in New Party Creation menu."};
        Key Yes = {this, INPUT_ACTION_TRANSITION_YES, "yes", PlatformKey::KEY_Y, "Yes answer key."};
        Key No = {this, INPUT_ACTION_TRANSITION_NO, "no", PlatformKey::KEY_N, "No answer key."};
        Key Rest8Hours = {this, INPUT_ACTION_REST_HEAL, "rest_8_hours", PlatformKey::KEY_R, "Rest for 8 hours key in Rest menu."};
        Key WaitTillDawn = {this, INPUT_ACTION_REST_WAIT_TILL_DAWN, "wait_till_dawn", PlatformKey::KEY_D, "Wait till dawn key in Rest menu."};
        Key WaitHour = {this, INPUT_ACTION_REST_WAIT_1_HOUR, "wait_hour", PlatformKey::KEY_H, "Wait one hour key in Rest menu."};
        Key Wait5Minutes = {this, INPUT_ACTION_REST_WAIT_5_MINUTES, "wait_5_minutes", PlatformKey::KEY_M, "Wait 5 minutes key in Rest menu."};
        Key Screenshot = {this, INPUT_ACTION_TAKE_SCREENSHOT, "screenshot", PlatformKey::KEY_F2, "Make screenshot key."};
        Key Console = {this, INPUT_ACTION_OPEN_CONSOLE, "console", PlatformKey::KEY_TILDE, "Show/Hide overlays key."};
        Key SelectChar1 = {this, INPUT_ACTION_SELECT_CHAR_1, "select_char_1", PlatformKey::KEY_DIGIT_1, "Select 1 character key."};
        Key SelectChar2 = {this, INPUT_ACTION_SELECT_CHAR_2, "select_char_2", PlatformKey::KEY_DIGIT_2, "Select 2 character key."};
        Key SelectChar3 = {this, INPUT_ACTION_SELECT_CHAR_3, "select_char_3", PlatformKey::KEY_DIGIT_3, "Select 3 character key."};
        Key SelectChar4 = {this, INPUT_ACTION_SELECT_CHAR_4, "select_char_4", PlatformKey::KEY_DIGIT_4, "Select 4 character key."};
        Key SelectChar5 = {this, INPUT_ACTION_SELECT_CHAR_5, "select_char_5", PlatformKey::KEY_DIGIT_5, "Select fifth character in MM8. MM6/MM7 keep key 5 for the first hireling."};
        Key SelectNPC1 = {this, INPUT_ACTION_SELECT_NPC_1, "select_npc_1", PlatformKey::KEY_DIGIT_5, "Select 1 hireling key."};
        Key SelectNPC2 = {this, INPUT_ACTION_SELECT_NPC_2, "select_npc_2", PlatformKey::KEY_DIGIT_6, "Select 2 hireling key."};
        Key DialogUp = {this, INPUT_ACTION_DIALOG_UP, "dialog_up", PlatformKey::KEY_UP, "Dialog up key."};
        Key DialogDown = {this, INPUT_ACTION_DIALOG_DOWN, "dialog_down", PlatformKey::KEY_DOWN, "Dialog down key."};
        Key DialogLeft = {this, INPUT_ACTION_DIALOG_LEFT, "dialog_left", PlatformKey::KEY_LEFT, "Dialog left key."};
        Key DialogRight = {this, INPUT_ACTION_DIALOG_RIGHT, "dialog_right", PlatformKey::KEY_RIGHT, "Dialog right key."};
        Key DialogSelect = {this, INPUT_ACTION_DIALOG_PRESS, "dialog_select", PlatformKey::KEY_RETURN, "Dialog select key."};
        Key Escape = {this, INPUT_ACTION_ESCAPE, "escape", PlatformKey::KEY_ESCAPE, "Escape key."};
        Key ToggleMouseLook = {this, INPUT_ACTION_TOGGLE_MOUSE_LOOK, "toggle_mouse_look", PlatformKey::KEY_F10, "Toggle mouse look key."};
        Key ToggleWindowMode = {this, INPUT_ACTION_TOGGLE_WINDOW_MODE, "toggle_window_mode", PlatformKey::KEY_F11, "Toggle window mode key."};

        Key ArcomagePlayCard = { this, INPUT_ACTION_ARCOMAGE_PLAY_CARD, "arcomage_play", PlatformKey::KEY_SPACE, "Play currently selected card." };
        Key ArcomageDiscard = { this, INPUT_ACTION_ARCOMAGE_DISCARD, "arcomage_discard", PlatformKey::KEY_CONTROL, "Discard currently selected card." };
        Key ArcomageLeft = { this, INPUT_ACTION_ARCOMAGE_LEFT, "arcomage_left", PlatformKey::KEY_LEFT, "Select next card to left." };
        Key ArcomageRight = { this, INPUT_ACTION_ARCOMAGE_RIGHT, "arcomage_right", PlatformKey::KEY_RIGHT, "Select next card to right." };
    };

    Keybindings keybindings{this};

    class Settings : public ConfigSection {
     public:
        explicit Settings(GameConfig *config) : ConfigSection(config, "settings") {}

        Bool AlwaysRun = {this, "always_run", true, "Enable always run."};

        Bool FlipOnExit = {this, "flip_on_exit", false, "Flip 180 degrees when leaving a building."};

        Bool ShowHits = {this, "show_hits", true, "Show HP status in status bar."};

        // TODO(captainurist): move to [audio]?
        Int MusicLevel = {this, "music_level", 3, &ValidateLevel, "Music volume level."};

        Int SoundLevel = {this, "sound_level", 4, &ValidateLevel, "Sound volume level."};

        Int VoiceLevel = {this, "voice_level", 5, &ValidateLevel, "Voice volume level."};

        Int ScreenshotNumber = {this, "screenshot_number", 0, "Last saved screenshot number."};

        Int TurnSpeed = {this, "turn_speed", 0, &ValidateTurnSpeed,
                         "Discrete turn speed, use 0 for smooth, 16 for 64 degrees turn, 32 for 128 degrees turn, etc. "
                         "Only smooth is usable on modern machines."};

        Int VerticalTurnSpeed = {this, "vertical_turn_speed", 25, &ValidateVerticalTurnSpeed, "Discrete vertical turn speed."};

        // TODO(captainurist): move to [audio]?
        Bool WalkSound = {this, "walk_sound", true, "Enable footsteps sound when walking."};

        Bool ExtendedMonsterInfo = {this, "extended_monster_info", true, "Display second and special attack in the Monster Info popup."};

        Float MouseLookSensitivity = { this, "mouse_look_sens", 2.5f, "Mouse sensitivity in mouse look mode." };

        Bool MouseLookEnabled = {this, "mouse_look_enabled", false, "Whether mouse look is enabled. Persisted between sessions."};

        Int MinimapZoomOutdoor = {this, "minimap_zoom_outdoor", 512, &ValidateMinimapZoomOutdoor,
            "Minimap zoom in outdoor maps, from 512 to 2048. Persisted between sessions."};

     private:
        static int ValidateLevel(int level) {
            return std::clamp(level, 0, 9);
        }
        static int ValidateVerticalTurnSpeed(int speed) {
            return std::clamp(speed, 1, 128);
        }
        static int ValidateTurnSpeed(int speed) {
            return std::clamp(speed, 0, 1024);
        }
        static int ValidateMinimapZoomOutdoor(int zoom) {
            return std::clamp(zoom, 512, 2048);
        }
    };

    Settings settings{this};

    class Window : public ConfigSection {
     public:
        explicit Window(GameConfig *config): ConfigSection(config, "window") {}

        String Title = String(this, "title", "OpenEnroth", &ValidateTitle,
            "Game window title.");

        Int Display = {this, "display", 0,
            "Display number as exposed by SDL. "
            "Order is platform-specific, e.g. on windows 0 is main display."};

        ConfigEntry<PlatformWindowMode> Mode = {this, "mode", ConfigWindowMode,
            "Window mode, one of 'windowed', 'borderless', 'fullscreen' or 'fullscreen_borderless'."};

        Int PositionX = {this, "position_x", -1, &ValidatePosition,
            "Game window x position in display coordinates. Use -1 for centered."};

        Int PositionY = {this, "position_y", -1, &ValidatePosition,
            "Game window y position in display coordinates. Use -1 for centered."};

        Int Width = {this, "width", 640, &ValidateWidth,
            "Window width."};

        Int Height = {this, "height", 480, &ValidateHeight,
            "Window height."};

        Bool MouseGrab = {this, "mouse_grab", false,
            "Restrict mouse movement to game window when it's in focus."};

        Bool Resizable = {this, "resizable", true,
            "Make window resizable by user or not."};

        Bool ReloadTex = {this, "reload_tex", true,
            "Reload texture assets if window is reinitialised."};

     private:
         static std::string ValidateTitle(std::string title) {
             if (title.empty())
                 title = "OpenEnroth";

             return title;
         }
         static int ValidatePosition(int position) {
            if (position < -1)
                return -1;

            return position;
        }
        static int ValidateWidth(int dimension) {
            if (dimension <= 0)
                return 640;

            return dimension;
        }
        static int ValidateHeight(int dimension) {
            if (dimension <= 0)
                return 480;

            return dimension;
        }
    };

    Window window{this};

    class CheatCommands : public ConfigSection {
     public:
        explicit CheatCommands(GameConfig *config);

     private:
        void _addCommand(int commandIndex, const std::string& defaultValue);
        std::vector<std::unique_ptr<String>> _commandList;
    };

    CheatCommands commands{this};
};
