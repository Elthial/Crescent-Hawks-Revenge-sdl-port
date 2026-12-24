#include "fake_backend.h"
#include "revenge/input.h"
#include "revenge/original_data.h"
#include "../src/Original/REVENGE.h"

#include <assert.h>

static void ExpectTranslation(uint16 rawKeypress, int16 translated)
{
    fakeBackend.rawKeypress = rawKeypress;
    fakeBackend.inputPending = TRUE;
    assert((int16)(int8_t)TranslateKeyCode() == translated);
}

int main(void)
{
    FakeBackend_Reset();

    fakeBackend.rawKeypress = 0x0020;
    fakeBackend.inputPending = TRUE;
    assert(KeyboardInputPending() == 0x0002);
    assert(ReadRawKeypress() == 0x0020);

    ExpectTranslation(0x0020, 's');
    ExpectTranslation(0x0120, 'S');
    ExpectTranslation(0x0220, 0x0013);
    ExpectTranslation(0x006E, KEY_ESCAPE);
    ExpectTranslation(0x0070, -0x003B);
    ExpectTranslation(0x005C, -0x004B);

    fakeBackend.interruptVectors[0x09] = 0xAAAA1111;
    fakeBackend.interruptVectors[0x23] = 0xBBBB2222;
    InstallKeyboardHandlers();
    assert(fakeBackend.interruptVectors[0x09] == 0x30370510);
    assert(fakeBackend.interruptVectors[0x23] == 0x30370762);
    HandleKeyboardScanCode(0x2A, 0);
    HandleKeyboardScanCode(0x1F, 0);
    HandleKeyboardScanCode(0x1F, 0);
    HandleKeyboardScanCode(0x9F, 0);
    HandleKeyboardScanCode(0xAA, 0);
    assert(TranslateKeyCode() == 0);
    assert(TranslateKeyCode() == 'S');
    assert(!KeyboardInputPending());

    SoundEffectsEnabled = RequestedMusicEnabled = TRUE;
    NarrationMode = 2;
    HandleKeyboardScanCode(0xE038, 0);
    HandleKeyboardScanCode(0x1F, 0);
    HandleKeyboardScanCode(0x32, 0);
    HandleKeyboardScanCode(0x2F, 0);
    HandleKeyboardScanCode(0xE0B8, 0);
    assert(!SoundEffectsEnabled && !RequestedMusicEnabled && !NarrationMode);
    assert(ReadRawKeypress() == 0x043C);
    assert(ReadRawKeypress() == 0x0420);
    assert(ReadRawKeypress() == 0x0434);
    assert(ReadRawKeypress() == 0x0431);
    assert(!KeyboardInputPending());

    InitializeKeyboardModifiers(0, 0, 0);
    HandleKeyboardScanCode(0xE01D, 0);
    HandleKeyboardScanCode(0x1F, 0);
    HandleKeyboardScanCode(0xE09D, 0);
    assert(TranslateKeyCode() == 0);
    assert(TranslateKeyCode() == KEY_CTRL_S);
    HandleKeyboardScanCode(0x1E, KEYBOARD_LOCK_CAPS);
    assert(TranslateKeyCode() == 'A');
    HandleKeyboardScanCode(0x48, KEYBOARD_LOCK_NUM);
    assert(TranslateKeyCode() == '8');
    QueueRawKeypress(0x004B);
    QueueRawKeypress(0x0059);
    assert((byte)TranslateKeyCode() == 0xCC);
    assert(TranslateKeyCode() == 0x01);
    HandleKeyboardScanCode(0xE048, 0);
    assert(TranslateKeyCode() == TranslatedExtendedKey(KEY_UP));

    /* Keep one slot free. Shortcuts still execute when no word fits. */
    InitializeKeyboardModifiers(0, 0, 0);
    for (word16 i = 1; i <= 63; ++i)
        QueueRawKeypress(i);
    HandleKeyboardScanCode(0x38, 0);
    HandleKeyboardScanCode(0x1F, 0);
    assert(SoundEffectsEnabled == TRUE);
    for (word16 i = 1; i <= 63; ++i)
        assert(ReadRawKeypress() == i);
    assert(!KeyboardInputPending());
    RestoreKeyboardHandlers();
    assert(fakeBackend.interruptVectors[0x09] == 0xAAAA1111);
    assert(fakeBackend.interruptVectors[0x23] == 0xBBBB2222);

    return 0x00;
}
