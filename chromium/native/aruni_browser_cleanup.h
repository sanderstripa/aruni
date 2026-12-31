#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_BROWSER_CLEANUP_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_BROWSER_CLEANUP_H_

#include "base/functional/callback_forward.h"

class BrowserWindowInterface;

namespace aruni {

bool DeferCloseForHistoryCleanup(BrowserWindowInterface* browser,
                                 base::OnceClosure resume);

}  // namespace aruni

#endif
