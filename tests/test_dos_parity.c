#include "Units/REVENGE_2507_LANCE_EDITOR_INTERNAL.h"
#include "fake_backend.h"

#include <assert.h>
#include <string.h>

void RetreatTacticalCursorCell(void);
void AdvanceTacticalCampaignClock(void);
void DrawLanceFormationMarker(int16 formationCode, word16 tileColumnOffset);

/* Select the fourth row of the actual 2507 menu without interactive input. */
void OpenModalTextWindow(word16 index, word16 clear)
{
	assert(index == UNIT_SELECTION_TEXT_WINDOW_INDEX && clear);
}
void RestoreModalTextWindow(void) {}
void FlushPendingInput(void) {}
int16 RunSingleUiRegionSelection(int16 index)
{
	assert(index == UNIT_SELECTION_UI_REGION_INDEX);
	return 3;
}
void DrawCenteredClippedText(const char *s, word16 split, word16 x,
	word16 y, word16 width, byte fg, byte bg)
{
	(void)s; (void)split; (void)x; (void)y; (void)width; (void)fg; (void)bg;
}

static void CheckHighlight(void (*draw)(word16), word16 *row,
	word16 *colour, word16 *cached)
{
	RevengeTacticalImpactRecord *last =
		&TacticalImpactQueue[TACTICAL_IMPACT_RECORD_COUNT - 1];
	assert(*row == 0xFFFF);
	last->terminalSpriteId = 0x1234;
	*colour = 2;
	draw(3);
	assert(last->terminalSpriteId == 0xFF34 && *row == 3);
	memset(TacticalStatusRowInvalidation, 0, sizeof(TacticalStatusRowInvalidation));
	*colour = 3;
	draw(3);
	assert(*cached == 3);
	for (size_t i = 0; i < sizeof(TacticalStatusRowInvalidation); ++i)
		assert(TacticalStatusRowInvalidation[i] == 0);
	draw(4);
	for (size_t i = 0; i < sizeof(TacticalStatusRowInvalidation); ++i)
		assert(TacticalStatusRowInvalidation[i] == (i == 3 ? 0xFF : 0));
}

static void CheckVideoWrap(void)
{
	static byte backing[VIDEO_SEGMENT_BYTES];
	byte *vga = (byte *)(uintptr_t)0xA0000000UL;
	byte *pixels = fakeBackend.indexedFramebuffer;
	VideoAdapterType = ActiveVideoAdapterType = VIDEO_ADAPTER_VGA;
	/* Window 0F plus its border spans rows 152..215. */
	for (size_t i = 0; i < sizeof(backing); ++i)
		pixels[i] = (byte)(1 + i % 251);
	CopyClippedVideoRegion(0, 152, 0, 152, 40, 64, vga, backing);
	memset(pixels, 0, sizeof(backing));
	CopyClippedVideoRegion(0, 152, 0, 152, 40, 64, backing, vga);
	for (size_t i = 0; i < sizeof(backing); ++i)
	{
		int copied = i >= 152 * 320 || i < 216 * 320 - VIDEO_SEGMENT_BYTES;
		assert(pixels[i] == (copied ? (byte)(1 + i % 251) : 0));
	}
	/* Only the source crosses FFFF in this transfer. */
	CopyClippedVideoRegion(0, 204, 0, 0, 40, 1, vga, backing);
	for (size_t i = 0; i < 320; ++i)
		assert(backing[i] == pixels[(word16)(204 * 320 + i)]);
}

int main(void)
{
	RevengeUnitRecord unit = {0};
	const byte *omni = UnitClassTypeLists[UNIT_CLASS_OMNI_INDEX];
	assert(TacticalSelectedUnitIndex == 0xFFFF);
	MouseInputDisabled = TRUE;
	CheckVideoWrap();
	VideoFramebuffer = ActiveRenderTarget = fakeBackend.indexedFramebuffer;
	CheckHighlight(UpdatePrimaryUnitStatusRowHighlight, &PrimaryStatusRow,
		&PrimaryStatusHighlightColor, &CachedPrimaryStatusHighlightColor);
	CheckHighlight(UpdateSecondaryUnitStatusRowHighlight, &SecondaryStatusRow,
		&SecondaryStatusHighlightColor, &CachedSecondaryStatusHighlightColor);
	assert(UnitClassTypeLists[UNIT_CLASS_MENU_CANCEL_INDEX] == NULL);
	ActiveFontLineHeight = 8;
	UnitEditorAllegiance = 0;
	assert(SelectUnitTypeFromList(omni) == -1);
	assert(UiRegionTable[UNIT_SELECTION_UI_REGION_INDEX].rowCount == 4);
	assert(SelectUnitTypeFromList(UnitClassTypeLists[0]) == 3);
	UnitEditorAllegiance = UNIT_ALLEGIANCE_ENEMY;
	assert(SelectUnitTypeFromList(omni) == 0x41);
	assert(UiRegionTable[UNIT_SELECTION_UI_REGION_INDEX].rowCount == 5);

	TacticalCursorViewportX = TacticalCursorViewportY = 0;
	RetreatTacticalCursorCell();
	assert(TacticalCursorViewportX == 18 && TacticalCursorViewportY == 11);
	TacticalClockSubtick = 55;
	AdvanceTacticalCampaignClock();
	assert(CampaignClockState[2] == 57);
	CampaignClockState[2] = 9;
	assert(TacticalClockSubtick == 9);

	unit.deploymentState = 1;
	unit.currentArmor[0] = 0xFF;
	unit.maximumArmor[10] = 0x80;
	CalculateUnitDurabilityTotals(&unit);
	assert(CurrentUnitDurabilityTotal == -1 && MaximumUnitDurabilityTotal == -128);
	unit.damageModel = UNIT_DAMAGE_MODEL_INFANTRY;
	unit.currentDurability[10] = 5;
	unit.maximumDurability[10] = 0xFE;
	CalculateUnitDurabilityTotals(&unit);
	assert(CurrentUnitDurabilityTotal == 4 && MaximumUnitDurabilityTotal == -2);
	assert(sizeof(FormationOffsetTable) == 40 * 6);
	DrawLanceFormationMarker(0x7F, 0);
	return 0;
}
