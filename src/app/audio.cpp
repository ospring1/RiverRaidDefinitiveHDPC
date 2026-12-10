// SPDX-License-Identifier: MIT
#include "audio.h"

namespace rr {

bool Audio::init() {
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_F32;
    spec.channels = 1;
    spec.freq = kTiaRate;
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!stream_) {
        SDL_Log("Audio: %s", SDL_GetError());
        return false;
    }
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void Audio::shutdown() {
    if (stream_) SDL_DestroyAudioStream(stream_);
    stream_ = nullptr;
}

void Audio::clear() {
    if (stream_) SDL_ClearAudioStream(stream_);
}

double Audio::queuedSeconds() const {
    if (!stream_) return 0;
    return SDL_GetAudioStreamQueued(stream_) / double(sizeof(float) * kTiaRate);
}

void Audio::push(const std::vector<uint8_t>& levels, const AudioSettings& s, bool silent) {
    if (!stream_ || levels.empty()) return;
    // Keep latency bounded: if we are far ahead, drop this chunk.
    if (queuedSeconds() > s.bufferMs / 1000.0 * 2.0) return;

    const float vol = (s.mute || silent) ? 0.0f : s.master;
    buf_.resize(levels.size());
    for (size_t i = 0; i < levels.size(); ++i) {
        const float in = levels[i] / 30.0f;
        // one-pole DC blocker
        const float out = in - dcPrevIn_ + 0.995f * dcPrevOut_;
        dcPrevIn_ = in;
        dcPrevOut_ = out;
        float v = out;
        if (s.lowPass) {
            lp_ += (v - lp_) * 0.45f;
            v = lp_;
        }
        buf_[i] = v * vol;
    }
    SDL_PutAudioStreamData(stream_, buf_.data(), int(buf_.size() * sizeof(float)));
}

} // namespace rr
