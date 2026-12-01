#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "Engine/Data/HouseEnums.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Objects/ChestEnums.h"
#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Objects/ActorEnums.h"
#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Data/SoundEnums.h"
#include "Engine/GameTitle.h"

class InputStream;

class EvtInstruction {
 public:
    EvtInstruction() = default;
    explicit EvtInstruction(EvtOpcode opcode) : opcode(opcode), data() {}

    /**
     * @param source                    Evt file the instruction comes from, which picks the table its texts come from.
     * @return                          The instruction in readable form, for logging.
     */
    std::string toString(EvtSource source) const;
    static EvtInstruction parse(InputStream &stream, size_t size, GameTitle gameTitle = GameTitle::MM7);

    EvtOpcode opcode = EVENT_Invalid;
    GameTitle gameTitle = GameTitle::MM7;
    int step = 0;
    int target_step = 0;
    EvtTargetCharacter who = CHOOSE_PLAYER1;
    std::string str;
    union {
        HouseId house_id;
        int chest_id;
        PortraitId portrait_id;
        SpeechId speech_id;
        int text_id;
        Season season;
        int event_id;
        int movie_unknown_field;
        int can_show_npc_dialogue;
        int roster_id;
        struct {
            uint8_t id;
            std::array<uint8_t, 4> dateOperands;
            uint16_t fullYearPlusOne;
            bool enableAfter;
        } mm8_date_registration;
        struct {
            uint16_t nativeId;
            bool on;
        } mm8_date_enable;
        struct {
            std::array<int, 6> random_goto;  // TODO(yoctozepto): only a byte is read in
            int random_goto_len;
        } random_goto_descr;
        struct {
            int npc_id;
            int greeting;
        } npc_descr;
        struct {
            int id;
            ItemId item;
            bool is_give;
        } npc_item_descr;
        struct {
            EvtVariable type;
            int value;
        } variable_descr;
        struct {
            SoundId sound_id;
            int x;
            int y;
        } sound_descr;
        struct {
            DamageType damage_type;
            int damage;
        } damage_descr;
        struct {
            ActorKillCheckPolicy policy;
            int param;
            int num;
            int invisible_as_dead; // MM8 only.
        } actor_descr;
        struct {
            int id;
            ActorAttribute attr;
            int is_set;
        } actor_flag_descr;
        struct {
            SpellId spell_id;
            Mastery spell_mastery;
            int spell_level;
            int fromx;
            int fromy;
            int fromz;
            int tox;
            int toy;
            int toz;
        } spell_descr;
        struct {
            int type;
            int level;
            int count;
            int x;
            int y;
            int z;
            int group;
            int name_id;
        } monster_descr;
        struct {
            bool is_yearly;
            bool is_monthly;
            bool is_weekly;
            int daily_start_hour;
            int daily_start_minute;
            int daily_start_second;
            int alt_halfmin_interval;
        } timer_descr;
        struct {
            bool is_nop;
            bool is_enable;
        } snow_descr;
        struct {
            int cog;
            int hide;
        } sprite_texture_descr;
        struct {
            int door_id;
            DoorAction door_action;
        } door_descr;
        struct {
            int light_id;
            int is_enable;
        } light_descr;
        struct {
            int npc_id;
            int index;
            int event_id;
        } npc_topic_descr;
        struct {
            int x;
            int y;
            int z;
            int yaw;
            int pitch;
            int zspeed;
            HouseId house_id;
            int exit_pic_id;
        } move_map_descr;
        struct {
            int cog;
            FaceAttribute face_bit;
            int is_on;
        } faces_bit_descr;
        struct {
            int model;
            int facet;
        } mm6_outdoor_texture_descr;
        struct {
            int model;
            int facet;
            int bit;
            int is_on;
        } mm6_outdoor_facet_descr;
        struct {
            int question;
            int answer1;
            int answer2;
        } question_descr;
        struct {
            std::array<uint8_t, 5> bytes;
            int length;
        } mm6_unknown_descr;
        struct {
            SpriteId sprite;
            int item; // MM8 summons an item, coded like `ItemId` or above 1000 for a random item of a kind.
            int x;
            int y;
            int z;
            int speed;
            int count;
            bool random_rotate;
        } summon_item_descr;
        struct {
            int npc_id;
            HouseId location_id;
        } npc_move_descr;
        struct {
            int groups_id;
            int group;
        } npc_groups_descr;
        struct {
            ItemTreasureLevel treasure_level;
            RandomItemType treasure_type;
            ItemId item_id;
        } give_item_descr;
        struct {
            int chest_id;
            ChestFlag flag;
            int is_set;
        } chest_flag_descr;
        struct {
            Skill skill_type;
            Mastery skill_mastery;
            int skill_level;
        } check_skill_descr;
        struct {
            int min_item;
            int max_item;
            int count;
        } items_count_descr;
        struct {
            int yaw;
            int pitch;
            int speed;
        } special_jump_descr;
        struct {
            int min;
            int max;
        } gold_range_descr;
    } data;
};

