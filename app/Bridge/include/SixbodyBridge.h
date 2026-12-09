#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SB_CHANNELS = 6, SB_MAX_TAPS = 64, SB_SAMPLE_RATE = 48000 };

typedef struct {
    float gain_db;
    float phase_deg;
    float frequency_hz;
    float amplitude;
    float delay_samples;
    int32_t polarity;
    uint32_t fir_size;
    float fir[SB_MAX_TAPS];
} SBChannel;

typedef struct {
    uint64_t frames;
    uint64_t limited_samples;
    float peak[SB_CHANNELS];
    float rms[SB_CHANNELS];
    char input_format[64]; // e.g. "wav/2ch/int24"; empty for generated sources
} SBReport;

typedef enum { SB_TONES, SB_IMPULSE, SB_PCM } SBSource;
typedef enum { SB_NOMINAL, SB_MISSING, SB_UNSAFE } SBTelemetry;

const char* sb_channel_name(uint32_t channel);
float sb_demo_frequency(uint32_t channel);

// Preview mode has a null output path and writes at most `frames` interleaved
// frames to `preview`. Export mode renders the full input file or `frames` of
// generated audio. Return values match the CLI: 0 success, 1 fault, 2 error.
int32_t sb_render(SBSource source, SBTelemetry telemetry, int32_t muted, const SBChannel* channels,
                  const char* input_path, const char* output_path, uint64_t frames, float* preview,
                  SBReport* report, char* message, uint32_t message_capacity);

#ifdef __cplusplus
}
#endif
