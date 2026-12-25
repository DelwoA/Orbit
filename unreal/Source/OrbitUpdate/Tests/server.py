"""A small stand-in for GitHub: serves the folder it is given, with parts of files. Files in that folder change how it behaves:
cut: closes the connection after this many bytes of a zip, or with hold, keeps it open and sends nothing more.
no_ranges: always sends the whole file. redirect: sends requests for a zip on to this address.
Each request is a line in requests.txt: the name and the range that was asked for."""
import http.server, os, sys, time

ROOT = sys.argv[1]


def note(name: str) -> str:
    try:
        return open(os.path.join(ROOT, name)).read().strip()
    except FileNotFoundError:
        return ""


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        name = self.path.lstrip("/").split("?")[0]
        asked = self.headers.get("Range", "")
        with open(os.path.join(ROOT, "requests.txt"), "a") as log:
            log.write(f"{os.path.basename(name)} {asked or 'all'} {self.headers.get('User-Agent')} {self.headers.get('Accept-Language')}\n")
        is_zip = name.endswith(".zip")
        if is_zip and note("redirect"):
            self.send_response(302)
            self.send_header("Location", note("redirect") + self.path)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        path = os.path.join(ROOT, name)
        if not os.path.isfile(path):
            self.send_error(404)
            return
        whole = os.path.getsize(path)
        first, size = 0, whole
        if asked and not note("no_ranges"):
            start, end = asked.removeprefix("bytes=").split("-")
            first = int(start)
            size = int(end or whole - 1) - first + 1
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {first}-{first + size - 1}/{whole}")
        else:
            self.send_response(200)
        self.send_header("Content-Length", str(size))
        self.end_headers()
        cut = int(note("cut") or 0)
        is_cut = is_zip and 0 < cut < size
        with open(path, "rb") as f:
            f.seek(first)
            left = cut if is_cut else size
            while left > 0:
                part = f.read(min(left, 1 << 20))
                self.wfile.write(part)
                left -= len(part)
        if is_cut:
            self.wfile.flush()
            time.sleep(0.05)  # macOS drops what it has not handed on yet when the end comes at the same moment
            while note("hold"):
                time.sleep(0.1)
            self.connection.close()

    def log_message(self, *_):
        pass


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
with open(os.path.join(ROOT, "port.new"), "w") as f:
    f.write(str(server.server_address[1]))
os.rename(os.path.join(ROOT, "port.new"), os.path.join(ROOT, "port"))
server.serve_forever()
