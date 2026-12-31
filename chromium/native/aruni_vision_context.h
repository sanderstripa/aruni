#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VISION_CONTEXT_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VISION_CONTEXT_H_

#include <string>
#include <utility>
#include "base/functional/callback.h"
#include "base/supports_user_data.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/weak_document_ptr.h"

namespace aruni {

enum class VisionCommand : int {
  kLinkQR = 54040,
  kSelectionQR,
  kReadQR,
  kReadText,
  kReadRegion,
};

class VisionContext final : public base::SupportsUserData::Data {
 public:
  using Action = base::RepeatingCallback<void(VisionCommand,
      content::WeakDocumentPtr, std::u16string, GURL)>;

  VisionContext(bool english, Action action);
  ~VisionContext() override;
  static VisionContext* Get(content::WebContents* contents) {
    return static_cast<VisionContext*>(contents->GetUserData(&kKey));
  }
  static void Set(content::WebContents* contents, bool english, Action action) {
    contents->SetUserData(&kKey,
                          std::make_unique<VisionContext>(english, std::move(action)));
  }

  const bool english;
  const Action action;

 private:
  static inline const char kKey = 0;
};

}  // namespace aruni

#endif
