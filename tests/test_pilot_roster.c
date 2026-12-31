#include "Tactical/REVENGE_1A1F_INTERNAL.h"

#include "Units/REVENGE_2507_LANCE_EDITOR_INTERNAL.h"

#include <assert.h>
#include <stddef.h>
#include <string.h>

int16 PopRandomPilotId(void);
void SelectUnitTacticalTargets(void);

/* Both training grids read three X coordinates. The third word is also
 * the right endpoint used by the horizontal strokes. Slot 15 draws the
 * fourth far pointer at DS:338C (2507:15A0). */
static void CheckTrainingRosterLayout(void)
{
	assert(offsetof(LanceEditorLayoutData, TrainingUnitGroupLeft[2]) == 0x34B4 - 0x3470);
	assert(offsetof(LanceEditorLayoutData, TrainingDeploymentFrameLeft[2]) == 0x3512 - 0x3470);
	assert(sizeof(LanceEditorLayout.TrainingUnitGroupLeft) == 3 * sizeof(word16));
	assert(sizeof(LanceEditorLayout.TrainingDeploymentFrameLeft) == 3 * sizeof(word16));
	assert(sizeof(UnitRosterColumnLabelTextTable) == 4 * sizeof(const char *));
	assert(strcmp(UnitRosterColumnLabelTextTable[15 / 5], "COMPANY") == 0);
}

static void CheckPilotPool(void)
{
	assert(CampaignState1B8C == 15 && CampaignState1B8D == 15);
	assert(CampaignState1B8E == 15 && RandomSelectionPoolCount == 15);
	CampaignState1B8E = 1;
	ReplayExtendedCampaignState[0] = 0x1A;
	assert(PopRandomPilotId() == 0x1A);
	assert(CampaignState1B8E == 0 && RandomPilotPool[0] == 0xFF);
	CampaignState1B8E = 1;
	assert(PopRandomPilotId() == -1);
	CampaignState1B8E = CampaignState1B8D;
	assert(RandomSelectionPoolCount == 15);
}

static int TargetingRan(word16 divider)
{
	TacticalClockDivider = divider;
	UnitTacticalTarget[0] = 5;
	SelectUnitTacticalTargets();
	return UnitTacticalTarget[0] == TACTICAL_TARGET_NONE;
}

/* Use the restricted firing arc to observe whether the heat gate let
 * the AI rebuild the mask. Empty arms guarantee no attack occurs. */
static int HeatGateAllows(byte heat)
{
	PersistentUnitRoster[0].currentHeat = heat;
	UnitWeaponAvailabilityMask[0] = 0x80000000UL;
	assert(!ExecuteUnitWeaponAI(0));
	return UnitWeaponAvailabilityMask[0] == 0;
}

static void CheckHeatLimits(void)
{
	static byte limits[] = { 2, 0 };
	HostFarPointer_RegisterAt(limits, sizeof(limits), 0x3A6A0421UL);
	RevengeUnitRecord *unit = &PersistentUnitRoster[0];
	unit->pilotExperience = 0x41;
	UnitTacticalOrderMode[0] = 1;
	UnitTacticalTarget[0] = 12;
	PersistentUnitRoster[12].deploymentState = 1;
	ScenarioUnitMapX[12] = 1;
	ScenarioUnitFacing[0] = (byte)((DetermineRelativeAttackDirection(
		0, 0, 1, 0) + 5) & 7);
	UnitOverburnOrCloseAssaultEnabled[0] = 0;
	assert(HeatGateAllows(0) && !HeatGateAllows(1));
	UnitOverburnOrCloseAssaultEnabled[0] = 1;
	assert(HeatGateAllows(2) && !HeatGateAllows(3));
	limits[0] = 0x80;
	assert(HeatGateAllows(0xFF));
	HostFarPointer_Reset();
}

static void CheckExperienceMasks(void)
{
	static byte stats[] = { 0x41, 0x4C };
	static byte mask[] = { 0x6A, 0x3A };
	static byte preceding[] = { 0x01, 0x00 };
	RevengeUnitRecord *unit = &PersistentUnitRoster[0];
	unit->deploymentState = 1;
	UnitAttackTarget[0] = TACTICAL_TARGET_NONE;
	UnitTacticalOrderMode[0] = 0;
	HostFarPointer_RegisterAt(stats, sizeof(stats), 0x3A6A2149UL);
	HostFarPointer_RegisterAt(mask, sizeof(mask), 0x3A6A3D78UL);
	HostFarPointer_RegisterAt(preceding, sizeof(preceding), 0x3A6A3CF4UL);
	AssignPilotRosterEntryToUnit(0, 0xFF);
	assert(unit->pilotId == REVENGE_PILOT_ID_NONE);
	assert(unit->pilotExperience == 0x41 && unit->gunneryTargetNumber == 0x4C);
	assert(TargetingRan(2) && !TargetingRan(4));
	assert(TargetingRan(0x0200));
	/* Same DS offset with the segment value from the DOSBox-X run. */
	mask[0] = 0x8C;
	assert(!TargetingRan(2) && TargetingRan(4));
	stats[0] = 0xFF;
	stats[1] = 0x33;
	AssignPilotRosterEntryToUnit(0, 0xFF);
	assert(unit->gunneryTargetNumber == 0x33);
	assert(TargetingRan(1) && !TargetingRan(2));
	unit->pilotExperience = 0;
	assert(TargetingRan(0x10) && !TargetingRan(2));
	HostFarPointer_Reset();
}

static void CheckLateAssignments(void)
{
	RevengeUnitLanceAssignment *button = &LanceAssignments[12];
	PilotCardText text;

	UnitEditorLanceGroupCount = 3;
	for (int group = 0; group < 3; ++group)
		UnitEditorLanceSlotCount[group] = 4;
	for (int slot = 0; slot < 12; ++slot)
	{
		LanceAssignments[slot].style = 6;
		LanceAssignments[slot].persistentUnitSlot = (RevengeUnitSlot)slot;
		LanceAssignments[slot].liveUnitSlot = (RevengeUnitSlot)slot;
		LanceAssignments[slot].pilotId = (RevengePilotId)(slot + 1);
	}
	InitializeLanceAssignments(3, 1);
	for (int slot = 0; slot < 12; ++slot)
	{
		assert(LanceAssignments[slot].style == 6);
		assert(LanceAssignments[slot].persistentUnitSlot == REVENGE_UNIT_SLOT_NONE);
		assert(LanceAssignments[slot].liveUnitSlot == slot);
		assert(LanceAssignments[slot].pilotId == slot + 1);
	}

	button->style = 0;
	button->persistentUnitSlot = REVENGE_UNIT_SLOT_NONE;
	button->liveUnitSlot = REVENGE_UNIT_SLOT_NONE;
	text = ResolvePilotCardText(REVENGE_PILOT_ID_NONE);
	assert(text.givenName == PilotGivenNameTextTable[0]);
	assert(text.surname == PilotSurnameTextTable[0]);
	assert(text.experience[0] == '\0');
	assert(strcmp(text.gunnery, "Regular") == 0);
	button->style = 3;
	text = ResolvePilotCardText(REVENGE_PILOT_ID_NONE);
	assert(text.surname == PilotSurnameTextTable[3]);
	text = ResolvePilotCardText(0);
	assert(text.surname == PilotSurnameTextTable[0]);
	assert(text.experience == PilotExperienceLabelTextTable[2]);
	assert(text.gunnery == PilotGunneryLabelTextTable[1]);
}

static void CheckSignedRecovery(void)
{
	static const byte before[] = { 129, 130, 1, 2, 3 };
	static const byte after[] = { 127, 0, 0, 0, 1 };
	UnitCachedWeaponCounts[15] = 2;
	for (unsigned i = 0; i < sizeof(before); ++i)
	{
		UnitWeaponRecoveryCounters[15] = before[i];
		RecalculateUnitCombatRatings(&PersistentUnitRoster[0], 0, FALSE, TRUE);
		assert(UnitWeaponRecoveryCounters[15] == after[i]);
	}
}

int main(void)
{
	unsigned experience[4] = {0};
	unsigned gunnery[5] = {0};

	for (word16 slot = 0; slot < REVENGE_PILOT_ROSTER_COUNT; ++slot)
	{
		const RevengePilotRosterRecord *pilot = &PilotRoster[slot];
		assert(pilot->identityId == (int16)slot);
		assert(pilot->experienceIndex >= 0 && pilot->experienceIndex <= 3);
		assert(pilot->gunneryIndex >= 2 && pilot->gunneryIndex <= 4);
		assert(pilot->availability == 0);
		++experience[(unsigned)pilot->experienceIndex];
		++gunnery[(unsigned)pilot->gunneryIndex];
	}
	assert(experience[0] == 8 && experience[1] == 15);
	assert(experience[2] == 14 && experience[3] == 22);
	assert(gunnery[2] == 16 && gunnery[3] == 28 && gunnery[4] == 15);

	/* SCENE1 assigns the Jenner to Anderson. Later assignments reuse the slot. */
	AssignPilotRosterEntryToUnit(0, 3);
	assert(PersistentUnitRoster[0].pilotId == 3);
	assert(PersistentUnitRoster[0].pilotExperience == 0);
	assert(PersistentUnitRoster[0].gunneryTargetNumber == 4);
	PilotRoster[0].availability = 1;
	AssignPilotRosterEntryToUnit(0, 0);
	AssignPilotRosterEntryToUnit(1, 1);
	assert(PilotRoster[0].availability == 1);
	assert(PersistentUnitRoster[0].pilotExperience == 2);
	assert(PersistentUnitRoster[0].gunneryTargetNumber == 3);
	assert(PersistentUnitRoster[1].pilotExperience == 3);
	assert(PersistentUnitRoster[1].gunneryTargetNumber == 2);
	CheckTrainingRosterLayout();
	CheckPilotPool();
	CheckExperienceMasks();
	CheckHeatLimits();
	CheckLateAssignments();
	CheckSignedRecovery();
	return 0;
}
