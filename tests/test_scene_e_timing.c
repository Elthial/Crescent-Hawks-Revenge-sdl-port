#include "Tactical/REVENGE_1A1F_INTERNAL.h"
#include "revenge/combat_data.h"
#include "revenge/random.h"

#include <assert.h>
#include <string.h>

void AdvanceTerrainEffects(word16 advanceEffects);

/* Scene E, steps 23-140. A null schedule uses the game budget. The DOS
 * counts exclude the advancing frame and cover only active intervals. */
typedef struct
{
	const char *name;
	const word16 *passes24;
	const word16 *passes134;
	int16 expectedY[3];
	int damageStep;
	byte nextRandom[5];
} Schedule;

/* 1A1F:352A. Run just the scene's one-in-55 edge attack check. */
static byte code[] = {SCENE_CREATE_RANDOM_EDGE_EFFECT, 194, 11, 55, SCENE_END};

static const word16 maxFirst[] = {28, 28, 22, 27};
static const word16 fixedFirst[] = {32, 32, 23, 33};
static const word16 fixedSecond[] = {34, 34, 35};
static const Schedule schedules[] = {
	{ "sdl", NULL, NULL, {32, 65, 98}, 140,
		{0xBF, 0x35, 0x4E, 0x0F, 0xD7} },
	{ "dos_max", maxFirst, NULL, {28, 57, 80}, 0,
		{0x36, 0x06, 0xB9, 0x29, 0x7E} },
	{ "dos_100000", fixedFirst, fixedSecond, {32, 65, 89}, 136,
		{0xF6, 0x63, 0x00, 0x62, 0x74} }
};

static void PlaceUnit(int index, byte x, byte y, byte facing)
{
	RevengeUnitRecord *unit = &PersistentUnitRoster[index];
	ScenarioUnitMapX[index] = x;
	ScenarioUnitMapY[index] = y;
	ScenarioUnitFacing[index] = facing;
	unit->deploymentState = 1;
	memset(unit->currentInternal, 14, sizeof(unit->currentInternal));
	memset(unit->maximumInternal, 14, sizeof(unit->maximumInternal));
	memset(unit->currentArmor, 26, sizeof(unit->currentArmor));
	memset(unit->maximumArmor, 26, sizeof(unit->maximumArmor));
}

static void Setup(void)
{
	static byte terrain[200 * 100];
	static byte damage[50 * 100];
	static byte capability[256];
	HostFarPointer_Register(code, sizeof(code));
	MapWidth = 200;
	MapHeight = 100;
	TerrainTypeMap = terrain;
	TerrainDamageCapabilityTable = capability;
	PackedTerrainDamageMap = damage;
	PackedTerrainDamageRowBytes = 50;
	DestructibleTerrainTypeBase = 10;
	for (int i = 0; i < 90; ++i)
		TerrainImpactAnimationRecords[i].mapX = -1;
	MouseInputDisabled = TRUE;
	TacticalOverviewActive = TRUE;
	PlaceUnit(1, 195, 90, 0);
	PlaceUnit(12, 192, 42, 4);
	/* Destroyed locations are rerolled by ApplyWeaponDamage (2D1B:1E2B). */
	PersistentUnitRoster[1].currentInternal[BATTLEMECH_LOCATION_LEFT_ARM] = 0;
	PersistentUnitRoster[1].currentInternal[BATTLEMECH_LOCATION_LEFT_TORSO] = 0;
	PersistentUnitRoster[1].currentInternal[BATTLEMECH_LOCATION_LEFT_LEG] = 0;
	PersistentUnitRoster[1].currentArmor[BATTLEMECH_ARMOR_RIGHT_LEG] = 0;
	ScenarioUnitMapX[0] = 181;
	ScenarioUnitMapY[0] = 77;

	/* Reach the winning route's step 22 without a seed override or a save. */
	for (int i = 0; i < 11622; ++i)
		GeneratePseudoRandomByte();
}

static void RollForEdgeAttack(void)
{
	SceneInstructionCursor.segment = FAR_SEGMENT(code);
	SceneInstructionCursor.offset = FAR_OFFSET(code);
	ExecuteSceneInstructions();
}

static void Replay(const Schedule *schedule)
{
	Setup();
	RollForEdgeAttack();
	assert(MapEdgeEffectCount == 1);
	assert(MapEdgeEffectQueue[0].mapX == 192);
	assert(MapEdgeEffectQueue[0].mapY == -1);
	assert(MapEdgeEffectQueue[0].edgeDirection == 2);
	assert(TacticalIdleEffectBudget(2) == 32);

	for (int step = 24; step <= 140; ++step)
	{
		word16 remaining = TacticalIdleEffectBudget(2);
		if (schedule->passes24 && step <= 27)
			remaining = schedule->passes24[step - 24];
		if (schedule->passes134 && step >= 134 && step <= 136)
			remaining = schedule->passes134[step - 134];
		while (AdvancePendingTacticalEffect(&remaining, FALSE))
			;
		AdvanceTerrainEffects(TRUE);
		RollForEdgeAttack();
		if (step <= 26)
		{
			assert(MapEdgeEffectCount == 1);
			assert(MapEdgeEffectQueue[0].mapY == schedule->expectedY[step - 24]);
		}
		if (step == 27)
		{
			assert(MapEdgeEffectCount == 0);
			assert(PersistentUnitRoster[12].currentArmor[BATTLEMECH_ARMOR_RIGHT_LEG] == 16);
			/* Unit 12 leaves the path before the next attack. Unit 0
			 * supplies the origin for the hit direction at 2007:0CFB. */
			ScenarioUnitMapX[12] = 180;
			ScenarioUnitMapX[0] = 158;
			ScenarioUnitMapY[0] = 53;
		}
		int hit = schedule->damageStep != 0 && step >= schedule->damageStep;
		assert(PersistentUnitRoster[1].currentInternal[BATTLEMECH_LOCATION_RIGHT_LEG]
			== (hit ? 11 : 14));
	}
	/* Check the stream after step 140 without exposing mutable RNG state. */
	for (size_t i = 0; i < sizeof(schedule->nextRandom); ++i)
		assert(GeneratePseudoRandomByte() == schedule->nextRandom[i]);
}

int main(int argc, char **argv)
{
	assert(argc == 2);
	for (size_t i = 0; i < sizeof(schedules) / sizeof(schedules[0]); ++i)
	{
		if (strcmp(argv[1], schedules[i].name) == 0)
		{
			Replay(&schedules[i]);
			return 0;
		}
	}
	return 1;
}
