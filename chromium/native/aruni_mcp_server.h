// Localhost Streamable HTTP MCP server (protocol 2026-07-28 only).
#ifndef CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_SERVER_H_
#define CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_SERVER_H_

#include <memory>
#include <string>

namespace aruni {

class McpServer {
 public:
  McpServer();
  ~McpServer();
  McpServer(const McpServer&) = delete;
  McpServer& operator=(const McpServer&) = delete;

  bool Start(int port, std::string key_hash);
  void Stop();
  void DisconnectClients();
  bool listening() const;
  int port() const;

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace aruni

#endif  // CHROME_BROWSER_UI_WEBUI_BROWSER_ARUNI_MCP_SERVER_H_
