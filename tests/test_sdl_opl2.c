#include "revenge/audio.h"
#include "revenge/midi_data.h"
#include "revenge/platform_backend.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* 375F:0158 is the sampled driver's own OPL write wrapper. */
void WriteAdLibRegister(word16 registerAndValue);

/* Exercise 3621 through the actual mixer without opening a device. A silent
 * modulator and sustained 1x carrier make pitch and release measurable. */
static void StartTone(byte release)
{
    byte patch[] = {
        0x21, 0x78, 0, 0, 0x0F, 0x3F,
        0x21, 0x78, 0, 0, release
    };

    ActivateMIDIDriver(&AdLibMIDIDriverDescriptor);
    LoadAdLibMIDIInstrument(patch, (byte *)&MIDIInstrumentPatches[0]);
    SetMIDIChannelProgram(0, 0);
    MIDIVoiceRecordAt(0x62C0)->PlaybackNote = 69;
    AdLibMIDIVoiceOn(0x62C0, 0x6420, 127);
}

static void Finish(void)
{
    DeactivateMIDIDriver();
    SDLBackend_CloseAudio();
}

static int Peak(const int16 *samples, int length)
{
    int peak = 0;
    for (int i = 0; i < length; ++i)
    {
        int value = abs(samples[i]);
        if (value > peak)
            peak = value;
    }
    return peak;
}

static void TestPitchAndRelease(void)
{
    int16 samples[12000];
    int crossings = 0;
    int positive = 0, negative = 0;

    StartTone(3);
    SDLBackend_MixAudio(samples, 12000);
    /* F-number 241h, block 4, clock 3579545/72. About 438 Hz for
     * the last 200 ms after discarding startup and attack. */
    for (int i = 2400; i < 12000; ++i)
    {
        if (samples[i - 1] <= 0 && samples[i] > 0)
            ++crossings;
        if (samples[i] > 2000)
            ++positive;
        if (samples[i] < -2000)
            ++negative;
    }
    assert(crossings >= 87 && crossings <= 88);
    assert(positive > 1000 && negative > 1000);
    AdLibMIDIVoiceOff(0x62C0);
    SDLBackend_MixAudio(samples, 12000);
    assert(Peak(samples + 9600, 2400) > 500);
    Finish();

    StartTone(15);
    SDLBackend_MixAudio(samples, 12000);
    assert(Peak(samples, 12000) > 2000);
    AdLibMIDIVoiceOff(0x62C0);
    SDLBackend_MixAudio(samples, 12000);
    assert(Peak(samples + 9600, 2400) < 16);
    Finish();
}

static void Render(int16 *samples, int chunk, int retrigger)
{
    int16 lead[3500];

    StartTone(3);
    SDLBackend_MixAudio(lead, 3500);
    if (retrigger)
    {
        /* B0h off and on are issued before the next callback. */
        AdLibMIDIVoiceOn(0x62C0, 0x6420, 127);
    }
    for (int i = 0; i < 4096; i += chunk)
        SDLBackend_MixAudio(samples + i, chunk < 4096 - i ? chunk : 4096 - i);
    Finish();
}

static void TestRetriggerAndContinuity(void)
{
    int16 first[4096], second[4096];

    Render(first, 4096, 1);
    Render(second, 37, 1);
    assert(memcmp(first, second, sizeof(first)) == 0);
    Render(second, 4096, 0);
    assert(memcmp(first + 512, second + 512, 3584 * sizeof(*first)) != 0);

    /* A digital carrier write must leave the OPL music channel alone. */
    StartTone(3);
    SDLBackend_MixAudio(first, 3500);
    WriteAdLibRegister(0x00B0);
    SDLBackend_MixAudio(first, 4096);
    assert(memcmp(first, second, sizeof(first)) == 0);
    Finish();
}

static void TestRhythmAndReset(void)
{
    int16 samples[8192];

    StartTone(15);
    AdLibMIDIVoiceOff(0x62C0);
    SDLBackend_MixAudio(samples, 8192);
    assert(Peak(samples + 7000, 1192) < 32);
    MIDIVoiceRecordAt(0x6380)->PlaybackNote = 48;
    AdLibMIDIVoiceOn(0x6380, 0x6420, 127);
    SDLBackend_MixAudio(samples, 8192);
    assert(Peak(samples + 512, 7680) > 500);
    ResetAdLibMIDIDriver();
    SDLBackend_MixAudio(samples, 8192);
    assert(Peak(samples + 7000, 1192) < 128);
    Finish();
    SDLBackend_MixAudio(samples, 8192);
    assert(Peak(samples, 8192) == 0);
}

int main(void)
{
    TestPitchAndRelease();
    TestRetriggerAndContinuity();
    TestRhythmAndReset();
    return 0;
}
