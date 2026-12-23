#include <windows.h>
#include <bcrypt.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "whisper.h"

namespace {

using Cancelled = bool (*)(void*);
using Progress = void (*)(void*, const char*);
using Clock = std::chrono::steady_clock;
constexpr size_t kModelSize = 77691713;
constexpr std::array<unsigned char, 32> kModelHash{
    0xbe, 0x07, 0xe0, 0x48, 0xe1, 0xe5, 0x99, 0xad, 0x46, 0x34, 0x1c, 0x8d, 0x2a, 0x13, 0x56, 0x45,
    0x09, 0x7a, 0x53, 0x82, 0x21, 0x67, 0x8b, 0x7a, 0xcd, 0xd1, 0xb1, 0x91, 0x9c, 0x6e, 0x1b, 0x21};

enum Result {
  kUnavailable = 0,
  kRecognized = 1,
  kNoSpeech = 2,
  kUnrecognized = 3,
  kDenied = 4,
  kCancelled = 5,
};

bool MicrophoneDenied() {
  const std::wstring key =
      L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone";
  for (const HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
    for (const wchar_t* suffix : {L"", L"\\NonPackaged"}) {
      wchar_t value[32]{};
      DWORD bytes = sizeof(value);
      if (RegGetValueW(root, (key + suffix).c_str(), L"Value", RRF_RT_REG_SZ,
                       nullptr, value, &bytes) == ERROR_SUCCESS && _wcsicmp(value, L"Deny") == 0) {
        return true;
      }
    }
  }
  return false;
}

bool VerifyModel(std::vector<unsigned char>& model) {
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
  std::array<unsigned char, 32> digest{};
  const bool hashed = BCryptHash(algorithm, nullptr, 0, model.data(),
      static_cast<ULONG>(model.size()), digest.data(), static_cast<ULONG>(digest.size())) >= 0;
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return hashed && digest == kModelHash;
}

struct Audio {
  std::vector<float> samples;
  ~Audio() {
    if (!samples.empty()) SecureZeroMemory(samples.data(), samples.size() * sizeof(float));
  }
};

class Capture {
 public:
  ~Capture() {
    if (input) {
      waveInReset(input);
      for (auto& header : headers) {
        if (header.dwFlags & WHDR_PREPARED) waveInUnprepareHeader(input, &header, sizeof(header));
      }
      waveInClose(input);
    }
    if (event) CloseHandle(event);
    SecureZeroMemory(buffers.data(), sizeof(buffers));
  }

  bool Start() {
    event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event) return false;
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = 16000;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = 32000;
    if (waveInOpen(&input, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(event),
                   0, CALLBACK_EVENT) != MMSYSERR_NOERROR) return false;
    for (size_t i = 0; i < headers.size(); ++i) {
      auto& header = headers[i];
      header.lpData = reinterpret_cast<LPSTR>(buffers[i].data());
      header.dwBufferLength = static_cast<DWORD>(sizeof(buffers[i]));
      if (waveInPrepareHeader(input, &header, sizeof(header)) != MMSYSERR_NOERROR ||
          waveInAddBuffer(input, &header, sizeof(header)) != MMSYSERR_NOERROR) return false;
    }
    return waveInStart(input) == MMSYSERR_NOERROR;
  }

  HWAVEIN input = nullptr;
  HANDLE event = nullptr;
  std::array<std::array<short, 1600>, 2> buffers{};
  std::array<WAVEHDR, 2> headers{};
};

Result ReadAudio(Audio& audio, Cancelled cancelled, Progress progress, void* context) {
  Capture capture;
  if (!capture.Start()) return kUnavailable;
  const auto deadline = Clock::now() + std::chrono::seconds(15);
  std::array<double, 5> noise{};
  size_t calibration = 0;
  double threshold = 0.003;
  bool voiced = false;
  int silent = 0;
  audio.samples.reserve(250000);
  while (!cancelled(context) && Clock::now() < deadline) {
    if (WaitForSingleObject(capture.event, 100) == WAIT_FAILED) return kUnavailable;
    for (size_t i = 0; i < capture.headers.size(); ++i) {
      auto& header = capture.headers[i];
      if (!(header.dwFlags & WHDR_DONE)) continue;
      double energy = 0;
      const auto count = std::min<size_t>(header.dwBytesRecorded / 2, capture.buffers[i].size());
      for (size_t j = 0; j < count; ++j) {
        const float sample = capture.buffers[i][j] / 32768.0f;
        audio.samples.push_back(sample);
        energy += sample * sample;
      }
      const double rms = count ? std::sqrt(energy / count) : 0;
      if (count && calibration < noise.size()) {
        noise[calibration++] = rms;
        if (calibration == noise.size()) {
          std::sort(noise.begin(), noise.end());
          threshold = std::max(0.003, noise[2] * 2.5);
          progress(context, "listening");
        }
      } else if (count && rms > threshold) {
        voiced = true;
        silent = 0;
      } else {
        ++silent;
      }
      header.dwBytesRecorded = 0;
      if (waveInAddBuffer(capture.input, &header, sizeof(header)) != MMSYSERR_NOERROR)
        return kUnavailable;
    }
    if ((voiced && silent >= 15) || (!voiced && silent >= 60)) break;
  }
  if (cancelled(context)) return kCancelled;
  return voiced ? kRecognized : kNoSpeech;
}

Result Transcribe(Audio& audio, const wchar_t* model_path, const char* language,
                  Cancelled cancelled, void* opaque, std::string& text) {
  if (audio.samples.size() < 8000 || audio.samples.size() > 320000) return kNoSpeech;
  std::ifstream input(std::filesystem::path(model_path), std::ios::binary | std::ios::ate);
  if (!input || input.tellg() != static_cast<std::streamoff>(kModelSize)) return kUnavailable;
  input.seekg(0);
  std::vector<unsigned char> model(kModelSize);
  if (!input.read(reinterpret_cast<char*>(model.data()), model.size()) || !VerifyModel(model))
    return kUnavailable;
  if (cancelled(opaque)) return kCancelled;
  whisper_log_set([](ggml_log_level, const char*, void*) {}, nullptr);
  auto options = whisper_context_default_params();
  options.use_gpu = false;
  std::unique_ptr<whisper_context, decltype(&whisper_free)> context(
      whisper_init_from_buffer_with_params(model.data(), model.size(), options), whisper_free);
  if (!context) return kUnavailable;
  float peak = 0;
  for (float sample : audio.samples) peak = std::max(peak, std::abs(sample));
  if (peak > 0 && peak < 0.5f) {
    const float gain = std::min(32.0f, 0.5f / peak);
    for (float& sample : audio.samples) sample *= gain;
  }
  auto params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
  params.n_threads = 2;
  params.language = std::string_view(language) == "en" ? "en" : "ru";
  params.no_context = true;
  params.no_timestamps = true;
  params.single_segment = true;
  params.print_progress = false;
  params.print_realtime = false;
  params.print_timestamps = false;
  params.max_tokens = 128;
  struct Abort {
    Cancelled cancelled;
    void* opaque;
    Clock::time_point deadline;
  } abort{cancelled, opaque, Clock::now() + std::chrono::seconds(60)};
  params.abort_callback = [](void* data) {
    const auto& job = *static_cast<const Abort*>(data);
    return job.cancelled(job.opaque) || Clock::now() >= job.deadline;
  };
  params.abort_callback_user_data = &abort;
  const int status = whisper_full(context.get(), params, audio.samples.data(),
                                  static_cast<int>(audio.samples.size()));
  if (cancelled(opaque)) return kCancelled;
  if (Clock::now() >= abort.deadline) return kUnavailable;
  if (status != 0) return kUnrecognized;
  for (int i = 0; i < whisper_full_n_segments(context.get()); ++i)
    text += whisper_full_get_segment_text(context.get(), i);
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return kUnrecognized;
  text = text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
  return kRecognized;
}

}  // namespace

extern "C" __declspec(dllexport) int AruniRecognizeHomeSpeech(
    const wchar_t* model_path, const char* language, Cancelled cancelled,
    Progress progress, void* context, char* output, size_t capacity) {
  if (!model_path || !language || !cancelled || !progress || !output || !capacity) return kUnavailable;
  output[0] = '\0';
  static std::mutex recognition;
  std::unique_lock lock(recognition, std::try_to_lock);
  if (!lock.owns_lock()) return kUnavailable;
  try {
    if (MicrophoneDenied()) return kDenied;
    Audio audio;
    const auto recording = ReadAudio(audio, cancelled, progress, context);
    if (recording != kRecognized) return recording;
    progress(context, "processing");
    std::string text;
    const auto result = Transcribe(audio, model_path, language, cancelled, context, text);
    if (result != kRecognized) return result;
    if (text.size() >= capacity) return kUnrecognized;
    std::copy(text.begin(), text.end(), output);
    output[text.size()] = '\0';
    return kRecognized;
  } catch (...) {
    return kUnavailable;
  }
}
