#include "revenge/platform_backend.h"
#include "revenge/audio.h"
#include "revenge/debug.h"

#include <SDL3/SDL.h>
#include <limits.h>
#include <math.h>
#include <string.h>

enum
{
    AudioSampleRate = 0xBB80,
    AudioQueueCapacity = 0x20000,
    AudioChunkSampleCount = 0x0200,
    BitstreamAmplitude = 0x2000,
    SpeakerRate = 65536,
    SpeakerHigh = 10000,
    SpeakerCutoffHz = 10000,
    SpeakerQueueCapacity = 0x2000,
	MIDIEnvelopeMaximum = 0xFFFF,
	MIDIEnvelopeAttackStep = 0x0100,
	MIDIEnvelopeReleaseStep = 0x0040
};

#define AUDIO_TWO_PI 6.28318530717958647692

typedef struct MIDIVoice
{
    uint32 phase;
    uint32 phaseStep;
	uint32 noiseState;
	word16 semanticVoiceId;
	word16 envelopeLevel;
    byte channel;
    byte note;
    byte velocity;
	byte program;
	byte voiceClass;
	byte semanticVoice;
	byte releasing;
    byte active;
} MIDIVoice;

static SDL_AudioStream *audioStream;
static SDL_Mutex *audioMutex;
static int16_t digitalQueue[AudioQueueCapacity];
static size_t digitalQueueRead;
static size_t digitalQueueCount;
static uint16 speakerDivisor = 0x0000;
static uint16 digitalSampleRate = 0x1F40;
static uint32 digitalOutputPhase;

/* The speaker is a single continuous output. Its phase and filter history
 * advance on the audio thread, including through rests and buffer boundaries. */
static struct
{
    uint32 untilEdge;
    bool high;
    double level;
    double lowpass[3];
    double previous;
    uint32 resamplePhase;
    double bias;
} speaker;
static byte speakerEnabled;
static uint32 speakerQueue[SpeakerQueueCapacity];
static size_t speakerRead;
static size_t speakerCount;
static uint32 speakerRemainder;
static bool effectActive;
static bool effectPrimed;
static byte speakerControlState;
static word16 timedDelayScale;
static word16 timedByteCount;
static uint16 speakerSampleRate = SCENARIO_DIGITAL_SOUND_SAMPLE_RATE_HZ;
static size_t speechFrames;
static MIDIVoice midiVoices[0x20];
static byte midiStatus;
static byte midiData[0x02];
static byte midiDataCount;
static byte midiDataExpected;
static byte tracedMusicVoiceCount;
static int32_t midiFilterSample;

/* 3621:0A5C and 0B88 service one SN76496-style tone per interrupt.
 * Keep the latch and free-running oscillators separate for each device. */
typedef struct PSGTone
{
    uint32 phase;
    uint32 step;
    int16 amplitude;
} PSGTone;

typedef struct PSG
{
    PSGTone tone[3];
    byte latch;
} PSG;

static PSG tandyPSG;
static PSG ps1PSG;

static void WritePSG(PSG *chip, byte value)
{
    /* 2 dB per step. Attenuation 15 disconnects the voice. */
    static const int16 levels[16] = {
        4096, 3254, 2584, 2053, 1631, 1295, 1029, 817,
        649, 516, 410, 325, 258, 205, 163, 0
    };
    if (value & 0x80)
        chip->latch = value;
    unsigned channel = (chip->latch >> 5) & 3;
    if (channel == 3 || !(chip->latch & 0x80))
        return; /* The music drivers never program the noise channel. */

    PSGTone *tone = &chip->tone[channel];
    if (chip->latch & 0x10)
        tone->amplitude = levels[value & 0x0F];
    else if (!(value & 0x80))
    {
        /* Commit the paired frequency writes together. The low nibble
         * arrives first, followed by six high bits. f = clock / (32*N). */
        uint32 period = ((value & 0x3F) << 4) | (chip->latch & 0x0F);
        uint32 clockHz = chip == &tandyPSG ? 3579545 : 4000000;
        /* 375F:02F2 programs Tandy tone 0 as a PCM carrier. Its audio
         * already comes through WriteUnsigned8Sample. Also reject the
         * out-of-range note sentinel (period 1) above Nyquist. */
        if ((chip == &tandyPSG && channel == 0 && period == 7)
            || period * 16 * AudioSampleRate <= clockHz)
            tone->step = 0;
        else
            tone->step = (uint32)(((uint64_t)clockHz << 32)
                / (32 * period * AudioSampleRate));
    }
}

static int32_t NextPSGSample(PSG *chip)
{
    int32_t sample = 0;
    for (int i = 0; i < 3; ++i)
    {
        PSGTone *tone = &chip->tone[i];
        if (tone->step == 0)
            continue;
        sample += (tone->phase & 0x80000000u) ? -tone->amplitude : tone->amplitude;
        tone->phase += tone->step;
    }
    return sample;
}

static uint32 MIDIPhaseStep(byte note)
{
    static const uint16 baseFrequencyHundredths[0x0C] =
    {
        0x0331, 0x0362, 0x0395, 0x03CC,
        0x0406, 0x0443, 0x0484, 0x04C9,
        0x0512, 0x055F, 0x05B1, 0x0608
    };
    uint64_t frequencyHundredths;

    frequencyHundredths = (uint64_t)baseFrequencyHundredths[note % 0x0C]
        << (note / 0x0C);
    return (uint32)((frequencyHundredths << 0x20)
        / (AudioSampleRate * 0x64ULL));
}

static void StopMIDINote(byte channel, byte note)
{
    byte voice;

    for (voice = 0x00; voice < 0x20; ++voice)
    {
        if (midiVoices[voice].active != FALSE
            && midiVoices[voice].channel == channel
            && midiVoices[voice].note == note)
			midiVoices[voice].releasing = TRUE;
    }
}

static void StartSynthMIDINote(byte channel, byte note, byte velocity)
{
    byte voice;
    byte selectedVoice;

    StopMIDINote(channel, note);
    selectedVoice = 0x00;
    for (voice = 0x00; voice < 0x20; ++voice)
    {
        selectedVoice = voice;
        if (midiVoices[voice].active == FALSE)
            break;
    }
    midiVoices[selectedVoice].phase = 0x00000000UL;
    midiVoices[selectedVoice].phaseStep = MIDIPhaseStep(note);
	midiVoices[selectedVoice].noiseState =
		0x9E3779B9UL ^ ((uint32)channel << 0x10) ^ note;
	midiVoices[selectedVoice].envelopeLevel = 0x0000;
    midiVoices[selectedVoice].channel = channel;
    midiVoices[selectedVoice].note = note;
    midiVoices[selectedVoice].velocity = velocity;
	midiVoices[selectedVoice].program = channel;
	midiVoices[selectedVoice].voiceClass = 0x20;
	midiVoices[selectedVoice].semanticVoice = FALSE;
	midiVoices[selectedVoice].releasing = FALSE;
    midiVoices[selectedVoice].active = TRUE;
}

static void ApplyMIDIMessage(void)
{
    byte messageType;
    byte channel;

    messageType = midiStatus & 0xF0;
    channel = midiStatus & 0x0F;
    if (messageType == 0x80)
        StopMIDINote(channel, midiData[0x00]);
    else if (messageType == 0x90)
    {
        if (midiData[0x01] == 0x00)
            StopMIDINote(channel, midiData[0x00]);
        else
            StartSynthMIDINote(channel, midiData[0x00], midiData[0x01]);
    }
    else if (messageType == 0xB0 && midiData[0x00] == 0x7B)
    {
        byte voice;

        for (voice = 0x00; voice < 0x20; ++voice)
        {
            if (midiVoices[voice].channel == channel)
				midiVoices[voice].releasing = TRUE;
        }
    }
}

static int16_t NextMIDISample(void)
{
    int32_t mixedSample;
    byte voice;

    mixedSample = 0x00000000L;
    for (voice = 0x00; voice < 0x20; ++voice)
    {
        if (midiVoices[voice].active == FALSE)
            continue;
		{
			int16_t waveformSample;

			if (midiVoices[voice].releasing != FALSE)
			{
				if (midiVoices[voice].envelopeLevel <=
					MIDIEnvelopeReleaseStep)
				{
					midiVoices[voice].envelopeLevel = 0x0000;
					midiVoices[voice].active = FALSE;
					continue;
				}
				midiVoices[voice].envelopeLevel -=
					MIDIEnvelopeReleaseStep;
			}
			else if (midiVoices[voice].envelopeLevel <
				MIDIEnvelopeMaximum - MIDIEnvelopeAttackStep)
			{
				midiVoices[voice].envelopeLevel += MIDIEnvelopeAttackStep;
			}
			else
			{
				midiVoices[voice].envelopeLevel = MIDIEnvelopeMaximum;
			}
			if ((midiVoices[voice].voiceClass & 0x20) == 0x00)
			{
				uint32 noise;

				noise = midiVoices[voice].noiseState;
				noise ^= noise << 0x0D;
				noise ^= noise >> 0x11;
				noise ^= noise << 0x05;
				midiVoices[voice].noiseState = noise;
				waveformSample = (int16_t)((int32_t)(noise >> 0x18)
					- 0x0080) * 0x02;
			}
			else
			{
				double carrierPhase;
				double modulationIndex;
				double modulator;

				carrierPhase = (double)midiVoices[voice].phase
					* AUDIO_TWO_PI / 4294967296.0;
				modulationIndex = 0.15
					+ (double)(midiVoices[voice].program & 0x07) * 0.08;
				modulator = sin(carrierPhase * 0x02) * modulationIndex;
				waveformSample = (int16_t)(
					sin(carrierPhase + modulator) * 0x0200);
			}
			/* Preserve the sign through gain scaling. At full velocity
			 * the product can exceed INT32_MAX before division. */
			mixedSample += (int32_t)((int64_t)waveformSample
				* midiVoices[voice].velocity * midiVoices[voice].envelopeLevel
				/ (0x20L * MIDIEnvelopeMaximum));
		}
        midiVoices[voice].phase += midiVoices[voice].phaseStep;
    }
	midiFilterSample = (midiFilterSample * 0x03 + mixedSample) / 0x04;
	mixedSample = midiFilterSample;
    if (mixedSample > INT16_MAX)
        mixedSample = INT16_MAX;
    else if (mixedSample < INT16_MIN)
        mixedSample = INT16_MIN;
    return (int16_t)mixedSample;
}

/* Zero in the queue means gate off. PIT count zero represents 65536. */
static uint32 CurrentSpeakerCount(void)
{
    if (!speakerEnabled)
        return 0;
    return speakerDivisor ? speakerDivisor : 65536u;
}

/* Integrate the finite rise/fall across part of a 65536 Hz sample.
 * The DOSBox-X reference takes about 7.43 us for a full excursion. */
static double SpeakerArea(double target, double duration)
{
    const double riseTime = 7.43e-6 * SpeakerRate;
    double delta = target - speaker.level;
    double ramp = fabs(delta) * (riseTime / SpeakerHigh);
    double elapsed = ramp < duration ? ramp : duration;
    double start = speaker.level;

    if (ramp <= duration)
        speaker.level = target;
    else
        speaker.level += delta * (duration / ramp);
    return (start + speaker.level) * 0.5 * elapsed
        + target * (duration - elapsed);
}

static void AdvanceSpeakerSource(uint32 count)
{
    /* Time units are 1 / SpeakerRate of a PIT clock. A mode 3 reload
     * takes effect at the next edge. Raising the gate starts high. */
    const uint32 halfPeriod = count * (SpeakerRate / 2u);
    uint32 remaining = PIT_INPUT_FREQUENCY_HZ;
    double value = 0;

    if (count == 0)
    {
        speaker.untilEdge = 0;
        value = SpeakerArea(0, 1);
    }
    else
    {
        if (!speaker.untilEdge)
        {
            speaker.high = true;
            speaker.untilEdge = halfPeriod;
        }
        while (remaining)
        {
            uint32 span = remaining < speaker.untilEdge
                ? remaining : speaker.untilEdge;
            value += SpeakerArea(speaker.high ? SpeakerHigh : 0,
                (double)span / PIT_INPUT_FREQUENCY_HZ);
            remaining -= span;
            speaker.untilEdge -= span;
            if (!speaker.untilEdge)
            {
                speaker.high = !speaker.high;
                speaker.untilEdge = halfPeriod;
            }
        }
    }

    /* Three cascaded RC stages before conversion to the output rate. */
    const double alpha =
        1.0 / (1.0 + SpeakerRate / (AUDIO_TWO_PI * SpeakerCutoffHz));
    for (int i = 0; i < 3; ++i)
    {
        speaker.lowpass[i] += alpha * (value - speaker.lowpass[i]);
        /* Avoid subnormal arithmetic during long silent intervals. */
        if (speaker.lowpass[i] < 1e-10)
            speaker.lowpass[i] = 0;
        value = speaker.lowpass[i];
    }
}

static int16_t RenderSpeakerSample(uint32 count)
{
    speaker.resamplePhase += SpeakerRate;
    while (speaker.resamplePhase >= AudioSampleRate)
    {
        speaker.resamplePhase -= AudioSampleRate;
        speaker.previous = speaker.lowpass[2];
        AdvanceSpeakerSource(count);
    }
    double sample = speaker.previous + (speaker.lowpass[2] - speaker.previous)
        * speaker.resamplePhase / AudioSampleRate;

    /* Remove the unipolar drive's DC component over one second. Apply
     * this only to the speaker so PCM and MIDI keep their existing mix. */
    sample -= speaker.bias;
    speaker.bias += sample / AudioSampleRate;
    if (speaker.bias < 1e-10)
        speaker.bias = 0;
    return (int16_t)sample;
}

/* Queue one gate/count snapshot per output frame. A device buffer can
 * span several IRQs, and the filter must also run during unqueued silence.
 * SDL mutexes are recursive, so the decoder can use the normal port calls. */
void SDLBackend_ServiceSpeakerEffectTick(void)
{
    if (!Seg426B.SpeakerEffectServiceActive)
    {
        DecodePCSpeakerEffectTick();
        return;
    }

    if (audioMutex != NULL)
        SDL_LockMutex(audioMutex);
    DecodePCSpeakerEffectTick();
    effectActive = Seg426B.SpeakerEffectServiceActive != 0;
    if (effectActive)
    {
        /* Carry the fractional sample across the 4096-clock intervals. */
        speakerRemainder += AudioSampleRate * 0x1000;
        while (speakerRemainder >= PIT_INPUT_FREQUENCY_HZ)
        {
            speakerRemainder -= PIT_INPUT_FREQUENCY_HZ;
            if (speakerCount == SpeakerQueueCapacity)
            {
                /* Bound latency after a stalled audio device. */
                speakerRead = (speakerRead + 1) % SpeakerQueueCapacity;
                --speakerCount;
            }
            speakerQueue[(speakerRead + speakerCount) % SpeakerQueueCapacity] =
                CurrentSpeakerCount();
            ++speakerCount;
        }
    }
    if (audioMutex != NULL)
        SDL_UnlockMutex(audioMutex);
}

static uint32 NextSpeakerCount(size_t primeFrames)
{
    if (speakerCount == 0)
    {
        effectPrimed = false;
        return effectActive ? 0 : CurrentSpeakerCount();
    }
    /* Always drain a finished effect, even a short one below threshold. */
    if (!effectPrimed && effectActive && speakerCount < primeFrames)
        return 0;
    effectPrimed = true;
    uint32 count = speakerQueue[speakerRead];
    speakerRead = (speakerRead + 1) % SpeakerQueueCapacity;
    --speakerCount;
    return count;
}

static int MixAudioBlock(int16 *samples, int remainingFrames)
{
    int sampleCount = remainingFrames < AudioChunkSampleCount
        ? remainingFrames : AudioChunkSampleCount;
    /* SDL can ask for several submissions at once. Before starting a
     * speaker effect, cover the rest of this request plus a chunk for
     * the discrete 4096-clock producer ticks and host scheduling jitter.
     * Reconsider at each chunk so playback can start within a request. */
    size_t primeFrames = (size_t)remainingFrames + AudioChunkSampleCount;
    if (primeFrames < 2 * AudioChunkSampleCount)
        primeFrames = 2 * AudioChunkSampleCount;
    if (primeFrames > SpeakerQueueCapacity)
        primeFrames = SpeakerQueueCapacity;

    if (audioMutex != NULL)
        SDL_LockMutex(audioMutex);
    for (int sample = 0; sample < sampleCount; ++sample)
    {
        int32_t mixedSample = 0;
        if (speechFrames != 0)
            --speechFrames;
        else
            mixedSample = (int32_t)RenderSpeakerSample(NextSpeakerCount(primeFrames))
                + NextMIDISample() + NextPSGSample(&tandyPSG) + NextPSGSample(&ps1PSG);
        if (digitalQueueCount != 0)
        {
            mixedSample += digitalQueue[digitalQueueRead];
            digitalQueueRead = (digitalQueueRead + 1) % AudioQueueCapacity;
            --digitalQueueCount;
        }
        if (mixedSample > INT16_MAX)
            mixedSample = INT16_MAX;
        else if (mixedSample < INT16_MIN)
            mixedSample = INT16_MIN;
        samples[sample] = (int16_t)mixedSample;
    }
    if (audioMutex != NULL)
        SDL_UnlockMutex(audioMutex);
    return sampleCount;
}

void SDLBackend_MixAudio(int16 *samples, int sampleCount)
{
    while (sampleCount > 0)
    {
        int count = MixAudioBlock(samples, sampleCount);
        samples += count;
        sampleCount -= count;
    }
}

static void SDLCALL FeedAudio(
    void *userData,
    SDL_AudioStream *stream,
    int additionalAmount,
    int totalAmount)
{
    int16_t samples[AudioChunkSampleCount];

    (void)userData;
    (void)totalAmount;
    while (additionalAmount > 0x00)
    {
        int sampleCount;

        int remainingFrames = additionalAmount / (int)sizeof(samples[0x00]);
        if (remainingFrames == 0)
            break;
        sampleCount = MixAudioBlock(samples, remainingFrames);
        if (!SDL_PutAudioStreamData(
            stream, samples, sampleCount * (int)sizeof(samples[0x00])))
            break;
        additionalAmount -= sampleCount * (int)sizeof(samples[0x00]);
    }
}

int SDLBackend_OpenAudio(void)
{
    SDL_AudioSpec specification;

    if (audioStream != NULL)
        return TRUE;
    specification.format = SDL_AUDIO_S16;
    specification.channels = 0x01;
    specification.freq = AudioSampleRate;
    audioMutex = SDL_CreateMutex();
    if (audioMutex == NULL)
        return FALSE;
    audioStream = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
        &specification,
        FeedAudio,
        NULL);
    if (audioStream == NULL || !SDL_ResumeAudioStreamDevice(audioStream))
    {
        SDLBackend_CloseAudio();
        return FALSE;
    }
    return TRUE;
}

void SDLBackend_CloseAudio(void)
{
    SDL_DestroyAudioStream(audioStream);
    audioStream = NULL;
    SDL_DestroyMutex(audioMutex);
    audioMutex = NULL;
    speechFrames = 0;
    digitalQueueRead = 0x0000;
    digitalQueueCount = 0x0000;
    digitalOutputPhase = 0x00000000UL;
    speakerRead = 0;
    speakerCount = 0;
    speakerRemainder = 0;
    memset(&speaker, 0, sizeof(speaker));
    speakerDivisor = 0;
    effectActive = false;
    effectPrimed = false;
    speakerControlState = 0x00;
    speakerEnabled = FALSE;
    memset(midiVoices, 0x00, sizeof(midiVoices));
    memset(&tandyPSG, 0, sizeof(tandyPSG));
    memset(&ps1PSG, 0, sizeof(ps1PSG));
	midiFilterSample = 0x00000000L;
    midiStatus = 0x00;
    midiDataCount = 0x00;
    midiDataExpected = 0x00;
}

byte SDLBackend_EnablePCSpeaker(void)
{
    if (audioMutex != NULL)
        SDL_LockMutex(audioMutex);
    speakerControlState |= 0x03;
    speakerEnabled = TRUE;
    if (audioMutex != NULL)
        SDL_UnlockMutex(audioMutex);
    return speakerControlState;
}

void SDLBackend_SilencePCSpeaker(void)
{
    if (audioMutex != NULL)
        SDL_LockMutex(audioMutex);
    speakerControlState &= 0xFC;
    speakerEnabled = FALSE;
    if (audioMutex != NULL)
        SDL_UnlockMutex(audioMutex);
}

void SDLBackend_WritePCSpeakerPITDivisor(uint16 divisor)
{
    if (audioMutex != NULL)
        SDL_LockMutex(audioMutex);
    speakerDivisor = divisor;
    if (audioMutex != NULL)
        SDL_UnlockMutex(audioMutex);
}

void SDLBackend_SetPCSpeakerSampleRate(uint16 sampleRateHz)
{
    if (sampleRateHz != 0x0000)
        speakerSampleRate = sampleRateHz;
}

void SDLBackend_BeginPCSpeakerTimedOutput(word16 delayScale)
{
    /* 373D:000E loads the word argument into DX, but every delay loop uses
     * DL/DH/AH. The high argument byte is therefore discarded by the DOS
     * routine before any timed output is produced. */
    timedDelayScale = (word16)(byte)delayScale;
    timedByteCount = 0x0000;
}

void SDLBackend_WritePCSpeakerBitstream(
    const byte *sampleData,
    word16 byteCount)
{
    /* 373D:0057 consumes complete words. Calibration only measures the
     * delay loop. Keep its synthetic pattern out of the speech queue. */
    word16 count = byteCount & 0xFFFE;
    timedByteCount = (word16)(timedByteCount + count);
    if (sampleData == NULL || sampleData ==
        (const byte *)PCSpeakerSampleConversion.CalibrationBitstream)
        return;

    /* 3717:0046 replaces each source byte with eight speaker bits. One
     * byte lasts one source sample, including when audio is unavailable.
     * Bound each write so a long descriptor can span the host queue. */
    while (count != 0)
    {
        uint32 bytes = count > 0x0800 ? 0x0800 : count;
        uint32 frames = bytes * AudioSampleRate / speakerSampleRate;
        if (audioMutex != NULL)
        {
            SDL_LockMutex(audioMutex);
            for (uint32 i = 0; i < frames && digitalQueueCount < AudioQueueCapacity; ++i)
            {
                uint32 bit = (uint32)((uint64_t)i * speakerSampleRate * 8 / AudioSampleRate);
                size_t offset = (digitalQueueRead + digitalQueueCount) % AudioQueueCapacity;
                digitalQueue[offset] = (sampleData[bit >> 3] & (1u << (bit & 7)))
                    ? BitstreamAmplitude : -BitstreamAmplitude;
                ++digitalQueueCount;
                ++speechFrames;
            }
            SDL_UnlockMutex(audioMutex);
        }
        SDLBackend_HoldSpeakerOutput(UINT64_C(1000000000) * bytes / speakerSampleRate);
        sampleData += bytes;
        count = (word16)(count - bytes);
    }
}

word16 SDLBackend_EndPCSpeakerTimedOutput(void)
{
    /* The DOS routine measured calibration output with PIT channel zero. The
     * host has no corresponding busy-loop cost, so report the instruction-
     * proportional count used by the recovered scale search. */
    return (word16)((uint32)timedByteCount * 0x08 * timedDelayScale);
}

void SDLBackend_PlayUnsigned8PCM(
    const byte *sampleData,
    uint16 byteCount,
    uint16 sourceRateHz,
    uint16 playbackScale,
    uint16 repeatCount)
{
    uint32 effectiveRateHz;
    uint16 pass;

    if (audioMutex == NULL || sampleData == NULL || byteCount == 0x0000
        || sourceRateHz == 0x0000 || playbackScale == 0x0000)
    {
        return;
    }
    effectiveRateHz = (uint32)(((uint64_t)sourceRateHz * playbackScale)
        / DIGITAL_WEAPON_EFFECT_UNITY_SCALE);
    if (effectiveRateHz == 0x00000000UL)
        effectiveRateHz = 0x00000001UL;

    SDL_LockMutex(audioMutex);
    speechFrames = 0;
    digitalQueueRead = 0x0000;
    digitalQueueCount = 0x0000;
    for (pass = 0x0000; pass <= repeatCount; ++pass)
    {
        uint32 outputSampleCount;
        uint32 outputSample;

        outputSampleCount = (uint32)(((uint64_t)byteCount
            * AudioSampleRate) / effectiveRateHz);
        if (outputSampleCount > AudioQueueCapacity - digitalQueueCount)
            outputSampleCount = (uint32)(AudioQueueCapacity
                - digitalQueueCount);
        for (outputSample = 0x00000000UL;
            outputSample < outputSampleCount;
            ++outputSample)
        {
            uint32 sourceSample;
            size_t writeOffset;

            sourceSample = (uint32)(((uint64_t)outputSample
                * effectiveRateHz) / AudioSampleRate);
            if (sourceSample >= byteCount)
                sourceSample = byteCount - 0x0001;
            writeOffset = (digitalQueueRead + digitalQueueCount)
                % AudioQueueCapacity;
            digitalQueue[writeOffset] = (int16_t)(
                ((int16)sampleData[sourceSample] - 0x0080) * 0x0100);
            ++digitalQueueCount;
        }
        if (digitalQueueCount == AudioQueueCapacity)
            break;
    }
    SDL_UnlockMutex(audioMutex);
}

void SDLBackend_WaitForUnsigned8PCM(void)
{
    for (;;)
    {
        size_t queuedSampleCount;

        if (audioMutex == NULL)
            return;
        SDL_LockMutex(audioMutex);
        queuedSampleCount = digitalQueueCount;
        SDL_UnlockMutex(audioMutex);
        if (queuedSampleCount == 0x0000)
            return;
        SDL_Delay(0x01);
    }
}

void SDLBackend_WriteMIDIByte(byte midiByte)
{
    if (audioMutex != NULL)
        SDL_LockMutex(audioMutex);
    if ((midiByte & 0x80) != 0x00)
    {
        midiStatus = midiByte;
        midiDataCount = 0x00;
        if (midiByte < 0xF0)
        {
            byte messageType;

            messageType = midiByte & 0xF0;
            midiDataExpected = messageType == 0xC0 || messageType == 0xD0
                ? 0x01 : 0x02;
        }
        else
            midiDataExpected = 0x00;
    }
    else if (midiDataExpected != 0x00)
    {
        midiData[midiDataCount++] = midiByte;
        if (midiDataCount == midiDataExpected)
        {
            ApplyMIDIMessage();
            midiDataCount = 0x00;
        }
    }
    if (audioMutex != NULL)
        SDL_UnlockMutex(audioMutex);
}

void SDLBackend_StartMusicVoice(
	word16 voiceId,
	byte note,
	byte velocity,
	byte program,
	byte voiceClass)
{
	byte voice;
	byte selectedVoice;

	if (audioMutex != NULL)
		SDL_LockMutex(audioMutex);
	/* A retrigger owns the same DOS voice even while its previous note
	 * is releasing. Remember the first gap but search all active slots. */
	selectedVoice = 0x20;
	for (voice = 0x00; voice < 0x20; ++voice)
	{
		if (midiVoices[voice].active == FALSE)
		{
			if (selectedVoice == 0x20)
				selectedVoice = voice;
			continue;
		}
		if (midiVoices[voice].semanticVoice != FALSE
			&& midiVoices[voice].semanticVoiceId == voiceId)
		{
			selectedVoice = voice;
			break;
		}
	}
	if (selectedVoice == 0x20)
		selectedVoice = 0x1F;
	midiVoices[selectedVoice].phase = 0x00000000UL;
	midiVoices[selectedVoice].phaseStep = MIDIPhaseStep(note);
	midiVoices[selectedVoice].noiseState =
		0x9E3779B9UL ^ ((uint32)voiceId << 0x08) ^ note;
	midiVoices[selectedVoice].envelopeLevel = 0x0000;
	midiVoices[selectedVoice].semanticVoiceId = voiceId;
	midiVoices[selectedVoice].channel = 0x00;
	midiVoices[selectedVoice].note = note;
	midiVoices[selectedVoice].velocity = velocity;
	midiVoices[selectedVoice].program = program;
	midiVoices[selectedVoice].voiceClass = voiceClass;
	midiVoices[selectedVoice].semanticVoice = TRUE;
	midiVoices[selectedVoice].releasing = FALSE;
	midiVoices[selectedVoice].active = TRUE;
	if (tracedMusicVoiceCount < 0x10)
	{
		RevengeTrace(
			"audio: voice=%04X note=%u velocity=%u program=%u class=%02X\n",
			voiceId, note, velocity, program, voiceClass);
		++tracedMusicVoiceCount;
	}
	if (audioMutex != NULL)
		SDL_UnlockMutex(audioMutex);
}

void SDLBackend_StopMusicVoice(word16 voiceId)
{
	byte voice;

	if (audioMutex != NULL)
		SDL_LockMutex(audioMutex);
	for (voice = 0x00; voice < 0x20; ++voice)
	{
		if (midiVoices[voice].semanticVoice != FALSE
			&& midiVoices[voice].semanticVoiceId == voiceId)
		{
			midiVoices[voice].releasing = TRUE;
		}
	}
	if (audioMutex != NULL)
		SDL_UnlockMutex(audioMutex);
}

void SDLBackend_ResetMusicVoices(void)
{
	byte voice;

	if (audioMutex != NULL)
		SDL_LockMutex(audioMutex);
	for (voice = 0x00; voice < 0x20; ++voice)
	{
		if (midiVoices[voice].semanticVoice != FALSE)
		{
			midiVoices[voice].active = FALSE;
			midiVoices[voice].releasing = FALSE;
			midiVoices[voice].envelopeLevel = 0x0000;
		}
	}
	if (audioMutex != NULL)
		SDL_UnlockMutex(audioMutex);
}

word16 SDLBackend_ProbeLegacyAudioDevice(byte deviceId)
{
	/* Tandy, IBM PS/1, hosted AdLib voices and the MPU-401 byte path. */
	return deviceId >= 0x01 && deviceId <= 0x04 ? TRUE : FALSE;
}

byte SDLBackend_ReadLegacyAudioPort(word16 port)
{
	(void) port;
	return 0x00;
}

void SDLBackend_WriteLegacyAudioPort(word16 port, byte value)
{
    PSG *chip;
    if (port == 0x00C0 || port == 0x00C1)
        chip = &tandyPSG;
    else if (port == 0x0205)
        chip = &ps1PSG;
    else
        return;

    if (audioMutex != NULL)
        SDL_LockMutex(audioMutex);
    WritePSG(chip, value);
    if (audioMutex != NULL)
        SDL_UnlockMutex(audioMutex);
}

void SDLBackend_SetDigitalOutputRate(word16 sampleRateHz)
{
    if (sampleRateHz != 0x0000)
        digitalSampleRate = sampleRateHz;
    digitalOutputPhase = 0x00000000UL;
}

void SDLBackend_WriteUnsigned8Sample(byte sample)
{
    if (audioMutex == NULL || digitalSampleRate == 0x0000)
        return;
    SDL_LockMutex(audioMutex);
    digitalOutputPhase += AudioSampleRate;
    while (digitalOutputPhase >= digitalSampleRate &&
        digitalQueueCount < AudioQueueCapacity)
    {
        size_t writeOffset;

        writeOffset = (digitalQueueRead + digitalQueueCount)
            % AudioQueueCapacity;
        digitalQueue[writeOffset] =
            (int16_t)(((int16)sample - 0x0080) * 0x0100);
        ++digitalQueueCount;
        digitalOutputPhase -= digitalSampleRate;
    }
    SDL_UnlockMutex(audioMutex);
}
