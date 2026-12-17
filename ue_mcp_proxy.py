import http.client
import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

UE_HOST = "127.0.0.1"
UE_PORT = 8001      # where Unreal's MCP server actually listens
PROXY_PORT = 8002   # point Antigravity at http://127.0.0.1:8002/mcp

# Client->server notifications Unreal rejects with 400 and the proxy swallows.
ABSORB = {"notifications/roots/list_changed"}


def rpc_messages(body: bytes):
    """Return [(method, id), ...] for a JSON-RPC body, or [] if it isn't JSON-RPC."""
    try:
        payload = json.loads(body.decode("utf-8"))
    except Exception:
        return []
    items = payload if isinstance(payload, list) else [payload]
    return [(m.get("method"), m.get("id")) for m in items if isinstance(m, dict)]


def should_absorb(msgs) -> bool:
    return bool(msgs) and all(m in ABSORB and i is None for m, i in msgs)


class MCPProxyHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def _read_body(self) -> bytes:
        if "chunked" in self.headers.get("Transfer-Encoding", "").lower():
            chunks = []
            while True:
                line = self.rfile.readline()
                if not line:  # client hung up
                    break
                line = line.strip()
                if not line:
                    continue
                size = int(line.split(b";")[0], 16)
                if size == 0:
                    self.rfile.readline()
                    break
                chunks.append(self.rfile.read(size))
                self.rfile.readline()
            return b"".join(chunks)
        length = int(self.headers.get("Content-Length", 0))
        return self.rfile.read(length) if length > 0 else b""

    def _reply(self, status: int, text: str = ""):
        data = text.encode()
        self.send_response(status)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        if data:
            self.wfile.write(data)

    def _forward(self):
        body = self._read_body()
        msgs = rpc_messages(body)
        names = [m for m, _ in msgs]

        if should_absorb(msgs):
            print(f"[UE-MCP-Proxy] absorbed {names} -> 202")
            self._reply(202)
            return

        # No timeout on GET: that is the long-lived SSE stream.
        conn = http.client.HTTPConnection(
            UE_HOST, UE_PORT, timeout=None if self.command == "GET" else 120
        )
        fwd = {
            k: v
            for k, v in self.headers.items()
            if k.lower() not in ("host", "content-length", "transfer-encoding", "connection")
        }
        if body:
            fwd["Content-Length"] = str(len(body))

        try:
            conn.request(self.command, self.path, body=body or None, headers=fwd)
            resp = conn.getresponse()
        except OSError as e:
            print(f"[UE-MCP-Proxy] cannot reach UE on {UE_HOST}:{UE_PORT}: {e}")
            self._reply(502, f"UE MCP server unreachable: {e}")
            conn.close()
            return

        print(f"[UE-MCP-Proxy] {self.command} {self.path} {names or ''} -> {resp.status}")
        try:
            self.send_response(resp.status)
            has_length = False
            for k, v in resp.getheaders():
                kl = k.lower()
                if kl in ("transfer-encoding", "connection", "keep-alive", "date", "server"):
                    continue
                if kl == "content-length":
                    has_length = True
                self.send_header(k, v)

            bodyless = resp.status in (204, 304) or resp.status < 200
            chunked = not has_length and not bodyless
            if chunked:
                self.send_header("Transfer-Encoding", "chunked")
            elif not has_length:
                self.send_header("Content-Length", "0")
            self.end_headers()

            while not bodyless:
                # resp.read1 decodes upstream chunking; resp.fp.read1 would not.
                chunk = resp.read1(4096)
                if not chunk:
                    break
                if chunked:
                    self.wfile.write(f"{len(chunk):x}\r\n".encode() + chunk + b"\r\n")
                else:
                    self.wfile.write(chunk)
                self.wfile.flush()

            if chunked:
                self.wfile.write(b"0\r\n\r\n")
                self.wfile.flush()
        except (BrokenPipeError, ConnectionResetError):
            pass  # client went away mid-stream
        finally:
            conn.close()

    def do_POST(self):
        self._forward()

    def do_GET(self):
        self._forward()

    def do_DELETE(self):
        self._forward()

    def log_message(self, format, *args):
        pass  # _forward logs the JSON-RPC method and upstream status instead


if __name__ == "__main__":
    server = ThreadingHTTPServer(("127.0.0.1", PROXY_PORT), MCPProxyHandler)
    server.daemon_threads = True
    print(f"Forwarding MCP http://127.0.0.1:{PROXY_PORT}/mcp -> http://{UE_HOST}:{UE_PORT}/mcp")
    server.serve_forever()
