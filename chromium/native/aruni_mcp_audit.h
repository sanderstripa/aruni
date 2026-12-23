// Owner-only MCP audit log. Stored in the AI profile / user data directory.
#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_AUDIT_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_AUDIT_H_

#include <string>
#include <string_view>

#include "base/values.h"

namespace aruni {

struct McpAuditEvent {
  std::string client;
  std::string tool;
  std::string site;
  std::string result;
  std::string owner_decision;
};

void RecordMcpAudit(McpAuditEvent event);
base::DictValue QueryMcpAudit(std::string_view day, std::string_view site);
base::DictValue ExportMcpAudit(std::string_view format,
                               std::string_view day,
                               std::string_view site);
base::DictValue ClearMcpAudit();
void PruneMcpAudit();

}  // namespace aruni

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_AUDIT_H_
