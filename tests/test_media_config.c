#include "REVENGE.h"
#include "revenge/original_data.h"
#include <assert.h>
#include <string.h>

word16 LoadMediaConfiguration(void);

/* Invalid records wait for a key after logging the configuration error. */
int8 TranslateKeyCode(void) { return 13; }

static const char *contents;
static byte storage[0xC8];
int16 CRT_OpenFile(const char *name, uint16 flags, ...)
{
	assert(!strcmp(name, MediaConfigurationFileName) && flags == 0x8001);
	return 5;
}
int16 CRT_CloseFile(int16 handle) { assert(handle == 5); return 0; }
int32 GetFileLength(word16 handle)
{
	assert(handle == 5);
	return (int32)strlen(contents);
}
int16 ReadFileWithTextTranslation(word16 handle, byte *buffer, word16 size)
{
	assert(handle == 5 && size == strlen(contents));
	memcpy(buffer, contents, size);
	return (int16)size;
}
byte *AllocateFarMemory(int32 size)
{
	assert(size >= 0 && size <= 0xC8);
	return storage;
}
void FreeFarMemory(byte *buffer) { assert(buffer == storage); }

int main(void)
{
	InputDeviceType = 0;
	contents = "INPUTDEVICE=KEYB\r\nINPUTDEVICE=MOUS\r\n";
	assert(LoadMediaConfiguration() && InputDeviceType == 1);
	contents = "INPUTDEVICE=KEYB\n";
	assert(LoadMediaConfiguration() && InputDeviceType == 0);
	/* DOS only dispatches newline-terminated records. */
	contents = "INPUTDEVICE=MOUS";
	assert(LoadMediaConfiguration() && InputDeviceType == 0);
	contents = "INPUTDEVICE=\n";
	assert(!LoadMediaConfiguration());
	contents = "\n";
	assert(!LoadMediaConfiguration());
	return 0;
}
