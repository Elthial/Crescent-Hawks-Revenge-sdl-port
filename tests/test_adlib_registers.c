#include "fake_backend.h"
#include "revenge/audio.h"
#include "revenge/midi_data.h"

#include <assert.h>
#include <string.h>

/* AX at 3621:0BBE contains the value in AH and the register in AL. */
static void ExpectWrites(const word16 *expected, size_t bytes)
{
    assert(fakeBackend.oplWriteCount == bytes / sizeof(*expected));
    assert(memcmp(fakeBackend.oplWrites, expected, bytes) == 0);
    fakeBackend.oplWriteCount = 0;
}

static void TestMelodicKey(void)
{
    static const word16 start[] = {
        0x8120, 0xE640, 0x0360, 0xE580, 0x02E0,
        0x8723, 0x1963, 0xFB83, 0x00E3, 0x08C0,
        0xD243, 0xAEA0, 0x0EB0, 0x2EB0
    };
    static const word16 retrigger[] = { 0xD243, 0xAEA0, 0x0EB0, 0x2EB0 };
    static const word16 release[] = { 0x0EB0 };
    MIDIVoiceRecord *voice = MIDIVoiceRecordAt(0x62C0);

    voice->PlaybackNote = 0x3C;
    AdLibMIDIVoiceOn(0x62C0, 0x6420, 0x5A);
    ExpectWrites(start, sizeof(start));
    AdLibMIDIVoiceOn(0x62C0, 0x6420, 0x5A);
    ExpectWrites(retrigger, sizeof(retrigger));
    AdLibMIDIVoiceOff(0x62C0);
    ExpectWrites(release, sizeof(release));
    voice->PlaybackNote = 0x73; /* 3621:0C96 rejects notes above 72h. */
    AdLibMIDIVoiceOn(0x62C0, 0x6420, 0x5A);
    ExpectWrites(release, sizeof(release));
}

static void TestRhythmKeys(void)
{
    /* 3621:0CC1 skips channel feedback for single-operator percussion.
     * Bass and tom also visit 0D47 after programming the frequency. */
    static const word16 snare[] = {
        0x8134, 0x0374, 0xE594, 0x02F4, 0xD254, 0x20BD, 0x28BD
    };
    static const word16 bass[] = {
        0x8130, 0xE650, 0x0370, 0xE590, 0x02F0,
        0x8733, 0x1973, 0xFB93, 0x00F3, 0x08C6,
        0xD253, 0xABA6, 0x00B6, 0x28BD, 0x38BD
    };
    static const word16 tom[] = {
        0x8132, 0x0372, 0xE592, 0x02F2, 0xD252,
        0x01B7, 0x01A7, 0xABA8, 0x00B8, 0x38BD, 0x3CBD
    };
    /* DS:6A82 + 2*72h falls in the layout at DS:6B5A + 0Ch. */
    static const word16 highTom[] = {
        0xD252, 0x09B7, 0x04A7, 0xCAA8, 0x1FB8, 0x38BD, 0x3CBD
    };
    static const word16 release[] = { 0x2CBD, 0x24BD, 0x20BD };

    MIDIVoiceRecordAt(0x63A0)->PlaybackNote = 0;
    MIDIVoiceRecordAt(0x6380)->PlaybackNote = 0;
    MIDIVoiceRecordAt(0x63C0)->PlaybackNote = 0;
    AdLibMIDIVoiceOn(0x63A0, 0x6420, 0x5A);
    ExpectWrites(snare, sizeof(snare));
    AdLibMIDIVoiceOn(0x6380, 0x6420, 0x5A);
    ExpectWrites(bass, sizeof(bass));
    AdLibMIDIVoiceOn(0x63C0, 0x6420, 0x5A);
    ExpectWrites(tom, sizeof(tom));
    MIDIVoiceRecordAt(0x63C0)->PlaybackNote = 0x72;
    AdLibMIDIVoiceOn(0x63C0, 0x6420, 0x5A);
    ExpectWrites(highTom, sizeof(highTom));
    AdLibMIDIVoiceOff(0x6380);
    AdLibMIDIVoiceOff(0x63A0);
    AdLibMIDIVoiceOff(0x63C0);
    ExpectWrites(release, sizeof(release));
    assert(AdLibMIDIRuntime.RhythmMask == 0x20);
}

int main(void)
{
    static const byte packed[] = {
        0x01, 0x02, 0x63, 0x74, 0x45, 0x26,
        0x07, 0x08, 0x69, 0x7A, 0x4B
    };

    FakeBackend_Reset();
    ActivateMIDIDriver(&AdLibMIDIDriverDescriptor);
    assert(fakeBackend.oplWriteCount == 3 + 18 + 9);
    assert(fakeBackend.oplWrites[0] == 0x2001);
    assert(fakeBackend.oplWrites[1] == 0x0008);
    assert(fakeBackend.oplWrites[2] == 0x00BD);
    assert(fakeBackend.oplWrites[29] == 0x20BD);
    fakeBackend.oplWriteCount = 0;
    SetMIDIChannelProgram(0, 0);
    LoadAdLibMIDIInstrument(packed, (byte *)&MIDIInstrumentPatches[0]);
    TestMelodicKey();
    TestRhythmKeys();
    DeactivateMIDIDriver();
    ExpectWrites(AdLibDeactivateRegisterList, 18 * sizeof(word16));
    return 0;
}
