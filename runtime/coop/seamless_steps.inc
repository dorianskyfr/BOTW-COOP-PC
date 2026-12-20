// BOTW Seamless Coop: collective quest steps (data). Ported from BOTW-COOP-mod tools/collective_steps.py (same
// author), where each step was measured by diffing reference saves before / after the action, in game, on Switch
// 1.9.0 (the same executable Savage Wind recompiles).
//
// A step: its trigger (the flag the game sets at the end of the action; it alone is sent), the flags the game wrote
// with it in the acting player's game (set to 1 / to 0), the step it needs first, and an item handed to an NPC (it
// leaves the pouch of every player who still has a copy). Not copied: what belongs to each player (whistle, horse,
// arrows picked up, enemy counters, time) and the entrance itself (Enter_Remains*, its scene), which the game sets
// when that player goes in.
//
// Included by seamless_progress.inc and tests/test_seamless_progress.c.

#define SJL(...) ((const char *const[]){__VA_ARGS__, NULL})
#define SJ_NONE ((const char *const[]){NULL})

static const SjStep sj_steps[] = {
    // ---- Rudania (Fire_Relic), reference saves rdn5..rdn8 (December 2026): Moblins beaten -> bridge lowered ->
    // cannon 1 -> cannon 2 -> cannon 3 -> entrance.
    /* 0 */ {"Rudania: bridge lowered", "Fire_Relic_Bridge",
             SJL("Fire_Relic_Bridge_Enemy_A_Die", "Fire_Relic_Bridge_Enemy_B_Die", "Fire_Relic_GoDeathMt",
                 "Fire_Relic_NPC020_Follow", "Fire_Relic_DeathBridgeONOFF", "Fire_Relic_DemoArea_Demo346_4",
                 "IsPlayed_Demo346_3", "Fire_Relic_BattlePlaying_AreaInAppear"),
             SJ_NONE, -1, NULL},
    /* 1 */ {"Rudania: cannon 1", "Fire_Relic_Battle1stAttack",
             SJL("Fire_Relic_Battle", "Fire_Relic_BattlePlaying_ForceSavePos_YunBo_Cannon1st",
                 "Fire_Relic_BattlePlaying_HintArea1_OFF", "Fire_Relic_DeathMt_Wind_OFF", "Fire_Relic_Demo346_4",
                 "Fire_Relic_Demo346_4_1st", "Fire_Relic_FireRelicONOFF", "Fire_Relic_Rready_NPC020_Wink",
                 "Fire_Relic_WhistleMessage", "Fire_Relic_YunboStopGo", "IsPlayed_Demo346_4", "IsPlayed_Demo346_6"),
             SJL("Fire_Relic_DeathMT_Cannon1"), 0, NULL},
    /* 2 */ {"Rudania: cannon 2", "Fire_Relic_Battle2ndAttack",
             SJL("Fire_Relic_BattlePlaying_ForceSavePos_YunBo_Cannon2nd"),
             SJL("Fire_Relic_DeathMT_Cannon2", "Fire_Relic_BattlePlaying_ForceSavePos_YunBo_Cannon1st"), 1, NULL},
    /* 3 */ {"Rudania: cannon 3", "Fire_Relic_Battle3rdAttack",
             SJL("Fire_Relic_BattlePlaying", "Fire_Relic_StopForever_VolcanicPlume", "IsPlayed_Demo114_0"),
             SJL("Fire_Relic_DeathMT_Cannon3", "Fire_Relic_NPC020_Follow", "Fire_Relic_YunboStopGo",
                 "Fire_Relic_BattlePlaying_AreaInAppear", "Fire_Relic_BattlePlaying_ForceSavePos_YunBo_Cannon2nd"),
             2, NULL},
    // ---- Medoh (Wind_Relic), saves medoh-apres-saki -> medoh-entree-apres-canons (12 December 2026) and the
    // Demo348_0 flow. The four cannons fall in any order: each needs only Teba's trial.
    /* 4 */ {"Medoh: Teba's trial", "Wind_Relic_ParashawlClear",
             SJL("Wind_Relic_Parashawl", "Wind_Relic_ParashawlFinished", "Wind_Relic_ParashawlPlaying",
                 "Wind_Relic_Step1", "Wind_Relic_NPC010_First", "Wind_Relic_NPC010_Parashowl_First",
                 "Wind_Relic_BombArrow2", "Rito_NPC010_First_Parashawl"),
             SJ_NONE, -1, NULL},
    /* 5 */ {"Medoh: front cannon", "Wind_Relic_Battery_A_02_Die_Front", SJ_NONE, SJ_NONE, 4, NULL},
    /* 6 */ {"Medoh: left cannon", "Wind_Relic_Battery_A_02_Die_L", SJ_NONE, SJ_NONE, 4, NULL},
    /* 7 */ {"Medoh: right cannon", "Wind_Relic_Battery_A_02_Die_R", SJ_NONE, SJ_NONE, 4, NULL},
    /* 8 */ {"Medoh: rear cannon", "Wind_Relic_Battery_A_02_Die_Rear", SJ_NONE, SJ_NONE, 4, NULL},
    /* 9 */ {"Medoh: battle won", "Wind_Relic_BattleClear",
             SJL("Wind_Relic_Battle", "Wind_Relic_BattleFinished", "Wind_Relic_BattlePlaying",
                 "Wind_Relic_NPC010_Battle_First", "Wind_Relic_Battery_A_02_Die_Front", "Wind_Relic_Battery_A_02_Die_L",
                 "Wind_Relic_Battery_A_02_Die_R", "Wind_Relic_Battery_A_02_Die_Rear", "IsPlayed_Demo348_0",
                 "IsPlayed_Demo117_0"),
             SJL("Wind_Relic_NPC10_HelpYou"), 4, NULL},
    // ---- Naboris (Electric_Relic), saves naboris-kohga-renfort2 -> nab11 (20 December 2026: Kohga beaten by hand
    // by Dorian on P1, chest opened). Kohga's fight start is taken too, so a receiver does not meet Kohga again.
    // The helm itself (Obj_Armor_115_Head) is not copied: only its IsGet flag (nab13: P2 played the hand-over scene
    // without the item, thanks to this step).
    /* 10 */ {"Naboris: Thunder Helm recovered", "Electric_Relic_GetBack",
              SJL("Electric_Relic_AssassinFirst", "AssassinBoss_Create", "IsPlayed_Demo347_0", "IsPlayed_Demo347_1",
                  "AssassinBoss_TreasureBoxCreate", "MainField_TBox_Field_Stone_NoReaction_854114284",
                  "MainField_Enemy_Assassin_Senior_2126854204", "IsGet_Obj_Armor_115_Head"),
              SJ_NONE, -1, NULL},
    // Hand-over to Riju (Demo347_6: the quest moves to Strategy, Urbosa's memory Demo153). The scene takes the helm
    // from the acting player's pouch (Demo_IncreasePorchItem Obj_Armor_115_Head -1); every other copy goes too.
    /* 11 */ {"Naboris: helm handed to Riju", "Electric_Relic_Deliver",
              SJL("IsPlayed_Demo347_6", "Electlic_Relic_raimeinokabuto", "Demo347_2RougeGenFlg", "RemainsElectric_2nd",
                  "IsPlayed_Demo153_0"),
              SJL("RemainsElectric_1st"), 10, "Obj_Armor_115_Head"},
    // Outer assault won (Demo347_3), nab16 (Riju's plan at the lookout, sand-seal battle played by hand by Dorian).
    // The battle's passing state is not sent, only the state after the win; Riju's bomb arrows
    // (Electric_Relic_BomArrowGet) stay with the player who fought.
    /* 12 */ {"Naboris: outer assault won", "Electric_Relic_Invasion",
              SJL("Electric_Relic_Strategy", "Electlic_Relic_Rush", "Electlic_Relic_Sunazarashi",
                  "Electric_Relic_BomArrowGet", "IsPlayed_Demo347_2", "IsPlayed_Demo709_0", "IsPlayed_Demo721_0",
                  "IsPlayed_Demo347_3", "IsPlayed_Demo123_0"),
              SJL("Demo347_2RougeGenFlg", "Electric_Relic_Battle", "Electric_Relic_SunazarashiRouge",
                  "Electlic_Relic_Demo347_2"),
              11, NULL},
};

static const SjChain sj_chains[] = {
    {"Rudania", "Fire_Relic_Ready", 0, 4},
    {"Medoh", "Wind_Relic_Activated", 4, 6},
    {"Naboris", "Electric_Relic_Activated", 10, 3},
};

#define SJ_N_STEPS ((int)(sizeof sj_steps / sizeof *sj_steps))
#define SJ_N_CHAINS ((int)(sizeof sj_chains / sizeof *sj_chains))
