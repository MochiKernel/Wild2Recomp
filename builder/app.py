#!/usr/bin/env python3
"""Builder UI: a small server on the user's own computer (127.0.0.1) + one page (index.html).

build.py does the real work; the page only starts it, shows progress and cancels it. The server only accepts requests from
its own page: the address holds a random token, so other websites cannot make it do anything."""
import base64
import http.server
import json
import os
import secrets
import shutil
import signal
import subprocess
import sys
import threading
import time
import webbrowser

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import build  # noqa: E402

TOKEN = secrets.token_urlsafe(24)
lock = threading.Lock()
state = {"nup": "", "checks": [], "running": False, "step": 0, "name": "", "steps": build.STEPS, "progress": None,
         "log": [], "done": "", "error": ""}
process = None
quitting = threading.Event()
last_seen = time.monotonic()   # the last request from the page


def powershell(script):
    """Run a script in Windows, from Linux inside Windows (WSL), and return what it prints. Encoded: nothing to quote."""
    program = shutil.which("powershell.exe") or "/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe"
    script = "$ProgressPreference = 'SilentlyContinue'; [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)\n" + script
    r = subprocess.run([program, "-NoProfile", "-STA", "-ExecutionPolicy", "Bypass", "-EncodedCommand",
                        base64.b64encode(script.encode("utf-16-le")).decode()], stdin=subprocess.DEVNULL, capture_output=True)
    return r.stdout.decode("utf-8", "replace").strip()


def wsl_path(kind, path):
    """-u: a Windows path as Linux sees it. -w: the other way round."""
    return subprocess.run(["wslpath", kind, path], capture_output=True, text=True, check=True).stdout.rstrip("\n")


# the empty window keeps the file picker in front of the browser
PICKER = """Add-Type -AssemblyName System.Windows.Forms
$top = New-Object System.Windows.Forms.Form -Property @{TopMost = $true; ShowInTaskbar = $false; Opacity = 0}
$top.Show()
$pick = New-Object System.Windows.Forms.OpenFileDialog -Property @{Title = '%s'; Filter = 'Game dump (*.nup)|*.nup'}
if ($pick.ShowDialog($top) -eq 'OK') { [Console]::Write($pick.FileName) }
$top.Close()"""


def recheck():
    items = build.check(state["nup"])
    with lock:
        state["checks"] = items


def choose():
    """The system's own file picker: a browser does not reveal a file's full path."""
    prompt = "Choose your Breath of the Wild .nup file"
    if build.WSL:
        try:
            path = powershell(PICKER % prompt)
            path = path and wsl_path("-u", path)
        except (OSError, subprocess.CalledProcessError):
            with lock:
                state["error"] = "The Windows file picker did not open. Start the builder with the path of your .nup file instead"
            return
        return chosen(path)
    if sys.platform == "darwin":
        script = 'try\nPOSIX path of (choose file with prompt "%s")\non error number -128\n""\nend try' % prompt
        command = ["osascript", "-e", "activate", "-e", script]
    elif shutil.which("zenity"):
        command = ["zenity", "--file-selection", "--title=" + prompt, "--file-filter=Game dump (*.nup) | *.nup"]
    elif shutil.which("kdialog"):
        command = ["kdialog", "--title", prompt, "--getopenfilename", os.path.expanduser("~"), "Game dump (*.nup)"]
    else:
        with lock:
            state["error"] = "No file picker was found. Install zenity, or start the builder with the path of your .nup file"
        return
    chosen(subprocess.run(command, capture_output=True, text=True).stdout.rstrip("\n"))


def chosen(path):
    if path:   # empty: the user pressed Cancel
        with lock:
            state.update(nup=path, done="", error="", step=0, progress=None)
    recheck()


def follow(proc):
    global process
    for line in proc.stdout:
        line = line.rstrip("\n")
        with lock:
            if line.startswith("@@step "):
                _, n, _, name = line.split(" ", 3)
                state.update(step=int(n), name=name, progress=None)
            elif line.startswith("@@progress "):
                state["progress"] = [int(x) for x in line.split()[1:3]]
            elif line.startswith("@@check "):
                state["checks"] = json.loads(line[8:])
            elif line.startswith("@@done "):
                state["done"] = line[7:]
            elif line.startswith("@@error "):
                state["error"] = line[8:]
            elif line:
                state["log"] = state["log"][-399:] + [line[:400]]
    code = proc.wait()
    with lock:
        if code and not state["error"]:
            state["error"] = "Build cancelled" if code < 0 else "The build stopped unexpectedly. See the log for details"
        state["running"] = False
        process = None


def start():
    global process
    with lock:
        if state["running"] or not state["nup"]:
            return
        state.update(running=True, step=1, name=build.STEPS[0], progress=None, log=[], done="", error="")
        # Keep the computer awake during the build. Its own process group, so cancelling stops everything.
        awake = ["caffeinate", "-i"] if sys.platform == "darwin" else []
        if shutil.which("systemd-inhibit") and os.path.isdir("/run/systemd/system"):
            awake = ["systemd-inhibit", "--what=idle:sleep", "--who=Wild2Recomp", "--why=Building"]
        process = subprocess.Popen(awake + [sys.executable, "-u", os.path.join(HERE, "build.py"), state["nup"]],
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace",
                                   start_new_session=True)
    threading.Thread(target=follow, args=(process,), daemon=True).start()


def cancel():
    proc = process
    if proc and proc.poll() is None:
        os.killpg(proc.pid, signal.SIGTERM)


def show():
    if state["done"]:
        if build.WSL:
            powershell("Start-Process explorer.exe '\"%s\"'" % wsl_path("-w", state["done"]).replace("'", "''"))
        else:
            subprocess.run(["open" if sys.platform == "darwin" else "xdg-open", state["done"]])


class Handler(http.server.BaseHTTPRequestHandler):
    def reply(self, body, kind="application/json", code=200):
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Referrer-Policy", "no-referrer")
        self.end_headers()
        self.wfile.write(data)

    def allowed(self):
        global last_seen
        last_seen = time.monotonic()
        return self.headers.get("Host") == "127.0.0.1:%d" % self.server.server_port and self.path.startswith("/%s/" % TOKEN)

    def do_GET(self):
        if not self.allowed():
            return self.reply(b"Not found", "text/plain", 404)
        page = self.path[len(TOKEN) + 2:]
        if page == "":
            with open(os.path.join(HERE, "index.html"), "rb") as f:
                return self.reply(f.read(), "text/html; charset=utf-8")
        if page == "icon.png":
            with open(os.path.join(ROOT, "title", "sce_sys", "icon0.png"), "rb") as f:
                return self.reply(f.read(), "image/png")
        if page == "state":
            with lock:
                return self.reply(dict(state))
        self.reply(b"Not found", "text/plain", 404)

    def do_POST(self):
        if not self.allowed():
            return self.reply(b"Not found", "text/plain", 404)
        action = {"choose": choose, "check": recheck, "build": start, "cancel": cancel, "open": show,
                  "quit": quitting.set}.get(self.path[len(TOKEN) + 2:])
        if not action:
            return self.reply(b"Not found", "text/plain", 404)
        if state["running"] and action in (choose, recheck, quitting.set):
            return self.reply({"busy": True})
        if action != quitting.set:   # answer first: once quitting is set, the program may end before the reply is out
            action()
        with lock:
            self.reply(dict(state))
        if action == quitting.set:
            self.wfile.flush()
            action()

    def log_message(self, *args):
        pass


def close_when_forgotten():
    """Started without a terminal (a double-clicked AppImage) nothing else would stop us after the page is closed."""
    while time.monotonic() - last_seen < 1800 or state["running"]:
        time.sleep(30)
    quitting.set()


def main():
    server = http.server.ThreadingHTTPServer(("127.0.0.1", int(os.environ.get("PORT", 0))), Handler)
    server.daemon_threads = True
    given = [a for a in sys.argv[1:] if not a.startswith("--")]
    if given:
        dropped = build.WSL and given[0][1:3] == ":\\"   # a .nup dragged onto Wild2Recomp.bat
        state["nup"] = wsl_path("-u", given[0]) if dropped else os.path.abspath(given[0])
    recheck()
    url = "http://127.0.0.1:%d/%s/" % (server.server_port, TOKEN)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    if not sys.stdout.isatty():
        threading.Thread(target=close_when_forgotten, daemon=True).start()
    print("Wild2Recomp builder is open in your browser:\n  %s\nClose this window to stop it." % url, flush=True)
    if "--no-browser" not in sys.argv:
        if build.WSL:
            powershell("Start-Process '%s'" % url)
        else:
            webbrowser.open(url)
    try:
        quitting.wait()
    except KeyboardInterrupt:
        pass
    cancel()
    print("Builder closed. You can close this window.")


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, lambda *_: quitting.set())
    signal.signal(signal.SIGHUP, lambda *_: quitting.set())
    main()
