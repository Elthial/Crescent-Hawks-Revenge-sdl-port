// YM3812 hardware boundary for the AdLib music driver at 3621:0BBE.
#include "opl2.h"
#include "ymfm_notice.h"
#include <ymfm_opl.h>
#include <optional>

namespace
{
constexpr uint32_t chipClock = 3579545;
constexpr uint32_t outputPeriod = 72 * 48000;

class AdLib
{
public:
    AdLib() { chip.reset(); }

    void write(uint16_t port, uint8_t value)
    {
        if (port == 0x388)
        {
            address = value;
            return;
        }

        // An off/on pair can arrive in a single PIT service. Give the
        // chip time to see both edges, even in a large SDL callback.
        if (count == capacity)
        {
            // Catch up after an output stall without losing register state
            // or blocking a producer that also owns the audio mutex.
            while (count == capacity)
                clockSample();
        }
        pending[(head + count) % capacity] = { address, value };
        ++count;
    }

    int32_t sample()
    {
        // One DAC sample per 72 master clocks. Keep the fractional phase
        // across callbacks and interpolate to the 48 kHz mono SDL stream.
        phase += chipClock;
        while (phase >= outputPeriod)
        {
            phase -= outputPeriod;
            previous = current;
            current = clockSample();
        }
        const int32_t dac = previous +
            int32_t(int64_t(current - previous) * phase / outputPeriod);

        // Remove DC from asymmetric waveforms (about 3.7 Hz at 48 kHz).
        // A fixed 3:2 mixer gain matches the reference FM channel level.
        // Leave saturation to SDL after speech and effects are mixed in.
        bias += (dac - bias) / 2048.0;
        return int32_t((dac - bias) * 1.5);
    }

private:
    int32_t clockSample()
    {
        if (wait != 0)
            --wait;
        else if (count != 0)
        {
            const Write &next = pending[head];
            chip.write_address(next.reg);
            chip.write_data(next.data);
            head = (head + 1) % capacity;
            --count;
            wait = 1; // Two chip samples between data writes.
        }
        ymfm::ym3812::output_data output;
        chip.generate(&output);
        return output.data[0];
    }

    struct Write { uint8_t reg, data; };
    static constexpr unsigned capacity = 1024;
    ymfm::ymfm_interface bus;
    ymfm::ym3812 chip{bus};
    Write pending[capacity]{};
    unsigned head = 0, count = 0, wait = 0;
    uint8_t address = 0;
    uint32_t phase = 0;
    double bias = 0;
    int32_t previous = 0, current = 0;
};

// Construct on the producer's first port access, never in the audio callback.
std::optional<AdLib> adlib;
}

void OPL2Write(uint16_t port, uint8_t value)
{
    if (!adlib)
        adlib.emplace();
    adlib->write(port, value);
}

int32_t OPL2Sample(void)
{
    return adlib ? adlib->sample() : 0;
}

void OPL2Close(void)
{
    adlib.reset();
}

const char *OPL2License(void)
{
    return ymfmNotice;
}
