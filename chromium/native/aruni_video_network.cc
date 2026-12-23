#include "chrome/browser/ui/webui_browser/aruni_video_network.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "net/base/load_flags.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "net/url_request/redirect_info.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace aruni {
namespace {

constexpr size_t kBodyLimit = 64 * 1024 * 1024;
constexpr size_t kUploadLimit = 3 * 1024 * 1024;

constexpr auto kVideoTraffic = net::DefineNetworkTrafficAnnotation(
    "aruni_video_translation", R"(
      semantics {
        sender: "Aruni Video Translate"
        description: "Requests audio translations, captions, and video metadata from the bundled Aruni translation feature."
        trigger: "The video translation feature is enabled on a supported YouTube page."
        data: "Video URL, selected languages, options, or audio translation data."
        destination: OTHER
        destination_other: "The video host and the configured translation provider."
      }
      policy {
        cookies_allowed: NO
        setting: "Can be disabled in Aruni's video translation settings."
        policy_exception_justification: "Aruni-specific optional translation feature."
      })");

bool IsVideoDestination(const GURL& url) {
  if (!url.is_valid() || !url.SchemeIs("https") || url.has_port() ||
      url.has_username() || url.has_password()) return false;
  constexpr std::string_view domains[] = {
      "youtube.com", "youtube-nocookie.com", "googlevideo.com", "ytimg.com",
      "googleapis.com", "yandex.ru", "yandex.net", "toil.cc", "timeweb.cloud",
      "onrender.com", "workers.dev", "eu.cc", "cloudflare-dns.com", "raw.githubusercontent.com"};
  return std::ranges::any_of(domains, [&](auto domain) { return url.DomainIs(domain); });
}

}  // namespace

VideoRequest::VideoRequest() = default;
VideoRequest::~VideoRequest() = default;

void VideoRequest::Start(const base::DictValue& input,
                         network::SharedURLLoaderFactory& factory,
                         Reply reply) {
  reply_ = std::move(reply);
  const auto* address = input.FindString("url");
  const auto* method = input.FindString("method");
  const GURL url(address ? *address : "");
  if (!IsVideoDestination(url) || !method ||
      (*method != "GET" && *method != "POST" && *method != "HEAD" && *method != "PUT")) {
    Fail("Video request destination or method is unavailable");
    return;
  }
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = url;
  request->method = *method;
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  request->load_flags = net::LOAD_DISABLE_CACHE;
  if (const auto* headers = input.FindDict("headers")) {
    if (headers->size() > 60) {
      Fail("Too many video request headers");
      return;
    }
    for (const auto [name, value] : *headers) {
      const auto lower = base::ToLowerASCII(name);
      if (lower == "cookie" || lower == "host" || lower == "connection" ||
          lower == "content-length" || lower.starts_with("proxy-") ||
          lower.starts_with("sec-") || lower == "referer" || lower == "origin") continue;
      if (!value.is_string() || name.size() > 200 || value.GetString().size() > 16384 ||
          !net::HttpUtil::IsValidHeaderName(name) ||
          !net::HttpUtil::IsValidHeaderValue(value.GetString())) {
        Fail("Invalid video request header");
        return;
      }
      request->headers.SetHeader(name, value.GetString());
    }
  }
  std::string upload;
  if (const auto* data = input.FindString("data"); data && !data->empty()) {
    if (data->size() > kUploadLimit || (*method != "POST" && *method != "PUT")) {
      Fail("Invalid video request body");
      return;
    }
    if (input.FindBool("binary").value_or(false)) {
      if (!base::Base64Decode(*data, &upload)) {
        Fail("Invalid binary video request");
        return;
      }
    } else {
      upload = *data;
    }
  }
  loader_ = network::SimpleURLLoader::Create(std::move(request), kVideoTraffic);
  loader_->SetAllowHttpErrorResults(true);
  loader_->SetTimeoutDuration(base::Milliseconds(
      std::clamp(input.FindInt("timeout").value_or(60000), 1000, 120000)));
  loader_->SetOnRedirectCallback(base::BindRepeating(
      [](VideoRequest* self, const GURL& before, const net::RedirectInfo& redirect,
         const network::mojom::URLResponseHead&, std::vector<std::string>* remove) {
        const bool changed_origin = url::Origin::Create(before) != url::Origin::Create(redirect.new_url);
        if (++self->redirects_ > 5 || !IsVideoDestination(redirect.new_url) ||
            (changed_origin && redirect.new_method != "GET" && redirect.new_method != "HEAD")) {
          self->Fail("Video redirect destination is unavailable");
          return;
        }
        if (changed_origin) remove->emplace_back("Authorization");
      }, base::Unretained(this)));
  if (!upload.empty()) loader_->AttachStringForUpload(std::move(upload));
  loader_->DownloadAsStream(&factory, this);
}

void VideoRequest::Cancel() {
  Fail("Video request aborted");
}

void VideoRequest::OnDataReceived(std::string_view bytes, base::OnceClosure resume) {
  if (bytes.size() > kBodyLimit - body_.size()) {
    Fail("Video response exceeds 64 MB");
    return;
  }
  body_.append(bytes);
  std::move(resume).Run();
}

void VideoRequest::OnComplete(bool success) {
  const auto* info = loader_->ResponseInfo();
  if (!success || !info || !info->headers) {
    Fail(loader_->NetError() == net::ERR_TIMED_OUT ? "Video request timeout"
                                                  : "Video network request failed");
    return;
  }
  std::string headers;
  std::string name;
  std::string value;
  size_t cursor = 0;
  while (info->headers->EnumerateHeaderLines(&cursor, &name, &value)) {
    if (base::EqualsCaseInsensitiveASCII(name, "set-cookie") ||
        headers.size() + name.size() + value.size() > 64 * 1024) continue;
    base::StrAppend(&headers, {name, ": ", value, "\r\n"});
  }
  base::DictValue result;
  result.Set("ok", true);
  result.Set("status", info->headers->response_code());
  result.Set("statusText", info->headers->GetStatusText());
  result.Set("url", loader_->GetFinalURL().spec());
  result.Set("contentType", info->mime_type);
  result.Set("headers", std::move(headers));
  result.Set("body", base::Base64Encode(body_));
  Finish(std::move(result));
}

void VideoRequest::OnRetry(base::OnceClosure retry) {
  body_.clear();
  std::move(retry).Run();
}

void VideoRequest::Fail(std::string_view error) {
  base::DictValue result;
  result.Set("ok", false);
  result.Set("error", error);
  Finish(std::move(result));
}

void VideoRequest::Finish(base::DictValue result) {
  loader_.reset();
  body_.clear();
  if (reply_) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(reply_), std::move(result)));
  }
}

}  // namespace aruni
