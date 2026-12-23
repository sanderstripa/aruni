"""CI stand-in for the owner MCP audit log.

Mirrors native redaction and 30-day retention. The agent has no MCP tool that
reads or clears this store.
"""
from __future__ import annotations

import csv
import io
import json
import sqlite3
import time
from typing import Any
from urllib.parse import urlparse

RETENTION_DAYS = 30
ALLOWED_RESULTS = {"ok", "blocked", "error", "login_required", "stopped"}
STAGE_TOOLS = {
    "tabs_list", "tab_open", "tab_close", "navigate", "page_read", "screenshot",
    "click", "type", "download", "upload",
}


def origin_only(url: str) -> str:
    if not url or url == "about:blank":
        return url
    parsed = urlparse(url)
    if parsed.scheme not in {"http", "https"} or not parsed.hostname:
        host = url.split("/")[0]
        return host
    host = parsed.hostname.encode("idna").decode("ascii")
    port = parsed.port
    default = 443 if parsed.scheme == "https" else 80
    if port and port != default:
        return f"{parsed.scheme}://{host}:{port}"
    return f"{parsed.scheme}://{host}"


def sanitize_client(name: str) -> str:
    cleaned = "".join(ch for ch in name if ch.isalnum() or ch in " ._-/")[:80]
    lowered = cleaned.lower()
    if not cleaned or any(token in lowered for token in ("bearer ", "password", "cookie:", "authorization")):
        return "unknown"
    return cleaned


def record_is_safe(client: str, tool: str, site: str, result: str, owner_decision: str) -> bool:
    blob = " ".join((client, tool, site, result, owner_decision)).lower()
    if result not in ALLOWED_RESULTS:
        return False
    if any(token in blob for token in ("bearer ", "password", "cookie:", "authorization")):
        return False
    if "?" in site or "#" in site or "@" in site:
        return False
    if site and site != "about:blank" and "://" in site and "/" in site.split("://", 1)[1]:
        return False
    return True


class AuditLog:
    def __init__(self, path: str = ":memory:"):
        self.db = sqlite3.connect(path)
        self.db.execute(
            "CREATE TABLE IF NOT EXISTS events ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "time_unix INTEGER NOT NULL,"
            "time_iso TEXT NOT NULL,"
            "client TEXT NOT NULL,"
            "tool TEXT NOT NULL,"
            "site TEXT NOT NULL,"
            "result TEXT NOT NULL,"
            "owner_decision TEXT NOT NULL)"
        )

    def prune(self, now: int | None = None) -> None:
        now = int(time.time() if now is None else now)
        cutoff = now - RETENTION_DAYS * 24 * 60 * 60
        self.db.execute("DELETE FROM events WHERE time_unix < ?", (cutoff,))
        self.db.commit()

    def append(self, client: str, tool: str, site: str, result: str,
               owner_decision: str = "n/a", now: int | None = None) -> dict[str, str]:
        now = int(time.time() if now is None else now)
        event = {
            "client": sanitize_client(client),
            "tool": tool if tool in STAGE_TOOLS else "unknown",
            "site": origin_only(site),
            "result": result if result in ALLOWED_RESULTS else "error",
            "owner_decision": owner_decision or "n/a",
        }
        if not record_is_safe(event["client"], event["tool"], event["site"],
                              event["result"], event["owner_decision"]):
            event["client"] = "unknown"
            event["site"] = ""
            event["owner_decision"] = "n/a"
        iso = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(now))
        self.db.execute(
            "INSERT INTO events(time_unix, time_iso, client, tool, site, result, owner_decision) "
            "VALUES(?,?,?,?,?,?,?)",
            (now, iso, event["client"], event["tool"], event["site"], event["result"], event["owner_decision"]),
        )
        self.db.commit()
        self.prune(now)
        event["time"] = iso
        return event

    def query(self, day: str = "", site: str = "") -> list[dict[str, Any]]:
        self.prune()
        sql = "SELECT time_iso, client, tool, site, result, owner_decision FROM events WHERE 1=1"
        args: list[Any] = []
        if day:
            sql += " AND time_iso >= ? AND time_iso <= ?"
            args.extend((day, day + "T23:59:59Z"))
        if site:
            sql += " AND site = ?"
            args.append(origin_only(site))
        sql += " ORDER BY time_unix DESC, id DESC"
        rows = []
        for time_iso, client, tool, site_value, result, decision in self.db.execute(sql, args):
            rows.append({
                "time": time_iso,
                "client": client,
                "tool": tool,
                "site": site_value,
                "result": result,
                "ownerDecision": decision,
            })
        return rows

    def export(self, fmt: str, day: str = "", site: str = "") -> str:
        rows = self.query(day, site)
        if fmt == "csv":
            buf = io.StringIO()
            writer = csv.writer(buf)
            writer.writerow(["time", "client", "tool", "site", "result", "owner_decision"])
            for row in rows:
                writer.writerow([row["time"], row["client"], row["tool"], row["site"],
                                 row["result"], row["ownerDecision"]])
            return buf.getvalue()
        return json.dumps(rows, ensure_ascii=False)

    def clear(self) -> None:
        self.db.execute("DELETE FROM events")
        self.db.commit()
