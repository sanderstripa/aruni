#ifndef CHROME_BROWSER_UI_WEBUI_HISTORY_ARUNI_HISTORY_HANDLER_H_
#define CHROME_BROWSER_UI_WEBUI_HISTORY_ARUNI_HISTORY_HANDLER_H_

#include <memory>

namespace content {
class WebUIMessageHandler;
}

std::unique_ptr<content::WebUIMessageHandler> CreateAruniHistoryHandler();

#endif  // CHROME_BROWSER_UI_WEBUI_HISTORY_ARUNI_HISTORY_HANDLER_H_
