"""Runs an invisible Chrome with one page at a time in it, which stays open for input.

Chrome gets an empty, temporary profile, so it never sees the user's own logins. It is controlled through a
pipe (Chrome DevTools Protocol), so no other program can connect to it.
"""
import base64
import json
import os
import select
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

import images

NAMES = ("google-chrome-stable", "google-chrome", "chromium", "chromium-browser",
         "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
LOAD_TIME = 15   # Seconds until the page is taken as it is. NetCE gives up after 30.
QUIET_TIME = 0.6  # The text must stay the same this long after loading.
ACT_TIME = 20    # The same after input. Images may take 4 more.
PENDING_TIME = 8  # The text may stay the same this long while the page waits for an answer, as from a chatbot.
REREAD_TIME = 2
COMMAND_TIME = 5
READ_PAGE = (Path(__file__).parent / "page.js").read_text()


class ChromeError(Exception):
    """Chrome itself failed, not the page."""


class PageError(Exception):
    """The page could not be loaded."""


class Gone(PageError):
    """The page, or this part of it, is no longer open."""


def is_text(kind):
    return kind.startswith("text/") or "html" in kind


def find():
    return next((path for name in NAMES if (path := shutil.which(name))), None)


class Chrome:
    def __init__(self, program):
        self.profile = tempfile.TemporaryDirectory(prefix="netce-chrome-", ignore_cleanup_errors=True)
        read_end, self.write_fd = os.pipe()
        self.read_fd, write_end = os.pipe()
        # Chrome expects the pipes at 3 and 4. Its sandbox stays on.
        self.process = subprocess.Popen(
            ["sh", "-c", f'exec "$0" "$@" 3<&{read_end} 4>&{write_end}', program, "--headless=new",
             "--remote-debugging-pipe", f"--user-data-dir={self.profile.name}", "--no-first-run",
             "--no-default-browser-check", "--disable-extensions", "--disable-sync", "--mute-audio",
             "--window-size=1024,900", "--force-device-scale-factor=1", "about:blank"],
            pass_fds=(read_end, write_end), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, start_new_session=True)
        os.close(read_end)
        os.close(write_end)
        self.buffer = b""
        self.last_id = 0
        self.events = []
        self.session = None  # Of the open page.
        self.first = 1  # The next page's first number, so that numbers from an older page don't fit.
        try:
            self.call("Browser.setDownloadBehavior", behavior="deny", timeout=20)
            self.blank = self.tabs()  # Without any tab, Chrome might exit.
        except ChromeError:
            self.close()
            raise

    def close(self):
        for fd in (self.write_fd, self.read_fd):  # Chrome exits when its pipe closes.
            os.close(fd)
        try:
            self.process.wait(2)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        self.profile.cleanup()

    def receive(self, end):
        """Returns the next message, or None when the time is over."""
        while b"\0" not in self.buffer:
            if not select.select([self.read_fd], [], [], max(0, end - time.monotonic()))[0]:
                return None
            data = os.read(self.read_fd, 1 << 20)
            if not data:
                raise ChromeError("Chrome stopped")
            self.buffer += data
        message, self.buffer = self.buffer.split(b"\0", 1)
        message = json.loads(message)
        if message.get("method") == "Page.javascriptDialogOpening":  # It would block the page.
            self.send("Page.handleJavaScriptDialog", message["sessionId"],
                      accept=message["params"]["type"] == "beforeunload")
        return message

    def send(self, method, session=None, **params):
        self.last_id += 1
        message = {"id": self.last_id, "method": method, "params": params}
        if session:
            message["sessionId"] = session
        data = json.dumps(message).encode() + b"\0"
        try:
            while data:
                data = data[os.write(self.write_fd, data):]
        except OSError as error:
            raise ChromeError("Chrome stopped") from error
        return self.last_id

    def call(self, method, session=None, timeout=COMMAND_TIME, **params):
        number = self.send(method, session, **params)
        end = time.monotonic() + timeout
        while message := self.receive(end):
            if message.get("id") == number:
                if "error" in message:
                    raise PageError(message["error"]["message"])
                return message["result"]
            if "method" in message:
                self.events.append(message)
        raise ChromeError(f"Chrome did not answer {method}")

    def evaluate(self, script, **params):
        result = self.call("Runtime.evaluate", self.session, expression=script, returnByValue=True, awaitPromise=True,
                           **params)
        if "exceptionDetails" in result:
            raise PageError("The page could not be read")
        return result["result"].get("value")

    def tabs(self):
        return {tab["targetId"] for tab in self.call("Target.getTargets")["targetInfos"] if tab["type"] == "page"}

    def close_tabs(self, tabs):
        for tab in tabs:
            try:
                self.call("Target.closeTarget", targetId=tab)
            except PageError:  # It closed by itself.
                pass

    def open_tab(self, target):
        self.session = self.call("Target.attachToTarget", targetId=target, flatten=True)["sessionId"]
        self.call("Page.enable", self.session)
        self.call("Network.enable", self.session)
        self.call("Emulation.setFocusEmulationEnabled", self.session, enabled=True)
        self.frame = self.call("Page.getFrameTree", self.session)["frameTree"]["frame"]["id"]

    def load(self, url, room=0):
        """Returns the final address, the status, the content type, the visible page as HTML, and its images.

        room is how many bytes NetCE has for images. 0 leaves them out. The page stays open for act().
        """
        self.session = None
        self.close_tabs(self.tabs() - self.blank)
        self.events.clear()
        self.open_tab(self.call("Target.createTarget", url="about:blank")["targetId"])
        end = time.monotonic() + LOAD_TIME
        answer = self.call("Page.navigate", self.session, timeout=LOAD_TIME, url=url)
        if error := answer.get("errorText"):
            info = self.document()
            if error == "net::ERR_ABORTED" and not is_text(info["mimeType"]):  # A download.
                return url, 200, info["mimeType"], "", b""
            raise PageError(error)
        self.settle(end)
        return self.read(room)

    def act(self, changes, go, room=0):
        """Changes fields, given as pairs of number and text, and presses go. Returns the same as load().

        go is a button, or a field for ENTER. 0 presses nothing and only reads the page again.
        """
        if not self.session:
            raise Gone("No page is open")
        self.events.clear()
        try:
            problem = self.netce("problem", changes, go)
        except PageError as error:  # The page has moved to another address by itself.
            raise Gone("The page is no longer open") from error
        if problem == "gone":
            raise Gone("This part of the page is no longer there")
        if problem:
            raise ValueError("This value does not fit the field")
        self.call("Network.enable", self.session)
        before = self.tabs()
        end = time.monotonic() + ACT_TIME
        try:
            for number, value in changes:
                self.do(self.netce("set", number, value), value)
            if go:
                self.do(self.netce("go", go))
        except PageError:  # A change has already moved the page to another address.
            pass
        self.settle(end, PENDING_TIME, QUIET_TIME if changes or go else REREAD_TIME)
        if new := self.tabs() - before:  # The page opened another window. It takes the place of this one.
            self.close_tabs(self.tabs() - self.blank - {tab := new.pop()})
            self.events.clear()
            self.open_tab(tab)
            self.settle(end)
        return self.read(room)

    def netce(self, name, *values):
        """Calls what page.js left in the page."""
        return self.evaluate(f"netce.{name}({', '.join(map(json.dumps, values))})", contextId=self.world,
                             userGesture=True)

    def do(self, action, text=""):
        """Does what page.js can't do with real events."""
        if action == "enter" or action == "type" and not text:
            key, code = ("Enter", 13) if action == "enter" else ("Backspace", 8)
            more = {"text": "\r"} if action == "enter" else {}
            self.call("Input.dispatchKeyEvent", self.session, type="keyDown", key=key, code=key,
                      windowsVirtualKeyCode=code, **more)
            self.call("Input.dispatchKeyEvent", self.session, type="keyUp", key=key, code=key,
                      windowsVirtualKeyCode=code)
        elif action == "type":
            self.call("Input.insertText", self.session, text=text)
        elif action:
            for kind in ("mouseMoved", "mousePressed", "mouseReleased"):
                self.call("Input.dispatchMouseEvent", self.session, type=kind, x=action[0], y=action[1],
                          button="none" if kind == "mouseMoved" else "left", clickCount=int(kind != "mouseMoved"))

    def settle(self, end, pending_time=0, quiet_time=QUIET_TIME):
        """Waits until the page has loaded and its text stays the same.

        With pending_time, the text may also pause that long while the page waits for the network.
        """
        seen, size, since = 0, None, time.monotonic()
        moving, pending = None, set()  # Requests for a new page, and by scripts.
        while time.monotonic() < end:
            for event in self.events[seen:]:
                method, params = event["method"], event["params"]
                number = params.get("requestId")
                if method == "Network.requestWillBeSent":
                    if params.get("type") == "Document" and params.get("frameId") == self.frame:
                        moving = number
                    elif params.get("type") in ("Fetch", "XHR", "EventSource", "Script"):
                        pending.add(number)
                elif method in ("Network.loadingFinished", "Network.loadingFailed") and number in pending:
                    pending.remove(number)
                    since = time.monotonic()
                elif method == "Page.loadEventFired" or method == "Network.loadingFailed" and number == moving:
                    moving, since = None, time.monotonic()
                    pending.clear()
            seen = len(self.events)
            if not moving and time.monotonic() - since >= max(quiet_time, pending_time if pending else 0):
                return
            tick = min(end, time.monotonic() + 0.15)
            while message := self.receive(tick):
                if "method" in message:
                    self.events.append(message)
            if moving:
                continue
            try:
                now = self.evaluate("document.body ? document.body.innerText.length : 0")
            except PageError:  # The page is moving to another address.
                now = -1
            if now != size:
                size, since = now, time.monotonic()

    def document(self):
        """The newest answer to a request for the page itself."""
        found = [e["params"]["response"] for e in self.events if e["method"] == "Network.responseReceived"
                 and e["params"]["type"] == "Document" and e["params"].get("frameId") == self.frame]
        return found[-1] if found else {"status": 200, "mimeType": "text/html"}

    def read(self, room):
        info = self.document()
        self.world = self.call("Page.createIsolatedWorld", self.session, frameId=self.frame)["executionContextId"]
        script = READ_PAGE.replace("ROOM,", f"{room},", 1).replace("FIRST,", f"{self.first},", 1)
        page = self.evaluate(script, contextId=self.world)
        if not page["url"].startswith(("http://", "https://")):  # Chrome's own error page.
            raise PageError("The page moved to an address that does not work")
        self.first = page["next"] if page["next"] < 9000 else 1
        pictures = b""
        if page["images"]:
            sheet = self.call("Page.captureScreenshot", self.session, format="png")
            pictures = images.encode_sheet(base64.b64decode(sheet["data"]), page["images"])
        try:
            self.netce("uncover")  # It would catch all clicks.
        except PageError:  # The page has just moved. The next input gets Gone.
            pass
        self.call("Network.disable", self.session)  # Nobody reads the events until the next input.
        return page["url"], info["status"], info["mimeType"], page["html"], pictures
