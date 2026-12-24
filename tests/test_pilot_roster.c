#include "Tactical/REVENGE_1A1F_INTERNAL.h"

#include <assert.h>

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
	return 0;
}
