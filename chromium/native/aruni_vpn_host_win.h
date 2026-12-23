#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VPN_HOST_WIN_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VPN_HOST_WIN_H_

#include "base/process/process.h"
#include "base/values.h"
#include "base/win/scoped_handle.h"

namespace aruni {

// Used on a blocking sequence. The job owns the host and its tunnel processes.
class VpnHost {
 public:
  explicit VpnHost(bool component_mode);
  ~VpnHost();
  VpnHost(const VpnHost&) = delete;
  VpnHost& operator=(const VpnHost&) = delete;

  base::DictValue Exchange(const base::DictValue& request);

 private:
  bool Start();
  void Stop();

  const bool component_mode_;
  base::Process process_;
  base::win::ScopedHandle job_;
  base::win::ScopedHandle request_pipe_;
  base::win::ScopedHandle response_pipe_;
};

}  // namespace aruni

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VPN_HOST_WIN_H_
