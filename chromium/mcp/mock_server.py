"""Run the Stage 1 mock MCP server for protocol tests and MCP Inspector."""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from protocol import DEFAULT_PORT, MockState, serve


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=DEFAULT_PORT)
    parser.add_argument("--key", default="test-key")
    parser.add_argument("--off", action="store_true")
    args = parser.parse_args()
    state = MockState(key=args.key, enabled=not args.off)
    server = serve(state, args.port)
    print(f"mock MCP on http://127.0.0.1:{server.server_address[1]}/mcp", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
