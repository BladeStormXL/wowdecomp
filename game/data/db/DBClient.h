#pragma once

#include "game/data/db/Types.h"
#include "game/data/db/RecordTable.h"
#include "game/data/records/AchievementRec.h"
#include "game/data/records/Achievement_CategoryRec.h"
#include "game/data/records/Achievement_CriteriaRec.h"
#include "game/data/records/AnimationDataRec.h"
#include "game/data/records/AreaGroupRec.h"
#include "game/data/records/AreaPOIRec.h"
#include "game/data/records/AreaTableRec.h"
#include "game/data/records/AreaTriggerRec.h"
#include "game/data/records/AttackAnimKitsRec.h"
#include "game/data/records/AttackAnimTypesRec.h"
#include "game/data/records/AuctionHouseRec.h"
#include "game/data/records/BankBagSlotPricesRec.h"
#include "game/data/records/BannedAddOnsRec.h"
#include "game/data/records/BarberShopStyleRec.h"
#include "game/data/records/BattlemasterListRec.h"
#include "game/data/records/CameraShakesRec.h"
#include "game/data/records/Cfg_CategoriesRec.h"
#include "game/data/records/Cfg_ConfigsRec.h"
#include "game/data/records/CharBaseInfoRec.h"
#include "game/data/records/CharHairGeosetsRec.h"
#include "game/data/records/CharSectionsRec.h"
#include "game/data/records/CharStartOutfitRec.h"
#include "game/data/records/CharTitlesRec.h"
#include "game/data/records/CharacterFacialHairStylesRec.h"
#include "game/data/records/ChatChannelsRec.h"
#include "game/data/records/ChatProfanityRec.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/CinematicCameraRec.h"
#include "game/data/records/CinematicSequencesRec.h"
#include "game/data/records/CreatureDisplayInfoRec.h"
#include "game/data/records/CreatureDisplayInfoExtraRec.h"
#include "game/data/records/CreatureFamilyRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/CreatureMovementInfoRec.h"
#include "game/data/records/CreatureSoundDataRec.h"
#include "game/data/records/CreatureSpellDataRec.h"
#include "game/data/records/CreatureTypeRec.h"
#include "game/data/records/CurrencyCategoryRec.h"
#include "game/data/records/CurrencyTypesRec.h"
#include "game/data/records/DanceMovesRec.h"
#include "game/data/records/DeathThudLookupsRec.h"
#include "game/data/records/DeclinedWordRec.h"
#include "game/data/records/DeclinedWordCasesRec.h"
#include "game/data/records/DestructibleModelDataRec.h"
#include "game/data/records/DungeonEncounterRec.h"
#include "game/data/records/DungeonMapRec.h"
#include "game/data/records/DungeonMapChunkRec.h"
#include "game/data/records/DurabilityCostsRec.h"
#include "game/data/records/DurabilityQualityRec.h"
#include "game/data/records/EmotesRec.h"
#include "game/data/records/EmotesTextRec.h"
#include "game/data/records/EmotesTextDataRec.h"
#include "game/data/records/EmotesTextSoundRec.h"
#include "game/data/records/EnvironmentalDamageRec.h"
#include "game/data/records/ExhaustionRec.h"
#include "game/data/records/FactionRec.h"
#include "game/data/records/FactionGroupRec.h"
#include "game/data/records/FactionTemplateRec.h"
#include "game/data/records/FileDataRec.h"
#include "game/data/records/FootprintTexturesRec.h"
#include "game/data/records/FootstepTerrainLookupRec.h"
#include "game/data/records/GMSurveyAnswersRec.h"
#include "game/data/records/GMSurveyCurrentSurveyRec.h"
#include "game/data/records/GMSurveyQuestionsRec.h"
#include "game/data/records/GMSurveySurveysRec.h"
#include "game/data/records/GMTicketCategoryRec.h"
#include "game/data/records/GameObjectArtKitRec.h"
#include "game/data/records/GameObjectDisplayInfoRec.h"
#include "game/data/records/GameTablesRec.h"
#include "game/data/records/GameTipsRec.h"
#include "game/data/records/GemPropertiesRec.h"
#include "game/data/records/GlyphPropertiesRec.h"
#include "game/data/records/GlyphSlotRec.h"
#include "game/data/records/GroundEffectDoodadRec.h"
#include "game/data/records/GroundEffectTextureRec.h"
#include "game/data/records/HelmetGeosetVisDataRec.h"
#include "game/data/records/HolidayDescriptionsRec.h"
#include "game/data/records/HolidayNamesRec.h"
#include "game/data/records/HolidaysRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/records/ItemBagFamilyRec.h"
#include "game/data/records/ItemClassRec.h"
#include "game/data/records/ItemCondExtCostsRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/ItemExtendedCostRec.h"
#include "game/data/records/ItemGroupSoundsRec.h"
#include "game/data/records/ItemLimitCategoryRec.h"
#include "game/data/records/ItemPetFoodRec.h"
#include "game/data/records/ItemPurchaseGroupRec.h"
#include "game/data/records/ItemRandomPropertiesRec.h"
#include "game/data/records/ItemRandomSuffixRec.h"
#include "game/data/records/ItemSetRec.h"
#include "game/data/records/ItemSubClassRec.h"
#include "game/data/records/ItemSubClassMaskRec.h"
#include "game/data/records/ItemVisualEffectsRec.h"
#include "game/data/records/ItemVisualsRec.h"
#include "game/data/records/LanguageWordsRec.h"
#include "game/data/records/LanguagesRec.h"
#include "game/data/records/LfgDungeonExpansionRec.h"
#include "game/data/records/LfgDungeonGroupRec.h"
#include "game/data/records/LfgDungeonsRec.h"
#include "game/data/records/LightFloatBandRec.h"
#include "game/data/records/LightIntBandRec.h"
#include "game/data/records/LiquidMaterialRec.h"
#include "game/data/records/LiquidTypeRec.h"
#include "game/data/records/LoadingScreenTaxiSplinesRec.h"
#include "game/data/records/LoadingScreensRec.h"
#include "game/data/records/LockRec.h"
#include "game/data/records/LockTypeRec.h"
#include "game/data/records/MailTemplateRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/MapDifficultyRec.h"
#include "game/data/records/MaterialRec.h"
#include "game/data/records/MovieRec.h"
#include "game/data/records/MovieFileDataRec.h"
#include "game/data/records/MovieVariationRec.h"
#include "game/data/records/NPCSoundsRec.h"
#include "game/data/records/NameGenRec.h"
#include "game/data/records/NamesProfanityRec.h"
#include "game/data/records/NamesReservedRec.h"
#include "game/data/records/ObjectEffectRec.h"
#include "game/data/records/ObjectEffectGroupRec.h"
#include "game/data/records/ObjectEffectModifierRec.h"
#include "game/data/records/ObjectEffectPackageRec.h"
#include "game/data/records/ObjectEffectPackageElemRec.h"
#include "game/data/records/OverrideSpellDataRec.h"
#include "game/data/records/PackageRec.h"
#include "game/data/records/PageTextMaterialRec.h"
#include "game/data/records/PaperDollItemFrameRec.h"
#include "game/data/records/ParticleColorRec.h"
#include "game/data/records/PetPersonalityRec.h"
#include "game/data/records/PowerDisplayRec.h"
#include "game/data/records/PvpDifficultyRec.h"
#include "game/data/records/QuestFactionRewardRec.h"
#include "game/data/records/QuestInfoRec.h"
#include "game/data/records/QuestSortRec.h"
#include "game/data/records/QuestXPRec.h"
#include "game/data/records/RandPropPointsRec.h"
#include "game/data/records/ResistancesRec.h"
#include "game/data/records/ScalingStatDistributionRec.h"
#include "game/data/records/ScalingStatValuesRec.h"
#include "game/data/records/ScreenEffectRec.h"
#include "game/data/records/ServerMessagesRec.h"
#include "game/data/records/SheatheSoundLookupsRec.h"
#include "game/data/records/SkillCostsDataRec.h"
#include "game/data/records/SkillLineRec.h"
#include "game/data/records/SkillLineAbilityRec.h"
#include "game/data/records/SkillLineCategoryRec.h"
#include "game/data/records/SkillRaceClassInfoRec.h"
#include "game/data/records/SkillTiersRec.h"
#include "game/data/records/SoundAmbienceRec.h"
#include "game/data/records/SoundEmittersRec.h"
#include "game/data/records/SoundEntriesRec.h"
#include "game/data/records/SoundEntriesAdvancedRec.h"
#include "game/data/records/SoundFilterRec.h"
#include "game/data/records/SoundFilterElemRec.h"
#include "game/data/records/SoundProviderPreferencesRec.h"
#include "game/data/records/SoundSamplePreferencesRec.h"
#include "game/data/records/SoundWaterTypeRec.h"
#include "game/data/records/SpamMessagesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellCastTimesRec.h"
#include "game/data/records/SpellCategoryRec.h"
#include "game/data/records/SpellChainEffectsRec.h"
#include "game/data/records/SpellDescriptionVariablesRec.h"
#include "game/data/records/SpellDifficultyRec.h"
#include "game/data/records/SpellDispelTypeRec.h"
#include "game/data/records/SpellDurationRec.h"
#include "game/data/records/SpellEffectCameraShakesRec.h"
#include "game/data/records/SpellFocusObjectRec.h"
#include "game/data/records/SpellIconRec.h"
#include "game/data/records/SpellItemEnchantmentRec.h"
#include "game/data/records/SpellItemEnchantmentConditionRec.h"
#include "game/data/records/SpellMechanicRec.h"
#include "game/data/records/SpellMissileRec.h"
#include "game/data/records/SpellMissileMotionRec.h"
#include "game/data/records/SpellRadiusRec.h"
#include "game/data/records/SpellRangeRec.h"
#include "game/data/records/SpellRuneCostRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualKitAreaModelRec.h"
#include "game/data/records/SpellVisualKitModelAttachRec.h"
#include "game/data/records/StableSlotPricesRec.h"
#include "game/data/records/Startup_StringsRec.h"
#include "game/data/records/StationeryRec.h"
#include "game/data/records/StringLookupsRec.h"
#include "game/data/records/SummonPropertiesRec.h"
#include "game/data/records/TalentRec.h"
#include "game/data/records/TalentTabRec.h"
#include "game/data/records/TaxiNodesRec.h"
#include "game/data/records/TaxiPathRec.h"
#include "game/data/records/TaxiPathNodeRec.h"
#include "game/data/records/TeamContributionPointsRec.h"
#include "game/data/records/TerrainTypeRec.h"
#include "game/data/records/TerrainTypeSoundsRec.h"
#include "game/data/records/TotemCategoryRec.h"
#include "game/data/records/TransportAnimationRec.h"
#include "game/data/records/TransportPhysicsRec.h"
#include "game/data/records/TransportRotationRec.h"
#include "game/data/records/UISoundLookupsRec.h"
#include "game/data/records/UnitBloodRec.h"
#include "game/data/records/UnitBloodLevelsRec.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/data/records/VehicleUIIndSeatRec.h"
#include "game/data/records/VehicleUIIndicatorRec.h"
#include "game/data/records/VideoHardwareRec.h"
#include "game/data/records/VocalUISoundsRec.h"
#include "game/data/records/WMOAreaTableRec.h"
#include "game/data/records/WeaponImpactSoundsRec.h"
#include "game/data/records/WeaponSwingSounds2Rec.h"
#include "game/data/records/WeatherRec.h"
#include "game/data/records/WorldChunkSoundsRec.h"
#include "game/data/records/WorldMapAreaRec.h"
#include "game/data/records/WorldMapContinentRec.h"
#include "game/data/records/WorldMapOverlayRec.h"
#include "game/data/records/WorldMapTransformsRec.h"
#include "game/data/records/WorldSafeLocsRec.h"
#include "game/data/records/WorldStateUIRec.h"
#include "game/data/records/WorldStateZoneSoundsRec.h"
#include "game/data/records/ZoneIntroMusicTableRec.h"
#include "game/data/records/ZoneMusicRec.h"
#include "game/data/records/gtBarberShopCostBaseRec.h"
#include "game/data/records/gtChanceToMeleeCritRec.h"
#include "game/data/records/gtChanceToMeleeCritBaseRec.h"
#include "game/data/records/gtChanceToSpellCritRec.h"
#include "game/data/records/gtChanceToSpellCritBaseRec.h"
#include "game/data/records/gtCombatRatingsRec.h"
#include "game/data/records/gtNPCManaCostScalerRec.h"
#include "game/data/records/gtOCTClassCombatRatingScalarRec.h"
#include "game/data/records/gtOCTRegenHPRec.h"
#include "game/data/records/gtOCTRegenMPRec.h"
#include "game/data/records/gtRegenHPPerSptRec.h"
#include "game/data/records/gtRegenMPPerSptRec.h"
#include "game/data/tables/ClientTables.h"

enum STRINGLOOKUP : uint32_t {
    SLOOKUP_INVENTORYICONPATH = 3,
    NUM_STRINGLOOKUPS = 4, // 12213 assertion bound

    // Unused 0.5.3 definitions; current assignments are unverified.
    // SLOOKUP_UNUSED = 0,
    // SLOOKUP_DEFAULTCURSOR = 1,
    // SLOOKUP_INVENTORYICONBUTTONGEOMETRY = 2,
    // SLOOKUP_QUESTGIVERINDICATORTEXTURE = 4,
    // SLOOKUP_QUESTGIVERINDICATORMODEL = 5,
    // SLOOKUP_QUESTGIVERINDICATORMODELFUTURE = 6,
    // SLOOKUP_TAXINODEINDICATORMODEL = 7,
    // SLOOKUP_BINDERINDICATORMODEL = 8,
    // SLOOKUP_QUESTGIVERINDICATORMODELCOMPLETION = 9,
    // NUM_STRINGLOOKUPS = 10,
};

extern const char* g_localeNames[NUM_DB_LOCALES];
extern RecordTable<AchievementRec> g_achievementDB;
extern RecordTable<Achievement_CriteriaRec> g_achievement_CriteriaDB;
extern RecordTable<Achievement_CategoryRec> g_achievement_CategoryDB;
extern RecordTable<AnimationDataRec> g_animationDataDB;
extern RecordTable<AreaGroupRec> g_areaGroupDB;
extern RecordTable<AreaPOIRec> g_areaPOIDB;
extern RecordTable<AreaTableRec> g_areaTableDB;
extern RecordTable<AreaTriggerRec> g_areaTriggerDB;
extern RecordTable<AttackAnimKitsRec> g_attackAnimKitsDB;
extern RecordTable<AttackAnimTypesRec> g_attackAnimTypesDB;
extern RecordTable<AuctionHouseRec> g_auctionHouseDB;
extern RecordTable<BankBagSlotPricesRec> g_bankBagSlotPricesDB;
extern RecordTable<BannedAddOnsRec> g_bannedAddOnsDB;
extern RecordTable<BarberShopStyleRec> g_barberShopStyleDB;
extern RecordTable<BattlemasterListRec> g_battlemasterListDB;
extern RecordTable<CameraShakesRec> g_cameraShakesDB;
extern RecordTable<Cfg_CategoriesRec> g_cfg_CategoriesDB;
extern RecordTable<Cfg_ConfigsRec> g_cfg_ConfigsDB;
extern RecordTable<CharBaseInfoRec> g_charBaseInfoDB;
extern RecordTable<CharHairGeosetsRec> g_charHairGeosetsDB;
extern RecordTable<CharSectionsRec> g_charSectionsDB;
extern RecordTable<CharStartOutfitRec> g_charStartOutfitDB;
extern RecordTable<CharTitlesRec> g_charTitlesDB;
extern RecordTable<CharacterFacialHairStylesRec> g_characterFacialHairStylesDB;
extern RecordTable<ChatChannelsRec> g_chatChannelsDB;
extern RecordTable<ChatProfanityRec> g_chatProfanityDB;
extern RecordTable<ChrClassesRec> g_chrClassesDB;
extern RecordTable<ChrRacesRec> g_chrRacesDB;
extern RecordTable<CinematicCameraRec> g_cinematicCameraDB;
extern RecordTable<CinematicSequencesRec> g_cinematicSequencesDB;
extern RecordTable<CreatureDisplayInfoExtraRec> g_creatureDisplayInfoExtraDB;
extern RecordTable<CreatureDisplayInfoRec> g_creatureDisplayInfoDB;
extern RecordTable<CreatureFamilyRec> g_creatureFamilyDB;
extern RecordTable<CreatureModelDataRec> g_creatureModelDataDB;
extern RecordTable<CreatureMovementInfoRec> g_creatureMovementInfoDB;
extern RecordTable<CreatureSoundDataRec> g_creatureSoundDataDB;
extern RecordTable<CreatureSpellDataRec> g_creatureSpellDataDB;
extern RecordTable<CreatureTypeRec> g_creatureTypeDB;
extern RecordTable<CurrencyTypesRec> g_currencyTypesDB;
extern RecordTable<CurrencyCategoryRec> g_currencyCategoryDB;
extern RecordTable<DanceMovesRec> g_danceMovesDB;
extern RecordTable<DeathThudLookupsRec> g_deathThudLookupsDB;
extern RecordTable<DeclinedWordRec> g_declinedWordDB;
extern RecordTable<DeclinedWordCasesRec> g_declinedWordCasesDB;
extern RecordTable<DestructibleModelDataRec> g_destructibleModelDataDB;
extern RecordTable<DungeonEncounterRec> g_dungeonEncounterDB;
extern RecordTable<DungeonMapRec> g_dungeonMapDB;
extern RecordTable<DungeonMapChunkRec> g_dungeonMapChunkDB;
extern RecordTable<DurabilityCostsRec> g_durabilityCostsDB;
extern RecordTable<DurabilityQualityRec> g_durabilityQualityDB;
extern RecordTable<EmotesRec> g_emotesDB;
extern RecordTable<EmotesTextDataRec> g_emotesTextDataDB;
extern RecordTable<EmotesTextSoundRec> g_emotesTextSoundDB;
extern RecordTable<EmotesTextRec> g_emotesTextDB;
extern RecordTable<EnvironmentalDamageRec> g_environmentalDamageDB;
extern RecordTable<ExhaustionRec> g_exhaustionDB;
extern RecordTable<FactionGroupRec> g_factionGroupDB;
extern RecordTable<FactionRec> g_factionDB;
extern RecordTable<FactionTemplateRec> g_factionTemplateDB;
extern RecordTable<FileDataRec> g_fileDataDB;
extern RecordTable<FootprintTexturesRec> g_footprintTexturesDB;
extern RecordTable<FootstepTerrainLookupRec> g_footstepTerrainLookupDB;
extern RecordTable<GameObjectArtKitRec> g_gameObjectArtKitDB;
extern RecordTable<GameObjectDisplayInfoRec> g_gameObjectDisplayInfoDB;
extern RecordTable<GameTablesRec> g_gameTablesDB;
extern RecordTable<GameTipsRec> g_gameTipsDB;
extern RecordTable<GemPropertiesRec> g_gemPropertiesDB;
extern RecordTable<GlyphPropertiesRec> g_glyphPropertiesDB;
extern RecordTable<GlyphSlotRec> g_glyphSlotDB;
extern RecordTable<GMSurveyAnswersRec> g_gmSurveyAnswersDB;
extern RecordTable<GMSurveyCurrentSurveyRec> g_gmSurveyCurrentSurveyDB;
extern RecordTable<GMSurveyQuestionsRec> g_gmSurveyQuestionsDB;
extern RecordTable<GMSurveySurveysRec> g_gmSurveySurveysDB;
extern RecordTable<GMTicketCategoryRec> g_gmTicketCategoryDB;
extern RecordTable<GroundEffectDoodadRec> g_groundEffectDoodadDB;
extern RecordTable<GroundEffectTextureRec> g_groundEffectTextureDB;
extern RecordTable<gtBarberShopCostBaseRec> g_gtBarberShopCostBaseDB;
extern RecordTable<gtCombatRatingsRec> g_gtCombatRatingsDB;
extern RecordTable<gtChanceToMeleeCritRec> g_gtChanceToMeleeCritDB;
extern RecordTable<gtChanceToMeleeCritBaseRec> g_gtChanceToMeleeCritBaseDB;
extern RecordTable<gtChanceToSpellCritRec> g_gtChanceToSpellCritDB;
extern RecordTable<gtChanceToSpellCritBaseRec> g_gtChanceToSpellCritBaseDB;
extern RecordTable<gtNPCManaCostScalerRec> g_gtNPCManaCostScalerDB;
extern RecordTable<gtOCTClassCombatRatingScalarRec> g_gtOCTClassCombatRatingScalarDB;
extern RecordTable<gtOCTRegenHPRec> g_gtOCTRegenHPDB;
extern RecordTable<gtOCTRegenMPRec> g_gtOCTRegenMPDB;
extern RecordTable<gtRegenHPPerSptRec> g_gtRegenHPPerSptDB;
extern RecordTable<gtRegenMPPerSptRec> g_gtRegenMPPerSptDB;
extern RecordTable<HelmetGeosetVisDataRec> g_helmetGeosetVisDataDB;
extern RecordTable<HolidayDescriptionsRec> g_holidayDescriptionsDB;
extern RecordTable<HolidayNamesRec> g_holidayNamesDB;
extern RecordTable<HolidaysRec> g_holidaysDB;
extern RecordTable<ItemRec> g_itemDB;
extern RecordTable<ItemBagFamilyRec> g_itemBagFamilyDB;
extern RecordTable<ItemClassRec> g_itemClassDB;
extern RecordTable<ItemCondExtCostsRec> g_itemCondExtCostsDB;
extern RecordTable<ItemDisplayInfoRec> g_itemDisplayInfoDB;
extern RecordTable<ItemExtendedCostRec> g_itemExtendedCostDB;
extern RecordTable<ItemGroupSoundsRec> g_itemGroupSoundsDB;
extern RecordTable<ItemLimitCategoryRec> g_itemLimitCategoryDB;
extern RecordTable<ItemPetFoodRec> g_itemPetFoodDB;
extern RecordTable<ItemPurchaseGroupRec> g_itemPurchaseGroupDB;
extern RecordTable<ItemRandomPropertiesRec> g_itemRandomPropertiesDB;
extern RecordTable<ItemRandomSuffixRec> g_itemRandomSuffixDB;
extern RecordTable<ItemSetRec> g_itemSetDB;
extern RecordTable<ItemSubClassMaskRec> g_itemSubClassMaskDB;
extern RecordTable<ItemSubClassRec> g_itemSubClassDB;
extern RecordTable<ItemVisualEffectsRec> g_itemVisualEffectsDB;
extern RecordTable<ItemVisualsRec> g_itemVisualsDB;
extern RecordTable<LanguageWordsRec> g_languageWordsDB;
extern RecordTable<LanguagesRec> g_languagesDB;
extern RecordTable<LfgDungeonExpansionRec> g_lfgDungeonExpansionDB;
extern RecordTable<LfgDungeonGroupRec> g_lfgDungeonGroupDB;
extern RecordTable<LfgDungeonsRec> g_lfgDungeonsDB;
extern RecordTable<LiquidTypeRec> g_liquidTypeDB;
extern RecordTable<LiquidMaterialRec> g_liquidMaterialDB;
extern RecordTable<LoadingScreensRec> g_loadingScreensDB;
extern RecordTable<LoadingScreenTaxiSplinesRec> g_loadingScreenTaxiSplinesDB;
extern RecordTable<LockRec> g_lockDB;
extern RecordTable<LockTypeRec> g_lockTypeDB;
extern RecordTable<MailTemplateRec> g_mailTemplateDB;
extern RecordTable<MapRec> g_mapDB;
extern RecordTable<MapDifficultyRec> g_mapDifficultyDB;

MapDifficultyRec* GetMapDifficultyEntryByMapIdAndDifficulty(int32_t mapId, uint32_t difficulty, int32_t* index);
int32_t GetMaxPlayersForMap(const MapRec* map, int32_t difficulty);
int32_t GetMapResetTime(int32_t mapId, uint32_t difficulty);
extern RecordTable<MaterialRec> g_materialDB;
extern RecordTable<MovieRec> g_movieDB;
extern RecordTable<MovieFileDataRec> g_movieFileDataDB;
extern RecordTable<MovieVariationRec> g_movieVariationDB;
extern RecordTable<NameGenRec> g_nameGenDB;
extern RecordTable<NPCSoundsRec> g_npcSoundsDB;
extern RecordTable<NamesProfanityRec> g_namesProfanityDB;
extern RecordTable<NamesReservedRec> g_namesReservedDB;
extern RecordTable<OverrideSpellDataRec> g_overrideSpellDataDB;
extern RecordTable<PackageRec> g_packageDB;
extern RecordTable<PageTextMaterialRec> g_pageTextMaterialDB;
extern RecordTable<PaperDollItemFrameRec> g_paperDollItemFrameDB;
extern RecordTable<ParticleColorRec> g_particleColorDB;
extern RecordTable<PetPersonalityRec> g_petPersonalityDB;
extern RecordTable<PowerDisplayRec> g_powerDisplayDB;
extern RecordTable<PvpDifficultyRec> g_pvpDifficultyDB;
extern RecordTable<QuestFactionRewardRec> g_questFactionRewardDB;
extern RecordTable<QuestInfoRec> g_questInfoDB;
extern RecordTable<QuestSortRec> g_questSortDB;
extern RecordTable<QuestXPRec> g_questXPDB;
extern RecordTable<ResistancesRec> g_resistancesDB;
extern RecordTable<RandPropPointsRec> g_randPropPointsDB;
extern RecordTable<ScalingStatDistributionRec> g_scalingStatDistributionDB;
extern RecordTable<ScalingStatValuesRec> g_scalingStatValuesDB;
extern RecordTable<ScreenEffectRec> g_screenEffectDB;
extern RecordTable<ServerMessagesRec> g_serverMessagesDB;
extern RecordTable<SheatheSoundLookupsRec> g_sheatheSoundLookupsDB;
extern RecordTable<SkillCostsDataRec> g_skillCostsDataDB;
extern RecordTable<SkillLineAbilityRec> g_skillLineAbilityDB;
extern RecordTable<SkillLineCategoryRec> g_skillLineCategoryDB;
extern RecordTable<SkillLineRec> g_skillLineDB;
extern RecordTable<SkillRaceClassInfoRec> g_skillRaceClassInfoDB;
extern RecordTable<SkillTiersRec> g_skillTiersDB;
extern RecordTable<SoundAmbienceRec> g_soundAmbienceDB;
extern RecordTable<SoundEntriesRec> g_soundEntriesDB;
extern RecordTable<SoundEmittersRec> g_soundEmittersDB;
extern RecordTable<SoundProviderPreferencesRec> g_soundProviderPreferencesDB;
extern RecordTable<SoundSamplePreferencesRec> g_soundSamplePreferencesDB;
extern RecordTable<SoundWaterTypeRec> g_soundWaterTypeDB;
extern RecordTable<SpamMessagesRec> g_spamMessagesDB;
extern RecordTable<SpellCastTimesRec> g_spellCastTimesDB;
extern RecordTable<SpellCategoryRec> g_spellCategoryDB;
extern RecordTable<SpellChainEffectsRec> g_spellChainEffectsDB;
extern RecordTable<SpellDescriptionVariablesRec> g_spellDescriptionVariablesDB;
extern RecordTable<SpellDifficultyRec> g_spellDifficultyDB;
extern RecordTable<SpellDispelTypeRec> g_spellDispelTypeDB;
extern RecordTable<SpellDurationRec> g_spellDurationDB;
extern RecordTable<SpellEffectCameraShakesRec> g_spellEffectCameraShakesDB;
extern RecordTable<SpellFocusObjectRec> g_spellFocusObjectDB;
extern RecordTable<SpellIconRec> g_spellIconDB;
extern RecordTable<SpellItemEnchantmentRec> g_spellItemEnchantmentDB;
extern RecordTable<SpellItemEnchantmentConditionRec> g_spellItemEnchantmentConditionDB;
extern RecordTable<SpellMechanicRec> g_spellMechanicDB;
extern RecordTable<SpellMissileRec> g_spellMissileDB;
extern RecordTable<SpellMissileMotionRec> g_spellMissileMotionDB;
extern RecordTable<SpellRadiusRec> g_spellRadiusDB;
extern RecordTable<SpellRangeRec> g_spellRangeDB;
extern RecordTable<SpellRuneCostRec> g_spellRuneCostDB;
extern RecordTable<SpellRec> g_spellDB;
extern RecordTable<SpellShapeshiftFormRec> g_spellShapeshiftFormDB;
extern RecordTable<SpellVisualEffectNameRec> g_spellVisualEffectNameDB;
extern RecordTable<SpellVisualKitRec> g_spellVisualKitDB;
extern RecordTable<SpellVisualKitAreaModelRec> g_spellVisualKitAreaModelDB;
extern RecordTable<SpellVisualKitModelAttachRec> g_spellVisualKitModelAttachDB;
extern RecordTable<SpellVisualRec> g_spellVisualDB;
extern RecordTable<StableSlotPricesRec> g_stableSlotPricesDB;
extern RecordTable<StationeryRec> g_stationeryDB;
extern RecordTable<StringLookupsRec> g_stringLookupsDB;
extern RecordTable<SummonPropertiesRec> g_summonPropertiesDB;
extern RecordTable<TalentRec> g_talentDB;
extern RecordTable<TalentTabRec> g_talentTabDB;
extern RecordTable<TaxiNodesRec> g_taxiNodesDB;
extern RecordTable<TaxiPathNodeRec> g_taxiPathNodeDB;
extern RecordTable<TaxiPathRec> g_taxiPathDB;
extern RecordTable<TeamContributionPointsRec> g_teamContributionPointsDB;
extern RecordTable<TerrainTypeRec> g_terrainTypeDB;
extern RecordTable<TerrainTypeSoundsRec> g_terrainTypeSoundsDB;
extern RecordTable<TotemCategoryRec> g_totemCategoryDB;
extern RecordTable<TransportAnimationRec> g_transportAnimationDB;
extern RecordTable<TransportPhysicsRec> g_transportPhysicsDB;
extern RecordTable<TransportRotationRec> g_transportRotationDB;
extern RecordTable<UISoundLookupsRec> g_uiSoundLookupsDB;
extern RecordTable<UnitBloodLevelsRec> g_unitBloodLevelsDB;
extern RecordTable<UnitBloodRec> g_unitBloodDB;
extern RecordTable<VehicleRec> g_vehicleDB;
extern RecordTable<VehicleSeatRec> g_vehicleSeatDB;
extern RecordTable<VehicleUIIndicatorRec> g_vehicleUIIndicatorDB;
extern RecordTable<VehicleUIIndSeatRec> g_vehicleUIIndSeatDB;
extern RecordTable<VocalUISoundsRec> g_vocalUISoundsDB;
extern RecordTable<WMOAreaTableRec> g_wmoAreaTableDB;
extern RecordTable<WeaponImpactSoundsRec> g_weaponImpactSoundsDB;
extern RecordTable<WeaponSwingSounds2Rec> g_weaponSwingSounds2DB;
extern RecordTable<WeatherRec> g_weatherDB;
extern RecordTable<WorldMapAreaRec> g_worldMapAreaDB;
extern RecordTable<WorldMapContinentRec> g_worldMapContinentDB;
extern RecordTable<WorldMapOverlayRec> g_worldMapOverlayDB;
extern RecordTable<WorldMapTransformsRec> g_worldMapTransformsDB;
extern RecordTable<WorldSafeLocsRec> g_worldSafeLocsDB;
extern RecordTable<WorldStateUIRec> g_worldStateUIDB;
extern RecordTable<ZoneIntroMusicTableRec> g_zoneIntroMusicTableDB;
extern RecordTable<ZoneMusicRec> g_zoneMusicDB;
extern RecordTable<WorldStateZoneSoundsRec> g_worldStateZoneSoundsDB;
extern RecordTable<WorldChunkSoundsRec> g_worldChunkSoundsDB;
extern RecordTable<SoundEntriesAdvancedRec> g_soundEntriesAdvancedDB;
extern RecordTable<ObjectEffectRec> g_objectEffectDB;
extern RecordTable<ObjectEffectGroupRec> g_objectEffectGroupDB;
extern RecordTable<ObjectEffectModifierRec> g_objectEffectModifierDB;
extern RecordTable<ObjectEffectPackageRec> g_objectEffectPackageDB;
extern RecordTable<ObjectEffectPackageElemRec> g_objectEffectPackageElemDB;
extern RecordTable<SoundFilterRec> g_soundFilterDB;
extern RecordTable<SoundFilterElemRec> g_soundFilterElemDB;
extern RecordTable<LightIntBandRec> g_lightIntBandDB;
extern RecordTable<LightFloatBandRec> g_lightFloatBandDB;

uint32_t ClientDBGetNumWeaponSubclasses();
int32_t ClientDBGetUnarmedWeapon();
void ClientDBInitialize();
void ClientDBShutdown();
void GameTablesInitialize();
void InitLights(bool transform);
// Lights.cpp; DayNight::LoadLightIntBand uses it (inferred).
class CImVector InterpolateIntBand(const class LightIntBandRec& rec, int32_t time);
void InitResistances();
void InitTerrainTypeFlags();
void SDBItemSubclassInitialize();
const ItemSubClassRec* SDBItemSubclassGetSubClassRec(ITEM_CLASS classID, uint32_t subClassID);
int32_t GetPhysicalDamageClassID();
uint32_t GetPhysicalDamageClassMask();

int32_t GetMapResetTime(int32_t mapId, uint32_t difficulty);
DB_LOCALE_INDEX LocaleNameToIndex(const char* locale);

void DBCache_ClearTemporaryCaches();
const char* ClientDBStringLookup(STRINGLOOKUP lookup);
