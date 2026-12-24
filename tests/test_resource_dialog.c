#include "REVENGE.h"
#include "revenge/original_data.h"
#include "fake_backend.h"

#include <assert.h>
#include <string.h>

static int waits;
static const char *expected;

int16 ReadTranslatedKeypress(void)
{
	++waits;
	return 13;
}

void RenderFormattedText(const char *message)
{
	assert(ActiveTextWindowIndex == StartupResourceState);
	assert(ActiveTextForegroundColor == 15 && ActiveTextBackgroundColor == 12);
	assert(!strcmp(message, expected));
}

int main(void)
{
	static byte backing[VIDEO_SEGMENT_BYTES];
	static byte font[1];
	ActiveVideoAdapterType = VideoAdapterType = VIDEO_ADAPTER_VGA;
	ActiveFontResource = font;
	VideoFramebuffer = ActiveRenderTarget = fakeBackend.indexedFramebuffer;
	InvalidSaveDialogBacking = backing;
	StartupResourceState = 1;
	SelectTextWindow(0);
	memset(fakeBackend.indexedFramebuffer, 7, VIDEO_SEGMENT_BYTES);
	ResourceFiles.pendingDriveMask = 2;
	SecondaryResourceDriveEnabled = 1;
	ResourceDriveSelectionDisabled = 0;
	ResourceFiles.errorText = DosAddress_FromValue(HostFarPointer_Register(
		(void *)ResourceInsertDiskErrorText, sizeof(ResourceInsertDiskErrorText)));
	expected = "Insert disk C in drive B: and press a key...";
	DisplayResourceError();
	assert(waits == 1 && ActiveTextWindowIndex == 0);
	assert(ResourceInsertDiskErrorText[12] == '_');
	expected = "A fatal disk error has occurred.  Now returning to DOS.";
	DisplayFatalDiskError();
	assert(waits == 2 && ActiveTextWindowIndex == 0);
	assert(InvalidSaveDialogBacking == backing);
	for (size_t i = 0; i < VIDEO_SEGMENT_BYTES; ++i)
		assert(fakeBackend.indexedFramebuffer[i] == 7);
	return 0;
}
