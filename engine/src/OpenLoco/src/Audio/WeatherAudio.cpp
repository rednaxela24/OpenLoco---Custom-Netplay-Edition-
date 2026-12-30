// The sound of rain (28.12.2026). The game has none, so it is worked out here, once, when it is first
// needed: no files, nobody else's recordings. It follows what is to be seen (Graphics/Weather.h) and goes
// away with it. Purely local, like all sounds.
#include "Audio.h"
#include "Graphics/Weather.h"
#include "Logging.h"
#include "SceneManager.h"
#include "Ui/WindowManager.h"
#include <OpenLoco/Audio/AudioEngine.h>
#include <OpenLoco/Core/FileSystem.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <random>
#include <vector>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Audio
{
    constexpr int kRate = 44100;
    constexpr float kTurn = 2 * std::numbers::pi_v<float>;

    using Stereo = std::array<std::vector<float>, 2>;

    // One-pole filter: only what is below this frequency.
    class LowPass
    {
    public:
        explicit LowPass(float frequency)
            : _share(1 - std::exp(-kTurn * frequency / kRate))
        {
        }
        float operator()(float in) { return _value += _share * (in - _value); }

    private:
        float _share;
        float _value = 0;
    };

    // Adds a short tone at a place of the loop; what reaches over the end goes on at the beginning.
    template<typename Shape>
    static void addTone(Stereo& loop, float start, float seconds, float side, Shape&& shape)
    {
        const auto length = loop[0].size();
        const auto first = static_cast<size_t>(start * kRate);
        const float left = std::sqrt((1 - side) / 2), right = std::sqrt((1 + side) / 2);
        for (size_t i = 0; i < static_cast<size_t>(seconds * kRate); i++)
        {
            const float value = shape(static_cast<float>(i) / kRate);
            loop[0][(first + i) % length] += value * left;
            loop[1][(first + i) % length] += value * right;
        }
    }

    static Stereo makeRain()
    {
        constexpr size_t kLength = 9 * kRate, kOverlap = kRate;
        std::minstd_rand dice(28);
        std::uniform_real_distribution<float> noise(-1, 1), part(0, 1);
        Stereo loop;
        for (auto& side : loop)
        {
            // Many drops far away are a hiss, the ground under them a low murmur.
            LowPass top(3800), topAgain(6500), middle(900), low(700), floor(140), swell(0.7f);
            std::vector<float> raw(kLength + kOverlap);
            for (auto& value : raw)
            {
                const float white = noise(dice);
                const float band = topAgain(top(white));
                const float hiss = band - middle(band);
                const float murmur = low(white);
                value = (hiss * 0.34f + (murmur - floor(murmur)) * 0.38f) * (1 + 14 * swell(noise(dice)));
            }
            // The end fades into the beginning, so the loop has no seam.
            side.assign(raw.begin(), raw.begin() + kLength);
            for (size_t i = 0; i < kOverlap; i++)
            {
                const float in = static_cast<float>(i) / kOverlap;
                side[i] = side[i] * std::sqrt(in) + raw[kLength + i] * std::sqrt(1 - in);
            }
        }
        // Single drops close by.
        for (int i = 0; i < 9 * 55; i++)
        {
            const float pitch = 900 + 3200 * part(dice) * part(dice);
            const float fall = 0.002f + 0.006f * part(dice);
            const float loud = 0.20f * std::pow(part(dice), 3.0f);
            addTone(loop, part(dice) * 9, fall * 6, noise(dice) * 0.9f, [=](float t) {
                return loud * std::exp(-t / fall) * std::min(1.0f, t / 0.0004f) * std::sin(kTurn * pitch * (t + 6 * t * t));
            });
        }
        return loop;
    }

    // name: for listening to it outside the game, OPENLOCO_DUMP_SOUNDS=<folder>.
    static BufferId toBuffer(const Stereo& loop, const char* name)
    {
        std::vector<int16_t> pcm(loop[0].size() * 2);
        for (size_t i = 0; i < loop[0].size(); i++)
        {
            for (size_t side = 0; side < 2; side++)
            {
                pcm[i * 2 + side] = static_cast<int16_t>(std::lround(std::clamp(loop[side][i], -0.98f, 0.98f) * 32767));
            }
        }
        const std::span<const uint8_t> bytes(reinterpret_cast<const uint8_t*>(pcm.data()), pcm.size() * 2);
        if (const char* folder = std::getenv("OPENLOCO_DUMP_SOUNDS"); folder != nullptr)
        {
            std::ofstream file(fs::u8path(folder) / name, std::ios::binary);
            const auto number = [&](uint32_t value, int size) { file.write(reinterpret_cast<const char*>(&value), size); };
            file << "RIFF";
            number(static_cast<uint32_t>(bytes.size()) + 36, 4);
            file << "WAVEfmt ";
            number(16, 4);
            number(1, 2);
            number(2, 2);
            number(kRate, 4);
            number(kRate * 4, 4);
            number(4, 2);
            number(16, 2);
            file << "data";
            number(static_cast<uint32_t>(bytes.size()), 4);
            file.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        }
        return loadBuffer(bytes, AudioFormat{ kRate, 2, 16 });
    }

    // Fades in and out, in hundredths of a decibel like all volumes here.
    struct Loop
    {
        std::optional<BufferId> buffer;
        AudioHandle handle = AudioHandle::null;
        int32_t volume = 0;
    };
    static Loop _rain;
    constexpr int32_t kSilent = -5000;
    constexpr int32_t kChangePerTick = 40;

    static void bringTo(Loop& loop, int32_t wanted)
    {
        if (loop.handle == AudioHandle::null)
        {
            if (wanted <= kSilent)
            {
                return;
            }
            if (!loop.buffer.has_value())
            {
                loop.buffer = toBuffer(makeRain(), "rain.wav");
            }
            loop.volume = kSilent;
            AudioAttributes attribs{};
            attribs.volume = loop.volume;
            attribs.loop = true;
            loop.handle = create(*loop.buffer, ChannelId::ambient, attribs);
            play(loop.handle);
            Logging::info("WEATHER-SOUND: rain starts");
        }
        if (loop.volume == wanted)
        {
            return;
        }
        loop.volume += std::clamp(wanted - loop.volume, -kChangePerTick, kChangePerTick);
        if (loop.volume <= kSilent)
        {
            destroy(loop.handle);
            loop.handle = AudioHandle::null;
            return;
        }
        setVolume(loop.handle, loop.volume);
    }

    void updateWeatherNoise()
    {
        // Paused: Audio::pauseSound() has ended the loop, it starts again with the game.
        if (!isAudioEnabled() || !hasDevice() || SceneManager::isPaused())
        {
            return;
        }
        int32_t rain = kSilent;
        const auto* view = Ui::WindowManager::getMainViewport();
        if (view != nullptr && !SceneManager::isTitleMode() && !SceneManager::isEditorMode())
        {
            // From high above the ground is far away.
            constexpr std::array<int32_t, 4> kFarther{ 0, -500, -1200, -2000 };
            const auto farther = kFarther[std::min<size_t>(view->zoom, 3)];
            const auto weather = Weather::current();
            if (weather.kind == Weather::Kind::rain && weather.strength > 0)
            {
                rain = -500 - static_cast<int32_t>((1 - weather.strength) * 1700) + farther;
            }
        }
        bringTo(_rain, rain);
    }

    void stopWeatherNoise()
    {
        if (_rain.handle != AudioHandle::null)
        {
            destroy(_rain.handle);
            _rain.handle = AudioHandle::null;
        }
    }

    // The sound card goes, and everything loaded into it.
    void disposeWeatherNoise()
    {
        stopWeatherNoise();
        if (_rain.buffer.has_value())
        {
            unloadBuffer(*_rain.buffer);
            _rain.buffer.reset();
        }
    }
}
