#include "game/data/db/DBClient.h"
#include <map>
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "game/data/records/MapDifficultyRec.h"
#include "game/data/tables/ClientTables.h"
#include "game/data/tables/CreatureTables.h"

const char* g_localeNames[NUM_DB_LOCALES] = { "deDE", "enGB", "enUS", "esES", "frFR", "koKR", "zhCN", "zhTW", "enCN", "enTW", "esMX", "ruRU" };

int32_t g_clientDbPerformCompress;

static int32_t s_physicalDamageClassID = -1;

static const ItemSubClassRec* s_unarmedWeaponSubclass;

static const ItemClassRec* s_weaponClassRecPtr;

static TSFixedArray<const ResistancesRec*> s_resistances;

static TSFixedArray<uint32_t> s_terrainTypeSoundIDs;

static TSFixedArray<const ItemSubClassRec*> s_weaponSubclasses;

WowClientDB<AchievementRec> g_achievementDB;

WowClientDB<Achievement_CriteriaRec> g_achievement_CriteriaDB;

WowClientDB<Achievement_CategoryRec> g_achievement_CategoryDB;

WowClientDB<AnimationDataRec> g_animationDataDB;

WowClientDB<AreaGroupRec> g_areaGroupDB;

WowClientDB<AreaPOIRec> g_areaPOIDB;

WowClientDB<AreaTableRec> g_areaTableDB;

WowClientDB<AreaTriggerRec> g_areaTriggerDB;

WowClientDB<AttackAnimKitsRec> g_attackAnimKitsDB;

WowClientDB<AttackAnimTypesRec> g_attackAnimTypesDB;

WowClientDB<AuctionHouseRec> g_auctionHouseDB;

WowClientDB<BankBagSlotPricesRec> g_bankBagSlotPricesDB;

WowClientDB<BannedAddOnsRec> g_bannedAddOnsDB;

WowClientDB<BarberShopStyleRec> g_barberShopStyleDB;

WowClientDB<BattlemasterListRec> g_battlemasterListDB;

WowClientDB<CameraShakesRec> g_cameraShakesDB;

WowClientDB<Cfg_CategoriesRec> g_cfg_CategoriesDB;

WowClientDB<Cfg_ConfigsRec> g_cfg_ConfigsDB;

WowClientDB<CharBaseInfoRec> g_charBaseInfoDB;

WowClientDB<CharHairGeosetsRec> g_charHairGeosetsDB;

WowClientDB<CharSectionsRec> g_charSectionsDB;

WowClientDB<CharStartOutfitRec> g_charStartOutfitDB;

WowClientDB<CharTitlesRec> g_charTitlesDB;

WowClientDB<CharacterFacialHairStylesRec> g_characterFacialHairStylesDB;

WowClientDB<ChatChannelsRec> g_chatChannelsDB;

WowClientDB<ChatProfanityRec> g_chatProfanityDB;

WowClientDB<ChrClassesRec> g_chrClassesDB;

WowClientDB<ChrRacesRec> g_chrRacesDB;

WowClientDB<CinematicCameraRec> g_cinematicCameraDB;

WowClientDB<CinematicSequencesRec> g_cinematicSequencesDB;

WowClientDB<CreatureDisplayInfoExtraRec> g_creatureDisplayInfoExtraDB;

WowClientDB<CreatureDisplayInfoRec> g_creatureDisplayInfoDB;

WowClientDB<CreatureFamilyRec> g_creatureFamilyDB;

WowClientDB<CreatureModelDataRec> g_creatureModelDataDB;

WowClientDB<CreatureMovementInfoRec> g_creatureMovementInfoDB;

WowClientDB<CreatureSoundDataRec> g_creatureSoundDataDB;

WowClientDB<CreatureSpellDataRec> g_creatureSpellDataDB;

WowClientDB<CreatureTypeRec> g_creatureTypeDB;

WowClientDB<CurrencyTypesRec> g_currencyTypesDB;

WowClientDB<CurrencyCategoryRec> g_currencyCategoryDB;

WowClientDB<DanceMovesRec> g_danceMovesDB;

WowClientDB<DeathThudLookupsRec> g_deathThudLookupsDB;

WowClientDB<DeclinedWordRec> g_declinedWordDB;

WowClientDB<DeclinedWordCasesRec> g_declinedWordCasesDB;

WowClientDB<DestructibleModelDataRec> g_destructibleModelDataDB;

WowClientDB<DungeonEncounterRec> g_dungeonEncounterDB;

WowClientDB<DungeonMapRec> g_dungeonMapDB;

WowClientDB<DungeonMapChunkRec> g_dungeonMapChunkDB;

WowClientDB<DurabilityCostsRec> g_durabilityCostsDB;

WowClientDB<DurabilityQualityRec> g_durabilityQualityDB;

WowClientDB<EmotesRec> g_emotesDB;

WowClientDB<EmotesTextDataRec> g_emotesTextDataDB;

WowClientDB<EmotesTextSoundRec> g_emotesTextSoundDB;

WowClientDB<EmotesTextRec> g_emotesTextDB;

WowClientDB<EnvironmentalDamageRec> g_environmentalDamageDB;

WowClientDB<ExhaustionRec> g_exhaustionDB;

WowClientDB<FactionGroupRec> g_factionGroupDB;

WowClientDB<FactionRec> g_factionDB;

WowClientDB<FactionTemplateRec> g_factionTemplateDB;

WowClientDB<FileDataRec> g_fileDataDB;

WowClientDB<FootprintTexturesRec> g_footprintTexturesDB;

WowClientDB<FootstepTerrainLookupRec> g_footstepTerrainLookupDB;

WowClientDB<GameObjectArtKitRec> g_gameObjectArtKitDB;

WowClientDB<GameObjectDisplayInfoRec> g_gameObjectDisplayInfoDB;

WowClientDB<GameTablesRec> g_gameTablesDB;

WowClientDB<GameTipsRec> g_gameTipsDB;

WowClientDB<GemPropertiesRec> g_gemPropertiesDB;

WowClientDB<GlyphPropertiesRec> g_glyphPropertiesDB;

WowClientDB<GlyphSlotRec> g_glyphSlotDB;

WowClientDB<GMSurveyAnswersRec> g_gmSurveyAnswersDB;

WowClientDB<GMSurveyCurrentSurveyRec> g_gmSurveyCurrentSurveyDB;

WowClientDB<GMSurveyQuestionsRec> g_gmSurveyQuestionsDB;

WowClientDB<GMSurveySurveysRec> g_gmSurveySurveysDB;

WowClientDB<GMTicketCategoryRec> g_gmTicketCategoryDB;

WowClientDB<GroundEffectDoodadRec> g_groundEffectDoodadDB;

WowClientDB<GroundEffectTextureRec> g_groundEffectTextureDB;

WowClientDB<gtBarberShopCostBaseRec> g_gtBarberShopCostBaseDB;

WowClientDB<gtCombatRatingsRec> g_gtCombatRatingsDB;

WowClientDB<gtChanceToMeleeCritRec> g_gtChanceToMeleeCritDB;

WowClientDB<gtChanceToMeleeCritBaseRec> g_gtChanceToMeleeCritBaseDB;

WowClientDB<gtChanceToSpellCritRec> g_gtChanceToSpellCritDB;

WowClientDB<gtChanceToSpellCritBaseRec> g_gtChanceToSpellCritBaseDB;

WowClientDB<gtNPCManaCostScalerRec> g_gtNPCManaCostScalerDB;

WowClientDB<gtOCTClassCombatRatingScalarRec> g_gtOCTClassCombatRatingScalarDB;

WowClientDB<gtOCTRegenHPRec> g_gtOCTRegenHPDB;

WowClientDB<gtOCTRegenMPRec> g_gtOCTRegenMPDB;

WowClientDB<gtRegenHPPerSptRec> g_gtRegenHPPerSptDB;

WowClientDB<gtRegenMPPerSptRec> g_gtRegenMPPerSptDB;

WowClientDB<HelmetGeosetVisDataRec> g_helmetGeosetVisDataDB;

WowClientDB<HolidayDescriptionsRec> g_holidayDescriptionsDB;

WowClientDB<HolidayNamesRec> g_holidayNamesDB;

WowClientDB<HolidaysRec> g_holidaysDB;

WowClientDB<ItemRec> g_itemDB;

WowClientDB<ItemBagFamilyRec> g_itemBagFamilyDB;

WowClientDB<ItemClassRec> g_itemClassDB;

WowClientDB<ItemCondExtCostsRec> g_itemCondExtCostsDB;

WowClientDB_RLE<ItemDisplayInfoRec> g_itemDisplayInfoDB;

WowClientDB<ItemExtendedCostRec> g_itemExtendedCostDB;

WowClientDB<ItemGroupSoundsRec> g_itemGroupSoundsDB;

WowClientDB<ItemLimitCategoryRec> g_itemLimitCategoryDB;

WowClientDB<ItemPetFoodRec> g_itemPetFoodDB;

WowClientDB<ItemPurchaseGroupRec> g_itemPurchaseGroupDB;

WowClientDB<ItemRandomPropertiesRec> g_itemRandomPropertiesDB;

WowClientDB<ItemRandomSuffixRec> g_itemRandomSuffixDB;

WowClientDB<ItemSetRec> g_itemSetDB;

WowClientDB<ItemSubClassMaskRec> g_itemSubClassMaskDB;

WowClientDB<ItemSubClassRec> g_itemSubClassDB;

WowClientDB<ItemVisualEffectsRec> g_itemVisualEffectsDB;

WowClientDB<ItemVisualsRec> g_itemVisualsDB;

WowClientDB<LanguageWordsRec> g_languageWordsDB;

WowClientDB<LanguagesRec> g_languagesDB;

WowClientDB<LfgDungeonExpansionRec> g_lfgDungeonExpansionDB;

WowClientDB<LfgDungeonGroupRec> g_lfgDungeonGroupDB;

WowClientDB<LfgDungeonsRec> g_lfgDungeonsDB;

WowClientDB<LiquidTypeRec> g_liquidTypeDB;

WowClientDB<LiquidMaterialRec> g_liquidMaterialDB;

WowClientDB<LoadingScreensRec> g_loadingScreensDB;

WowClientDB<LoadingScreenTaxiSplinesRec> g_loadingScreenTaxiSplinesDB;

WowClientDB<LockRec> g_lockDB;

WowClientDB<LockTypeRec> g_lockTypeDB;

WowClientDB<MailTemplateRec> g_mailTemplateDB;

WowClientDB<MapRec> g_mapDB;

WowClientDB<MapDifficultyRec> g_mapDifficultyDB;

WowClientDB<MaterialRec> g_materialDB;

WowClientDB<MovieRec> g_movieDB;

WowClientDB<MovieFileDataRec> g_movieFileDataDB;

WowClientDB<MovieVariationRec> g_movieVariationDB;

WowClientDB<NameGenRec> g_nameGenDB;

WowClientDB<NPCSoundsRec> g_npcSoundsDB;

WowClientDB<NamesProfanityRec> g_namesProfanityDB;

WowClientDB<NamesReservedRec> g_namesReservedDB;

WowClientDB<OverrideSpellDataRec> g_overrideSpellDataDB;

WowClientDB<PackageRec> g_packageDB;

WowClientDB<PageTextMaterialRec> g_pageTextMaterialDB;

WowClientDB<PaperDollItemFrameRec> g_paperDollItemFrameDB;

WowClientDB<ParticleColorRec> g_particleColorDB;

WowClientDB<PetPersonalityRec> g_petPersonalityDB;

WowClientDB<PowerDisplayRec> g_powerDisplayDB;

WowClientDB<PvpDifficultyRec> g_pvpDifficultyDB;

WowClientDB<QuestFactionRewardRec> g_questFactionRewardDB;

WowClientDB<QuestInfoRec> g_questInfoDB;

WowClientDB<QuestSortRec> g_questSortDB;

WowClientDB<QuestXPRec> g_questXPDB;

WowClientDB<ResistancesRec> g_resistancesDB;

WowClientDB<RandPropPointsRec> g_randPropPointsDB;

WowClientDB<ScalingStatDistributionRec> g_scalingStatDistributionDB;

WowClientDB<ScalingStatValuesRec> g_scalingStatValuesDB;

WowClientDB<ScreenEffectRec> g_screenEffectDB;

WowClientDB<ServerMessagesRec> g_serverMessagesDB;

WowClientDB<SheatheSoundLookupsRec> g_sheatheSoundLookupsDB;

WowClientDB<SkillCostsDataRec> g_skillCostsDataDB;

WowClientDB<SkillLineAbilityRec> g_skillLineAbilityDB;

WowClientDB<SkillLineCategoryRec> g_skillLineCategoryDB;

WowClientDB<SkillLineRec> g_skillLineDB;

WowClientDB<SkillRaceClassInfoRec> g_skillRaceClassInfoDB;

WowClientDB<SkillTiersRec> g_skillTiersDB;

WowClientDB<SoundAmbienceRec> g_soundAmbienceDB;

WowClientDB<SoundEntriesRec> g_soundEntriesDB;

WowClientDB<SoundEmittersRec> g_soundEmittersDB;

WowClientDB<SoundProviderPreferencesRec> g_soundProviderPreferencesDB;

WowClientDB<SoundSamplePreferencesRec> g_soundSamplePreferencesDB;

WowClientDB<SoundWaterTypeRec> g_soundWaterTypeDB;

WowClientDB<SpamMessagesRec> g_spamMessagesDB;

WowClientDB<SpellCastTimesRec> g_spellCastTimesDB;

WowClientDB<SpellCategoryRec> g_spellCategoryDB;

WowClientDB<SpellChainEffectsRec> g_spellChainEffectsDB;

WowClientDB<SpellDescriptionVariablesRec> g_spellDescriptionVariablesDB;

WowClientDB<SpellDifficultyRec> g_spellDifficultyDB;

WowClientDB<SpellDispelTypeRec> g_spellDispelTypeDB;

WowClientDB<SpellDurationRec> g_spellDurationDB;

WowClientDB<SpellEffectCameraShakesRec> g_spellEffectCameraShakesDB;

WowClientDB<SpellFocusObjectRec> g_spellFocusObjectDB;

WowClientDB<SpellIconRec> g_spellIconDB;

WowClientDB<SpellItemEnchantmentRec> g_spellItemEnchantmentDB;

WowClientDB<SpellItemEnchantmentConditionRec> g_spellItemEnchantmentConditionDB;

WowClientDB<SpellMechanicRec> g_spellMechanicDB;

WowClientDB<SpellMissileRec> g_spellMissileDB;

WowClientDB<SpellMissileMotionRec> g_spellMissileMotionDB;

WowClientDB<SpellRadiusRec> g_spellRadiusDB;

WowClientDB<SpellRangeRec> g_spellRangeDB;

WowClientDB<SpellRuneCostRec> g_spellRuneCostDB;

WowClientDB_RLE<SpellRec> g_spellDB;

WowClientDB<SpellShapeshiftFormRec> g_spellShapeshiftFormDB;

WowClientDB<SpellVisualEffectNameRec> g_spellVisualEffectNameDB;

WowClientDB<SpellVisualKitRec> g_spellVisualKitDB;

WowClientDB<SpellVisualKitAreaModelRec> g_spellVisualKitAreaModelDB;

WowClientDB<SpellVisualKitModelAttachRec> g_spellVisualKitModelAttachDB;

WowClientDB<SpellVisualRec> g_spellVisualDB;

WowClientDB<StableSlotPricesRec> g_stableSlotPricesDB;

WowClientDB<StationeryRec> g_stationeryDB;

WowClientDB<StringLookupsRec> g_stringLookupsDB;

WowClientDB<SummonPropertiesRec> g_summonPropertiesDB;

WowClientDB<TalentRec> g_talentDB;

WowClientDB<TalentTabRec> g_talentTabDB;

WowClientDB<TaxiNodesRec> g_taxiNodesDB;

WowClientDB<TaxiPathNodeRec> g_taxiPathNodeDB;

WowClientDB<TaxiPathRec> g_taxiPathDB;

WowClientDB<TeamContributionPointsRec> g_teamContributionPointsDB;

WowClientDB<TerrainTypeRec> g_terrainTypeDB;

WowClientDB<TerrainTypeSoundsRec> g_terrainTypeSoundsDB;

WowClientDB<TotemCategoryRec> g_totemCategoryDB;

WowClientDB<TransportAnimationRec> g_transportAnimationDB;

WowClientDB<TransportPhysicsRec> g_transportPhysicsDB;

WowClientDB<TransportRotationRec> g_transportRotationDB;

WowClientDB<UISoundLookupsRec> g_uiSoundLookupsDB;

WowClientDB<UnitBloodLevelsRec> g_unitBloodLevelsDB;

WowClientDB<UnitBloodRec> g_unitBloodDB;

WowClientDB<VehicleRec> g_vehicleDB;

WowClientDB<VehicleSeatRec> g_vehicleSeatDB;

WowClientDB<VehicleUIIndicatorRec> g_vehicleUIIndicatorDB;

WowClientDB<VehicleUIIndSeatRec> g_vehicleUIIndSeatDB;

WowClientDB<VocalUISoundsRec> g_vocalUISoundsDB;

WowClientDB<WMOAreaTableRec> g_wmoAreaTableDB;

WowClientDB<WeaponImpactSoundsRec> g_weaponImpactSoundsDB;

WowClientDB<WeaponSwingSounds2Rec> g_weaponSwingSounds2DB;

WowClientDB<WeatherRec> g_weatherDB;

WowClientDB<WorldMapAreaRec> g_worldMapAreaDB;

WowClientDB<WorldMapContinentRec> g_worldMapContinentDB;

WowClientDB<WorldMapOverlayRec> g_worldMapOverlayDB;

WowClientDB<WorldMapTransformsRec> g_worldMapTransformsDB;

WowClientDB<WorldSafeLocsRec> g_worldSafeLocsDB;

WowClientDB<WorldStateUIRec> g_worldStateUIDB;

WowClientDB<ZoneIntroMusicTableRec> g_zoneIntroMusicTableDB;

WowClientDB<ZoneMusicRec> g_zoneMusicDB;

WowClientDB<WorldStateZoneSoundsRec> g_worldStateZoneSoundsDB;

WowClientDB<WorldChunkSoundsRec> g_worldChunkSoundsDB;

WowClientDB<SoundEntriesAdvancedRec> g_soundEntriesAdvancedDB;

WowClientDB<ObjectEffectRec> g_objectEffectDB;

WowClientDB<ObjectEffectGroupRec> g_objectEffectGroupDB;

WowClientDB<ObjectEffectModifierRec> g_objectEffectModifierDB;

WowClientDB<ObjectEffectPackageRec> g_objectEffectPackageDB;

WowClientDB<ObjectEffectPackageElemRec> g_objectEffectPackageElemDB;

WowClientDB<SoundFilterRec> g_soundFilterDB;

WowClientDB<SoundFilterElemRec> g_soundFilterElemDB;

WowClientDB_RLE<LightIntBandRec> g_lightIntBandDB;

WowClientDB_RLE<LightFloatBandRec> g_lightFloatBandDB;


static void StaticDBLoadAll(void (WowClientDB_Base::*loadFunction)(const char*, int32_t)) {
    (g_achievementDB.*loadFunction)(__FILE__, __LINE__);
    (g_achievement_CriteriaDB.*loadFunction)(__FILE__, __LINE__);
    (g_achievement_CategoryDB.*loadFunction)(__FILE__, __LINE__);
    (g_animationDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_areaGroupDB.*loadFunction)(__FILE__, __LINE__);
    (g_areaPOIDB.*loadFunction)(__FILE__, __LINE__);
    (g_areaTableDB.*loadFunction)(__FILE__, __LINE__);
    (g_areaTriggerDB.*loadFunction)(__FILE__, __LINE__);
    (g_attackAnimKitsDB.*loadFunction)(__FILE__, __LINE__);
    (g_attackAnimTypesDB.*loadFunction)(__FILE__, __LINE__);
    (g_auctionHouseDB.*loadFunction)(__FILE__, __LINE__);
    (g_bankBagSlotPricesDB.*loadFunction)(__FILE__, __LINE__);
    (g_bannedAddOnsDB.*loadFunction)(__FILE__, __LINE__);
    (g_barberShopStyleDB.*loadFunction)(__FILE__, __LINE__);
    (g_battlemasterListDB.*loadFunction)(__FILE__, __LINE__);
    (g_cameraShakesDB.*loadFunction)(__FILE__, __LINE__);
    (g_cfg_CategoriesDB.*loadFunction)(__FILE__, __LINE__);
    (g_cfg_ConfigsDB.*loadFunction)(__FILE__, __LINE__);
    (g_charBaseInfoDB.*loadFunction)(__FILE__, __LINE__);
    (g_charHairGeosetsDB.*loadFunction)(__FILE__, __LINE__);
    (g_charSectionsDB.*loadFunction)(__FILE__, __LINE__);
    (g_charStartOutfitDB.*loadFunction)(__FILE__, __LINE__);
    (g_charTitlesDB.*loadFunction)(__FILE__, __LINE__);
    (g_characterFacialHairStylesDB.*loadFunction)(__FILE__, __LINE__);
    (g_chatChannelsDB.*loadFunction)(__FILE__, __LINE__);
    (g_chatProfanityDB.*loadFunction)(__FILE__, __LINE__);
    (g_chrClassesDB.*loadFunction)(__FILE__, __LINE__);
    (g_chrRacesDB.*loadFunction)(__FILE__, __LINE__);
    (g_cinematicCameraDB.*loadFunction)(__FILE__, __LINE__);
    (g_cinematicSequencesDB.*loadFunction)(__FILE__, __LINE__);
    (g_creatureDisplayInfoDB.*loadFunction)(__FILE__, __LINE__);
    (g_creatureDisplayInfoExtraDB.*loadFunction)(__FILE__, __LINE__);
    (g_creatureFamilyDB.*loadFunction)(__FILE__, __LINE__);
    (g_creatureModelDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_creatureMovementInfoDB.*loadFunction)(__FILE__, __LINE__);
    (g_creatureSoundDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_creatureSpellDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_creatureTypeDB.*loadFunction)(__FILE__, __LINE__);
    (g_currencyTypesDB.*loadFunction)(__FILE__, __LINE__);
    (g_currencyCategoryDB.*loadFunction)(__FILE__, __LINE__);
    (g_danceMovesDB.*loadFunction)(__FILE__, __LINE__);
    (g_deathThudLookupsDB.*loadFunction)(__FILE__, __LINE__);
    (g_destructibleModelDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_dungeonEncounterDB.*loadFunction)(__FILE__, __LINE__);
    (g_dungeonMapDB.*loadFunction)(__FILE__, __LINE__);
    (g_dungeonMapChunkDB.*loadFunction)(__FILE__, __LINE__);
    (g_durabilityCostsDB.*loadFunction)(__FILE__, __LINE__);
    (g_durabilityQualityDB.*loadFunction)(__FILE__, __LINE__);
    (g_emotesDB.*loadFunction)(__FILE__, __LINE__);
    (g_emotesTextDB.*loadFunction)(__FILE__, __LINE__);
    (g_emotesTextDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_emotesTextSoundDB.*loadFunction)(__FILE__, __LINE__);
    (g_environmentalDamageDB.*loadFunction)(__FILE__, __LINE__);
    (g_exhaustionDB.*loadFunction)(__FILE__, __LINE__);
    (g_factionDB.*loadFunction)(__FILE__, __LINE__);
    (g_factionGroupDB.*loadFunction)(__FILE__, __LINE__);
    (g_factionTemplateDB.*loadFunction)(__FILE__, __LINE__);
    (g_fileDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_footprintTexturesDB.*loadFunction)(__FILE__, __LINE__);
    (g_footstepTerrainLookupDB.*loadFunction)(__FILE__, __LINE__);
    (g_gameObjectArtKitDB.*loadFunction)(__FILE__, __LINE__);
    (g_gameObjectDisplayInfoDB.*loadFunction)(__FILE__, __LINE__);
    (g_gameTablesDB.*loadFunction)(__FILE__, __LINE__);
    (g_gameTipsDB.*loadFunction)(__FILE__, __LINE__);
    (g_gemPropertiesDB.*loadFunction)(__FILE__, __LINE__);
    (g_glyphPropertiesDB.*loadFunction)(__FILE__, __LINE__);
    (g_glyphSlotDB.*loadFunction)(__FILE__, __LINE__);
    (g_gmSurveyAnswersDB.*loadFunction)(__FILE__, __LINE__);
    (g_gmSurveyCurrentSurveyDB.*loadFunction)(__FILE__, __LINE__);
    (g_gmSurveyQuestionsDB.*loadFunction)(__FILE__, __LINE__);
    (g_gmSurveySurveysDB.*loadFunction)(__FILE__, __LINE__);
    (g_gmTicketCategoryDB.*loadFunction)(__FILE__, __LINE__);
    (g_groundEffectDoodadDB.*loadFunction)(__FILE__, __LINE__);
    (g_groundEffectTextureDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtBarberShopCostBaseDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtCombatRatingsDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtChanceToMeleeCritDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtChanceToMeleeCritBaseDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtChanceToSpellCritDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtChanceToSpellCritBaseDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtNPCManaCostScalerDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtOCTClassCombatRatingScalarDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtOCTRegenHPDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtOCTRegenMPDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtRegenHPPerSptDB.*loadFunction)(__FILE__, __LINE__);
    (g_gtRegenMPPerSptDB.*loadFunction)(__FILE__, __LINE__);
    (g_helmetGeosetVisDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_holidayDescriptionsDB.*loadFunction)(__FILE__, __LINE__);
    (g_holidayNamesDB.*loadFunction)(__FILE__, __LINE__);
    (g_holidaysDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemBagFamilyDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemClassDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemCondExtCostsDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemDisplayInfoDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemExtendedCostDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemGroupSoundsDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemLimitCategoryDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemPetFoodDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemPurchaseGroupDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemRandomPropertiesDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemRandomSuffixDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemSetDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemSubClassDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemSubClassMaskDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemVisualEffectsDB.*loadFunction)(__FILE__, __LINE__);
    (g_itemVisualsDB.*loadFunction)(__FILE__, __LINE__);
    (g_languageWordsDB.*loadFunction)(__FILE__, __LINE__);
    (g_languagesDB.*loadFunction)(__FILE__, __LINE__);
    (g_lfgDungeonExpansionDB.*loadFunction)(__FILE__, __LINE__);
    (g_lfgDungeonGroupDB.*loadFunction)(__FILE__, __LINE__);
    (g_lfgDungeonsDB.*loadFunction)(__FILE__, __LINE__);
    (g_lightFloatBandDB.*loadFunction)(__FILE__, __LINE__);
    (g_lightIntBandDB.*loadFunction)(__FILE__, __LINE__);
    (g_liquidTypeDB.*loadFunction)(__FILE__, __LINE__);
    (g_liquidMaterialDB.*loadFunction)(__FILE__, __LINE__);
    (g_loadingScreensDB.*loadFunction)(__FILE__, __LINE__);
    (g_loadingScreenTaxiSplinesDB.*loadFunction)(__FILE__, __LINE__);
    (g_lockDB.*loadFunction)(__FILE__, __LINE__);
    (g_lockTypeDB.*loadFunction)(__FILE__, __LINE__);
    (g_mailTemplateDB.*loadFunction)(__FILE__, __LINE__);
    (g_mapDB.*loadFunction)(__FILE__, __LINE__);
    (g_mapDifficultyDB.*loadFunction)(__FILE__, __LINE__);
    (g_materialDB.*loadFunction)(__FILE__, __LINE__);
    (g_movieDB.*loadFunction)(__FILE__, __LINE__);
    (g_movieFileDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_movieVariationDB.*loadFunction)(__FILE__, __LINE__);
    (g_nameGenDB.*loadFunction)(__FILE__, __LINE__);
    (g_npcSoundsDB.*loadFunction)(__FILE__, __LINE__);
    (g_namesProfanityDB.*loadFunction)(__FILE__, __LINE__);
    (g_namesReservedDB.*loadFunction)(__FILE__, __LINE__);
    (g_overrideSpellDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_packageDB.*loadFunction)(__FILE__, __LINE__);
    (g_pageTextMaterialDB.*loadFunction)(__FILE__, __LINE__);
    (g_paperDollItemFrameDB.*loadFunction)(__FILE__, __LINE__);
    (g_particleColorDB.*loadFunction)(__FILE__, __LINE__);
    (g_petPersonalityDB.*loadFunction)(__FILE__, __LINE__);
    (g_powerDisplayDB.*loadFunction)(__FILE__, __LINE__);
    (g_pvpDifficultyDB.*loadFunction)(__FILE__, __LINE__);
    (g_questFactionRewardDB.*loadFunction)(__FILE__, __LINE__);
    (g_questInfoDB.*loadFunction)(__FILE__, __LINE__);
    (g_questSortDB.*loadFunction)(__FILE__, __LINE__);
    (g_questXPDB.*loadFunction)(__FILE__, __LINE__);
    (g_resistancesDB.*loadFunction)(__FILE__, __LINE__);
    (g_randPropPointsDB.*loadFunction)(__FILE__, __LINE__);
    (g_scalingStatDistributionDB.*loadFunction)(__FILE__, __LINE__);
    (g_scalingStatValuesDB.*loadFunction)(__FILE__, __LINE__);
    (g_screenEffectDB.*loadFunction)(__FILE__, __LINE__);
    (g_serverMessagesDB.*loadFunction)(__FILE__, __LINE__);
    (g_sheatheSoundLookupsDB.*loadFunction)(__FILE__, __LINE__);
    (g_skillCostsDataDB.*loadFunction)(__FILE__, __LINE__);
    (g_skillLineAbilityDB.*loadFunction)(__FILE__, __LINE__);
    (g_skillLineCategoryDB.*loadFunction)(__FILE__, __LINE__);
    (g_skillLineDB.*loadFunction)(__FILE__, __LINE__);
    (g_skillRaceClassInfoDB.*loadFunction)(__FILE__, __LINE__);
    (g_skillTiersDB.*loadFunction)(__FILE__, __LINE__);
    (g_soundAmbienceDB.*loadFunction)(__FILE__, __LINE__);
    (g_soundEmittersDB.*loadFunction)(__FILE__, __LINE__);
    (g_soundEntriesDB.*loadFunction)(__FILE__, __LINE__);
    (g_soundProviderPreferencesDB.*loadFunction)(__FILE__, __LINE__);
    (g_soundSamplePreferencesDB.*loadFunction)(__FILE__, __LINE__);
    (g_soundWaterTypeDB.*loadFunction)(__FILE__, __LINE__);
    (g_spamMessagesDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellCastTimesDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellCategoryDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellChainEffectsDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellDescriptionVariablesDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellDifficultyDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellDispelTypeDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellDurationDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellEffectCameraShakesDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellFocusObjectDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellIconDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellItemEnchantmentDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellItemEnchantmentConditionDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellMechanicDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellMissileDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellMissileMotionDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellRadiusDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellRangeDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellRuneCostDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellShapeshiftFormDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellVisualDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellVisualEffectNameDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellVisualKitDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellVisualKitAreaModelDB.*loadFunction)(__FILE__, __LINE__);
    (g_spellVisualKitModelAttachDB.*loadFunction)(__FILE__, __LINE__);
    (g_stableSlotPricesDB.*loadFunction)(__FILE__, __LINE__);
    (g_stationeryDB.*loadFunction)(__FILE__, __LINE__);
    (g_stringLookupsDB.*loadFunction)(__FILE__, __LINE__);
    (g_summonPropertiesDB.*loadFunction)(__FILE__, __LINE__);
    (g_talentDB.*loadFunction)(__FILE__, __LINE__);
    (g_talentTabDB.*loadFunction)(__FILE__, __LINE__);
    (g_taxiNodesDB.*loadFunction)(__FILE__, __LINE__);
    (g_taxiPathDB.*loadFunction)(__FILE__, __LINE__);
    (g_taxiPathNodeDB.*loadFunction)(__FILE__, __LINE__);
    (g_teamContributionPointsDB.*loadFunction)(__FILE__, __LINE__);
    (g_terrainTypeDB.*loadFunction)(__FILE__, __LINE__);
    (g_terrainTypeSoundsDB.*loadFunction)(__FILE__, __LINE__);
    (g_totemCategoryDB.*loadFunction)(__FILE__, __LINE__);
    (g_transportAnimationDB.*loadFunction)(__FILE__, __LINE__);
    (g_transportPhysicsDB.*loadFunction)(__FILE__, __LINE__);
    (g_transportRotationDB.*loadFunction)(__FILE__, __LINE__);
    (g_uiSoundLookupsDB.*loadFunction)(__FILE__, __LINE__);
    (g_unitBloodDB.*loadFunction)(__FILE__, __LINE__);
    (g_unitBloodLevelsDB.*loadFunction)(__FILE__, __LINE__);
    (g_vehicleDB.*loadFunction)(__FILE__, __LINE__);
    (g_vehicleSeatDB.*loadFunction)(__FILE__, __LINE__);
    (g_vehicleUIIndicatorDB.*loadFunction)(__FILE__, __LINE__);
    (g_vehicleUIIndSeatDB.*loadFunction)(__FILE__, __LINE__);
    (g_vocalUISoundsDB.*loadFunction)(__FILE__, __LINE__);
    (g_wmoAreaTableDB.*loadFunction)(__FILE__, __LINE__);
    (g_weaponImpactSoundsDB.*loadFunction)(__FILE__, __LINE__);
    (g_weaponSwingSounds2DB.*loadFunction)(__FILE__, __LINE__);
    (g_weatherDB.*loadFunction)(__FILE__, __LINE__);
    (g_worldMapAreaDB.*loadFunction)(__FILE__, __LINE__);
    (g_worldMapTransformsDB.*loadFunction)(__FILE__, __LINE__);
    (g_worldMapContinentDB.*loadFunction)(__FILE__, __LINE__);
    (g_worldMapOverlayDB.*loadFunction)(__FILE__, __LINE__);
    (g_worldSafeLocsDB.*loadFunction)(__FILE__, __LINE__);
    (g_worldStateUIDB.*loadFunction)(__FILE__, __LINE__);
    (g_zoneIntroMusicTableDB.*loadFunction)(__FILE__, __LINE__);
    (g_zoneMusicDB.*loadFunction)(__FILE__, __LINE__);
    (g_worldStateZoneSoundsDB.*loadFunction)(__FILE__, __LINE__);
    (g_worldChunkSoundsDB.*loadFunction)(__FILE__, __LINE__);
    (g_soundEntriesAdvancedDB.*loadFunction)(__FILE__, __LINE__);
    (g_objectEffectDB.*loadFunction)(__FILE__, __LINE__);
    (g_objectEffectGroupDB.*loadFunction)(__FILE__, __LINE__);
    (g_objectEffectModifierDB.*loadFunction)(__FILE__, __LINE__);
    (g_objectEffectPackageDB.*loadFunction)(__FILE__, __LINE__);
    (g_objectEffectPackageElemDB.*loadFunction)(__FILE__, __LINE__);
    (g_soundFilterDB.*loadFunction)(__FILE__, __LINE__);
    (g_soundFilterElemDB.*loadFunction)(__FILE__, __LINE__);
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

/**
 * Gives a stand-in to each creature display whose model has no row: the first display that has one, as for a display
 * that is not in the table at all. Who reads a display goes on to its model and counts on finding it.
 */
static void StandInForMissingModels() {
    const CreatureDisplayInfoRec* standIn = nullptr;

    for (int32_t i = 0; i < g_creatureDisplayInfoDB.GetNumRecords() && !standIn; i++) {
        const CreatureDisplayInfoRec* display = g_creatureDisplayInfoDB.GetRecordByIndex(i);
        standIn = g_creatureModelDataDB.GetRecord(display->m_modelID) ? display : nullptr;
    }

    if (!standIn) {
        return;
    }

    std::map<int32_t, uint32_t> missing;

    for (int32_t i = 0; i < g_creatureDisplayInfoDB.GetNumRecords(); i++) {
        CreatureDisplayInfoRec* display = g_creatureDisplayInfoDB.GetRecordByIndex(i);

        if (!g_creatureModelDataDB.GetRecord(display->m_modelID)) {
            missing[display->m_modelID]++;
            const int32_t id = display->m_ID;
            *display = *standIn;
            display->m_ID = id;
        }
    }

    for (const auto& [model, displays] : missing) {
        ConsoleWriteA("CreatureModelData has no row %d: %u creature displays look like display %d", WARNING_COLOR, model, displays, standIn->m_ID);
    }
}

void ClientDBInitialize() {
    CVar* cvar = CVar::Lookup("dbCompress");

    if (cvar) {
        switch (cvar->m_intValue) {
            case -1:
            case 1:
                g_clientDbPerformCompress = 1;
                break;

            case 0:
                g_clientDbPerformCompress = 0;
                break;
        }
    }

    StaticDBLoadAll(&WowClientDB_Base::Load);
    ClientTables::Load();
    CreatureTables::Join();
    StandInForMissingModels();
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
