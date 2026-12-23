#ifndef CHROME_BROWSER_UI_WEBUI_NEW_TAB_PAGE_ARUNI_HOME_HANDLER_H_
#define CHROME_BROWSER_UI_WEBUI_NEW_TAB_PAGE_ARUNI_HOME_HANDLER_H_

#include <memory>

namespace content {
class WebUIMessageHandler;
}

std::unique_ptr<content::WebUIMessageHandler> CreateAruniHomeHandler();

#endif  // CHROME_BROWSER_UI_WEBUI_NEW_TAB_PAGE_ARUNI_HOME_HANDLER_H_
