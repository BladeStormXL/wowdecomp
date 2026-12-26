#include "game/data/dbc/DBClient.h"
#include <algorithm>
#include <atomic>
#include <iterator>
#include <system_error>
#include <thread>
#include <vector>
#include "engine/base/Processor.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "game/data/db2/Animations.h"
#include "game/data/db2/ClientTables.h"
#include "game/data/db2/CreatureLooks.h"
#include "game/data/records/MapDifficultyRec.h"

const char* g_localeNames[NUM_DB_LOCALES] = { "deDE", "enGB", "enUS", "esES", "frFR", "koKR", "zhCN", "zhTW", "enCN", "enTW", "esMX", "ruRU" };

static int32_t s_physicalDamageClassID = -1;

static const ItemSubClassRec* s_unarmedWeaponSubclass;

static const ItemClassRec* s_weaponClassRecPtr;

static TSFixedArray<const ResistancesRec*> s_resistances;

static TSFixedArray<uint32_t> s_terrainTypeSoundIDs;

static TSFixedArray<const ItemSubClassRec*> s_weaponSubclasses;

RecordTable<AchievementRec> g_achievementDB;
RecordTable<Achievement_CriteriaRec> g_achievement_CriteriaDB;
RecordTable<Achievement_CategoryRec> g_achievement_CategoryDB;
RecordTable<AnimationDataRec> g_animationDataDB;
RecordTable<AreaGroupRec> g_areaGroupDB;
RecordTable<AreaPOIRec> g_areaPOIDB;
RecordTable<AreaTableRec> g_areaTableDB;
RecordTable<AreaTriggerRec> g_areaTriggerDB;
RecordTable<AttackAnimKitsRec> g_attackAnimKitsDB;
RecordTable<AttackAnimTypesRec> g_attackAnimTypesDB;
RecordTable<AuctionHouseRec> g_auctionHouseDB;
RecordTable<BankBagSlotPricesRec> g_bankBagSlotPricesDB;
RecordTable<BannedAddOnsRec> g_bannedAddOnsDB;
RecordTable<BarberShopStyleRec> g_barberShopStyleDB;
RecordTable<BattlemasterListRec> g_battlemasterListDB;
RecordTable<CameraShakesRec> g_cameraShakesDB;
RecordTable<Cfg_CategoriesRec> g_cfg_CategoriesDB;
RecordTable<Cfg_ConfigsRec> g_cfg_ConfigsDB;
RecordTable<CharBaseInfoRec> g_charBaseInfoDB;
RecordTable<CharHairGeosetsRec> g_charHairGeosetsDB;
RecordTable<CharSectionsRec> g_charSectionsDB;
RecordTable<CharStartOutfitRec> g_charStartOutfitDB;
RecordTable<CharTitlesRec> g_charTitlesDB;
RecordTable<CharacterFacialHairStylesRec> g_characterFacialHairStylesDB;
RecordTable<ChatChannelsRec> g_chatChannelsDB;
RecordTable<ChatProfanityRec> g_chatProfanityDB;
RecordTable<ChrClassesRec> g_chrClassesDB;
RecordTable<ChrRacesRec> g_chrRacesDB;
RecordTable<CinematicCameraRec> g_cinematicCameraDB;
RecordTable<CinematicSequencesRec> g_cinematicSequencesDB;
RecordTable<CreatureDisplayInfoExtraRec> g_creatureDisplayInfoExtraDB;
RecordTable<CreatureDisplayInfoRec> g_creatureDisplayInfoDB;
RecordTable<CreatureFamilyRec> g_creatureFamilyDB;
RecordTable<CreatureModelDataRec> g_creatureModelDataDB;
RecordTable<CreatureMovementInfoRec> g_creatureMovementInfoDB;
RecordTable<CreatureSoundDataRec> g_creatureSoundDataDB;
RecordTable<CreatureSpellDataRec> g_creatureSpellDataDB;
RecordTable<CreatureTypeRec> g_creatureTypeDB;
RecordTable<CurrencyTypesRec> g_currencyTypesDB;
RecordTable<CurrencyCategoryRec> g_currencyCategoryDB;
RecordTable<DanceMovesRec> g_danceMovesDB;
RecordTable<DeathThudLookupsRec> g_deathThudLookupsDB;
RecordTable<DeclinedWordRec> g_declinedWordDB;
RecordTable<DeclinedWordCasesRec> g_declinedWordCasesDB;
RecordTable<DestructibleModelDataRec> g_destructibleModelDataDB;
RecordTable<DungeonEncounterRec> g_dungeonEncounterDB;
RecordTable<DungeonMapRec> g_dungeonMapDB;
RecordTable<DungeonMapChunkRec> g_dungeonMapChunkDB;
RecordTable<DurabilityCostsRec> g_durabilityCostsDB;
RecordTable<DurabilityQualityRec> g_durabilityQualityDB;
RecordTable<EmotesRec> g_emotesDB;
RecordTable<EmotesTextDataRec> g_emotesTextDataDB;
RecordTable<EmotesTextSoundRec> g_emotesTextSoundDB;
RecordTable<EmotesTextRec> g_emotesTextDB;
RecordTable<EnvironmentalDamageRec> g_environmentalDamageDB;
RecordTable<ExhaustionRec> g_exhaustionDB;
RecordTable<FactionGroupRec> g_factionGroupDB;
RecordTable<FactionRec> g_factionDB;
RecordTable<FactionTemplateRec> g_factionTemplateDB;
RecordTable<FileDataRec> g_fileDataDB;
RecordTable<FootprintTexturesRec> g_footprintTexturesDB;
RecordTable<FootstepTerrainLookupRec> g_footstepTerrainLookupDB;
RecordTable<GameObjectArtKitRec> g_gameObjectArtKitDB;
RecordTable<GameObjectDisplayInfoRec> g_gameObjectDisplayInfoDB;
RecordTable<GameTablesRec> g_gameTablesDB;
RecordTable<GameTipsRec> g_gameTipsDB;
RecordTable<GemPropertiesRec> g_gemPropertiesDB;
RecordTable<GlyphPropertiesRec> g_glyphPropertiesDB;
RecordTable<GlyphSlotRec> g_glyphSlotDB;
RecordTable<GMSurveyAnswersRec> g_gmSurveyAnswersDB;
RecordTable<GMSurveyCurrentSurveyRec> g_gmSurveyCurrentSurveyDB;
RecordTable<GMSurveyQuestionsRec> g_gmSurveyQuestionsDB;
RecordTable<GMSurveySurveysRec> g_gmSurveySurveysDB;
RecordTable<GMTicketCategoryRec> g_gmTicketCategoryDB;
RecordTable<GroundEffectDoodadRec> g_groundEffectDoodadDB;
RecordTable<GroundEffectTextureRec> g_groundEffectTextureDB;
RecordTable<gtBarberShopCostBaseRec> g_gtBarberShopCostBaseDB;
RecordTable<gtCombatRatingsRec> g_gtCombatRatingsDB;
RecordTable<gtChanceToMeleeCritRec> g_gtChanceToMeleeCritDB;
RecordTable<gtChanceToMeleeCritBaseRec> g_gtChanceToMeleeCritBaseDB;
RecordTable<gtChanceToSpellCritRec> g_gtChanceToSpellCritDB;
RecordTable<gtChanceToSpellCritBaseRec> g_gtChanceToSpellCritBaseDB;
RecordTable<gtNPCManaCostScalerRec> g_gtNPCManaCostScalerDB;
RecordTable<gtOCTClassCombatRatingScalarRec> g_gtOCTClassCombatRatingScalarDB;
RecordTable<gtOCTRegenHPRec> g_gtOCTRegenHPDB;
RecordTable<gtOCTRegenMPRec> g_gtOCTRegenMPDB;
RecordTable<gtRegenHPPerSptRec> g_gtRegenHPPerSptDB;
RecordTable<gtRegenMPPerSptRec> g_gtRegenMPPerSptDB;
RecordTable<HelmetGeosetVisDataRec> g_helmetGeosetVisDataDB;
RecordTable<HolidayDescriptionsRec> g_holidayDescriptionsDB;
RecordTable<HolidayNamesRec> g_holidayNamesDB;
RecordTable<HolidaysRec> g_holidaysDB;
RecordTable<ItemRec> g_itemDB;
RecordTable<ItemBagFamilyRec> g_itemBagFamilyDB;
RecordTable<ItemClassRec> g_itemClassDB;
RecordTable<ItemCondExtCostsRec> g_itemCondExtCostsDB;
RecordTable<ItemDisplayInfoRec> g_itemDisplayInfoDB;
RecordTable<ItemExtendedCostRec> g_itemExtendedCostDB;
RecordTable<ItemGroupSoundsRec> g_itemGroupSoundsDB;
RecordTable<ItemLimitCategoryRec> g_itemLimitCategoryDB;
RecordTable<ItemPetFoodRec> g_itemPetFoodDB;
RecordTable<ItemPurchaseGroupRec> g_itemPurchaseGroupDB;
RecordTable<ItemRandomPropertiesRec> g_itemRandomPropertiesDB;
RecordTable<ItemRandomSuffixRec> g_itemRandomSuffixDB;
RecordTable<ItemSetRec> g_itemSetDB;
RecordTable<ItemSubClassMaskRec> g_itemSubClassMaskDB;
RecordTable<ItemSubClassRec> g_itemSubClassDB;
RecordTable<ItemVisualEffectsRec> g_itemVisualEffectsDB;
RecordTable<ItemVisualsRec> g_itemVisualsDB;
RecordTable<LanguageWordsRec> g_languageWordsDB;
RecordTable<LanguagesRec> g_languagesDB;
RecordTable<LfgDungeonExpansionRec> g_lfgDungeonExpansionDB;
RecordTable<LfgDungeonGroupRec> g_lfgDungeonGroupDB;
RecordTable<LfgDungeonsRec> g_lfgDungeonsDB;
RecordTable<LiquidTypeRec> g_liquidTypeDB;
RecordTable<LiquidMaterialRec> g_liquidMaterialDB;
RecordTable<LoadingScreensRec> g_loadingScreensDB;
RecordTable<LoadingScreenTaxiSplinesRec> g_loadingScreenTaxiSplinesDB;
RecordTable<LockRec> g_lockDB;
RecordTable<LockTypeRec> g_lockTypeDB;
RecordTable<MailTemplateRec> g_mailTemplateDB;
RecordTable<MapRec> g_mapDB;
RecordTable<MapDifficultyRec> g_mapDifficultyDB;
RecordTable<MaterialRec> g_materialDB;
RecordTable<MovieRec> g_movieDB;
RecordTable<MovieFileDataRec> g_movieFileDataDB;
RecordTable<MovieVariationRec> g_movieVariationDB;
RecordTable<NameGenRec> g_nameGenDB;
RecordTable<NPCSoundsRec> g_npcSoundsDB;
RecordTable<NamesProfanityRec> g_namesProfanityDB;
RecordTable<NamesReservedRec> g_namesReservedDB;
RecordTable<OverrideSpellDataRec> g_overrideSpellDataDB;
RecordTable<PackageRec> g_packageDB;
RecordTable<PageTextMaterialRec> g_pageTextMaterialDB;
RecordTable<PaperDollItemFrameRec> g_paperDollItemFrameDB;
RecordTable<ParticleColorRec> g_particleColorDB;
RecordTable<PetPersonalityRec> g_petPersonalityDB;
RecordTable<PowerDisplayRec> g_powerDisplayDB;
RecordTable<PvpDifficultyRec> g_pvpDifficultyDB;
RecordTable<QuestFactionRewardRec> g_questFactionRewardDB;
RecordTable<QuestInfoRec> g_questInfoDB;
RecordTable<QuestSortRec> g_questSortDB;
RecordTable<QuestXPRec> g_questXPDB;
RecordTable<ResistancesRec> g_resistancesDB;
RecordTable<RandPropPointsRec> g_randPropPointsDB;
RecordTable<ScalingStatDistributionRec> g_scalingStatDistributionDB;
RecordTable<ScalingStatValuesRec> g_scalingStatValuesDB;
RecordTable<ScreenEffectRec> g_screenEffectDB;
RecordTable<ServerMessagesRec> g_serverMessagesDB;
RecordTable<SheatheSoundLookupsRec> g_sheatheSoundLookupsDB;
RecordTable<SkillCostsDataRec> g_skillCostsDataDB;
RecordTable<SkillLineAbilityRec> g_skillLineAbilityDB;
RecordTable<SkillLineCategoryRec> g_skillLineCategoryDB;
RecordTable<SkillLineRec> g_skillLineDB;
RecordTable<SkillRaceClassInfoRec> g_skillRaceClassInfoDB;
RecordTable<SkillTiersRec> g_skillTiersDB;
RecordTable<SoundAmbienceRec> g_soundAmbienceDB;
RecordTable<SoundEntriesRec> g_soundEntriesDB;
RecordTable<SoundEmittersRec> g_soundEmittersDB;
RecordTable<SoundProviderPreferencesRec> g_soundProviderPreferencesDB;
RecordTable<SoundSamplePreferencesRec> g_soundSamplePreferencesDB;
RecordTable<SoundWaterTypeRec> g_soundWaterTypeDB;
RecordTable<SpamMessagesRec> g_spamMessagesDB;
RecordTable<SpellCastTimesRec> g_spellCastTimesDB;
RecordTable<SpellCategoryRec> g_spellCategoryDB;
RecordTable<SpellChainEffectsRec> g_spellChainEffectsDB;
RecordTable<SpellDescriptionVariablesRec> g_spellDescriptionVariablesDB;
RecordTable<SpellDifficultyRec> g_spellDifficultyDB;
RecordTable<SpellDispelTypeRec> g_spellDispelTypeDB;
RecordTable<SpellDurationRec> g_spellDurationDB;
RecordTable<SpellEffectCameraShakesRec> g_spellEffectCameraShakesDB;
RecordTable<SpellFocusObjectRec> g_spellFocusObjectDB;
RecordTable<SpellIconRec> g_spellIconDB;
RecordTable<SpellItemEnchantmentRec> g_spellItemEnchantmentDB;
RecordTable<SpellItemEnchantmentConditionRec> g_spellItemEnchantmentConditionDB;
RecordTable<SpellMechanicRec> g_spellMechanicDB;
RecordTable<SpellMissileRec> g_spellMissileDB;
RecordTable<SpellMissileMotionRec> g_spellMissileMotionDB;
RecordTable<SpellRadiusRec> g_spellRadiusDB;
RecordTable<SpellRangeRec> g_spellRangeDB;
RecordTable<SpellRuneCostRec> g_spellRuneCostDB;
RecordTable<SpellRec> g_spellDB;
RecordTable<SpellShapeshiftFormRec> g_spellShapeshiftFormDB;
RecordTable<SpellVisualEffectNameRec> g_spellVisualEffectNameDB;
RecordTable<SpellVisualKitRec> g_spellVisualKitDB;
RecordTable<SpellVisualKitAreaModelRec> g_spellVisualKitAreaModelDB;
RecordTable<SpellVisualKitModelAttachRec> g_spellVisualKitModelAttachDB;
RecordTable<SpellVisualRec> g_spellVisualDB;
RecordTable<StableSlotPricesRec> g_stableSlotPricesDB;
RecordTable<StationeryRec> g_stationeryDB;
RecordTable<StringLookupsRec> g_stringLookupsDB;
RecordTable<SummonPropertiesRec> g_summonPropertiesDB;
RecordTable<TalentRec> g_talentDB;
RecordTable<TalentTabRec> g_talentTabDB;
RecordTable<TaxiNodesRec> g_taxiNodesDB;
RecordTable<TaxiPathNodeRec> g_taxiPathNodeDB;
RecordTable<TaxiPathRec> g_taxiPathDB;
RecordTable<TeamContributionPointsRec> g_teamContributionPointsDB;
RecordTable<TerrainTypeRec> g_terrainTypeDB;
RecordTable<TerrainTypeSoundsRec> g_terrainTypeSoundsDB;
RecordTable<TotemCategoryRec> g_totemCategoryDB;
RecordTable<TransportAnimationRec> g_transportAnimationDB;
RecordTable<TransportPhysicsRec> g_transportPhysicsDB;
RecordTable<TransportRotationRec> g_transportRotationDB;
RecordTable<UISoundLookupsRec> g_uiSoundLookupsDB;
RecordTable<UnitBloodLevelsRec> g_unitBloodLevelsDB;
RecordTable<UnitBloodRec> g_unitBloodDB;
RecordTable<VehicleRec> g_vehicleDB;
RecordTable<VehicleSeatRec> g_vehicleSeatDB;
RecordTable<VehicleUIIndicatorRec> g_vehicleUIIndicatorDB;
RecordTable<VehicleUIIndSeatRec> g_vehicleUIIndSeatDB;
RecordTable<VocalUISoundsRec> g_vocalUISoundsDB;
RecordTable<WMOAreaTableRec> g_wmoAreaTableDB;
RecordTable<WeaponImpactSoundsRec> g_weaponImpactSoundsDB;
RecordTable<WeaponSwingSounds2Rec> g_weaponSwingSounds2DB;
RecordTable<WeatherRec> g_weatherDB;
RecordTable<WorldMapAreaRec> g_worldMapAreaDB;
RecordTable<WorldMapContinentRec> g_worldMapContinentDB;
RecordTable<WorldMapOverlayRec> g_worldMapOverlayDB;
RecordTable<WorldMapTransformsRec> g_worldMapTransformsDB;
RecordTable<WorldSafeLocsRec> g_worldSafeLocsDB;
RecordTable<WorldStateUIRec> g_worldStateUIDB;
RecordTable<ZoneIntroMusicTableRec> g_zoneIntroMusicTableDB;
RecordTable<ZoneMusicRec> g_zoneMusicDB;
RecordTable<WorldStateZoneSoundsRec> g_worldStateZoneSoundsDB;
RecordTable<WorldChunkSoundsRec> g_worldChunkSoundsDB;
RecordTable<SoundEntriesAdvancedRec> g_soundEntriesAdvancedDB;
RecordTable<ObjectEffectRec> g_objectEffectDB;
RecordTable<ObjectEffectGroupRec> g_objectEffectGroupDB;
RecordTable<ObjectEffectModifierRec> g_objectEffectModifierDB;
RecordTable<ObjectEffectPackageRec> g_objectEffectPackageDB;
RecordTable<ObjectEffectPackageElemRec> g_objectEffectPackageElemDB;
RecordTable<SoundFilterRec> g_soundFilterDB;
RecordTable<SoundFilterElemRec> g_soundFilterElemDB;
RecordTable<LightIntBandRec> g_lightIntBandDB;
RecordTable<LightFloatBandRec> g_lightFloatBandDB;

/** What came of reading a table on any thread, for the main one to tell. */
struct StockReading {
    const char* file = nullptr;
    Formats::ReadReport fault;
    uint32_t strayTexts = 0;
};

template <class Row>
static void ReadInto(RecordTable<Row>& table, StockReading& reading) {
    reading.file = Row::STOCK_FILE;
    table.Read(reading.fault);
    reading.strayTexts = table.GetStrayTexts();
}

template <auto& TABLE>
static void ReadTable(StockReading& reading) {
    ReadInto(TABLE, reading);
}

// Every table the client reads at its start.
static constexpr void (*STOCK_TABLES[])(StockReading& reading) = {
    &ReadTable<g_achievementDB>,
    &ReadTable<g_achievement_CriteriaDB>,
    &ReadTable<g_achievement_CategoryDB>,
    &ReadTable<g_animationDataDB>,
    &ReadTable<g_areaGroupDB>,
    &ReadTable<g_areaPOIDB>,
    &ReadTable<g_areaTableDB>,
    &ReadTable<g_areaTriggerDB>,
    &ReadTable<g_attackAnimKitsDB>,
    &ReadTable<g_attackAnimTypesDB>,
    &ReadTable<g_auctionHouseDB>,
    &ReadTable<g_bankBagSlotPricesDB>,
    &ReadTable<g_bannedAddOnsDB>,
    &ReadTable<g_barberShopStyleDB>,
    &ReadTable<g_battlemasterListDB>,
    &ReadTable<g_cameraShakesDB>,
    &ReadTable<g_cfg_CategoriesDB>,
    &ReadTable<g_cfg_ConfigsDB>,
    &ReadTable<g_charBaseInfoDB>,
    &ReadTable<g_charHairGeosetsDB>,
    &ReadTable<g_charSectionsDB>,
    &ReadTable<g_charStartOutfitDB>,
    &ReadTable<g_charTitlesDB>,
    &ReadTable<g_characterFacialHairStylesDB>,
    &ReadTable<g_chatChannelsDB>,
    &ReadTable<g_chatProfanityDB>,
    &ReadTable<g_chrClassesDB>,
    &ReadTable<g_chrRacesDB>,
    &ReadTable<g_cinematicCameraDB>,
    &ReadTable<g_cinematicSequencesDB>,
    &ReadTable<g_creatureDisplayInfoDB>,
    &ReadTable<g_creatureDisplayInfoExtraDB>,
    &ReadTable<g_creatureFamilyDB>,
    &ReadTable<g_creatureModelDataDB>,
    &ReadTable<g_creatureMovementInfoDB>,
    &ReadTable<g_creatureSoundDataDB>,
    &ReadTable<g_creatureSpellDataDB>,
    &ReadTable<g_creatureTypeDB>,
    &ReadTable<g_currencyTypesDB>,
    &ReadTable<g_currencyCategoryDB>,
    &ReadTable<g_danceMovesDB>,
    &ReadTable<g_deathThudLookupsDB>,
    &ReadTable<g_destructibleModelDataDB>,
    &ReadTable<g_dungeonEncounterDB>,
    &ReadTable<g_dungeonMapDB>,
    &ReadTable<g_dungeonMapChunkDB>,
    &ReadTable<g_durabilityCostsDB>,
    &ReadTable<g_durabilityQualityDB>,
    &ReadTable<g_emotesDB>,
    &ReadTable<g_emotesTextDB>,
    &ReadTable<g_emotesTextDataDB>,
    &ReadTable<g_emotesTextSoundDB>,
    &ReadTable<g_environmentalDamageDB>,
    &ReadTable<g_exhaustionDB>,
    &ReadTable<g_factionDB>,
    &ReadTable<g_factionGroupDB>,
    &ReadTable<g_factionTemplateDB>,
    &ReadTable<g_fileDataDB>,
    &ReadTable<g_footprintTexturesDB>,
    &ReadTable<g_footstepTerrainLookupDB>,
    &ReadTable<g_gameObjectArtKitDB>,
    &ReadTable<g_gameObjectDisplayInfoDB>,
    &ReadTable<g_gameTablesDB>,
    &ReadTable<g_gameTipsDB>,
    &ReadTable<g_gemPropertiesDB>,
    &ReadTable<g_glyphPropertiesDB>,
    &ReadTable<g_glyphSlotDB>,
    &ReadTable<g_gmSurveyAnswersDB>,
    &ReadTable<g_gmSurveyCurrentSurveyDB>,
    &ReadTable<g_gmSurveyQuestionsDB>,
    &ReadTable<g_gmSurveySurveysDB>,
    &ReadTable<g_gmTicketCategoryDB>,
    &ReadTable<g_groundEffectDoodadDB>,
    &ReadTable<g_groundEffectTextureDB>,
    &ReadTable<g_gtBarberShopCostBaseDB>,
    &ReadTable<g_gtCombatRatingsDB>,
    &ReadTable<g_gtChanceToMeleeCritDB>,
    &ReadTable<g_gtChanceToMeleeCritBaseDB>,
    &ReadTable<g_gtChanceToSpellCritDB>,
    &ReadTable<g_gtChanceToSpellCritBaseDB>,
    &ReadTable<g_gtNPCManaCostScalerDB>,
    &ReadTable<g_gtOCTClassCombatRatingScalarDB>,
    &ReadTable<g_gtOCTRegenHPDB>,
    &ReadTable<g_gtOCTRegenMPDB>,
    &ReadTable<g_gtRegenHPPerSptDB>,
    &ReadTable<g_gtRegenMPPerSptDB>,
    &ReadTable<g_helmetGeosetVisDataDB>,
    &ReadTable<g_holidayDescriptionsDB>,
    &ReadTable<g_holidayNamesDB>,
    &ReadTable<g_holidaysDB>,
    &ReadTable<g_itemDB>,
    &ReadTable<g_itemBagFamilyDB>,
    &ReadTable<g_itemClassDB>,
    &ReadTable<g_itemCondExtCostsDB>,
    &ReadTable<g_itemDisplayInfoDB>,
    &ReadTable<g_itemExtendedCostDB>,
    &ReadTable<g_itemGroupSoundsDB>,
    &ReadTable<g_itemLimitCategoryDB>,
    &ReadTable<g_itemPetFoodDB>,
    &ReadTable<g_itemPurchaseGroupDB>,
    &ReadTable<g_itemRandomPropertiesDB>,
    &ReadTable<g_itemRandomSuffixDB>,
    &ReadTable<g_itemSetDB>,
    &ReadTable<g_itemSubClassDB>,
    &ReadTable<g_itemSubClassMaskDB>,
    &ReadTable<g_itemVisualEffectsDB>,
    &ReadTable<g_itemVisualsDB>,
    &ReadTable<g_languageWordsDB>,
    &ReadTable<g_languagesDB>,
    &ReadTable<g_lfgDungeonExpansionDB>,
    &ReadTable<g_lfgDungeonGroupDB>,
    &ReadTable<g_lfgDungeonsDB>,
    &ReadTable<g_lightFloatBandDB>,
    &ReadTable<g_lightIntBandDB>,
    &ReadTable<g_liquidTypeDB>,
    &ReadTable<g_liquidMaterialDB>,
    &ReadTable<g_loadingScreensDB>,
    &ReadTable<g_loadingScreenTaxiSplinesDB>,
    &ReadTable<g_lockDB>,
    &ReadTable<g_lockTypeDB>,
    &ReadTable<g_mailTemplateDB>,
    &ReadTable<g_mapDB>,
    &ReadTable<g_mapDifficultyDB>,
    &ReadTable<g_materialDB>,
    &ReadTable<g_movieDB>,
    &ReadTable<g_movieFileDataDB>,
    &ReadTable<g_movieVariationDB>,
    &ReadTable<g_nameGenDB>,
    &ReadTable<g_npcSoundsDB>,
    &ReadTable<g_namesProfanityDB>,
    &ReadTable<g_namesReservedDB>,
    &ReadTable<g_overrideSpellDataDB>,
    &ReadTable<g_packageDB>,
    &ReadTable<g_pageTextMaterialDB>,
    &ReadTable<g_paperDollItemFrameDB>,
    &ReadTable<g_particleColorDB>,
    &ReadTable<g_petPersonalityDB>,
    &ReadTable<g_powerDisplayDB>,
    &ReadTable<g_pvpDifficultyDB>,
    &ReadTable<g_questFactionRewardDB>,
    &ReadTable<g_questInfoDB>,
    &ReadTable<g_questSortDB>,
    &ReadTable<g_questXPDB>,
    &ReadTable<g_resistancesDB>,
    &ReadTable<g_randPropPointsDB>,
    &ReadTable<g_scalingStatDistributionDB>,
    &ReadTable<g_scalingStatValuesDB>,
    &ReadTable<g_screenEffectDB>,
    &ReadTable<g_serverMessagesDB>,
    &ReadTable<g_sheatheSoundLookupsDB>,
    &ReadTable<g_skillCostsDataDB>,
    &ReadTable<g_skillLineAbilityDB>,
    &ReadTable<g_skillLineCategoryDB>,
    &ReadTable<g_skillLineDB>,
    &ReadTable<g_skillRaceClassInfoDB>,
    &ReadTable<g_skillTiersDB>,
    &ReadTable<g_soundAmbienceDB>,
    &ReadTable<g_soundEmittersDB>,
    &ReadTable<g_soundEntriesDB>,
    &ReadTable<g_soundProviderPreferencesDB>,
    &ReadTable<g_soundSamplePreferencesDB>,
    &ReadTable<g_soundWaterTypeDB>,
    &ReadTable<g_spamMessagesDB>,
    &ReadTable<g_spellCastTimesDB>,
    &ReadTable<g_spellCategoryDB>,
    &ReadTable<g_spellChainEffectsDB>,
    &ReadTable<g_spellDB>,
    &ReadTable<g_spellDescriptionVariablesDB>,
    &ReadTable<g_spellDifficultyDB>,
    &ReadTable<g_spellDispelTypeDB>,
    &ReadTable<g_spellDurationDB>,
    &ReadTable<g_spellEffectCameraShakesDB>,
    &ReadTable<g_spellFocusObjectDB>,
    &ReadTable<g_spellIconDB>,
    &ReadTable<g_spellItemEnchantmentDB>,
    &ReadTable<g_spellItemEnchantmentConditionDB>,
    &ReadTable<g_spellMechanicDB>,
    &ReadTable<g_spellMissileDB>,
    &ReadTable<g_spellMissileMotionDB>,
    &ReadTable<g_spellRadiusDB>,
    &ReadTable<g_spellRangeDB>,
    &ReadTable<g_spellRuneCostDB>,
    &ReadTable<g_spellShapeshiftFormDB>,
    &ReadTable<g_spellVisualDB>,
    &ReadTable<g_spellVisualEffectNameDB>,
    &ReadTable<g_spellVisualKitDB>,
    &ReadTable<g_spellVisualKitAreaModelDB>,
    &ReadTable<g_spellVisualKitModelAttachDB>,
    &ReadTable<g_stableSlotPricesDB>,
    &ReadTable<g_stationeryDB>,
    &ReadTable<g_stringLookupsDB>,
    &ReadTable<g_summonPropertiesDB>,
    &ReadTable<g_talentDB>,
    &ReadTable<g_talentTabDB>,
    &ReadTable<g_taxiNodesDB>,
    &ReadTable<g_taxiPathDB>,
    &ReadTable<g_taxiPathNodeDB>,
    &ReadTable<g_teamContributionPointsDB>,
    &ReadTable<g_terrainTypeDB>,
    &ReadTable<g_terrainTypeSoundsDB>,
    &ReadTable<g_totemCategoryDB>,
    &ReadTable<g_transportAnimationDB>,
    &ReadTable<g_transportPhysicsDB>,
    &ReadTable<g_transportRotationDB>,
    &ReadTable<g_uiSoundLookupsDB>,
    &ReadTable<g_unitBloodDB>,
    &ReadTable<g_unitBloodLevelsDB>,
    &ReadTable<g_vehicleDB>,
    &ReadTable<g_vehicleSeatDB>,
    &ReadTable<g_vehicleUIIndicatorDB>,
    &ReadTable<g_vehicleUIIndSeatDB>,
    &ReadTable<g_vocalUISoundsDB>,
    &ReadTable<g_wmoAreaTableDB>,
    &ReadTable<g_weaponImpactSoundsDB>,
    &ReadTable<g_weaponSwingSounds2DB>,
    &ReadTable<g_weatherDB>,
    &ReadTable<g_worldMapAreaDB>,
    &ReadTable<g_worldMapTransformsDB>,
    &ReadTable<g_worldMapContinentDB>,
    &ReadTable<g_worldMapOverlayDB>,
    &ReadTable<g_worldSafeLocsDB>,
    &ReadTable<g_worldStateUIDB>,
    &ReadTable<g_zoneIntroMusicTableDB>,
    &ReadTable<g_zoneMusicDB>,
    &ReadTable<g_worldStateZoneSoundsDB>,
    &ReadTable<g_worldChunkSoundsDB>,
    &ReadTable<g_soundEntriesAdvancedDB>,
    &ReadTable<g_objectEffectDB>,
    &ReadTable<g_objectEffectGroupDB>,
    &ReadTable<g_objectEffectModifierDB>,
    &ReadTable<g_objectEffectPackageDB>,
    &ReadTable<g_objectEffectPackageElemDB>,
    &ReadTable<g_soundFilterDB>,
    &ReadTable<g_soundFilterElemDB>,
};

// Each table is a file of its own and touches no other: every processor takes the next one until none is left.
static void ReadStockTables() {
    std::vector<StockReading> readings(std::size(STOCK_TABLES));
    std::atomic<size_t> next = 0;
    const auto read = [&] {
        for (size_t table = next++; table < std::size(STOCK_TABLES); table = next++) {
            STOCK_TABLES[table](readings[table]);
        }
    };
    // More of them gain next to nothing: the archives are read one at a time.
    static constexpr uint32_t MOST_HELPERS = 8;
    std::vector<std::thread> helpers;

    for (uint32_t i = 0; i < std::min(Processor::GetWorkerCount(), MOST_HELPERS); i++) {
        try {
            helpers.emplace_back(read);
        } catch (const std::system_error&) {
            // The system has no more threads: those that started do the work with this one.
            break;
        }
    }

    read();

    for (std::thread& helper : helpers) {
        helper.join();
    }

    for (const StockReading& reading : readings) {
        if (reading.fault.Refused()) {
            StockFiles::Refuse(reading.fault);
        }

        if (reading.strayTexts) {
            ConsoleWriteA("%s names %u texts it does not have: they are empty", WARNING_COLOR, reading.file, reading.strayTexts);
        }
    }
}

int32_t GetPhysicalDamageClassID() {
    STORM_ASSERT(s_physicalDamageClassID != 0xffffffff);

    return s_physicalDamageClassID;
}

uint32_t GetPhysicalDamageClassMask() {
    return 1 << s_physicalDamageClassID;
}

int32_t ClientDBGetUnarmedWeapon() {
    STORM_ASSERT(s_unarmedWeaponSubclass);

    return s_unarmedWeaponSubclass->m_subClassID;
}

static void LocateWeaponSubclass() {
    s_weaponClassRecPtr = nullptr;

    for (int32_t i = g_itemClassDB.GetNumRecords() - 1; i >= 0; i--) {
        const ItemClassRec* rec = g_itemClassDB.GetRecordByIndex(i);

        if (rec->m_flags & ITEM_CLASS_FLAG_WEAPON) {
#if defined(WOWDECOMP_ASSERTIONS)
            if (s_weaponClassRecPtr) {
                STORM_ASSERT(!"Error, only one entry in the ItemClass can be a weapon!");
            }
#endif
            s_weaponClassRecPtr = rec;
        }
    }

#if defined(WOWDECOMP_ASSERTIONS)
    if (!s_weaponClassRecPtr) {
        STORM_ASSERT(!"Error, at least one entry in the ItemClass has to be a weapon!");
    }
#endif
}

uint32_t ClientDBGetNumWeaponSubclasses() {
    return s_weaponSubclasses.Count();
}

int32_t GetMapResetTime(int32_t mapId, uint32_t difficulty) {
    MapDifficultyRec* entry = GetMapDifficultyEntryByMapIdAndDifficulty(mapId, difficulty, nullptr);

    if (entry) {
        return entry->m_raidDuration;
    }

    return 0;
}

void InitResistances() {
    uint32_t count = g_resistancesDB.GetNumRecords();
    s_physicalDamageClassID = -1;

    if (count != 7) {
        ConsolePrintf("Warning: The Resistances table has the wrong number of entries");

        if (count > 7) {
            count = 7;
        }
    }

    s_resistances.SetCount(count);

    for (int32_t i = 0; static_cast<uint32_t>(i) < count; i++) {
        const ResistancesRec* rec = g_resistancesDB.GetRecordByIndex(i);

        if (rec->m_flags & RESISTANCE_FLAG_PHYSICAL) {
            s_physicalDamageClassID = i;
        }

        s_resistances[i] = rec;
    }
}

void InitTerrainTypeFlags() {
    uint32_t count = g_terrainTypeDB.GetMaxID() + 1;
    s_terrainTypeSoundIDs.SetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        s_terrainTypeSoundIDs[i] = 0;

        const TerrainTypeRec* rec = g_terrainTypeDB.GetRecord(i);

        if (rec) {
            s_terrainTypeSoundIDs[i] = rec->m_SoundID;
        }
    }
}

void ClientDBShutdown() {
    s_resistances.Clear();
    s_terrainTypeSoundIDs.Clear();
}

static void InitWeaponSubclasses() {
    s_weaponSubclasses.SetCount(0);
    s_unarmedWeaponSubclass = nullptr;
    LocateWeaponSubclass();

    STORM_ASSERT(s_weaponClassRecPtr);
    ITEM_CLASS weaponClass = s_weaponClassRecPtr->m_classID;
    int32_t count = 0;

    for (int32_t i = g_itemSubClassDB.GetNumRecords() - 1; i >= 0; i--) {
        const ItemSubClassRec* rec = g_itemSubClassDB.GetRecordByIndex(i);

        if (rec->m_subClassID < 0 || rec->m_subClassID == INT32_MAX) {
            continue;
        }

        if (rec->m_classID == weaponClass && count <= rec->m_subClassID + 1) {
            count = rec->m_subClassID + 1;
        }
    }

    s_weaponSubclasses.SetCount(count);

    for (int32_t i = g_itemSubClassDB.GetNumRecords() - 1; i >= 0; i--) {
        const ItemSubClassRec* rec = g_itemSubClassDB.GetRecordByIndex(i);

        if (rec->m_classID == weaponClass) {
            if (static_cast<uint32_t>(rec->m_subClassID) >= s_weaponSubclasses.Count()) {
                continue;
            }

            s_weaponSubclasses[rec->m_subClassID] = rec;

            if (rec->m_flags & ITEM_SUBCLASS_FLAG_UNARMED) {
#if defined(WOWDECOMP_ASSERTIONS)
                if (s_unarmedWeaponSubclass) {
                    STORM_ASSERT(!"Error, only one weapon subclass can be unarmed!");
                }
#endif
                s_unarmedWeaponSubclass = rec;
            }
        }
    }

#if defined(WOWDECOMP_ASSERTIONS)
    if (!s_unarmedWeaponSubclass) {
        STORM_ASSERT(!"Error, there has to be one weapon subclass that's marked as unarmed!");
    }

    for (uint32_t i = s_weaponSubclasses.Count(); i > 0; --i) {
        if (!s_weaponSubclasses[i - 1]) {
            STORM_ASSERT(!"Error, weapon subclasses in the ItemSubClass table have to be contiguous!");
        }
    }
#endif
}

void ClientDBInitialize() {
    ReadStockTables();
    ClientTables::Load();
    CreatureLooks::Load();
    Animations::Load();
    GameTablesInitialize();
    InitResistances();
    InitTerrainTypeFlags();
    InitWeaponSubclasses();
    SDBItemSubclassInitialize();
    InitLights(true);
}

DB_LOCALE_INDEX LocaleNameToIndex(const char* locale) {
    for (int32_t i = 0; i < NUM_DB_LOCALES; i++) {
        if (!SStrCmpI(locale, g_localeNames[i], 4)) {
            return static_cast<DB_LOCALE_INDEX>(i);
        }
    }

    return DB_LOCALE_enUS;
}

const char* ClientDBStringLookup(STRINGLOOKUP lookup) {
    STORM_ASSERT(lookup < NUM_STRINGLOOKUPS);

    StringLookupsRec* rec = g_stringLookupsDB.GetRecord(lookup);
    return rec ? rec->m_String : nullptr;
}

MapDifficultyRec* GetMapDifficultyEntryByMapIdAndDifficulty(int32_t mapId, uint32_t difficulty, int32_t* index) {
    for (int32_t i = 0; i < g_mapDifficultyDB.GetNumRecords(); i++) {
        MapDifficultyRec* rec = g_mapDifficultyDB.GetRecordByIndex(i);

        if (rec->m_mapID != mapId) {
            continue;
        }

        for (int32_t j = i; j < g_mapDifficultyDB.GetNumRecords(); j++) {
            MapDifficultyRec* entry = g_mapDifficultyDB.GetRecordByIndex(j);

            if (entry->m_mapID != mapId) {
                break;
            }

            if (entry->m_difficulty == static_cast<int32_t>(difficulty)) {
                if (index) {
                    *index = j;
                }

                return entry;
            }
        }
    }

    return nullptr;
}

int32_t GetMaxPlayersForMap(const MapRec* map, int32_t difficulty) {
    MapDifficultyRec* entry = GetMapDifficultyEntryByMapIdAndDifficulty(map->m_ID, difficulty, nullptr);

    if (!entry || !entry->m_maxPlayers) {
        return map->m_maxPlayers;
    }

    return entry->m_maxPlayers;
}
