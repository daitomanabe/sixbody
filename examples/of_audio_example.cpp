// Illustrative openFrameworks callback, not a standalone application.
// Requires an explicitly selected SIXBODY simulator device.
#include "ofMain.h"
#include <array>
#include <cmath>
class SixbodyExample : public ofBaseApp {
    std::array<double, 6> phase{};
    const std::array<double, 6> freq{101,113,127,139,151,163};
    float simGain = 0.0f; // intentionally silent
public:
    void audioOut(ofSoundBuffer& out) override {
        out.set(0.0f);
        if (out.getNumChannels() != 6 || out.getSampleRate() == 0) return;
        for (size_t i=0; i<out.getNumFrames(); ++i) {
            for (size_t c=0; c<6; ++c) {
                out[i*6+c] = simGain * static_cast<float>(std::sin(phase[c]));
                phase[c] = std::fmod(phase[c]+TWO_PI*freq[c]/out.getSampleRate(), TWO_PI);
            }
        }
    }
};
