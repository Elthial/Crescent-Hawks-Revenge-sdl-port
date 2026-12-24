#include "Tactical/REVENGE_1A1F_INTERNAL.h"
#include "revenge/combat_data.h"

#include <assert.h>
#include <string.h>

void QueueTacticalProjectile(word16 attackerUnitIndex, byte weaponIndex,
	word16 targetUnitIndex, word16 shotHit);
void AdvanceTerrainEffects(word16 advanceEffects);

static unsigned Armor(void)
{
	unsigned total = 0;
	for (int i = 0; i < BATTLEMECH_ARMOR_LOCATION_COUNT; ++i)
		total += PersistentUnitRoster[15].currentArmor[i];
	return total;
}

int main(void)
{
	RevengeUnitRecord *target = &PersistentUnitRoster[15];
	word16 remaining = 32;

	/* The PC-speaker timer can be active with the digital driver idle. */
	assert(!REVENGE_SOUND_EFFECT_BUSY);
	Seg426B.SpeakerEffectServiceActive = 1;
	assert(REVENGE_SOUND_EFFECT_BUSY);
	assert(DigitalSoundBusy == 0);
	DigitalSoundBusy = 1;
	Seg426B.SpeakerEffectServiceActive = 0;
	assert(REVENGE_SOUND_EFFECT_BUSY);
	DigitalSoundBusy = 0;
	assert(!REVENGE_SOUND_EFFECT_BUSY);

	PersistentUnitRoster[0].deploymentState = target->deploymentState = 1;
	target->walkMovement = 4;
	memset(target->currentArmor, 20, sizeof(target->currentArmor));
	memset(target->maximumArmor, 20, sizeof(target->maximumArmor));
	memset(target->currentInternal, 20, sizeof(target->currentInternal));
	memset(target->maximumInternal, 20, sizeof(target->maximumInternal));
	ScenarioUnitMapX[0] = 24;
	ScenarioUnitMapY[0] = 57;
	ScenarioUnitMapX[15] = 32;
	ScenarioUnitMapY[15] = 57;

	/* Suppress VGA drawing in this headless test. The overview remains live
	 * until its viewport is being edited. */
	MouseInputDisabled = TRUE;
	TacticalOverviewActive = TRUE;
	QueueTacticalProjectile(0, WEAPON_SRM_4, 15, TRUE);
	unsigned before = Armor();
	for (int i = 0; i < 40; ++i)
		AdvanceTerrainEffects(FALSE);
	assert(TacticalProjectileCount == 1);
	assert(TacticalProjectileRecords[0].currentMapX == 24);
	TacticalOverviewViewportDirty = TRUE;
	assert(!AdvancePendingTacticalEffect(&remaining, TRUE));
	assert(remaining == 32);
	TacticalOverviewViewportDirty = FALSE;

	/* Four visible steps leave a live missile. The remaining steps must
	 * resolve against the old target position before units move again. */
	for (int i = 0; i < 4; ++i)
		assert(AdvancePendingTacticalEffect(&remaining, TRUE));
	assert(TacticalProjectileRecords[0].currentMapX == 28);
	assert(Armor() == before);
	while (AdvancePendingTacticalEffect(&remaining, FALSE))
		;
	assert(remaining == 23);
	assert(TacticalProjectileCount == 0);
	assert(Armor() == before - WeaponDefinitions[WEAPON_SRM_4].damage);
	assert(TacticalImpactQueueCount == 1);

	/* A long flight may span intervals. Redraws cannot borrow future steps. */
	QueueTacticalProjectile(0, WEAPON_SRM_4, 15, TRUE);
	remaining = 1;
	assert(AdvancePendingTacticalEffect(&remaining, FALSE));
	assert(!AdvancePendingTacticalEffect(&remaining, TRUE));
	assert(TacticalProjectileRecords[0].currentMapX == 25);
	return 0;
}
