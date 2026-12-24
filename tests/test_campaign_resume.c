#include "Tactical/REVENGE_1A1F_INTERNAL.h"
void PromoteReserveUnitsForCampaignStage(void);

#include "revenge/representation.h"

#include <assert.h>
#include <string.h>

static void check_legacy_pilot_count(void)
{
	RevengeCampaignSnapshot snapshot = {0};
	memset(snapshot.state1BAD, 0xFF, sizeof(snapshot.state1BAD));
	OriginalData_RepairLegacyPilotCount(&snapshot);
	assert(snapshot.state1B8E == 0);
	snapshot.state1BAD[0] = 0x1D;
	snapshot.state1BAD[1] = 0x13;
	OriginalData_RepairLegacyPilotCount(&snapshot);
	assert(snapshot.state1B8E == 2 && snapshot.state1BAD[1] == 0x13);
	snapshot.state1B8E = 1;
	OriginalData_RepairLegacyPilotCount(&snapshot);
	assert(snapshot.state1B8E == 1);
	snapshot.state1B8E = 0;
	snapshot.state1BAD[3] = 0x1F;
	OriginalData_RepairLegacyPilotCount(&snapshot);
	assert(snapshot.state1B8E == 0);
	snapshot.state1BAD[2] = 0x80;
	OriginalData_RepairLegacyPilotCount(&snapshot);
	assert(snapshot.state1B8E == 0);
}

static void check_saved_coordinates(void)
{
	/* The scenario header inherits FFh coordinates from the loaded save. */
	SaveCampaignSnapshot.scenarioUnitMapX[0] = 46;
	SaveCampaignSnapshot.scenarioUnitMapY[23] = 95;
	assert(SavedScenarioUnitMapX[0] == 46);
	assert(SavedScenarioUnitMapY[23] == 95);
	SavedScenarioUnitMapX[23] = 17;
	assert(SaveCampaignSnapshot.scenarioUnitMapX[23] == 17);
}

static void check_unassigned_reserves(void)
{
	/* Both late campaign layouts promote reserves into active slots. */
	LiveScenarioUnits[16].tonnage = 20;
	LiveScenarioUnits[16].pilotId = REVENGE_PILOT_ID_NONE;
	LiveScenarioUnits[20] = LiveScenarioUnits[16];
	LanceAssignments[0].pilotId = LanceAssignments[8].pilotId = 1;
	CampaignStageIndex = 16;
	PromoteReserveUnitsForCampaignStage();
	assert(LanceAssignments[0].pilotId == REVENGE_PILOT_ID_NONE);
	assert(LanceAssignments[8].pilotId == REVENGE_PILOT_ID_NONE);
	LanceAssignments[4].pilotId = 1;
	CampaignStageIndex = 18;
	PromoteReserveUnitsForCampaignStage();
	assert(LanceAssignments[4].pilotId == REVENGE_PILOT_ID_NONE);
}

static void check_terrain_damage(void)
{
	static byte terrain[4] = { 1, 1, 1, 1 };
	static byte capability[2] = { 0, 1 };
	static byte packed = 0x1B; /* consecutive states 0, 1, 2, 3 */
	MapWidth = 4;
	MapHeight = 1;
	PackedTerrainDamageRowBytes = 1;
	PackedTerrainDamageMap = &packed;
	TerrainTypeMap = terrain;
	TerrainDamageCapabilityTable = capability;
	DestructibleTerrainTypeBase = 8;
	for (int16 x = 0; x < 4; ++x)
		assert(ReadTerrainDamageState(x, 0) == x);
	assert(AdvanceTerrainDamageState(2, 0, 3) == 3);
	assert(packed == 0x1F);
	assert(AdvanceTerrainDamageState(2, 0, 3) == 3);
	assert(packed == 0x1F);
	assert(AdvanceTerrainDamageState(0, 0, 3) == 1);
	assert(packed == 0x5F);
}

static void check_cleared_ground_order(void)
{
	/* SCENEN can clear the attack while the tactical target still says
	 * ground. Moving toward the route would turn this unit east. */
	static byte terrain[96 * 9];
	static byte capability[1];
	const word16 unit = 17;
	MapWidth = 96; /* Default neighbor offsets use a 96-cell row. */
	MapHeight = 9;
	TerrainTypeMap = terrain;
	TerrainDamageCapabilityTable = capability;
	ImpassableTerrainTypeMinimum = 1;
	PersistentUnitRoster[unit].deploymentState = 1;
	PersistentUnitRoster[unit].walkMovement = 8;
	TerrainImpactAnimationTypeMinimum = 2;
	TerrainImpactAnimationTypeMaximum = 3;
	TacticalClockDivider = 0xFF;
	UnitMovementHeatExponent[unit] = 1;
	UnitTacticalOrderMode[unit] = TACTICAL_ORDER_SEEK_AND_DESTROY;
	UnitAttackTarget[unit] = TACTICAL_TARGET_NONE;
	UnitTacticalTarget[unit] = TACTICAL_TARGET_MAP_CELL;
	UnitLanceFormationState[unit] = 1;
	UnitPreferredEngagementMode[unit] = 1;
	ScenarioUnitMapX[unit] = ScenarioUnitMapY[unit] = 4;
	ScenarioUnitFacing[unit] = 0;
	UnitRouteTargetMapX[unit] = 8;
	UnitRouteTargetMapY[unit] = 4;
	AdvanceUnitTacticalMovement(unit);
	assert(ScenarioUnitMapX[unit] == 3 && ScenarioUnitMapY[unit] == 3);
}

int main(void)
{
	check_legacy_pilot_count();
	check_saved_coordinates();
	SaveDirectory.raw[1] = 1;
	SaveDirectory.slots[0].occupied = 1;
	SavedSaveTransferState = 0x8000;
	assert(SaveDirectory.raw[2] == 0 && SaveDirectory.raw[3] == 0x80);
	assert(SaveDirectory.raw[1] == 1 && SaveDirectory.slots[0].occupied == 1);
	SaveDirectory.raw[3] = 0;
	assert(SavedSaveTransferState == 0);
	UnitWithdrawalState[12] = 0x80;
	UnitWithdrawalState[15] = 0x81;
	UnitWithdrawalState[20] = 0x01;
	assert(CampaignUnitThirteenAvailabilityFlag == 0x80);
	assert(CampaignUnitFifteenOverrideFlag == 0x81);
	assert(CampaignUnitFourteenAvailabilityFlag == 0x01);
	PresentationCallbackOffset = 1;
	assert(PresentScreenAndMessage(0xFFFF, 0) == 0);
	PresentationCallbackOffset = 0;
	AssignPilotRosterEntryToUnit(12, 0xFF);
	assert(PersistentUnitRoster[12].pilotId == REVENGE_PILOT_ID_NONE);
	assert(PersistentUnitRoster[12].pilotExperience == 65);
	assert(PersistentUnitRoster[12].gunneryTargetNumber == 76);
	check_unassigned_reserves();
	check_terrain_damage();
	check_cleared_ground_order();
	return 0;
}
