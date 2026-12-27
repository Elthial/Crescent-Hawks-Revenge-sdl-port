#include "../src/Original/REVENGE.h"
#include "revenge/audio.h"
#include "revenge/midi_data.h"
#include "revenge/original_data.h"
#include "revenge/platform_backend.h"

#include <SDL3/SDL.h>
#include <assert.h>

static unsigned clockTicks;

static void CountClockTick(void)
{
    ++clockTicks;
}

static uint64_t TimeForClocks(uint32 clocks)
{
    return (UINT64_C(1000000000) * clocks + PIT_INPUT_FREQUENCY_HZ - 1)
        / PIT_INPUT_FREQUENCY_HZ;
}

static void TestIRQ0(void)
{
    SDLBackend_InitializeDOSMemoryArena();
    SDLBackend_SetInterruptVector(0x1C, CountClockTick);
    MusicDriverIndex = MIDI_DRIVER_ROLAND;
    InitializeMusicDriver();
    assert(Seg426B.MusicDriverMode == 2);
    InstallMusicTimer();

    /* Observe the driver queue and sequencer counters without a track
     * or a device. The first BIOS chain is on the first IRQ. */
    RolandMPU401.ByteCount = 100;
    MIDISequence.MIDIPlaybackFlags = 1;
    MIDISequence.MIDIPlaybackStateBusy = TRUE;
    MIDISequence.MIDITicksPerMinute = 1;
    MIDISequence.MIDITimerCallsPerMinute = 1;
    MIDISequence.MIDITicksUntilNextEvent = 0;
    uint64_t first = TimeForClocks(0x400);
    SDLBackend_AdvancePIT(first - 1);
    assert(RolandMPU401.ByteCount == 100 && clockTicks == 0);
    SDLBackend_AdvancePIT(1);
    assert(RolandMPU401.ByteCount == 99 && clockTicks == 1);
    SDLBackend_AdvancePIT(TimeForClocks(0x10000) - first);
    assert(RolandMPU401.ByteCount == 36);
    assert(Seg426B.MusicElapsedSubtick == 16);
    assert(MIDISequence.MIDITicksUntilNextEvent == 4);
    assert(clockTicks == 1);

    RestoreSystemTimer();
    InstallDigitalPlaybackTimer(8000);
    SDLBackend_AdvancePIT(TimeForClocks(440 * 149));
    assert(clockTicks == 2);
    assert(RolandMPU401.ByteCount == 36);
    assert(Seg426B.MusicElapsedSubtick == 16);
    assert(MIDISequence.MIDITicksUntilNextEvent == 4);
    RestoreDigitalPlaybackTimer();
    InstallMusicTimer();
    SDLBackend_AdvancePIT(first);
    assert(RolandMPU401.ByteCount == 35 && clockTicks == 3);
    RestoreSystemTimer();
    MIDISequence.MIDIPlaybackStateBusy = FALSE;
    MIDISequence.MIDIPlaybackFlags = 0;
    ShutdownMusicDriver();

    Seg426B.MusicDriverMode = 0;
    InstallMusicTimer();
    SDLBackend_AdvancePIT(TimeForClocks(0x1000) - 1);
    assert(clockTicks == 3);
    SDLBackend_AdvancePIT(1);
    assert(clockTicks == 4 && Seg426B.MusicElapsedSubtick == 18);
    RestoreSystemTimer();
}

static void TestRolandQueueWait(void)
{
    /* A synthetic SysEx fills the 256-byte UART queue and needs another
     * 32 IRQs. Include the final F7 in the 287-byte payload. */
    static byte track[22 + 4 + 287 + 4] = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96,
        'M', 'T', 'r', 'k', 0, 0, 1, 39,
        0, 0xF0, 0x82, 0x1F
    };
    for (unsigned i = 0; i < 286; ++i)
        track[26 + i] = (byte)(i & 0x7F);
    track[312] = 0xF7;
    track[313] = 90;
    track[314] = 0xFF;
    track[315] = 0x2F;

    MusicDriverIndex = MIDI_DRIVER_ROLAND;
    InitializeMusicDriver();
    InstallMusicTimer();
    SetMIDITimingDivisor(1);
    ConfigureMIDITempo(1, 1);
    assert(StartMIDISequence(track, 1));
    unsigned before = clockTicks;
    word16 slow = Seg426B.MusicElapsedSubtick;

    /* IRQ 1 sends the driver's reset byte. IRQ 11 begins the first event. */
    SDLBackend_AdvancePIT(TimeForClocks(11 * 1024));
    assert(RolandMPU401.ByteCount == 256);
    assert(RolandMPU401.ReadIndex == 1 && RolandMPU401.WriteIndex == 1);
    assert(RolandMPU401.TransmitQueue[1] == 0xF0);
    assert(RolandMPU401.TransmitQueue[0] == 126);
    assert(Seg426B.MusicServiceBusy && MIDISequence.MIDITicksUntilNextEvent == 1);

    SDLBackend_AdvancePIT(TimeForClocks(31 * 1024));
    assert(RolandMPU401.ReadIndex == 32 && RolandMPU401.WriteIndex == 32);
    assert(RolandMPU401.ByteCount == 256 && Seg426B.MusicServiceBusy);
    assert(MIDISequence.MIDITicksUntilNextEvent == 1);
    /* IRQ 43 still belongs to the blocked call, just like IRQ 27. */
    SDLBackend_AdvancePIT(TimeForClocks(1024));
    assert(!Seg426B.MusicServiceBusy && RolandMPU401.ByteCount == 256);
    assert(RolandMPU401.ReadIndex == 33 && RolandMPU401.WriteIndex == 33);
    for (unsigned i = 0; i < 31; ++i)
        assert(RolandMPU401.TransmitQueue[i + 1] == ((i + 255) & 0x7F));
    assert(RolandMPU401.TransmitQueue[32] == 0xF7);
    assert(MIDISequence.MIDITicksUntilNextEvent == (word16)-89);
    SDLBackend_AdvancePIT(TimeForClocks(22 * 1024));
    assert(MIDISequence.MIDITicksUntilNextEvent == (word16)-88);
    assert(RolandMPU401.ByteCount == 234);
    assert(clockTicks == before + 2 && Seg426B.MusicElapsedSubtick == slow + 17);

    RestoreSystemTimer();
    ShutdownMusicDriver();
    assert(!RolandMPU401.ByteCount);
}

static void TestRolandEndOfTrack(void)
{
    /* F7 continuation, data with cleared running status, then a controller
     * change split across the last slot, followed immediately by EOT. */
    static byte track[22 + 4 + 252 + 3 + 4 + 4] = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96,
        'M', 'T', 'r', 'k', 0, 0, 1, 11,
        0, 0xF7, 0x81, 0x7C
    };
    static const byte tail[] = {
        0, 0x12, 0x34, 0, 0xB0, 7, 68, 0, 0xFF, 0x2F, 0
    };
    for (unsigned i = 0; i < sizeof(tail); ++i)
        track[sizeof(track) - sizeof(tail) + i] = tail[i];

    MusicDriverIndex = MIDI_DRIVER_ROLAND;
    InitializeMusicDriver();
    InstallMusicTimer();
    SetMIDITimingDivisor(1);
    ConfigureMIDITempo(1, 1);
    assert(StartMIDISequence(track, 1));
    SDLBackend_AdvancePIT(TimeForClocks(11 * 1024));
    assert(RolandMPU401.ReadIndex == 1 && RolandMPU401.ByteCount == 256);
    assert(RolandMPU401.TransmitQueue[253] == 0);
    assert(RolandMPU401.TransmitQueue[254] == 0x12);
    assert(RolandMPU401.TransmitQueue[255] == 0x34);
    assert(RolandMPU401.TransmitQueue[0] == 0xB0);

    SDLBackend_AdvancePIT(TimeForClocks(2 * 1024));
    assert(RolandMPU401.ReadIndex == 3 && RolandMPU401.WriteIndex == 3);
    assert(RolandMPU401.TransmitQueue[1] == 7 && RolandMPU401.TransmitQueue[2] == 68);
    assert(!MIDISequence.MIDIPlaybackFlags && MIDISequence.MIDIPlaybackStateBusy);
    assert(Seg426B.MusicServiceBusy);
    SDLBackend_AdvancePIT(TimeForClocks(48 * 1024));
    assert(!MIDISequence.MIDIPlaybackStateBusy && !Seg426B.MusicServiceBusy);
    assert(RolandMPU401.ReadIndex == 51 && RolandMPU401.ByteCount == 256);
    for (unsigned i = 0; i < 16; ++i)
    {
        assert(RolandMPU401.TransmitQueue[3 + i * 3] == 0xBF - i);
        assert(RolandMPU401.TransmitQueue[4 + i * 3] == 0x7B);
        assert(RolandMPU401.TransmitQueue[5 + i * 3] == 0);
    }

    /* Teardown can restore the BIOS vector while output is suspended. */
    assert(StartMIDISequence(track, 1));
    SDLBackend_AdvancePIT(TimeForClocks(14 * 1024));
    assert(Seg426B.MusicServiceBusy);
    RestoreSystemTimer();
    ShutdownMusicDriver();
    assert(!RolandMPU401.ByteCount && !Seg426B.MusicServiceBusy);
}

static void TestDigitalCompletion(void)
{
    static byte data[8] = { 0 };
    DigitalWeaponEffectRecord *effect = &DigitalSoundData.Layout.WeaponEffects[0x0E];
    effect->PackedBufferOffset = 0;
    effect->SampleLength = 4;
    effect->PlaybackScale = 0x6633;
    DigitalWeaponSampleBuffer = data;
    HostFarPointer_Register(data, sizeof(data));
    DigitalPlaybackRateHz = 8000;
    SoundDriverIndex = 1;
    SoundEffectsEnabled = TRUE;
    InitializeDigitalDriverQueue(&ActiveDigitalDriverQueue);
    InstallMusicTimer();
    for (unsigned i = 0; i < 2; ++i)
    {
        word16 before = Seg426B.MusicElapsedSubtick;
        DispatchWeaponEffect(0x0E);
        assert(DigitalSoundBusy);
        for (unsigned j = 0; j < 32 && DigitalSoundBusy; ++j)
            SDLBackend_AdvancePIT(TimeForClocks(149));
        assert(!DigitalSoundBusy && Seg426B.MusicElapsedSubtick == before);
        SDLBackend_AdvancePIT(TimeForClocks(0x1000));
        assert(Seg426B.MusicElapsedSubtick == before + 1);
    }
    RestoreSystemTimer();
}

static void AssertSilent(void)
{
    int16 samples[256];
    SDLBackend_MixAudio(samples, 256);
    for (int i = 0; i < 256; ++i)
        assert(samples[i] == 0);
}

static void TestPSGDriver(byte driver)
{
    int16 samples[4800];
    unsigned transitions = 0;

    SDLBackend_CloseAudio();
    assert(SDLBackend_ProbeLegacyAudioDevice(driver));
    MusicDriverIndex = driver;
    InitializeMusicDriver();
    InstallMusicTimer();
    /* 3621:077D jumps to 07E6 even with zero voices reserved. Set up
     * an unreserved channel and transpose A3 to A4 through the parser. */
    const byte setup[] = {
        0xF0, 0x7E, 0, 6, 0, 2, 100, 0, 3, 12, 0xF7
    };
    MIDIChannelState *channel = MIDIChannelStateAt(0x6420);
    for (unsigned i = 0; i < sizeof(setup); ++i)
        DispatchMIDIByte(setup[i]);
    assert(channel->ReservedVoiceCount == 0 && channel->AvailableVoiceCount == 0);
    assert(channel->Program == 3 && channel->InstrumentOffset == 0x65CC);
    assert(channel->NoteTransposeAndFlags == 12);
    assert(StartMIDINote(0, 57, 64));
    AssertSilent(); /* Voice records take effect on IRQ0, not on allocation. */

    /* A4 is 0F8Eh on Tandy (period 254), 118Ch on PS/1 (284).
     * Rewriting each voice every third IRQ must preserve its phase. */
    for (int block = 0; block < 40; ++block)
    {
        SDLBackend_AdvancePIT(TimeForClocks(3 * 0x400));
        SDLBackend_MixAudio(samples + block * 120, 120);
    }
    for (int i = 1; i < 4800; ++i)
        if ((samples[i] > 0) != (samples[i - 1] > 0))
            ++transitions;
    assert(transitions >= 87 && transitions <= 89);
    assert(ReleaseMIDINote(0, 57)); /* Release by the original source note. */
    SDLBackend_AdvancePIT(TimeForClocks(3 * 0x400));
    AssertSilent();

    /* The same reservation can receive a new program and transpose. */
    const byte update[] = {
        0xF0, 0x7E, 0, 6, 0, 2, 100, 0, 1, 0, 0xF7
    };
    for (unsigned i = 0; i < sizeof(update); ++i)
        DispatchMIDIByte(update[i]);
    assert(channel->Program == 1 && channel->InstrumentOffset == 0x65B4);
    assert(channel->NoteTransposeAndFlags == 0);

    /* Stop a sounding voice without issuing a note-off. */
    assert(StartMIDINote(0, 69, 64));
    SDLBackend_AdvancePIT(TimeForClocks(3 * 0x400));
    SDLBackend_MixAudio(samples, 1);
    assert(samples[0] != 0);
    RestoreSystemTimer();
    ShutdownMusicDriver();
    AssertSilent();
}

static void TestAdLibSignedMix(void)
{
    int16 samples[2048];
    int low = 0;
    int high = 0;

    SDLBackend_CloseAudio();
    SDLBackend_StartMusicVoice(0x62C0, 48, 127, 0, 0x20);
    SDLBackend_MixAudio(samples, 2048);
    /* Full velocity and envelope exceed a signed 32-bit intermediate.
     * Both halves of the sustained carrier must reach near full gain. */
    for (int i = 512; i < 2048; ++i)
    {
        if (samples[i] < low)
            low = samples[i];
        if (samples[i] > high)
            high = samples[i];
    }
    assert(low < -1900 && high > 1900);
    SDLBackend_StopMusicVoice(0x62C0);
    SDLBackend_MixAudio(samples, 2048);
    AssertSilent();
    SDLBackend_CloseAudio();
}

static void RenderAdLibRetrigger(int16 *samples, bool gapFirst, bool releasing)
{
    int16 scratch[1200];

    SDLBackend_CloseAudio();
    if (gapFirst)
        SDLBackend_StartMusicVoice(0x62C0, 60, 80, 1, 0x20);
    SDLBackend_StartMusicVoice(0x62E0, 67, 96, 2, 0x21);
    if (!gapFirst)
        SDLBackend_StartMusicVoice(0x62C0, 60, 80, 1, 0x20);
    SDLBackend_MixAudio(scratch, 512);
    SDLBackend_StopMusicVoice(0x62C0);
    SDLBackend_MixAudio(scratch, 1200);
    if (releasing)
        SDLBackend_StopMusicVoice(0x62E0);
    SDLBackend_StartMusicVoice(0x62E0, 72, 88, 3, 0x21);
    SDLBackend_MixAudio(samples, 512);
    SDLBackend_CloseAudio();
}

static void TestAdLibRetrigger(void)
{
    int16 first[512];
    int16 second[512];

    /* The same DOS voice owns one channel, even if an earlier SDL slot
     * became free before its next key-on. Test both held and releasing keys. */
    for (int release = 0; release <= 1; ++release)
    {
        RenderAdLibRetrigger(first, false, release != 0);
        RenderAdLibRetrigger(second, true, release != 0);
        for (int i = 0; i < 512; ++i)
            assert(first[i] == second[i]);
    }
}

static void TestPSGPorts(void)
{
    int16 samples[4];

    SDLBackend_CloseAudio();
    /* Interleave one write pair on each chip. Silence both by default.
     * The first few samples are well inside the first half-cycle. */
    SDLBackend_WriteLegacyAudioPort(0xC0, 0x8E);
    SDLBackend_WriteLegacyAudioPort(0x205, 0xCC);
    SDLBackend_WriteLegacyAudioPort(0xC1, 0x0F);
    SDLBackend_WriteLegacyAudioPort(0x205, 0x11);
    SDLBackend_MixAudio(samples, 1);
    assert(samples[0] == 0);
    SDLBackend_WriteLegacyAudioPort(0xC0, 0x90);
    SDLBackend_MixAudio(samples, 1);
    SDLBackend_WriteLegacyAudioPort(0xC0, 0x9A); /* -20 dB */
    SDLBackend_MixAudio(samples + 1, 1);
    assert(samples[0] > 0 && samples[1] > 0);
    assert(samples[1] * 10 >= samples[0] - 5 && samples[1] * 10 <= samples[0] + 5);
    SDLBackend_WriteLegacyAudioPort(0xC0, 0xAE);
    SDLBackend_WriteLegacyAudioPort(0xC1, 0x0F);
    SDLBackend_WriteLegacyAudioPort(0xC0, 0xB0);
    SDLBackend_WriteLegacyAudioPort(0x205, 0xD0);
    SDLBackend_MixAudio(samples + 2, 1);
    assert(samples[2] == 2 * samples[0] + samples[1]);
    SDLBackend_WriteLegacyAudioPort(0xC0, 0xBF);
    SDLBackend_WriteLegacyAudioPort(0x205, 0xDF);
    SDLBackend_MixAudio(samples + 3, 1);
    assert(samples[3] == samples[1]);
    SDLBackend_CloseAudio();
    AssertSilent();
}

static void TestSpeechHold(void)
{
    /* 800 complete source bytes last 100 ms. Compare the game clock
     * against host elapsed time so scheduling delays do not affect the test. */
    static const byte data[801] = { 0 };
    assert(InitializePCSpeakerSampleConversion(8000));
    SDLBackend_ProgramPITChannel0(0);
    unsigned before = clockTicks;
    uint64_t start = SDL_GetTicksNS();
    uint64_t gameStart = SDLBackend_Milliseconds();
    PlayPCSpeakerBitstream(data, sizeof(data));
    SDLBackend_ServiceTimers();
    uint64_t elapsed = SDL_GetTicksNS() - start;
    uint64_t gameElapsed = SDLBackend_Milliseconds() - gameStart;
    assert(elapsed >= UINT64_C(99000000));
    assert(gameElapsed + 98 <= elapsed / 1000000);
    assert(clockTicks - before <= (gameElapsed + 1) / 54);
}

static void TestInput(void)
{
    SDL_Event event = { 0 };
    InstallKeyboardHandlers();
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_LALT;
    assert(SDL_PushEvent(&event));
    event.key.scancode = SDL_SCANCODE_M;
    assert(SDL_PushEvent(&event));
    event.type = SDL_EVENT_KEY_UP;
    event.key.scancode = SDL_SCANCODE_LALT;
    assert(SDL_PushEvent(&event));
    RequestedMusicEnabled = TRUE;
    assert(KeyboardInputPending());
    assert(!RequestedMusicEnabled);
    assert(ReadRawKeypress() == 0x043C);
    assert(ReadRawKeypress() == 0x0434);
    assert(!KeyboardInputPending());

    MouseDriverInstalled = TRUE;
    MouseCursorUpdateLock = 1;
    SDLBackend_SetMouseCallbackMask(0x1F);
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.state = SDL_BUTTON_MMASK;
    assert(SDL_PushEvent(&event));
    assert(!KeyboardInputPending());
    assert(MouseButtonState == 4 && PendingMouseButtonEvent == 4);
    PendingMouseButtonEvent = 0;
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_RIGHT;
    assert(SDL_PushEvent(&event));
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    assert(SDL_PushEvent(&event));
    assert(!KeyboardInputPending());
    assert(MouseButtonState == 6 && PendingMouseButtonEvent == 2);
    PendingMouseButtonEvent = 0;
    assert(!KeyboardInputPending());
    assert(MouseButtonState == 4 && PendingMouseButtonEvent == 2);
    SDLBackend_SetMouseCallbackMask(0);
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.state = 0;
    assert(SDL_PushEvent(&event));
    assert(!KeyboardInputPending());
    assert(MouseButtonState == 4);
    RestoreKeyboardHandlers();
}

int main(void)
{
    assert(SDL_Init(SDL_INIT_EVENTS));
    TestIRQ0();
    TestDigitalCompletion();
    AssertSilent(); /* 375F:02F2 carrier must not outlive the digital sample. */
    TestPSGDriver(MIDI_DRIVER_TANDY);
    TestPSGDriver(MIDI_DRIVER_IBM_PS1);
    TestPSGPorts();
    TestAdLibRetrigger();
    TestAdLibSignedMix();
    TestRolandQueueWait();
    TestRolandEndOfTrack();
    TestSpeechHold();
    TestInput();
    SDL_Quit();
    return 0;
}
