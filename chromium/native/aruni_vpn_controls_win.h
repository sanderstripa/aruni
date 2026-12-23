#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VPN_CONTROLS_WIN_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VPN_CONTROLS_WIN_H_

#include <string_view>

#include "base/functional/callback_forward.h"
#include "base/values.h"

class Profile;

namespace aruni {

inline constexpr char kVpnSettingsPref[] = "aruni.vpn.settings";

bool HandleVpnRequest(Profile* profile,
                      std::string_view action,
                      const base::Value& payload,
                      base::OnceCallback<void(base::DictValue)>& reply);

}  // namespace aruni

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VPN_CONTROLS_WIN_H_
