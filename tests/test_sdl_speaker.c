#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "revenge/audio.h"
#include "revenge/original_data.h"
#include "revenge/platform_backend.h"

#include <assert.h>
#include <stdio.h>

/* A minimal loader fixture. No game files or audio device are required. */
static void TestSpeakerTable(void)
{
    static const byte header[32] = { 'M', 'Z', 0, 0, 0, 0, 0, 0, 2 };
    FILE *image = fopen("REVENGE.EXE", "wbx");
    assert(image != NULL);
    assert(fwrite(header, 1, sizeof(header), image) == sizeof(header));
    assert(fseek(image, 32L + (0x426B - 0x0800) * 16L + 0x20, SEEK_SET) == 0);
    for (int i = 0; i <= SPEAKER_EFFECT_NOTE_MAX; ++i)
    {
        assert(fputc(i, image) == i);
        assert(fputc(0x12, image) == 0x12);
    }
    assert(fclose(image) == 0);
    SDLBackend_InitializeDOSMemoryArena();
    assert(remove("REVENGE.EXE") == 0);
    for (int i = 0; i <= SPEAKER_EFFECT_NOTE_MAX; ++i)
        assert(Seg426B.MusicFrequencyDivisorTable[i] == 0x1200 + i);
}

static void TestSpeakerWaits(void)
{
    /* Decoder calls from 30B2:00E6 through 30B2:0283, inclusive,
     * measured in DOSBox-X with each effect dispatched in stage 00. */
    static const word16 ticks[PC_SPEAKER_EFFECT_COUNT] = {
        110, 43, 105, 86, 353, 97, 177, 13,
        7, 28, 34, 134, 34, 73, 13, 1717
    };

    SoundDriverIndex = 0;
    SoundEffectsEnabled = FALSE;
    DispatchWeaponEffect(9);
    assert(!REVENGE_SOUND_EFFECT_BUSY);
    SoundEffectsEnabled = TRUE;
    for (int16 effect = 0; effect < PC_SPEAKER_EFFECT_COUNT; ++effect)
    {
        DispatchWeaponEffect(effect);
        for (word16 tick = 0; tick < ticks[effect]; ++tick)
        {
            assert(REVENGE_SOUND_EFFECT_BUSY);
            assert(!DigitalSoundBusy);
            DecodePCSpeakerEffectTick();
        }
        assert(!REVENGE_SOUND_EFFECT_BUSY);
    }
}

static void TestBufferedEffect(void)
{
    int16 samples[1024];
    int transitions[2] = { 0, 0 };
    double energy = 0;

    /* Effect 08h changes divisor halfway through six audible ticks.
     * A single 1024-frame callback can arrive after both tones ended. */
    DispatchWeaponEffect(8);
    for (int tick = 0; tick < 7; ++tick)
        SDLBackend_ServiceSpeakerEffectTick();
    assert(!REVENGE_SOUND_EFFECT_BUSY);
    SDLBackend_MixAudio(samples, 1024);

    /* floor(6 * 4096 * 48000 / 1193182) = 988 frames. */
    for (int i = 0; i < 988; ++i)
    {
        /* The filtered edges cross midpoint once per half-cycle. */
        double centered = samples[i] - 5000.0;
        energy += centered * centered;
        if (i % 494 && (samples[i] > 5000) != (samples[i - 1] > 5000))
            ++transitions[i / 494];
    }
    assert(transitions[0] >= 134 && transitions[0] <= 135);
    assert(transitions[1] >= 128 && transitions[1] <= 130);
    /* DOSBox-X effect 08h has about 1812 AC RMS at 48 kHz. The gate
     * closes at frame 988, followed by the filter tail and DC recovery. */
    assert(energy / 988 > 1750 * 1750 && energy / 988 < 1875 * 1875);
    assert(samples[987] > 1000);
    assert(samples[1023] > -110 && samples[1023] < -90);
    SDLBackend_CloseAudio();
}

static void TestSpeakerResponse(void)
{
    int16 samples[128];

    /* Start with a 24-frame half-period. A new count written ten
     * frames in must wait for that first edge before taking effect. */
    SDLBackend_WritePCSpeakerPITDivisor(1193);
    SDLBackend_EnablePCSpeaker();
    SDLBackend_MixAudio(samples, 10);
    SDLBackend_WritePCSpeakerPITDivisor(596);
    SDLBackend_MixAudio(samples + 10, 118);
    assert(samples[0] > 0 && samples[0] < 1000);
    assert(samples[2] > 4000 && samples[2] < 5000);
    assert(samples[15] > 9900 && samples[15] <= 10000);
    assert(samples[23] > 9900);
    assert(samples[32] < 200);
    assert(samples[44] > 9700);

    SDLBackend_SilencePCSpeaker();
    SDLBackend_MixAudio(samples, 128);
    int16 tail = samples[127];
    assert(tail < 0);
    for (int block = 0; block < 375; ++block)
        SDLBackend_MixAudio(samples, 128);
    /* One second of silence leaves about 37 percent of the DC offset. */
    assert(samples[127] >= tail * 0.37 - 1 && samples[127] <= tail * 0.37 + 1);
    SDLBackend_CloseAudio();
    SDLBackend_MixAudio(samples, 128);
    for (int i = 0; i < 128; ++i)
        assert(samples[i] == 0);
}

int main(void)
{
    TestSpeakerTable();
    TestSpeakerWaits();
    TestBufferedEffect();
    TestSpeakerResponse();
    return 0;
}
