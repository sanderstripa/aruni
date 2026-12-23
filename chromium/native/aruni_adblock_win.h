#ifndef CHROME_BROWSER_NET_ARUNI_ADBLOCK_WIN_H_
#define CHROME_BROWSER_NET_ARUNI_ADBLOCK_WIN_H_

#include <string>
#include <string_view>

#include "base/values.h"

namespace base { class FilePath; }
class GURL;
class Profile;
namespace network { class URLLoaderFactoryBuilder; }
namespace url { class Origin; }

namespace aruni {

void StartAdblock(const base::FilePath& user_data);
bool IsAdblockReady();
bool ShouldBlock(const GURL& request, const GURL& source,
                 std::string_view type, std::string_view method);
base::DictValue AdblockStatus();
base::DictValue RefreshAdblock();
base::ListValue CosmeticSelectors(const GURL& page, std::string_view tokens);
void AddAdblockFactory(Profile& profile, const url::Origin& top_origin,
                       network::URLLoaderFactoryBuilder& builder);

}  // namespace aruni

#endif  // CHROME_BROWSER_NET_ARUNI_ADBLOCK_WIN_H_
