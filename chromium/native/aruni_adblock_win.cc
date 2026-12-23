#include "chrome/browser/net/aruni_adblock_win.h"

#include <atomic>
#include <mutex>
#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/location.h"
#include "base/native_library.h"
#include "base/path_service.h"
#include "base/task/thread_pool.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_paths.h"
#include "components/prefs/pref_service.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/net_errors.h"
#include "services/network/public/cpp/request_destination.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/self_deleting_url_loader_factory.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/cpp/url_loader_factory_builder.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace aruni {
namespace {

struct Engine {
  using Init = bool (*)(const char*, const char*, bool);
  using Check = char* (*)(const char*, const char*, const char*, const char*);
  using Status = char* (*)();
  using Cosmetic = char* (*)(const char*, const char*);
  using Free = void (*)(char*);

  std::once_flag starting;
  std::atomic<bool> ready = false;
  Check check = nullptr;
  Status status = nullptr;
  Status update = nullptr;
  Cosmetic cosmetic = nullptr;
  Free free = nullptr;
};

Engine& GetEngine() {
  static Engine engine;
  return engine;
}

template <typename Symbol>
Symbol BindSymbol(base::NativeLibrary library, const char* name) {
  return reinterpret_cast<Symbol>(base::GetFunctionPointerFromNativeLibrary(library, name));
}

void LoadEngine(base::FilePath user_data) {
  base::FilePath executable;
  if (!base::PathService::Get(base::DIR_EXE, &executable)) return;
  const auto cache = user_data.AppendASCII("Aruni Filters");
  if (!base::CreateDirectory(cache)) return;
  auto library = base::LoadNativeLibrary(executable.AppendASCII("aruni_adblock.dll"), nullptr);
  if (!library) return;
  auto& engine = GetEngine();
  const auto init = BindSymbol<Engine::Init>(library, "aruni_ab_init");
  engine.check = BindSymbol<Engine::Check>(library, "aruni_ab_check");
  engine.status = BindSymbol<Engine::Status>(library, "aruni_ab_status");
  engine.update = BindSymbol<Engine::Status>(library, "aruni_ab_update");
  engine.cosmetic = BindSymbol<Engine::Cosmetic>(library, "aruni_ab_cosmetic");
  engine.free = BindSymbol<Engine::Free>(library, "aruni_ab_free");
  const auto cache_file = cache.AppendASCII("lists.json").AsUTF8Unsafe();
  if (!init || !engine.check || !engine.status || !engine.update || !engine.cosmetic || !engine.free ||
      !init(cache_file.c_str(), nullptr, /*updates=*/true)) {
    base::UnloadNativeLibrary(library);
    return;
  }
  // The engine owns its update thread until process exit.
  engine.ready.store(true, std::memory_order_release);
}

base::DictValue ParseResult(char* raw) {
  if (!raw) return {};
  auto result = base::JSONReader::ReadDict(raw, base::JSON_PARSE_RFC);
  GetEngine().free(raw);
  return result ? std::move(*result) : base::DictValue();
}

std::string_view RequestType(const network::ResourceRequest& request) {
  const std::string_view destination = network::RequestDestinationToString(request.destination);
  if (destination == "document") return {};
  if (destination == "iframe" || destination == "frame") return "subdocument";
  if (destination == "style") return "stylesheet";
  if (destination == "audio" || destination == "video" || destination == "track") return "media";
  if (destination.empty()) return "xmlhttprequest";
  return destination;
}

class AdblockFactory : public network::SelfDeletingURLLoaderFactory {
 public:
  AdblockFactory(mojo::PendingReceiver<network::mojom::URLLoaderFactory> receiver,
                 mojo::PendingRemote<network::mojom::URLLoaderFactory> target,
                 base::WeakPtr<Profile> profile, GURL top, base::SelfDeletingPassKey key)
      : SelfDeletingURLLoaderFactory(std::move(receiver), key),
        target_(std::move(target)), profile_(std::move(profile)), top_(std::move(top)) {
    target_.set_disconnect_handler(base::BindOnce(&AdblockFactory::OnTargetError,
                                                   base::Unretained(this)));
  }

  void CreateLoaderAndStart(
      mojo::PendingReceiver<network::mojom::URLLoader> receiver, int32_t id,
      uint32_t options, const network::ResourceRequest& request,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client,
      const net::MutableNetworkTrafficAnnotationTag& annotation) override {
    if (!profile_) {
      DisconnectReceiversAndDestroy();
      return;
    }
    const auto& prefs = profile_->GetPrefs()->GetDict("aruni.settings").empty()
        ? profile_->GetPrefs()->GetDict("soulu.settings")
        : profile_->GetPrefs()->GetDict("aruni.settings");
    const auto* config = prefs.FindDict("adblock");
    auto enabled = config && config->FindBool("enabled").value_or(false);
    if (const auto* sites = config ? config->FindDict("sites") : nullptr) {
      enabled = sites->FindBool(top_.host()).value_or(enabled);
    }
    const auto type = RequestType(request);
    if (enabled && !type.empty()) {
      if (!IsAdblockReady()) {
        base::FilePath user_data;
        if (base::PathService::Get(chrome::DIR_USER_DATA, &user_data)) StartAdblock(user_data);
      } else if (ShouldBlock(request.url, top_, type, request.method)) {
        mojo::Remote<network::mojom::URLLoaderClient> blocked(std::move(client));
        blocked->OnComplete(network::URLLoaderCompletionStatus(net::ERR_BLOCKED_BY_CLIENT));
        return;
      }
    }
    target_->CreateLoaderAndStart(std::move(receiver), id, options, request,
                                  std::move(client), annotation);
  }

 private:
  ~AdblockFactory() override;
  void OnTargetError() { DisconnectReceiversAndDestroy(); }
  mojo::Remote<network::mojom::URLLoaderFactory> target_;
  base::WeakPtr<Profile> profile_;
  const GURL top_;
};

AdblockFactory::~AdblockFactory() = default;

}  // namespace

void StartAdblock(const base::FilePath& user_data) {
  std::call_once(GetEngine().starting, [&] {
    base::ThreadPool::PostTask(FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
                               base::BindOnce(&LoadEngine, user_data));
  });
}

bool IsAdblockReady() {
  return GetEngine().ready.load(std::memory_order_acquire);
}

bool ShouldBlock(const GURL& request, const GURL& source,
                 std::string_view type, std::string_view method) {
  if (!IsAdblockReady() || !request.SchemeIsHTTPOrHTTPS() || !source.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  const auto result = ParseResult(GetEngine().check(request.spec().c_str(), source.spec().c_str(),
      std::string(type).c_str(), std::string(method).c_str()));
  return result.FindBool("matched").value_or(false);
}

base::DictValue AdblockStatus() {
  if (IsAdblockReady()) return ParseResult(GetEngine().status());
  base::DictValue status;
  status.Set("ready", false);
  return status;
}

base::DictValue RefreshAdblock() {
  if (!IsAdblockReady()) return AdblockStatus();
  return ParseResult(GetEngine().update());
}

base::ListValue CosmeticSelectors(const GURL& page, std::string_view tokens) {
  if (!IsAdblockReady() || !page.SchemeIsHTTPOrHTTPS() || tokens.size() > 262144) return {};
  auto* raw = GetEngine().cosmetic(page.spec().c_str(), std::string(tokens).c_str());
  if (!raw) return {};
  auto result = base::JSONReader::ReadList(raw, base::JSON_PARSE_RFC);
  GetEngine().free(raw);
  return result ? std::move(*result) : base::ListValue();
}

void AddAdblockFactory(Profile& profile, const url::Origin& top_origin,
                       network::URLLoaderFactoryBuilder& builder) {
  if (top_origin.opaque()) return;
  const auto top = top_origin.GetURL();
  if (!top.SchemeIsHTTPOrHTTPS()) return;
  auto [receiver, target] = builder.Append();
  base::MakeSelfDeleting<AdblockFactory>(std::move(receiver), std::move(target),
                                        profile.GetWeakPtr(), top);
}

}  // namespace aruni
