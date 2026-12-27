#include "revenge/audio.h"
#include "revenge/midi_data.h"
#include "revenge/platform_backend.h"

#include <assert.h>
#include <math.h>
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

static void WriteOPL(byte reg, byte value)
{
    SDLBackend_WriteLegacyAudioPort(0x388, reg);
    SDLBackend_WriteLegacyAudioPort(0x389, value);
}

static double QuarterSecondPower(void)
{
    int16 samples[12000];
    double power = 0;

    SDLBackend_MixAudio(samples, 12000);
    for (int i = 0; i < 12000; ++i)
        power += (double)samples[i] * samples[i];
    return power / 12000;
}

/* Isolate the chip from the sequencer. A silent modulator and sustained
 * 4x carrier keep the measurement independent of the attack and mixer gain.
 * With NTS clear, key code = 2 * block + F-number bit 9. */
static double ReleaseSlope(byte keyCode, int ksr, byte release)
{
    const unsigned fnum = (keyCode & 1) ? 0x300 : 0x180;
    const byte pitch = (byte)(((keyCode >> 1) << 2) | (fnum >> 8));
    double early, late;

    WriteOPL(0x20, 0x21);
    WriteOPL(0x40, 0x3F);
    WriteOPL(0x60, 0xF0);
    WriteOPL(0x80, 0x0F);
    WriteOPL(0x23, ksr ? 0x34 : 0x24);
    WriteOPL(0x43, 0);
    WriteOPL(0x63, 0xF0);
    WriteOPL(0x83, release);
    WriteOPL(0xA0, (byte)fnum);
    WriteOPL(0xB0, (byte)(pitch | 0x20));
    QuarterSecondPower();
    WriteOPL(0xB0, pitch);
    QuarterSecondPower();
    early = QuarterSecondPower();
    for (int i = 0; i < 7; ++i)
        QuarterSecondPower();
    late = QuarterSecondPower();
    SDLBackend_CloseAudio();

    assert(early > 1000 && late > 1000);
    return 10.0 * log10(early / late) / 2.0;
}

static void TestSlowReleaseRates(void)
{
    /* YM3812 Application Manual, tables 3-2 and 3-6. RR=1 gives four
     * distinct rates (4..7). DOSBox-X measures 2.285, 2.855, 3.426 and
     * 3.999 dB/s. Allow for discrete envelope steps and partial cycles. */
    for (byte key = 0; key < 4; ++key)
        assert(fabs(ReleaseSlope(key, 1, 1) - (4 + key) * 0.571) < 0.12);

    /* RR=0 must stay flat even with KSR. Check rate 5 with KSR off,
     * then the next group (which supplies the step patterns). */
    assert(fabs(ReleaseSlope(1, 1, 0)) < 0.12);
    assert(fabs(ReleaseSlope(1, 0, 1) - 2.285) < 0.12);
    assert(fabs(ReleaseSlope(0, 1, 2) - 4.57) < 0.12);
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
    TestSlowReleaseRates();
    TestRetriggerAndContinuity();
    TestRhythmAndReset();
    return 0;
}
