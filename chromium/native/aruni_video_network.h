#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VIDEO_NETWORK_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VIDEO_NETWORK_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "base/values.h"
#include "services/network/public/cpp/simple_url_loader_stream_consumer.h"

namespace network {
class SharedURLLoaderFactory;
class SimpleURLLoader;
}

namespace aruni {

class VideoRequest final : private network::SimpleURLLoaderStreamConsumer {
 public:
  using Reply = base::OnceCallback<void(base::DictValue)>;

  VideoRequest();
  ~VideoRequest() override;
  VideoRequest(const VideoRequest&) = delete;
  VideoRequest& operator=(const VideoRequest&) = delete;

  void Start(const base::DictValue& input,
             network::SharedURLLoaderFactory& factory,
             Reply reply);
  void Cancel();

 private:
  void OnDataReceived(std::string_view bytes, base::OnceClosure resume) override;
  void OnComplete(bool success) override;
  void OnRetry(base::OnceClosure retry) override;
  void Fail(std::string_view error);
  void Finish(base::DictValue result);

  std::unique_ptr<network::SimpleURLLoader> loader_;
  Reply reply_;
  std::string body_;
  int redirects_ = 0;
};

}  // namespace aruni

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_VIDEO_NETWORK_H_
