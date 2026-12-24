// REVENGE_3037_KEYBOARD.c
// Resident IRQ1 producer, ring buffer and key translator.

#include "REVENGE.h"
#include "revenge/input.h"
#include "revenge/original_data.h"
#include "revenge/platform_backend.h"

#include <stddef.h>
#include <string.h>

enum
{
	KEYBOARD_EVENT_COUNT = 0x40,
	KEYBOARD_EVENT_WRAP_MASK = 0x7F,
	KEY_ID_ASCII_TABLE_LIMIT = 0x3E,
	KEY_ID_EXTENDED_LOOKUP_FIRST = 0x4B,
	KEY_ID_ESCAPE = 0x6E,
	KEY_EXTENDED_OUTPUT_FLAG = 0x80,
	KEY_MODIFIER_SHIFT = 0x01,
	KEY_MODIFIER_CTRL = 0x02,
	KEY_MODIFIER_ALT = 0x04,
	KEY_MODIFIER_ANY_MASK = 0x07,
	KEY_CTRL_OUTPUT_MASK = 0x1F,
	KEYBOARD_ALLOW_REPEAT = 0x01,
	KEYBOARD_DISTINCT_EXTENDED = 0x02,
	KEYBOARD_MODE_FORCE_EXTENDED_TABLE = 0x0200,
	KEY_SCAN_F1 = 0x70,
	KEY_SCAN_F10 = 0x79,
	KEYCODE_F1_BASE = 0xC5,
	KEYCODE_SHIFT_F1_BASE = 0xAC,
	KEYCODE_CTRL_F1_BASE = 0xA2,
	KEYCODE_ALT_F1_BASE = 0x98,
	INTERRUPT_KEYBOARD_IRQ = 0x09,
	INTERRUPT_DOS_CTRL_BREAK = 0x23
};

static const byte KeyBitMasks[0x08] =
{
	0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80
};

static const byte CtrlTranslationBitmap[0x08] =
{
	0x00, 0x00, 0xFE, 0x87, 0xFF, 0xC0, 0x1F, 0x00
};

static const byte AsciiTranslationTable[0x3E] =
{
	0x00, 0x60, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36,
	0x37, 0x38, 0x39, 0x30, 0x2D, 0x3D, 0x00, 0x08,
	0x09, 0x71, 0x77, 0x65, 0x72, 0x74, 0x79, 0x75,
	0x69, 0x6F, 0x70, 0x5B, 0x5D, 0x5C, 0x00, 0x61,
	0x73, 0x64, 0x66, 0x67, 0x68, 0x6A, 0x6B, 0x6C,
	0x3B, 0x27, 0x5C, 0x0D, 0x00, 0x00, 0x7A, 0x78,
	0x63, 0x76, 0x62, 0x6E, 0x6D, 0x2C, 0x2E, 0x2F,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x20
};

static const byte ShiftedAsciiTranslationTable[0x3E] =
{
	0x00, 0x7E, 0x21, 0x40, 0x23, 0x24, 0x25, 0x5E,
	0x26, 0x2A, 0x28, 0x29, 0x5F, 0x2B, 0x00, 0x08,
	0x09, 0x51, 0x57, 0x45, 0x52, 0x54, 0x59, 0x55,
	0x49, 0x4F, 0x50, 0x7B, 0x7D, 0x7C, 0x00, 0x41,
	0x53, 0x44, 0x46, 0x47, 0x48, 0x4A, 0x4B, 0x4C,
	0x3A, 0x22, 0x7C, 0x0D, 0x00, 0x00, 0x5A, 0x58,
	0x43, 0x56, 0x42, 0x4E, 0x4D, 0x3C, 0x3E, 0x3F,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x20
};

static const byte ExtendedTranslationTable[0x23] =
{
	0xAE, 0xAD, 0x00, 0x00, 0xB5, 0xB9, 0xB1, 0x00,
	0xB8, 0xB0, 0xB7, 0xAF, 0x00, 0x00, 0xB3, 0x00,
	0xB9, 0xB5, 0xB1, 0x00, 0x2F, 0xB8, 0x00, 0xB0,
	0xAE, 0x2A, 0xB7, 0xB3, 0xAF, 0xAD, 0x2D, 0x2B,
	0x00, 0x0D, 0x00
};

static const byte NumericKeypadTranslationTable[0x100] =
{
	0x00, 0x37, 0x34, 0x31, 0x00, 0x2F, 0x38, 0x35,
	0x32, 0x30, 0x2A, 0x39, 0x36, 0x33, 0x2E, 0x2D,
	0x2B, 0x00, 0x0D, 0x00,
	/* SUB BL,0Fh at 3037:024E wraps IDs 4Bh-59h to F1h-FFh.
	 * CS:032E + BL then reads the code bytes at CS:041F-042D. */
	[0xF1] = 0xCC, 0x04, 0x2E, 0xF6, 0x06, 0x82, 0x01, 0x10,
	0x75, 0x08, 0x2E, 0xF6, 0x06, 0x84, 0x01
};

#pragma pack(push, 1)
typedef struct KeyboardRuntime
{
	word16 events[KEYBOARD_EVENT_COUNT]; /* CS:007C */
	word16 readOffset; /* CS:00FC */
	word16 writeOffset; /* CS:00FE */
	word16 translationMode; /* CS:0100 */
	word16 modeFlags; /* CS:0102 */
} KeyboardRuntime;
#pragma pack(pop)

_Static_assert(sizeof(KeyboardRuntime) == 0x88,
	"The reconstructed CS:007C-0103 keyboard runtime block must be exact.");
_Static_assert(offsetof(KeyboardRuntime, readOffset) == 0x80,
	"The keyboard read offset must remain at CS:00FC.");
_Static_assert(offsetof(KeyboardRuntime, translationMode) == 0x84,
	"The translation mode must remain at CS:0100.");

static KeyboardRuntime Keyboard =
{
	{ 0x0000 },
	0x0000,
	0x0000,
	0x0110,
	0x0000
};
static uint32 SavedKeyboardInterruptVector; /* CS:018F */
static uint32 SavedCtrlBreakInterruptVector; /* CS:0193 */

static byte PressedKeys[0x10]; /* CS:017D */

/* 3037:046D-04C0 seeds held modifiers without queuing make codes. */
void InitializeKeyboardModifiers(byte biosFlags, byte extendedFlags, byte enhancedFlags)
{
	memset(PressedKeys, 0, sizeof(PressedKeys));
	Keyboard.modeFlags = ((biosFlags & 0x40) ? KEYBOARD_LOCK_CAPS : 0) |
		((biosFlags & 0x20) ? KEYBOARD_LOCK_NUM : 0);
	PressedKeys[5] = (biosFlags & 2) ? 0x10 : 0;
	PressedKeys[7] = ((biosFlags & 1) << 1) | ((extendedFlags & 3) << 2) |
		((enhancedFlags & 8) ? 0x40 : 0);
	PressedKeys[8] = (enhancedFlags & 4) ? 1 : 0;
}

void QueueRawKeypress(word16 rawKeypress)
{
	word16 next = (Keyboard.writeOffset + 0x02) & KEYBOARD_EVENT_WRAP_MASK;
	if (next != Keyboard.readOffset)
	{
		Keyboard.events[Keyboard.writeOffset >> 1] = rawKeypress;
		Keyboard.writeOffset = next;
	}
}

// 3037:0510. The host supplies a set-1 make/break byte, optionally
// prefixed by E0h in the high byte, and the BIOS lock state.
void HandleKeyboardScanCode(word16 scanCode, word16 lockFlags)
{
	static const byte scanCodeTranslation[0x59] =
	{
		0x7F, 0x6E, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
		0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0F, 0x10,
		0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18,
		0x19, 0x1A, 0x1B, 0x1C, 0x2B, 0x3A, 0x1F, 0x20,
		0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28,
		0x29, 0x01, 0x2C, 0x1D, 0x2E, 0x2F, 0x30, 0x31,
		0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x39, 0x64,
		0x3C, 0x3D, 0x1E, 0x70, 0x71, 0x72, 0x73, 0x74,
		0x75, 0x76, 0x77, 0x78, 0x79, 0x5A, 0x7D, 0x5B,
		0x60, 0x65, 0x69, 0x5C, 0x61, 0x66, 0x6A, 0x5D,
		0x62, 0x67, 0x63, 0x68, 0x7F, 0x7F, 0x7F, 0x7A,
		0x7B
	};
	/* Parallel scan, physical and compatibility tables at CS:004C-007B. */
	static const byte extended[0x10][3] =
	{
		{0x38, 0x3E, 0x3C}, {0x1D, 0x40, 0x3A}, {0x52, 0x4B, 0x63},
		{0x53, 0x4C, 0x68}, {0x4B, 0x4F, 0x5C}, {0x47, 0x50, 0x5B},
		{0x4F, 0x51, 0x5D}, {0x48, 0x53, 0x60}, {0x50, 0x54, 0x62},
		{0x49, 0x55, 0x65}, {0x51, 0x56, 0x67}, {0x4D, 0x59, 0x66},
		{0x35, 0x5F, 0x37}, {0x1C, 0x6C, 0x2B}, {0x37, 0x7C, 0x7C},
		{0x46, 0x00, 0x00}
	};
	static const byte numBitmap[0x10] = { [0x0B] = 0x38, 0xEF, 0x01 };
	byte scan = scanCode & 0x7F;
	byte keyId;
	byte physical;
	byte modifiers = 0;
	byte compatibility = HIGH_BYTE(scanCode) == 0xE0 &&
		(Keyboard.translationMode & KEYBOARD_DISTINCT_EXTENDED) == 0;
	Keyboard.modeFlags = lockFlags;
	if (HIGH_BYTE(scanCode) == 0xE0)
	{
		byte i = 0;
		while (i < 0x10 && extended[i][0] != scan)
			++i;
		if (i == 0x10)
			return;
		physical = extended[i][1];
		keyId = compatibility ? extended[i][2] : physical;
	}
	else
	{
		if (scan == 0 || scan >= sizeof(scanCodeTranslation))
			return;
		physical = keyId = scanCodeTranslation[scan];
	}

	byte index = physical >> 3;
	byte mask = KeyBitMasks[physical & 7];
	if ((scanCode & 0x80) != 0)
	{
		PressedKeys[index] &= (byte)~mask;
		return;
	}
	if ((PressedKeys[index] & mask) != 0 &&
		(Keyboard.translationMode & KEYBOARD_ALLOW_REPEAT) == 0)
		return;
	PressedKeys[index] |= mask;
	if ((PressedKeys[7] & 0x04) || (PressedKeys[8] & 0x01))
		modifiers |= KEY_MODIFIER_CTRL;
	if (PressedKeys[7] & 0x50)
		modifiers |= KEY_MODIFIER_ALT;
	if (!compatibility)
	{
		if ((PressedKeys[5] & 0x10) || (PressedKeys[7] & 0x02))
			modifiers |= KEY_MODIFIER_SHIFT;
		/* 064A and 065D test CH, which is not initialized on the
		 * ordinary scan path. Use the key bit for the two lock maps. */
		if ((lockFlags & KEYBOARD_LOCK_CAPS) && index < sizeof(CtrlTranslationBitmap)
			&& (CtrlTranslationBitmap[index] & mask))
			modifiers ^= KEY_MODIFIER_SHIFT;
		if ((lockFlags & KEYBOARD_LOCK_NUM) && (numBitmap[index] & mask))
			modifiers ^= KEY_MODIFIER_SHIFT;
	}

	word16 raw = (word16)((modifiers << 8) | keyId);
	if (raw == 0x0668 || raw == 0x064C)
		return;
	QueueRawKeypress(raw);
	/* 3037:06AF runs even when the ring is full. */
	if (raw == 0x0420)
		SoundEffectsEnabled ^= 1;
	else if (raw == 0x0434)
		RequestedMusicEnabled ^= 1;
	else if (raw == 0x0431)
	{
		if (++NarrationMode > 2)
			NarrationMode = 0;
	}
}

// 3037:01A0
word16 KeyboardInputPending(void)
{
	SDLBackend_PumpInput();
	return Keyboard.readOffset ^ Keyboard.writeOffset;
}

// 3037:01B5
word16 ReadRawKeypress(void)
{
	while (Keyboard.readOffset == Keyboard.writeOffset)
	{
		if (!KeyboardInputPending())
			SDLBackend_Delay(1);
	}
	word16 raw = Keyboard.events[Keyboard.readOffset >> 1];
	Keyboard.readOffset = (Keyboard.readOffset + 2) & KEYBOARD_EVENT_WRAP_MASK;
	return raw;
}

// 3037:01D7
int8 TranslateKeyCode(void)
{
	word16 rawKeypress = ReadRawKeypress();
	byte keyId = LOW_BYTE(rawKeypress);
	byte modifierFlags = HIGH_BYTE(rawKeypress);
	int8 translatedKeyCode;

	if (keyId == KEY_ID_ESCAPE)
		return KEY_ESCAPE;
	if (keyId < KEY_ID_ASCII_TABLE_LIMIT)
	{
		word16 tableIndex = keyId & 0x3F;
		translatedKeyCode = (int8)((modifierFlags & KEY_MODIFIER_SHIFT) == 0x00 ?
			AsciiTranslationTable[tableIndex] :
			ShiftedAsciiTranslationTable[tableIndex]);
		if ((modifierFlags & KEY_MODIFIER_CTRL) != 0x00 &&
			(CtrlTranslationBitmap[tableIndex >> 0x03] &
			 KeyBitMasks[tableIndex & 0x07]) != 0x00)
			translatedKeyCode &= KEY_CTRL_OUTPUT_MASK;
		return translatedKeyCode;
	}
	if (keyId >= KEY_ID_EXTENDED_LOOKUP_FIRST && keyId < KEY_ID_ESCAPE)
	{
		word16 translationIndex = keyId - KEY_ID_EXTENDED_LOOKUP_FIRST;
		if ((Keyboard.translationMode &
			KEYBOARD_MODE_FORCE_EXTENDED_TABLE) == 0x00 &&
			(Keyboard.modeFlags & KEYBOARD_LOCK_NUM) != 0x00)
			return (int8)NumericKeypadTranslationTable[(byte)(translationIndex - 0x0F)];
		return (int8)ExtendedTranslationTable[translationIndex];
	}
	if (keyId >= KEY_SCAN_F1 && keyId <= KEY_SCAN_F10)
	{
		byte functionKeyCode = KEYCODE_F1_BASE;
		if ((modifierFlags & KEY_MODIFIER_ANY_MASK) != 0x00)
		{
			functionKeyCode = KEYCODE_ALT_F1_BASE;
			if ((modifierFlags & KEY_MODIFIER_ALT) == 0x00)
			{
				functionKeyCode = KEYCODE_CTRL_F1_BASE;
				if ((modifierFlags & KEY_MODIFIER_CTRL) == 0x00)
					functionKeyCode = KEYCODE_SHIFT_F1_BASE;
			}
		}
		return (int8)(functionKeyCode - (keyId - KEY_SCAN_F1));
	}
	return (int8)(keyId | KEY_EXTENDED_OUTPUT_FLAG);
}

// 3037:0468
void InstallKeyboardHandlers(void)
{
	uint32 previousVector;

	Keyboard.readOffset = 0x0000;
	Keyboard.writeOffset = 0x0000;
	previousVector = SDLBackend_SwapInterruptVector(
		INTERRUPT_KEYBOARD_IRQ, MAKE_DWORD(0x3037, 0x0510));
	SavedKeyboardInterruptVector = previousVector;
	previousVector = SDLBackend_SwapInterruptVector(
		INTERRUPT_DOS_CTRL_BREAK, MAKE_DWORD(0x3037, 0x0762));
	SavedCtrlBreakInterruptVector = previousVector;
	SDLBackend_InstallKeyboardHandlers();
}

// 3037:0763
void RestoreKeyboardHandlers(void)
{
	SDLBackend_SwapInterruptVector(INTERRUPT_DOS_CTRL_BREAK,
		SavedCtrlBreakInterruptVector);
	SDLBackend_SwapInterruptVector(INTERRUPT_KEYBOARD_IRQ,
		SavedKeyboardInterruptVector);
	SDLBackend_RestoreKeyboardHandlers();
}
