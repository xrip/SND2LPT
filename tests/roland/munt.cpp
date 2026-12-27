/* Host-only adapter to the integer renderer in PicoFaceCM. */
#include <cstdint>
#include <cstring>
#include "File.h"
#include "ROMInfo.h"
#include "Synth.h"
#include "Structures.h"
#include "Tables.h"
#include "LA32WaveGenerator.h"

using namespace MT32Emu;
static Synth *synth;
static struct : ReportHandler {
    void printDebug(const char *, va_list) override {}
} silent;

extern "C" bool ref_open(const uint8_t *control, const uint8_t *pcm, unsigned pcmSize) {
    delete synth;
    synth = new Synth(&silent);
    ArrayFile c(control, 65536), p(pcm, pcmSize);
    const ROMImage *ctrl = ROMImage::makeROMImage(&c);
    const ROMImage *waves = ROMImage::makeROMImage(&p);
    synth->selectRendererType(RendererType_BIT16S);
    synth->setPerPartialPitchJitter(true);
    synth->setChunkedAbortRuns(true);
    synth->setMIDIDelayMode(MIDIDelayMode_IMMEDIATE);
    bool ok = synth->open(*ctrl, *waves, 32, AnalogOutputMode_DIGITAL_ONLY);
    // Munt can select the model-specific wet gain only after open.
    if (ok) synth->setReverbOutputGain(1.0f);
    ROMImage::freeROMImage(ctrl);
    ROMImage::freeROMImage(waves);
    return ok;
}

extern "C" void ref_close() {
    delete synth;
    synth = nullptr;
}

extern "C" bool ref_send(const uint8_t *bytes, unsigned count, bool queue) {
    if (bytes[0] == 0xf0) {
        if (queue) return synth->playSysex(bytes, count);
        synth->playSysexNow(bytes, count);
        return true;
    }
    uint32_t word = 0;
    for (unsigned i = 0; i < count; i++) word |= uint32_t(bytes[i]) << (8 * i);
    if (queue) return synth->playMsg(word);
    synth->playMsgNow(word);
    return true;
}

extern "C" void ref_render(int16_t *stereo, unsigned frames) {
    synth->render(stereo, frames);
}

/* Use -fno-access-control for the host check of the offline ROM converter. */
extern "C" void ref_bank(void *patches, void *pcm) {
    std::memcpy(patches, synth->mt32ram.timbres, sizeof synth->mt32ram.timbres);
    std::memcpy(pcm, synth->pcmROMData, 2 * synth->pcmROMSize);
}

extern "C" void ref_wave(int16_t *out, unsigned n, unsigned pitch, unsigned width, unsigned resonance,
                         bool saw, int amp, int da, int cutoff, int dc, const int16_t *pcm, bool loop) {
    LA32IntPartialPair wg;
    wg.initTables(Tables::getInstance());
    wg.init(false, false);
    const auto side = LA32PartialPair::MASTER;
    wg.deactivate(LA32PartialPair::SLAVE);
    if (pcm) wg.initPCM(side, pcm, 2048, loop);
    else wg.initSynth(side, saw, width, resonance);
    wg.setPitch(side, pitch);
    for (unsigned i = 0; i < n; ++i) {
        wg.setAmp(side, amp);
        if (!pcm) wg.setCutoff(side, cutoff > (240 << 18) ? 240 << 18 : cutoff);
        wg.generateNextSample(side);
        out[i] = wg.nextOutSample();
        amp += da;
        cutoff += dc;
    }
}
