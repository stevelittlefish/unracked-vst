// Granular 2: Beads as a plugin. For now a stereo passthrough, to prove
// the build and the formats before the DSP goes in.

#include "DistrhoPlugin.hpp"

START_NAMESPACE_DISTRHO

class Granular2 : public Plugin {
public:
    Granular2() : Plugin(0, 0, 0) {}

protected:
    const char* getLabel() const override { return "Granular2"; }
    const char* getDescription() const override {
        return "Granular texture processor, based on Mutable Instruments Beads.";
    }
    const char* getMaker() const override { return "Little Fish Audio"; }
    const char* getLicense() const override { return "Proprietary"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }

    void initParameter(uint32_t, Parameter&) override {}

    void run(const float** inputs, float** outputs, uint32_t frames,
             const MidiEvent*, uint32_t) override
    {
        for (uint32_t c = 0; c < 2; ++c)
            if (outputs[c] != inputs[c])
                std::memcpy(outputs[c], inputs[c], frames * sizeof(float));
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Granular2)
};

Plugin* createPlugin() { return new Granular2(); }

END_NAMESPACE_DISTRHO
