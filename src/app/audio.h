// Audio output: TIA samples (~31.4 kHz, mono) -> SDL3 audio stream, which
// resamples to the device rate. Includes DC removal and an optional low-pass.
// SPDX-License-Identifier: MIT
#pragma once
#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "config.h"

namespace rr {

class Audio {
public:
    static constexpr int kTiaRate = 31400;

    bool init();
    void shutdown();
    // Pushes one emulated frame of raw TIA levels (0..30).
    void push(const std::vector<uint8_t>& levels, const AudioSettings& s, bool silent);
    // Seconds of audio currently queued (used for pacing).
    double queuedSeconds() const;
    void clear();

private:
    SDL_AudioStream* stream_ = nullptr;
    float dcPrevIn_ = 0, dcPrevOut_ = 0, lp_ = 0;
    std::vector<float> buf_;
};

} // namespace rr
