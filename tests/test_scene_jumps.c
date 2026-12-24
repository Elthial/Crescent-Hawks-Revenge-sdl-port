#include "Tactical/REVENGE_1A1F_INTERNAL.h"

#include <assert.h>
#include <string.h>

static void StartScene(void)
{
	byte *start = LoadedSceneFile.raw + SCENE_HEADER_SIZE;
	SceneInstructionBaseOffset = SCENE_HEADER_SIZE;
	SceneInstructionCursor.segment = FAR_SEGMENT(start);
	SceneInstructionCursor.offset = FAR_OFFSET(start);
	assert(SceneInstructionCursor.segment != SCENE_DATA_SEGMENT);
}

int main(void)
{
	byte *code = LoadedSceneFile.raw + SCENE_HEADER_SIZE;
	/* If F7 switches to DS too early it reads this different, valid target. */
	static byte decoy[0x10];
	HostFarPointer_RegisterAt(decoy, sizeof(decoy), 0x3A6A0000UL);
	HostFarPointer_RegisterAt(&LoadedSceneFile, sizeof(LoadedSceneFile), 0x3A6A71A8UL);
	memset(code, SCENE_END, sizeof(LoadedSceneFile.raw) - SCENE_HEADER_SIZE);
	StartScene();
	decoy[SceneInstructionCursor.offset + 1] = 0x03;
	decoy[SceneInstructionCursor.offset + 2] = 0x02;
	code[0] = SCENE_JUMP;
	code[1] = 0x02;
	code[2] = 0x01;
	ExecuteSceneInstructions();
	assert(SceneInstructionCursor.segment == SCENE_DATA_SEGMENT);
	assert(SceneInstructionCursor.offset == 0x73D2);

	/* A taken conditional uses the same little-endian word as F7.
	 * Otherwise both bytes are skipped and the original segment survives. */
	code[0] = SCENE_BRANCH_IF_UNIT_NOT_ATTACKED;
	code[1] = 0;
	code[2] = 0x02;
	code[3] = 0x01;
	StartScene();
	UnitWasAttackedThisTick[0] = 0;
	ExecuteSceneInstructions();
	assert(SceneInstructionCursor.segment == SCENE_DATA_SEGMENT);
	assert(SceneInstructionCursor.offset == 0x73D2);
	StartScene();
	UnitWasAttackedThisTick[0] = 1;
	ExecuteSceneInstructions();
	assert(SceneInstructionCursor.segment == FAR_SEGMENT(code));
	assert(SceneInstructionCursor.offset == FAR_OFFSET(code) + 4);
	return 0;
}
