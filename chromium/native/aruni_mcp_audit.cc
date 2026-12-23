#include "chrome/browser/ui/webui_browser/aruni_mcp_audit.h"

#include <string>
#include <utility>

#include "base/files/file_path.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/path_service.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/stringprintf.h"
#include "base/time/time.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_host.h"
#include "chrome/browser/ui/webui_browser/aruni_mcp_policy.h"
#include "chrome/common/chrome_paths.h"
#include "components/prefs/pref_service.h"
#include "sql/database.h"
#include "sql/statement.h"

namespace aruni {
namespace {

constexpr char kCreateSql[] =
    "CREATE TABLE IF NOT EXISTS events ("
    "id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "time_unix INTEGER NOT NULL,"
    "time_iso TEXT NOT NULL,"
    "client TEXT NOT NULL,"
    "tool TEXT NOT NULL,"
    "site TEXT NOT NULL,"
    "result TEXT NOT NULL,"
    "owner_decision TEXT NOT NULL)";

sql::Database& Db() {
  static base::NoDestructor<sql::Database> db(sql::Database::Tag("AruniMcpAudit"));
  return *db;
}

base::FilePath AuditPath() {
  if (auto* manager = g_browser_process ? g_browser_process->profile_manager() : nullptr) {
    if (auto* prefs = g_browser_process->local_state()) {
      const auto stored = prefs->GetString(mcp::kMcpAiProfilePathPref);
      if (!stored.empty()) {
        return base::FilePath::FromUTF8Unsafe(stored).Append(
            FILE_PATH_LITERAL("aruni-mcp-audit.sqlite"));
      }
    }
    for (auto* profile : manager->GetLoadedProfiles()) {
      if (IsAiProfile(profile)) {
        return profile->GetPath().Append(FILE_PATH_LITERAL("aruni-mcp-audit.sqlite"));
      }
    }
  }
  base::FilePath user_data;
  if (base::PathService::Get(chrome::DIR_USER_DATA, &user_data)) {
    return user_data.Append(FILE_PATH_LITERAL("aruni-mcp-audit.sqlite"));
  }
  return base::FilePath(FILE_PATH_LITERAL("aruni-mcp-audit.sqlite"));
}

bool EnsureOpen() {
  auto& db = Db();
  if (db.is_open()) {
    return true;
  }
  if (!db.Open(AuditPath())) {
    return false;
  }
  return db.Execute(kCreateSql);
}

std::string IsoNow(base::Time now) {
  base::Time::Exploded exploded;
  now.UTCExplode(&exploded);
  return base::StringPrintf("%04d-%02d-%02dT%02d:%02d:%02dZ", exploded.year,
                            exploded.month, exploded.day_of_month, exploded.hour,
                            exploded.minute, exploded.second);
}

void BindFilters(sql::Statement& statement, int* index, std::string_view day,
                 std::string_view site) {
  if (!day.empty()) {
    statement.BindString((*index)++, day);
    statement.BindString((*index)++, std::string(day) + "T23:59:59Z");
  }
  if (!site.empty()) {
    statement.BindString((*index)++, mcp::SanitizeAuditSite(site));
  }
}

std::string FilterSql(std::string_view day, std::string_view site) {
  std::string sql =
      "SELECT time_iso, client, tool, site, result, owner_decision FROM events WHERE 1=1";
  if (!day.empty()) {
    sql += " AND time_iso >= ? AND time_iso <= ?";
  }
  if (!site.empty()) {
    sql += " AND site = ?";
  }
  sql += " ORDER BY time_unix DESC, id DESC LIMIT 2000";
  return sql;
}

base::ListValue ReadRows(std::string_view day, std::string_view site) {
  base::ListValue rows;
  if (!EnsureOpen()) {
    return rows;
  }
  PruneMcpAudit();
  sql::Statement statement(Db().GetUniqueStatement(FilterSql(day, site)));
  int index = 0;
  BindFilters(statement, &index, day, site);
  while (statement.Step()) {
    base::DictValue row;
    row.Set("time", statement.ColumnString(0));
    row.Set("client", statement.ColumnString(1));
    row.Set("tool", statement.ColumnString(2));
    row.Set("site", statement.ColumnString(3));
    row.Set("result", statement.ColumnString(4));
    row.Set("ownerDecision", statement.ColumnString(5));
    rows.Append(std::move(row));
  }
  return rows;
}

std::string CsvEscape(std::string_view value) {
  std::string out = "\"";
  for (char c : value) {
    if (c == '"') {
      out += "\"\"";
    } else {
      out.push_back(c);
    }
  }
  out.push_back('"');
  return out;
}

}  // namespace

void PruneMcpAudit() {
  if (!EnsureOpen()) {
    return;
  }
  const auto cutoff = mcp::AuditCutoffUnix(base::Time::Now().ToTimeT());
  sql::Statement statement(Db().GetUniqueStatement("DELETE FROM events WHERE time_unix < ?"));
  statement.BindInt64(0, cutoff);
  statement.Run();
}

void RecordMcpAudit(McpAuditEvent event) {
  event.client = mcp::SanitizeAuditClient(event.client);
  event.site = mcp::SanitizeAuditSite(event.site);
  if (!mcp::IsStage1Tool(event.tool) && event.tool != "navigate") {
    event.tool = "unknown";
  }
  if (!mcp::AuditResultAllowed(event.result)) {
    event.result = "error";
  }
  if (event.owner_decision.empty()) {
    event.owner_decision = "n/a";
  }
  if (!mcp::AuditRecordLooksSafe(event.client, event.tool, event.site, event.result,
                                 event.owner_decision)) {
    event.site.clear();
    event.client = "unknown";
    event.owner_decision = "n/a";
  }
  if (!EnsureOpen()) {
    return;
  }
  PruneMcpAudit();
  const auto now = base::Time::Now();
  sql::Statement statement(Db().GetUniqueStatement(
      "INSERT INTO events(time_unix, time_iso, client, tool, site, result, owner_decision) "
      "VALUES(?, ?, ?, ?, ?, ?, ?)"));
  statement.BindInt64(0, now.ToTimeT());
  statement.BindString(1, IsoNow(now));
  statement.BindString(2, event.client);
  statement.BindString(3, event.tool);
  statement.BindString(4, event.site);
  statement.BindString(5, event.result);
  statement.BindString(6, event.owner_decision);
  statement.Run();
}

base::DictValue QueryMcpAudit(std::string_view day, std::string_view site) {
  base::DictValue result;
  result.Set("ok", true);
  result.Set("retentionDays", mcp::kAuditRetentionDays);
  result.Set("rows", ReadRows(day, site));
  return result;
}

base::DictValue ExportMcpAudit(std::string_view format,
                               std::string_view day,
                               std::string_view site) {
  base::DictValue result;
  const auto rows = ReadRows(day, site);
  result.Set("ok", true);
  if (format == "csv") {
    std::string csv = "time,client,tool,site,result,owner_decision\n";
    for (const auto& item : rows) {
      const auto& row = item.GetDict();
      csv += CsvEscape(row.FindString("time") ? *row.FindString("time") : "") + ",";
      csv += CsvEscape(row.FindString("client") ? *row.FindString("client") : "") + ",";
      csv += CsvEscape(row.FindString("tool") ? *row.FindString("tool") : "") + ",";
      csv += CsvEscape(row.FindString("site") ? *row.FindString("site") : "") + ",";
      csv += CsvEscape(row.FindString("result") ? *row.FindString("result") : "") + ",";
      csv += CsvEscape(row.FindString("ownerDecision") ? *row.FindString("ownerDecision") : "");
      csv += "\n";
    }
    result.Set("format", "csv");
    result.Set("filename", "aruni-mcp-audit.csv");
    result.Set("mimeType", "text/csv");
    result.Set("body", csv);
    return result;
  }
  std::string json;
  base::JSONWriter::Write(rows, &json);
  result.Set("format", "json");
  result.Set("filename", "aruni-mcp-audit.json");
  result.Set("mimeType", "application/json");
  result.Set("body", json);
  return result;
}

base::DictValue ClearMcpAudit() {
  base::DictValue result;
  if (!EnsureOpen()) {
    result.Set("ok", false);
    result.Set("error", "Audit log is unavailable");
    return result;
  }
  result.Set("ok", Db().Execute("DELETE FROM events"));
  return result;
}

}  // namespace aruni
