#include "chrome/browser/ui/webui_browser/aruni_vpn_host_win.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "base/command_line.h"
#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/path_service.h"
#include "base/process/launch.h"
#include "base/threading/platform_thread.h"
#include "base/time/time.h"

namespace aruni {
namespace {

constexpr uint32_t kMaxRequest = 1024 * 1024;
constexpr uint32_t kMaxResponse = 8 * 1024 * 1024;

base::DictValue Failure(std::string_view message) {
  base::DictValue value;
  value.Set("ok", false);
  value.Set("error", message);
  return value;
}

bool Pipe(base::win::ScopedHandle& read, base::win::ScopedHandle& write) {
  SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
  HANDLE input = nullptr;
  HANDLE output = nullptr;
  if (!::CreatePipe(&input, &output, &inherit, 0)) {
    return false;
  }
  read.Set(input);
  write.Set(output);
  return true;
}

bool Write(HANDLE pipe, const void* data, DWORD size) {
  DWORD written = 0;
  return ::WriteFile(pipe, data, size, &written, nullptr) && written == size;
}

bool Read(HANDLE pipe, base::span<uint8_t> bytes, base::TimeTicks deadline) {
  while (!bytes.empty() && base::TimeTicks::Now() < deadline) {
    DWORD available = 0;
    if (!::PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) {
      return false;
    }
    if (!available) {
      base::PlatformThread::Sleep(base::Milliseconds(10));
      continue;
    }
    DWORD received = 0;
    const DWORD count = std::min(available, static_cast<DWORD>(bytes.size()));
    if (!::ReadFile(pipe, bytes.data(), count, &received, nullptr) || !received) {
      return false;
    }
    bytes = bytes.subspan(received);
  }
  return bytes.empty();
}

}  // namespace

VpnHost::VpnHost(bool component_mode) : component_mode_(component_mode) {}
VpnHost::~VpnHost() {
  Stop();
}

bool VpnHost::Start() {
  base::FilePath directory;
  if (!base::PathService::Get(base::DIR_EXE, &directory)) {
    return false;
  }
  const auto host_directory = directory.Append(L"vpn").Append(L"native-host");
  base::CommandLine command(host_directory.Append(L"AruniVpnHost.exe"));
  if (component_mode_) {
    command.AppendSwitch("components");
  }
  base::win::ScopedHandle child_input;
  base::win::ScopedHandle child_output;
  if (!Pipe(child_input, request_pipe_) || !Pipe(response_pipe_, child_output) ||
      !::SetHandleInformation(request_pipe_.get(), HANDLE_FLAG_INHERIT, 0) ||
      !::SetHandleInformation(response_pipe_.get(), HANDLE_FLAG_INHERIT, 0)) {
    Stop();
    return false;
  }
  SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
  base::win::ScopedHandle null_device(::CreateFileW(
      L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
      OPEN_EXISTING, 0, nullptr));
  job_.Set(::CreateJobObjectW(nullptr, nullptr));
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (!null_device.is_valid() || !job_.is_valid() ||
      !::SetInformationJobObject(job_.get(), JobObjectExtendedLimitInformation,
                                 &limits, sizeof(limits))) {
    Stop();
    return false;
  }
  base::LaunchOptions options;
  options.start_hidden = true;
  options.stdin_handle = child_input.get();
  options.stdout_handle = child_output.get();
  options.stderr_handle = null_device.get();
  options.handles_to_inherit = {child_input.get(), child_output.get(),
                                null_device.get()};
  options.current_directory = host_directory;
  options.job_handle = job_.get();
  process_ = base::LaunchProcess(command, options);
  if (!process_.IsValid()) {
    Stop();
    return false;
  }
  return true;
}

void VpnHost::Stop() {
  request_pipe_.Close();
  if (process_.IsValid()) {
    int status = 0;
    process_.WaitForExitWithTimeout(base::Seconds(2), &status);
  }
  job_.Close();
  process_.Close();
  response_pipe_.Close();
}

base::DictValue VpnHost::Exchange(const base::DictValue& request) {
  const auto serialized = base::WriteJson(request);
  if (!serialized || serialized->empty() || serialized->size() > kMaxRequest) {
    return Failure("Invalid VPN request");
  }
  if (!process_.IsValid() && !Start()) {
    return Failure("VPN helper is unavailable");
  }
  const uint32_t size = static_cast<uint32_t>(serialized->size());
  if (!Write(request_pipe_.get(), &size, sizeof(size)) ||
      !Write(request_pipe_.get(), serialized->data(), size)) {
    Stop();
    return Failure("Could not send request to VPN helper");
  }
  const auto deadline = base::TimeTicks::Now() +
                        (component_mode_ ? base::Minutes(3) : base::Seconds(18));
  uint32_t length = 0;
  if (!Read(response_pipe_.get(), base::byte_span_from_ref(length), deadline) ||
      !length || length > kMaxResponse) {
    Stop();
    return Failure("VPN helper did not return a valid response");
  }
  std::string response(length, '\0');
  if (!Read(response_pipe_.get(), base::as_writable_byte_span(response), deadline)) {
    Stop();
    return Failure("VPN helper response timed out");
  }
  auto result = base::JSONReader::ReadDict(response, base::JSON_PARSE_RFC);
  return result ? std::move(*result) : Failure("Invalid VPN helper response");
}

}  // namespace aruni
