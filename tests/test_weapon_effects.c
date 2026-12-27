#include "fake_backend.h"
#include "revenge/audio.h"
#include "revenge/far_memory.h"
#include "revenge/original_data.h"
#include "../src/Original/REVENGE.h"

#include <assert.h>
#include <stdlib.h>

static DigitalWeaponEffectRecord *WeaponEffectRecord(word16 effectId)
{
	return &DigitalSoundData.Layout.WeaponEffects[effectId];
}

static const byte *PendingSpeakerEffectStream(void)
{
	return (const byte *) HostFarPointer_Resolve(DosAddress_ToValue(
		Seg426B.PendingSpeakerEffectStream));
}

static byte repeatBank[0x100];

static DigitalSampleDescriptor *StartRepeatEffect(word16 effectId)
{
	DigitalWeaponEffectRecord *effect = WeaponEffectRecord(effectId);

	for (word16 i = 0; i < 0x80; ++i)
		repeatBank[0x30 + i] = (byte) (0x40 + i);
	HostFarPointer_Register(repeatBank, sizeof(repeatBank));
	DigitalWeaponSampleBuffer = repeatBank;
	effect->PackedBufferOffset = 0x30;
	effect->SampleLength = 0x80;
	effect->PlaybackScale = 0x6633;
	DigitalPlaybackRateHz = 8000;
	InitializeDigitalDriverQueue(&ActiveDigitalDriverQueue);
	DispatchWeaponEffect(effectId);
	return ActiveDigitalSampleDescriptor;
}

static void TestWeaponRepeats(word16 effectId, word16 repeats)
{
	DigitalSampleDescriptor *descriptor = StartRepeatEffect(effectId);
	assert(DigitalPlaybackRuntime.PlaybackRateHz == 8007);
	assert(FAR_POINTER(byte, descriptor->SampleDataSegment,
		descriptor->SampleDataOffset) == repeatBank + 0x30);

	/* At 8000/8007, the 129th tick consumes byte 127 and borrows.
	 * 31FB:0704 must rewind both halves of the cursor after that mix. */
	for (word16 pass = 0; pass <= repeats; ++pass)
	{
		assert(DigitalWeaponEffectRepeatCount == repeats - pass);
		assert(descriptor->SourceCursorOffset == descriptor->SampleDataOffset);
		assert(descriptor->SourceCursorSegment == descriptor->SampleDataSegment);
		assert(descriptor->SourceCursorFraction == 0);
		assert(descriptor->RemainingWhole == 0x80);
		assert(descriptor->RemainingFraction == 0);
		for (word16 tick = 0; tick < 129; ++tick)
		{
			byte sample = repeatBank[0x30 + (tick == 0 ? 0 : tick - 1)];
			byte expected = DigitalPlaybackRuntime.MixLookup[sample];
			assert(DigitalSoundBusy);
			assert(ActiveDigitalDriverQueue.ActiveDescriptorCount == 1);
			assert(GetDigitalSamplePlaybackState(descriptor) == 2);
			ServiceDigitalAudioTick();
			assert(ActiveDigitalDriverQueue.OutputSample == expected);
		}
	}
	assert(!DigitalSoundBusy);
	assert(ActiveDigitalDriverQueue.ActiveDescriptorCount == 0);
	assert(GetDigitalSamplePlaybackState(descriptor) == 0);
}

static void TestSimultaneousCompletions(void)
{
	DigitalSampleDescriptor *first = StartRepeatEffect(0x06);
	DigitalSampleDescriptor *second = &DigitalSoundData.Layout.SampleDescriptors[1];

	/* The prepended one-shot is visited first and called back last
	 * on the 375F:0AE5 RETF chain. Only the other voice rewinds. */
	InitializeDigitalSampleDescriptor(second,
		HostFarPointer_Encode(DigitalWeaponSampleBuffer + 0x31), 1, 8000, 0x6633);
	ConfigureDigitalSampleCompletion(second, MAKE_FAR_POINTER(0x31FB, 0x06E9),
		FAR_OFFSET(second), FAR_SEGMENT(second));
	PrepareDigitalSamplePlayback(second);
	EnqueueDigitalSampleDescriptor(second, &ActiveDigitalDriverQueue);
	first->RemainingWhole = second->RemainingWhole = 0;
	DigitalWeaponEffectRepeatCount = 1;
	byte expected = DigitalPlaybackRuntime.MixLookup[0x40 + 0x41 - 0x80];
	ServiceDigitalAudioTick();
	assert(ActiveDigitalDriverQueue.OutputSample == expected);
	assert(DigitalWeaponEffectRepeatCount == 0);
	assert(GetDigitalSamplePlaybackState(first) == 2);
	assert(first->SourceCursorFraction == 0);
	assert(GetDigitalSamplePlaybackState(second) == 0);
	assert(ActiveDigitalDriverQueue.ActiveDescriptorCount == 1);
	assert(!DigitalSoundBusy);
	RemoveDigitalSampleDescriptor(first);
	assert(ActiveDigitalDriverQueue.ActiveDescriptorCount == 0);
}

int main(void)
{
	static const uint16 expectedOffsets[0x10] =
	{
		0x0000, 0x0027, 0x0046, 0x0063,
		0x00A2, 0x0118, 0x015B, 0x016D,
		0x017C, 0x0187, 0x019C, 0x01B5,
		0x0208, 0x0221, 0x0250, 0x025B
	};
	byte sampleData[0x08] =
		{ 0x00, 0x40, 0x80, 0xFF, 0x80, 0x80, 0x80, 0x80 };
	const byte *speakerEffectBase;
	DigitalWeaponEffectRecord *effect;
	word16 effectIndex;

	FakeBackend_Reset();
	HostFarPointer_Reset();
	SoundEffectsEnabled = TRUE;
	SoundDriverIndex = 0x00;
	DispatchWeaponEffect(0x03);
	assert(!DosAddress_IsNull(Seg426B.PendingSpeakerEffectStream));
	assert(PendingSpeakerEffectStream()[0x00] == 0xE2);
	assert(PendingSpeakerEffectStream()[0x01] == 0x01);

	PlayPCSpeakerEffectByIndex(0x00);
	speakerEffectBase = PendingSpeakerEffectStream();
	for (effectIndex = 0x00; effectIndex < 0x10; ++effectIndex)
	{
		PlayPCSpeakerEffectByIndex(effectIndex);
		assert(PendingSpeakerEffectStream() ==
			speakerEffectBase + expectedOffsets[effectIndex]);
	}

	/* Exercise the original 31FB descriptor/queue path, not the rejected
	 * object-model shortcut. Effect 06h repeats three times. */
	effect = WeaponEffectRecord(0x06);
	effect->PackedBufferOffset = 0x0000;
	effect->SampleLength = 0x0004;
	effect->PlaybackScale = 0x6633;
	DigitalWeaponSampleBuffer = sampleData;
	HostFarPointer_Register(sampleData, sizeof(sampleData));
	DigitalPlaybackRateHz = 0x1F40;
	InitializeDigitalDriverQueue(&ActiveDigitalDriverQueue);
	DigitalSoundBusy = FALSE;
	SoundDriverIndex = 0x01;
	DispatchWeaponEffect(0x06);
	assert(DigitalSoundBusy == TRUE);
	assert(DigitalWeaponEffectRepeatCount == 0x03);
	assert(ActiveDigitalSampleDescriptor != NULL);
	assert(ActiveDigitalSampleDescriptor->SampleLength == 0x0004);

	ServiceDigitalAudioTick();
	ServiceDigitalAudioTick();
	assert(fakeBackend.firstWord == 0x00C0);
	assert(fakeBackend.firstByte == 0x90);
	HandleDigitalWeaponEffectCompletion(
		FAR_OFFSET(ActiveDigitalSampleDescriptor),
		FAR_SEGMENT(ActiveDigitalSampleDescriptor));
	assert(DigitalWeaponEffectRepeatCount == 0x02);
	assert(GetDigitalSamplePlaybackState(
		ActiveDigitalSampleDescriptor) == 0x02);
	RemoveDigitalSampleDescriptor(ActiveDigitalSampleDescriptor);
	ReleaseDigitalPlaybackDriver(0x6EBE);
	RestoreDigitalPlaybackTimer();
	DigitalSoundBusy = FALSE;

	/* A second combat effect replaces the descriptor currently being mixed.
	 * This is the machine-gun/laser overlap exercised by tactical combat. */
	effect = WeaponEffectRecord(0x0E);
	effect->PackedBufferOffset = 0x0000;
	effect->SampleLength = 0x0004;
	effect->PlaybackScale = 0x6633;
	InitializeDigitalDriverQueue(&ActiveDigitalDriverQueue);
	DispatchWeaponEffect(0x0E);
	ServiceDigitalAudioTick();
	DispatchWeaponEffect(0x0E);
	assert(DigitalSoundBusy == TRUE);
	assert(ActiveDigitalDriverQueue.ActiveDescriptorCount == 0x01);
	for (effectIndex = 0x00;
		effectIndex < 0x20 && DigitalSoundBusy != FALSE;
		++effectIndex)
		ServiceDigitalAudioTick();
	assert(DigitalSoundBusy == FALSE);

	TestWeaponRepeats(0x0F, 6);
	TestWeaponRepeats(0x06, 3);
	TestSimultaneousCompletions();
	SoundEffectsEnabled = FALSE;
	DigitalSoundBusy = FALSE;
	DispatchWeaponEffect(0x06);
	assert(DigitalSoundBusy == FALSE);
	return EXIT_SUCCESS;
}
