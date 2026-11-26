#include "MusicImport.h"
#include "Logging.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// windows.h must come first
#include <commdlg.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")
#endif

#include <atomic>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace OpenLoco::Diagnostics;
namespace fs = std::filesystem;

namespace OpenLoco::Audio::MusicImport
{
#ifdef _WIN32
    template<typename T>
    static void release(T*& p)
    {
        if (p != nullptr)
        {
            p->Release();
            p = nullptr;
        }
    }

    // Multi-select file dialog. Returns the chosen files, empty when cancelled.
    static std::vector<fs::path> pickFiles(std::vector<LogLine>& log)
    {
        std::vector<wchar_t> buffer(64 * 1024, L'\0');

        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        // No owner on purpose. With the game window as owner the dialog vanished together
        // with it: in exclusive fullscreen the game minimises as soon as it loses focus, and
        // an owned window is hidden while its owner is minimised. The player was left on the
        // desktop with no dialog and a game stuck waiting for it.
        ofn.hwndOwner = nullptr;
        ofn.lpstrFilter = L"Musik (*.mp3;*.wav;*.m4a;*.aac;*.wma;*.flac)\0*.mp3;*.wav;*.m4a;*.aac;*.wma;*.flac\0Alle Dateien (*.*)\0*.*\0";
        ofn.lpstrFile = buffer.data();
        ofn.nMaxFile = static_cast<DWORD>(buffer.size());
        ofn.lpstrTitle = L"Songs als Hintergrundmusik importieren";
        ofn.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_ENABLESIZING;

        if (!GetOpenFileNameW(&ofn))
        {
            const auto error = CommDlgExtendedError();
            if (error != 0)
            {
                log.push_back({ true, fmt::format("MUSIC-IMPORT: file dialog failed (error {:#x})", error) });
            }
            return {};
        }

        // One file: the buffer holds its full path. Several: the folder, then each name,
        // all separated by '\0' and ended by an empty string.
        std::vector<std::wstring> parts;
        for (const wchar_t* p = buffer.data(); *p != L'\0'; p += wcslen(p) + 1)
        {
            parts.emplace_back(p);
        }
        std::vector<fs::path> files;
        if (parts.size() == 1)
        {
            files.emplace_back(parts[0]);
        }
        else
        {
            for (size_t i = 1; i < parts.size(); ++i)
            {
                files.push_back(fs::path(parts[0]) / parts[i]);
            }
        }
        return files;
    }

    static void writeLe(std::ofstream& out, uint32_t value, int bytes)
    {
        for (int i = 0; i < bytes; ++i)
        {
            out.put(static_cast<char>((value >> (8 * i)) & 0xFF));
        }
    }

    // Decodes any format Media Foundation understands to 16 bit PCM and writes a plain WAV.
    // WAV input goes through here as well: 24 bit or float WAVs would otherwise be copied
    // over and then refused by the game's loader.
    static bool convertToWav(const fs::path& source, const fs::path& target, std::string& why)
    {
        IMFSourceReader* reader = nullptr;
        IMFMediaType* request = nullptr;
        IMFMediaType* actual = nullptr;
        bool ok = false;

        do
        {
            if (FAILED(MFCreateSourceReaderFromURL(source.wstring().c_str(), nullptr, &reader)))
            {
                why = "format not supported by Windows";
                break;
            }
            reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
            if (FAILED(reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), TRUE)))
            {
                why = "no audio stream";
                break;
            }

            MFCreateMediaType(&request);
            request->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            request->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            request->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            if (FAILED(reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, request)))
            {
                why = "cannot decode to PCM";
                break;
            }
            if (FAILED(reader->GetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), &actual)))
            {
                why = "no output format";
                break;
            }
            const auto channels = MFGetAttributeUINT32(actual, MF_MT_AUDIO_NUM_CHANNELS, 0);
            const auto rate = MFGetAttributeUINT32(actual, MF_MT_AUDIO_SAMPLES_PER_SECOND, 0);
            const auto bits = MFGetAttributeUINT32(actual, MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            if (channels < 1 || channels > 2 || rate == 0 || bits != 16)
            {
                // The game's loader (Audio.cpp, loadMusicFile) plays mono and stereo only.
                why = "unsupported layout: " + std::to_string(channels) + " channels, " + std::to_string(bits) + " bit";
                break;
            }

            std::vector<uint8_t> pcm;
            bool readFailed = false;
            for (;;)
            {
                DWORD flags = 0;
                IMFSample* sample = nullptr;
                if (FAILED(reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags, nullptr, &sample)))
                {
                    readFailed = true;
                    break;
                }
                if (sample != nullptr)
                {
                    IMFMediaBuffer* buffer = nullptr;
                    if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)))
                    {
                        BYTE* data = nullptr;
                        DWORD length = 0;
                        if (SUCCEEDED(buffer->Lock(&data, nullptr, &length)))
                        {
                            pcm.insert(pcm.end(), data, data + length);
                            buffer->Unlock();
                        }
                        release(buffer);
                    }
                    release(sample);
                }
                if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
                {
                    break;
                }
            }
            if (readFailed || pcm.empty())
            {
                why = "decoding failed";
                break;
            }

            std::ofstream out(target, std::ios::binary | std::ios::trunc);
            if (!out)
            {
                why = "cannot write " + target.u8string();
                break;
            }
            const auto blockAlign = channels * 2;
            const auto dataSize = static_cast<uint32_t>(pcm.size());
            out.write("RIFF", 4);
            writeLe(out, 36 + dataSize, 4);
            out.write("WAVEfmt ", 8);
            writeLe(out, 16, 4);
            writeLe(out, 1, 2); // PCM
            writeLe(out, channels, 2);
            writeLe(out, rate, 4);
            writeLe(out, rate * blockAlign, 4);
            writeLe(out, blockAlign, 2);
            writeLe(out, 16, 2);
            out.write("data", 4);
            writeLe(out, dataSize, 4);
            out.write(reinterpret_cast<const char*>(pcm.data()), pcm.size());
            ok = out.good();
            if (!ok)
            {
                why = "write error";
            }
        } while (false);

        release(actual);
        release(request);
        release(reader);
        return ok;
    }

    static Result importFiles(const std::vector<fs::path>& files, const fs::path& musicFolder, Result result)
    {

        const auto comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const bool comStarted = SUCCEEDED(comResult);
        const bool mfStarted = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
        if (!mfStarted)
        {
            result.log.push_back({ true, "MUSIC-IMPORT: Media Foundation is not available on this system" });
        }

        std::error_code ec;
        fs::create_directories(musicFolder, ec);

        for (const auto& source : files)
        {
            auto target = musicFolder / source.filename();
            target.replace_extension(".wav");
            std::error_code sameError;
            if (fs::equivalent(source, target, sameError))
            {
                // Picked a song that is already in the music folder; reading and rewriting
                // the same file would destroy it.
                result.imported++;
                continue;
            }
            std::string why;
            if (mfStarted && convertToWav(source, target, why))
            {
                result.imported++;
                result.log.push_back({ false, fmt::format("MUSIC-IMPORT: '{}' -> '{}'", source.u8string(), target.u8string()) });
            }
            else
            {
                result.failed++;
                std::error_code removeError;
                fs::remove(target, removeError); // no half written leftovers in the playlist
                result.log.push_back({ true, fmt::format("MUSIC-IMPORT: '{}' failed: {}", source.u8string(), mfStarted ? why : "no Media Foundation") });
            }
        }

        if (mfStarted)
        {
            MFShutdown();
        }
        if (comStarted)
        {
            CoUninitialize();
        }
        return result;
    }

    static std::mutex _jobLock;
    static std::atomic<bool> _running{};
    static std::optional<Result> _finished;

    bool startImport(const fs::path& musicFolder)
    {
        if (_running.exchange(true))
        {
            return false;
        }
        // Detached: if the player quits while the dialog is still open the process simply
        // ends; a joinable std::thread left behind at exit would call std::terminate.
        std::thread([musicFolder]() {
            // The file dialog needs a single threaded COM apartment on its own thread.
            const bool comStarted = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
            Result result{};
            const auto files = pickFiles(result.log);
            if (files.empty())
            {
                result.cancelled = true;
            }
            else
            {
                result = importFiles(files, musicFolder, std::move(result));
            }
            if (comStarted)
            {
                CoUninitialize();
            }
            std::lock_guard lk(_jobLock);
            _finished = std::move(result);
        }).detach();
        return true;
    }

    std::optional<Result> takeFinishedImport()
    {
        std::lock_guard lk(_jobLock);
        if (!_finished)
        {
            return std::nullopt;
        }
        auto result = std::move(_finished);
        _finished.reset();
        _running = false;
        for (const auto& line : result->log)
        {
            if (line.error)
            {
                Logging::error("{}", line.text);
            }
            else
            {
                Logging::info("{}", line.text);
            }
        }
        return result;
    }

    bool isImportRunning()
    {
        return _running;
    }
#else
    bool startImport(const fs::path& musicFolder)
    {
        Logging::info("MUSIC-IMPORT: only available on Windows - copy WAV files into {}", musicFolder.u8string());
        return false;
    }

    bool isImportRunning()
    {
        return false;
    }

    std::optional<Result> takeFinishedImport()
    {
        return std::nullopt;
    }
#endif
}
