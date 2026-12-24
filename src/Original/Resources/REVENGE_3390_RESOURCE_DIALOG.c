/* Resource callbacks stored at DS:5FBE and DS:5FC2. */
#include "REVENGE.h"
#include "revenge/original_data.h"
#include "revenge/text.h"
#include "revenge/video.h"

#include <string.h>

/* 3390:071E-097A. The segment listing labels these instructions as data.
 * The indexed host backing takes one byte per pixel for every adapter. */
void DisplayResourceError(void)
{
	word16 savedWindow = ActiveTextWindowIndex;
	word16 savedForeground, savedBackground;
	int16 left, top, right, bottom;
	byte *backing = InvalidSaveDialogBacking;
	word16 allocatedHere = backing == NULL;
	const char *message = HostFarPointer_Resolve(
		DosAddress_ToValue(ResourceFiles.errorText));
	char prompt[sizeof(ResourceInsertDiskErrorText)];

	if (message == ResourceInsertDiskErrorText)
	{
		memcpy(prompt, message, sizeof(prompt));
		prompt[0x0C] = (char)('A' + (byte)ResourceFiles.pendingDriveMask);
		if (!ResourceDriveSelectionDisabled)
			prompt[0x17] = (char)('A' + (byte)SecondaryResourceDriveEnabled);
		message = prompt;
	}

	SelectTextWindow(StartupResourceState);
	if (backing == NULL)
	{
		uint32 bytes = (uint32)ActiveTextWindowWidthTiles *
			ActiveTextWindowHeightTiles * 0x40;
		backing = AllocateFarHeapBytes(bytes);
		InvalidSaveDialogBacking = backing;
	}
	/* A host error can precede font setup or exhaust the DOS heap. */
	if (backing == NULL || ActiveFontResource == NULL)
	{
		DOS_PrintString(message);
		ReadTranslatedKeypress();
	}
	else
	{
		CopyVideoRegionToBuffer((int16)ActiveTextWindowLeftTile,
			ActiveTextWindowTopTile, ActiveTextWindowWidthTiles,
			ActiveTextWindowHeightTiles, backing);
		ClearActiveTextWindow();
		left = (int16)(ActiveTextWindowLeftTile * 8);
		top = (int16)(ActiveTextWindowTopTile * 8);
		right = (int16)(left + ActiveTextWindowWidthTiles * 8 - 1);
		bottom = (int16)(top + ActiveTextWindowHeightTiles * 8 - 1);
		DrawClippedAxisAlignedLine(left, top, right, top, 0x0F);
		DrawClippedAxisAlignedLine(left, bottom, right, bottom, 0x0F);
		DrawClippedAxisAlignedLine(left, top, left, bottom, 0x0F);
		DrawClippedAxisAlignedLine(right, top, right, bottom, 0x0F);
		AdjustActiveTextWindowMargin(0xFFFF);
		savedForeground = ActiveTextForegroundColor;
		savedBackground = ActiveTextBackgroundColor;
		ActiveTextForegroundColor = 0x0F;
		ActiveTextBackgroundColor = 0x0C;
		RenderFormattedText(message);
		ActiveTextForegroundColor = savedForeground;
		ActiveTextBackgroundColor = savedBackground;
		ReadTranslatedKeypress();
		AdjustActiveTextWindowMargin(1);
		CopyBufferToVideoRegion((int16)ActiveTextWindowLeftTile,
			ActiveTextWindowTopTile, ActiveTextWindowWidthTiles,
			ActiveTextWindowHeightTiles, backing);
	}
	SelectTextWindow(savedWindow);
	if (allocatedHere && backing != NULL)
	{
		FreeFarHeapAllocation(backing);
		InvalidSaveDialogBacking = NULL;
	}
}

/* 3390:097B-098B selects DS:61EC before calling the same dialog. */
void DisplayFatalDiskError(void)
{
	static const char fatalError[] =
		"A fatal disk error has occurred.  Now returning to DOS.";
	ResourceFiles.errorText = DosAddress_FromValue(
		HostFarPointer_Register((void *)fatalError, sizeof(fatalError)));
	DisplayResourceError();
}
