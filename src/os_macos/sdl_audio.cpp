#include "os_macos/sdl_audio.h"

#include "engine/audio/audio_device.h"
#include "platform/run_log.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

namespace audio {

// The game's effects and FFmpeg's ring buffers both supply little-endian 16-bit PCM.
struct SoundListener {
    Point3 pending_right{1, 0, 0};
    Point3 right{1, 0, 0};
};

struct SoundBuffer3d {
    Point3 position{};
    BufferRange range{};
    bool dirty{};
};

struct SoundBuffer {
    std::vector<int16_t> samples;
    unsigned channels{};
    double position{}; // fractional source frames
    uint32_t rate{};
    float volume{1}, left{1}, right{1};
    SoundBuffer3d spatial;
    bool positional{}, playing{}, loop{};
};

struct SoundOutput {
    SDL_AudioStream* stream{};
    std::mutex mutex;
    SoundListener listener;
    std::vector<std::unique_ptr<SoundBuffer>> voices;
};

namespace macos {
namespace {
constexpr int kMixRate = 48000;
constexpr int kChunkFrames = 512;

float gain(int attenuation)
{
    return attenuation <= kSilentAttenuation ? 0.0f : std::pow(10.0f, std::min(attenuation, 0) / 2000.0f);
}

void mix_voice(SoundBuffer& voice, std::span<float> stereo)
{
    const size_t frames = voice.samples.size() / voice.channels;
    const double step = static_cast<double>(voice.rate) / kMixRate;
    const float left = voice.volume * voice.left / 32768.0f;
    const float right = voice.volume * voice.right / 32768.0f;
    for (size_t i = 0; i < stereo.size(); i += 2) {
        const auto frame = static_cast<size_t>(voice.position);
        const auto next = frame + 1 < frames ? frame + 1 : (voice.loop ? 0 : frame);
        const auto fraction = static_cast<float>(voice.position - frame);
        const auto sample = [&](unsigned channel) {
            return std::lerp(static_cast<float>(voice.samples[frame * voice.channels + channel]),
                             static_cast<float>(voice.samples[next * voice.channels + channel]), fraction);
        };
        stereo[i] += left * sample(0);
        stereo[i + 1] += right * sample(voice.channels - 1);
        voice.position += step;
        if (voice.position >= frames) {
            if (!voice.loop) {
                voice.playing = false;
                voice.position = 0;
                break;
            }
            voice.position = std::fmod(voice.position, static_cast<double>(frames));
        }
    }
}

void SDLCALL supply(void* user, SDL_AudioStream* stream, int bytes, int)
{
    auto& output = *static_cast<SoundOutput*>(user);
    constexpr int frame_bytes = 2 * sizeof(float);
    int remaining = bytes / frame_bytes;
    while (remaining > 0) {
        std::array<float, 2 * kChunkFrames> chunk{};
        const int frames = std::min(remaining, kChunkFrames);
        auto samples = std::span(chunk).first(2 * frames);
        {
            std::lock_guard lock(output.mutex);
            for (auto& voice : output.voices) {
                if (voice->playing) {
                    mix_voice(*voice, samples);
                }
            }
        }
        for (auto& value : samples) {
            value = std::clamp(value, -1.0f, 1.0f);
        }
        if (!SDL_PutAudioStreamData(stream, chunk.data(), frames * frame_bytes)) {
            break;
        }
        remaining -= frames;
    }
}

class SdlDevice final : public Device {
    SoundOutput output_;

public:
    SoundOutput* open(void*) override
    {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kMixRate};
            output_.stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, supply, &output_);
            if (output_.stream && SDL_ResumeAudioStreamDevice(output_.stream)) {
                get_log("audio: SDL %s, stereo mixer at %d Hz", SDL_GetCurrentAudioDriver(), kMixRate);
                return &output_;
            }
        }
        get_log("audio: cannot open playback: %s", SDL_GetError());
        if (output_.stream) {
            SDL_DestroyAudioStream(output_.stream);
            output_.stream = nullptr;
        }
        return nullptr;
    }
    void close(SoundOutput* output) override
    {
        if (output && output->stream) {
            SDL_DestroyAudioStream(output->stream);
            output->stream = nullptr;
            output->voices.clear();
        }
    }
    void list_outputs(OutputListed listed) override
    {
        int count = 0;
        auto* devices = SDL_GetAudioPlaybackDevices(&count);
        for (int i = 0; i < count; ++i) {
            if (auto* name = SDL_GetAudioDeviceName(devices[i])) {
                listed(name);
            }
        }
        SDL_free(devices);
    }
    bool get_caps(SoundOutput* output, OutputCaps& caps) override
    {
        caps = {};
        if (output) {
            caps.free_3d_buffers = 48; // The game's full voice pool fits in the software mixer.
        }
        return output != nullptr;
    }
    SoundListener* create_listener(SoundOutput* output) override
    {
        if (!output) {
            return nullptr;
        }
        std::lock_guard lock(output->mutex);
        output->listener = {};
        return &output->listener;
    }
    void orient_listener(SoundListener* listener, Point3 front) override
    {
        const float horizontal = std::hypot(front.x, front.z);
        if (horizontal > 0.00001f) {
            std::lock_guard lock(output_.mutex);
            // DirectSound's left-handed listener has up = (0, -1, 0).
            listener->pending_right = {-front.z / horizontal, 0, front.x / horizontal};
        }
    }
    void commit_listener(SoundListener* listener) override
    {
        std::lock_guard lock(output_.mutex);
        const auto right = listener->pending_right;
        const bool turned = right.x != listener->right.x || right.z != listener->right.z;
        listener->right = right;
        for (auto& voice : output_.voices) {
            auto& spatial = voice->spatial;
            if (!voice->positional || (!turned && !spatial.dirty)) {
                continue;
            }
            spatial.dirty = false;
            const auto p = spatial.position;
            const float distance = std::hypot(p.x, p.y, p.z);
            const float pan = distance > 0 ? std::clamp((right.x * p.x + right.z * p.z) / distance, -1.f, 1.f) : 0;
            const float near = std::max(spatial.range.min_distance, 0.001f);
            const float level = distance >= spatial.range.max_distance && spatial.range.max_distance > 0
                                    ? 0.f : near / std::max(near, distance);
            voice->left = level * std::sqrt(0.5f * (1.f - pan));
            voice->right = level * std::sqrt(0.5f * (1.f + pan));
        }
    }
    SoundBuffer3d* buffer_3d(SoundBuffer* buffer) override
    {
        return buffer && buffer->positional ? &buffer->spatial : nullptr;
    }
    void release_buffer_3d(SoundBuffer3d*) override {} // Owned by the sample buffer.
    void place_buffer_3d(SoundBuffer3d* buffer, BufferRange range, Point3 position) override
    {
        std::lock_guard lock(output_.mutex);
        buffer->range = range;
        buffer->position = position;
        buffer->dirty = true;
    }

    MadeBuffer create_buffer(SoundOutput* output, const BufferDesc& desc) override
    {
        const auto& f = desc.format;
        if (!output || f.format_tag != 1 || f.bits_per_sample_ != 16 || (f.channels != 1 && f.channels != 2) ||
            !f.samples_per_second_ || !desc.bytes || desc.bytes % (2 * f.channels)) {
            return {};
        }
        auto voice = std::make_unique<SoundBuffer>();
        voice->samples.resize(desc.bytes / 2);
        constexpr uint32_t kControl3d = 0x10; // DSBCAPS_CTRL3D
        voice->positional = f.channels == 1 && (desc.flags & kControl3d) != 0;
        voice->channels = f.channels;
        voice->rate = f.samples_per_second_;
        auto* buffer = voice.get();
        std::lock_guard lock(output->mutex);
        output->voices.push_back(std::move(voice));
        return {buffer, true};
    }
    void release_buffer(SoundBuffer* b) override
    {
        std::lock_guard lock(output_.mutex);
        std::erase_if(output_.voices, [b](const auto& voice) { return voice.get() == b; });
    }
    void fill_buffer(SoundBuffer* b, std::span<const uint8_t> bytes) override { write_buffer(b, 0, bytes); }
    void write_buffer(SoundBuffer* b, uint32_t at, std::span<const uint8_t> bytes) override
    {
        std::lock_guard lock(output_.mutex);
        auto data = std::as_writable_bytes(std::span(b->samples));
        if (at >= data.size() || bytes.empty() || bytes.size() > data.size()) {
            return;
        }
        const size_t first = std::min(bytes.size(), data.size() - at);
        std::memcpy(data.data() + at, bytes.data(), first);
        std::memcpy(data.data(), bytes.data() + first, bytes.size() - first);
    }
    bool play_buffer(SoundBuffer* b, bool loop) override
    {
        std::lock_guard lock(output_.mutex);
        b->position = 0;
        b->loop = loop;
        b->playing = true;
        return true;
    }
    void stop_buffer(SoundBuffer* b) override
    {
        std::lock_guard lock(output_.mutex);
        b->playing = false;
    }
    bool buffer_finished(SoundBuffer* b) override
    {
        std::lock_guard lock(output_.mutex);
        return !b->playing;
    }
    bool resume_buffer(SoundBuffer* b) override
    {
        std::lock_guard lock(output_.mutex);
        b->loop = true;
        b->playing = true;
        return true;
    }
    bool buffer_position(SoundBuffer* b, uint32_t& bytes) override
    {
        std::lock_guard lock(output_.mutex);
        bytes = static_cast<uint32_t>(b->position) * b->channels * sizeof(int16_t);
        return true;
    }
    void set_buffer_volume(SoundBuffer* b, int attenuation) override
    {
        std::lock_guard lock(output_.mutex);
        b->volume = gain(attenuation);
    }
    void set_buffer_pan(SoundBuffer* b, int pan) override
    {
        std::lock_guard lock(output_.mutex);
        pan = std::clamp(pan, -10000, 10000);
        b->left = gain(-std::max(0, pan));
        b->right = gain(std::min(0, pan));
    }
    void set_buffer_frequency(SoundBuffer* b, uint32_t rate) override
    {
        std::lock_guard lock(output_.mutex);
        if (rate) {
            b->rate = rate;
        }
    }
    int track_volume(int volume) override { return volume; }
};
} // namespace

Device& sdl_device()
{
    static SdlDevice device;
    return device;
}
} // namespace macos
} // namespace audio
