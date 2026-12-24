#include "../src/Original/REVENGE.h"
#include "revenge/audio.h"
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
    TestSpeechHold();
    TestInput();
    SDL_Quit();
    return 0;
}
