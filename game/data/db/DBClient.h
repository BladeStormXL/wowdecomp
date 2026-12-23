#ifndef WOW_SOURCE_DB_DBCLIENT_DBCLIENT_H
#define WOW_SOURCE_DB_DBCLIENT_DBCLIENT_H

#include "game/data/db/Types.h"
#include "game/data/db/WowClientDB.h"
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
#include "game/data/records/LightRec.h"
#include "game/data/records/LightFloatBandRec.h"
#include "game/data/records/LightIntBandRec.h"
#include "game/data/records/LightParamsRec.h"
#include "game/data/records/LightSkyboxRec.h"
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
extern WowClientDB<AchievementRec> g_achievementDB;
extern WowClientDB<Achievement_CriteriaRec> g_achievement_CriteriaDB;
extern WowClientDB<Achievement_CategoryRec> g_achievement_CategoryDB;
extern WowClientDB<AnimationDataRec> g_animationDataDB;
extern WowClientDB<AreaGroupRec> g_areaGroupDB;
extern WowClientDB<AreaPOIRec> g_areaPOIDB;
extern WowClientDB<AreaTableRec> g_areaTableDB;
extern WowClientDB<AreaTriggerRec> g_areaTriggerDB;
extern WowClientDB<AttackAnimKitsRec> g_attackAnimKitsDB;
extern WowClientDB<AttackAnimTypesRec> g_attackAnimTypesDB;
extern WowClientDB<AuctionHouseRec> g_auctionHouseDB;
extern WowClientDB<BankBagSlotPricesRec> g_bankBagSlotPricesDB;
extern WowClientDB<BannedAddOnsRec> g_bannedAddOnsDB;
extern WowClientDB<BarberShopStyleRec> g_barberShopStyleDB;
extern WowClientDB<BattlemasterListRec> g_battlemasterListDB;
extern WowClientDB<CameraShakesRec> g_cameraShakesDB;
extern WowClientDB<Cfg_CategoriesRec> g_cfg_CategoriesDB;
extern WowClientDB<Cfg_ConfigsRec> g_cfg_ConfigsDB;
extern WowClientDB<CharBaseInfoRec> g_charBaseInfoDB;
extern WowClientDB<CharHairGeosetsRec> g_charHairGeosetsDB;
extern WowClientDB<CharSectionsRec> g_charSectionsDB;
extern WowClientDB<CharStartOutfitRec> g_charStartOutfitDB;
extern WowClientDB<CharTitlesRec> g_charTitlesDB;
extern WowClientDB<CharacterFacialHairStylesRec> g_characterFacialHairStylesDB;
extern WowClientDB<ChatChannelsRec> g_chatChannelsDB;
extern WowClientDB<ChatProfanityRec> g_chatProfanityDB;
extern WowClientDB<ChrClassesRec> g_chrClassesDB;
extern WowClientDB<ChrRacesRec> g_chrRacesDB;
extern WowClientDB<CinematicCameraRec> g_cinematicCameraDB;
extern WowClientDB<CinematicSequencesRec> g_cinematicSequencesDB;
extern WowClientDB<CreatureDisplayInfoExtraRec> g_creatureDisplayInfoExtraDB;
extern WowClientDB<CreatureDisplayInfoRec> g_creatureDisplayInfoDB;
extern WowClientDB<CreatureFamilyRec> g_creatureFamilyDB;
extern WowClientDB<CreatureModelDataRec> g_creatureModelDataDB;
extern WowClientDB<CreatureMovementInfoRec> g_creatureMovementInfoDB;
extern WowClientDB<CreatureSoundDataRec> g_creatureSoundDataDB;
extern WowClientDB<CreatureSpellDataRec> g_creatureSpellDataDB;
extern WowClientDB<CreatureTypeRec> g_creatureTypeDB;
extern WowClientDB<CurrencyTypesRec> g_currencyTypesDB;
extern WowClientDB<CurrencyCategoryRec> g_currencyCategoryDB;
extern WowClientDB<DanceMovesRec> g_danceMovesDB;
extern WowClientDB<DeathThudLookupsRec> g_deathThudLookupsDB;
extern WowClientDB<DeclinedWordRec> g_declinedWordDB;
extern WowClientDB<DeclinedWordCasesRec> g_declinedWordCasesDB;
extern WowClientDB<DestructibleModelDataRec> g_destructibleModelDataDB;
extern WowClientDB<DungeonEncounterRec> g_dungeonEncounterDB;
extern WowClientDB<DungeonMapRec> g_dungeonMapDB;
extern WowClientDB<DungeonMapChunkRec> g_dungeonMapChunkDB;
extern WowClientDB<DurabilityCostsRec> g_durabilityCostsDB;
extern WowClientDB<DurabilityQualityRec> g_durabilityQualityDB;
extern WowClientDB<EmotesRec> g_emotesDB;
extern WowClientDB<EmotesTextDataRec> g_emotesTextDataDB;
extern WowClientDB<EmotesTextSoundRec> g_emotesTextSoundDB;
extern WowClientDB<EmotesTextRec> g_emotesTextDB;
extern WowClientDB<EnvironmentalDamageRec> g_environmentalDamageDB;
extern WowClientDB<ExhaustionRec> g_exhaustionDB;
extern WowClientDB<FactionGroupRec> g_factionGroupDB;
extern WowClientDB<FactionRec> g_factionDB;
extern WowClientDB<FactionTemplateRec> g_factionTemplateDB;
extern WowClientDB<FileDataRec> g_fileDataDB;
extern WowClientDB<FootprintTexturesRec> g_footprintTexturesDB;
extern WowClientDB<FootstepTerrainLookupRec> g_footstepTerrainLookupDB;
extern WowClientDB<GameObjectArtKitRec> g_gameObjectArtKitDB;
extern WowClientDB<GameObjectDisplayInfoRec> g_gameObjectDisplayInfoDB;
extern WowClientDB<GameTablesRec> g_gameTablesDB;
extern WowClientDB<GameTipsRec> g_gameTipsDB;
extern WowClientDB<GemPropertiesRec> g_gemPropertiesDB;
extern WowClientDB<GlyphPropertiesRec> g_glyphPropertiesDB;
extern WowClientDB<GlyphSlotRec> g_glyphSlotDB;
extern WowClientDB<GMSurveyAnswersRec> g_gmSurveyAnswersDB;
extern WowClientDB<GMSurveyCurrentSurveyRec> g_gmSurveyCurrentSurveyDB;
extern WowClientDB<GMSurveyQuestionsRec> g_gmSurveyQuestionsDB;
extern WowClientDB<GMSurveySurveysRec> g_gmSurveySurveysDB;
extern WowClientDB<GMTicketCategoryRec> g_gmTicketCategoryDB;
extern WowClientDB<GroundEffectDoodadRec> g_groundEffectDoodadDB;
extern WowClientDB<GroundEffectTextureRec> g_groundEffectTextureDB;
extern WowClientDB<gtBarberShopCostBaseRec> g_gtBarberShopCostBaseDB;
extern WowClientDB<gtCombatRatingsRec> g_gtCombatRatingsDB;
extern WowClientDB<gtChanceToMeleeCritRec> g_gtChanceToMeleeCritDB;
extern WowClientDB<gtChanceToMeleeCritBaseRec> g_gtChanceToMeleeCritBaseDB;
extern WowClientDB<gtChanceToSpellCritRec> g_gtChanceToSpellCritDB;
extern WowClientDB<gtChanceToSpellCritBaseRec> g_gtChanceToSpellCritBaseDB;
extern WowClientDB<gtNPCManaCostScalerRec> g_gtNPCManaCostScalerDB;
extern WowClientDB<gtOCTClassCombatRatingScalarRec> g_gtOCTClassCombatRatingScalarDB;
extern WowClientDB<gtOCTRegenHPRec> g_gtOCTRegenHPDB;
extern WowClientDB<gtOCTRegenMPRec> g_gtOCTRegenMPDB;
extern WowClientDB<gtRegenHPPerSptRec> g_gtRegenHPPerSptDB;
extern WowClientDB<gtRegenMPPerSptRec> g_gtRegenMPPerSptDB;
extern WowClientDB<HelmetGeosetVisDataRec> g_helmetGeosetVisDataDB;
extern WowClientDB<HolidayDescriptionsRec> g_holidayDescriptionsDB;
extern WowClientDB<HolidayNamesRec> g_holidayNamesDB;
extern WowClientDB<HolidaysRec> g_holidaysDB;
extern WowClientDB<ItemRec> g_itemDB;
extern WowClientDB<ItemBagFamilyRec> g_itemBagFamilyDB;
extern WowClientDB<ItemClassRec> g_itemClassDB;
extern WowClientDB<ItemCondExtCostsRec> g_itemCondExtCostsDB;
extern WowClientDB_RLE<ItemDisplayInfoRec> g_itemDisplayInfoDB;
extern WowClientDB<ItemExtendedCostRec> g_itemExtendedCostDB;
extern WowClientDB<ItemGroupSoundsRec> g_itemGroupSoundsDB;
extern WowClientDB<ItemLimitCategoryRec> g_itemLimitCategoryDB;
extern WowClientDB<ItemPetFoodRec> g_itemPetFoodDB;
extern WowClientDB<ItemPurchaseGroupRec> g_itemPurchaseGroupDB;
extern WowClientDB<ItemRandomPropertiesRec> g_itemRandomPropertiesDB;
extern WowClientDB<ItemRandomSuffixRec> g_itemRandomSuffixDB;
extern WowClientDB<ItemSetRec> g_itemSetDB;
extern WowClientDB<ItemSubClassMaskRec> g_itemSubClassMaskDB;
extern WowClientDB<ItemSubClassRec> g_itemSubClassDB;
extern WowClientDB<ItemVisualEffectsRec> g_itemVisualEffectsDB;
extern WowClientDB<ItemVisualsRec> g_itemVisualsDB;
extern WowClientDB<LanguageWordsRec> g_languageWordsDB;
extern WowClientDB<LanguagesRec> g_languagesDB;
extern WowClientDB<LfgDungeonExpansionRec> g_lfgDungeonExpansionDB;
extern WowClientDB<LfgDungeonGroupRec> g_lfgDungeonGroupDB;
extern WowClientDB<LfgDungeonsRec> g_lfgDungeonsDB;
extern WowClientDB<LiquidTypeRec> g_liquidTypeDB;
extern WowClientDB<LiquidMaterialRec> g_liquidMaterialDB;
extern WowClientDB<LoadingScreensRec> g_loadingScreensDB;
extern WowClientDB<LoadingScreenTaxiSplinesRec> g_loadingScreenTaxiSplinesDB;
extern WowClientDB<LockRec> g_lockDB;
extern WowClientDB<LockTypeRec> g_lockTypeDB;
extern WowClientDB<MailTemplateRec> g_mailTemplateDB;
extern WowClientDB<MapRec> g_mapDB;
extern WowClientDB<MapDifficultyRec> g_mapDifficultyDB;

MapDifficultyRec* GetMapDifficultyEntryByMapIdAndDifficulty(int32_t mapId, uint32_t difficulty, int32_t* index);
int32_t GetMaxPlayersForMap(const MapRec* map, int32_t difficulty);
int32_t GetMapResetTime(int32_t mapId, uint32_t difficulty);
extern WowClientDB<MaterialRec> g_materialDB;
extern WowClientDB<MovieRec> g_movieDB;
extern WowClientDB<MovieFileDataRec> g_movieFileDataDB;
extern WowClientDB<MovieVariationRec> g_movieVariationDB;
extern WowClientDB<NameGenRec> g_nameGenDB;
extern WowClientDB<NPCSoundsRec> g_npcSoundsDB;
extern WowClientDB<NamesProfanityRec> g_namesProfanityDB;
extern WowClientDB<NamesReservedRec> g_namesReservedDB;
extern WowClientDB<OverrideSpellDataRec> g_overrideSpellDataDB;
extern WowClientDB<PackageRec> g_packageDB;
extern WowClientDB<PageTextMaterialRec> g_pageTextMaterialDB;
extern WowClientDB<PaperDollItemFrameRec> g_paperDollItemFrameDB;
extern WowClientDB<ParticleColorRec> g_particleColorDB;
extern WowClientDB<PetPersonalityRec> g_petPersonalityDB;
extern WowClientDB<PowerDisplayRec> g_powerDisplayDB;
extern WowClientDB<PvpDifficultyRec> g_pvpDifficultyDB;
extern WowClientDB<QuestFactionRewardRec> g_questFactionRewardDB;
extern WowClientDB<QuestInfoRec> g_questInfoDB;
extern WowClientDB<QuestSortRec> g_questSortDB;
extern WowClientDB<QuestXPRec> g_questXPDB;
extern WowClientDB<ResistancesRec> g_resistancesDB;
extern WowClientDB<RandPropPointsRec> g_randPropPointsDB;
extern WowClientDB<ScalingStatDistributionRec> g_scalingStatDistributionDB;
extern WowClientDB<ScalingStatValuesRec> g_scalingStatValuesDB;
extern WowClientDB<ScreenEffectRec> g_screenEffectDB;
extern WowClientDB<ServerMessagesRec> g_serverMessagesDB;
extern WowClientDB<SheatheSoundLookupsRec> g_sheatheSoundLookupsDB;
extern WowClientDB<SkillCostsDataRec> g_skillCostsDataDB;
extern WowClientDB<SkillLineAbilityRec> g_skillLineAbilityDB;
extern WowClientDB<SkillLineCategoryRec> g_skillLineCategoryDB;
extern WowClientDB<SkillLineRec> g_skillLineDB;
extern WowClientDB<SkillRaceClassInfoRec> g_skillRaceClassInfoDB;
extern WowClientDB<SkillTiersRec> g_skillTiersDB;
extern WowClientDB<SoundAmbienceRec> g_soundAmbienceDB;
extern WowClientDB<SoundEntriesRec> g_soundEntriesDB;
extern WowClientDB<SoundEmittersRec> g_soundEmittersDB;
extern WowClientDB<SoundProviderPreferencesRec> g_soundProviderPreferencesDB;
extern WowClientDB<SoundSamplePreferencesRec> g_soundSamplePreferencesDB;
extern WowClientDB<SoundWaterTypeRec> g_soundWaterTypeDB;
extern WowClientDB<SpamMessagesRec> g_spamMessagesDB;
extern WowClientDB<SpellCastTimesRec> g_spellCastTimesDB;
extern WowClientDB<SpellCategoryRec> g_spellCategoryDB;
extern WowClientDB<SpellChainEffectsRec> g_spellChainEffectsDB;
extern WowClientDB<SpellDescriptionVariablesRec> g_spellDescriptionVariablesDB;
extern WowClientDB<SpellDifficultyRec> g_spellDifficultyDB;
extern WowClientDB<SpellDispelTypeRec> g_spellDispelTypeDB;
extern WowClientDB<SpellDurationRec> g_spellDurationDB;
extern WowClientDB<SpellEffectCameraShakesRec> g_spellEffectCameraShakesDB;
extern WowClientDB<SpellFocusObjectRec> g_spellFocusObjectDB;
extern WowClientDB<SpellIconRec> g_spellIconDB;
extern WowClientDB<SpellItemEnchantmentRec> g_spellItemEnchantmentDB;
extern WowClientDB<SpellItemEnchantmentConditionRec> g_spellItemEnchantmentConditionDB;
extern WowClientDB<SpellMechanicRec> g_spellMechanicDB;
extern WowClientDB<SpellMissileRec> g_spellMissileDB;
extern WowClientDB<SpellMissileMotionRec> g_spellMissileMotionDB;
extern WowClientDB<SpellRadiusRec> g_spellRadiusDB;
extern WowClientDB<SpellRangeRec> g_spellRangeDB;
extern WowClientDB<SpellRuneCostRec> g_spellRuneCostDB;
extern WowClientDB_RLE<SpellRec> g_spellDB;
extern WowClientDB<SpellShapeshiftFormRec> g_spellShapeshiftFormDB;
extern WowClientDB<SpellVisualEffectNameRec> g_spellVisualEffectNameDB;
extern WowClientDB<SpellVisualKitRec> g_spellVisualKitDB;
extern WowClientDB<SpellVisualKitAreaModelRec> g_spellVisualKitAreaModelDB;
extern WowClientDB<SpellVisualKitModelAttachRec> g_spellVisualKitModelAttachDB;
extern WowClientDB<SpellVisualRec> g_spellVisualDB;
extern WowClientDB<StableSlotPricesRec> g_stableSlotPricesDB;
extern WowClientDB<StationeryRec> g_stationeryDB;
extern WowClientDB<StringLookupsRec> g_stringLookupsDB;
extern WowClientDB<SummonPropertiesRec> g_summonPropertiesDB;
extern WowClientDB<TalentRec> g_talentDB;
extern WowClientDB<TalentTabRec> g_talentTabDB;
extern WowClientDB<TaxiNodesRec> g_taxiNodesDB;
extern WowClientDB<TaxiPathNodeRec> g_taxiPathNodeDB;
extern WowClientDB<TaxiPathRec> g_taxiPathDB;
extern WowClientDB<TeamContributionPointsRec> g_teamContributionPointsDB;
extern WowClientDB<TerrainTypeRec> g_terrainTypeDB;
extern WowClientDB<TerrainTypeSoundsRec> g_terrainTypeSoundsDB;
extern WowClientDB<TotemCategoryRec> g_totemCategoryDB;
extern WowClientDB<TransportAnimationRec> g_transportAnimationDB;
extern WowClientDB<TransportPhysicsRec> g_transportPhysicsDB;
extern WowClientDB<TransportRotationRec> g_transportRotationDB;
extern WowClientDB<UISoundLookupsRec> g_uiSoundLookupsDB;
extern WowClientDB<UnitBloodLevelsRec> g_unitBloodLevelsDB;
extern WowClientDB<UnitBloodRec> g_unitBloodDB;
extern WowClientDB<VehicleRec> g_vehicleDB;
extern WowClientDB<VehicleSeatRec> g_vehicleSeatDB;
extern WowClientDB<VehicleUIIndicatorRec> g_vehicleUIIndicatorDB;
extern WowClientDB<VehicleUIIndSeatRec> g_vehicleUIIndSeatDB;
extern WowClientDB<VocalUISoundsRec> g_vocalUISoundsDB;
extern WowClientDB<WMOAreaTableRec> g_wmoAreaTableDB;
extern WowClientDB<WeaponImpactSoundsRec> g_weaponImpactSoundsDB;
extern WowClientDB<WeaponSwingSounds2Rec> g_weaponSwingSounds2DB;
extern WowClientDB<WeatherRec> g_weatherDB;
extern WowClientDB<WorldMapAreaRec> g_worldMapAreaDB;
extern WowClientDB<WorldMapContinentRec> g_worldMapContinentDB;
extern WowClientDB<WorldMapOverlayRec> g_worldMapOverlayDB;
extern WowClientDB<WorldMapTransformsRec> g_worldMapTransformsDB;
extern WowClientDB<WorldSafeLocsRec> g_worldSafeLocsDB;
extern WowClientDB<WorldStateUIRec> g_worldStateUIDB;
extern WowClientDB<ZoneIntroMusicTableRec> g_zoneIntroMusicTableDB;
extern WowClientDB<ZoneMusicRec> g_zoneMusicDB;
extern WowClientDB<WorldStateZoneSoundsRec> g_worldStateZoneSoundsDB;
extern WowClientDB<WorldChunkSoundsRec> g_worldChunkSoundsDB;
extern WowClientDB<SoundEntriesAdvancedRec> g_soundEntriesAdvancedDB;
extern WowClientDB<ObjectEffectRec> g_objectEffectDB;
extern WowClientDB<ObjectEffectGroupRec> g_objectEffectGroupDB;
extern WowClientDB<ObjectEffectModifierRec> g_objectEffectModifierDB;
extern WowClientDB<ObjectEffectPackageRec> g_objectEffectPackageDB;
extern WowClientDB<ObjectEffectPackageElemRec> g_objectEffectPackageElemDB;
extern WowClientDB<SoundFilterRec> g_soundFilterDB;
extern WowClientDB<SoundFilterElemRec> g_soundFilterElemDB;
extern WowClientDB<LightSkyboxRec> g_lightSkyboxDB;
extern WowClientDB_RLE<LightIntBandRec> g_lightIntBandDB;
extern WowClientDB_RLE<LightFloatBandRec> g_lightFloatBandDB;
extern WowClientDB<LightParamsRec> g_lightParamsDB;
extern WowClientDB<LightRec> g_lightDB;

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

#endif
