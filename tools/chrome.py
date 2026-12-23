"""Runs an invisible Chrome with one page at a time in it, which stays open for input.

Chrome gets an empty, temporary profile, so it never sees the user's own logins. It is controlled through a
pipe (Chrome DevTools Protocol), so no other program can connect to it.
"""
import base64
import json
import os
import select
import shutil
import signal
import subprocess
import tempfile
import time
from pathlib import Path

import font
import images

NAMES = ("google-chrome-stable", "google-chrome", "chromium", "chromium-browser",
         "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
LOAD_TIME = 15   # Seconds until the page is taken as it is. NetCE gives up after 30.
VIEW_W = 640  # How wide pages are in pictures of them. NetCE shows these at half their size.
QUIET_TIME = 0.6  # The text must stay the same this long after loading.
ACT_TIME = 20    # The same after input.
IMAGE_TIME = 4
ENOUGH_TEXT = 1000  # With this many characters, nothing else that still loads delays the text, such as images or ads.
                    # With less, the page may still be about to build itself.
SHORT_TIME = 1.5  # Such a page is taken when its text stays the same this long and no script waits for anything.
PENDING_TIME = 8  # The text may stay the same this long while the page waits for an answer, as from a chatbot.
REREAD_TIME = 2
COMMAND_TIME = 5
# Ads and trackers, which NetCE never shows, but which make up half of the time of some pages. No services that a page
# may wait for, such as cookie questions and logins.
ADS = """2mdn.net 3lift.com adform.net adnxs.com adsafeprotected.com adsrvr.org amazon-adsystem.com casalemedia.com
chartbeat.com chartbeat.net clarity.ms criteo.com criteo.net demdex.net doubleclick.net doubleverify.com
google-analytics.com googleadservices.com googlesyndication.com googletagmanager.com googletagservices.com hotjar.com
indexww.com moatads.com nr-data.net openx.net outbrain.com permutive.app permutive.com pubmatic.com quantserve.com
rubiconproject.com scorecardresearch.com sharethrough.com smartadserver.com taboola.com teads.tv""".split()
BLOCKED = [f"*://{host}/*" for ad in ADS for host in (ad, f"*.{ad}")]
LAYOUT = {"width": 608, "height": 900, "deviceScaleFactor": 1, "mobile": False}  # PAGE_W in layout.js.
LAYOUT_TIME = 10
READ_PAGE = (Path(__file__).parent / "page.js").read_text().replace(
    "LAYOUT\n", (Path(__file__).parent / "layout.js").read_text(), 1)
FONTS = font.make(False), font.make(True)


class ChromeError(Exception):
    """Chrome itself failed, not the page."""


class Stopped(ChromeError):
    """Chrome is no longer running."""


class PageError(Exception):
    """The page could not be loaded."""


class Gone(PageError):
    """The page, or this part of it, is no longer open."""


def is_text(kind):
    # Chrome shows JSON and XML as text, such as news feeds.
    return kind.startswith("text/") or "html" in kind or "json" in kind or "xml" in kind and not kind.startswith("image/")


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
             "--disable-component-update",  # They take 100 MB, again for every new profile.
             "--window-size=1024,900", "--force-device-scale-factor=1", "about:blank"],
            pass_fds=(read_end, write_end), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, start_new_session=True)
        os.close(read_end)
        os.close(write_end)
        self.buffer = b""
        self.last_id = 0
        self.events = []
        self.session = None  # Of the open page.
        self.world = 0  # Where page.js runs. No world has this number.
        self.interrupted = False  # Set by another thread when nobody waits for the current page any more.
        self.layout = False  # Whether NetCE can show things in their places.
        self.part, self.address = 0, ""  # Of a long page.
        self.first = 1  # The next page's first number, so that numbers from an older page don't fit.
        try:
            self.call("Browser.setDownloadBehavior", behavior="deny", timeout=20)
            self.blank = self.tabs()  # Without any tab, Chrome might exit.
        except BaseException:  # Also Ctrl+C. The profile must not stay behind.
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
        try:
            os.killpg(self.process.pid, signal.SIGKILL)  # After a crash, its other processes still write files for a moment.
        except (ProcessLookupError, PermissionError):  # Usually, there are none left. macOS has another error for that.
            pass
        end = time.monotonic() + 2
        self.profile.cleanup()
        while os.path.exists(self.profile.name) and time.monotonic() < end:
            time.sleep(0.05)
            self.profile.cleanup()

    def receive(self, end):
        """Returns the next message, or None when the time is over."""
        while b"\0" not in self.buffer:
            if not select.select([self.read_fd], [], [], max(0, end - time.monotonic()))[0]:
                return None
            data = os.read(self.read_fd, 1 << 20)
            if not data:
                raise Stopped("Chrome stopped")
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
            raise Stopped("Chrome stopped") from error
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
        self.large_image, self.image_colors = None, b""  # The image that fills the screen, or None for the page itself.
        self.view_colors = None  # Of the last picture of the page. None without one.
        self.session = self.call("Target.attachToTarget", targetId=target, flatten=True)["sessionId"]
        self.call("Page.enable", self.session)
        self.call("Network.enable", self.session)
        self.call("Network.setBlockedURLs", self.session, urls=BLOCKED)
        self.call("Emulation.setFocusEmulationEnabled", self.session, enabled=True)
        if self.layout:
            self.set_size()
            self.call("Emulation.setScrollbarsHidden", self.session, hidden=True)  # They take space.
        self.frame = self.call("Page.getFrameTree", self.session)["frameTree"]["frame"]["id"]

    def load(self, url, room=0, layout=False):
        """Returns the final address, the status, the content type, the visible page as HTML, and a function.

        The function gives one image after the other, and must end before the next load() or act(). It is None without
        images. room is how many bytes NetCE has for images. Below 2048, they are left out. The page stays open for act().
        With layout, everything keeps its place on the page if possible, and a long page is only its first part.
        """
        self.session = None
        self.layout, self.part = layout, 0
        self.close_tabs(self.tabs() - self.blank)
        self.events.clear()
        self.open_tab(self.call("Target.createTarget", url="about:blank")["targetId"])
        end = time.monotonic() + LOAD_TIME
        answer = self.navigate(url, end)
        if error := answer.get("errorText"):
            info = self.document()
            if error == "net::ERR_ABORTED" and not is_text(info["mimeType"]):  # A download.
                return url, 200, info["mimeType"], "", None
            raise PageError(error)
        self.settle(end)
        return self.read(room)

    def navigate(self, url, end):
        """Returns Chrome's answer, which comes when the site sends something."""
        number = self.send("Page.navigate", self.session, url=url)
        while time.monotonic() < end and not self.interrupted:
            message = self.receive(min(end, time.monotonic() + 0.1)) or {}
            if message.get("id") == number:
                if "error" in message:
                    raise PageError(message["error"]["message"])
                return message["result"]
            if "method" in message:
                self.events.append(message)
        self.session = None  # The tab does not react until the site answers.
        raise PageError("The site did not answer")

    def act(self, changes, go, room=0):
        """Changes fields, given as pairs of number and text, and presses go. Returns the same as load().

        The status is 201 for another part of the same page.

        go is a button, or a field for ENTER. 0 presses nothing and only reads the page again.
        """
        if not self.session:
            raise Gone("No page is open")
        self.events.clear()
        self.end_view()
        try:
            problem = self.netce("problem", changes, go)
        except PageError as error:  # The page has moved to another address by itself.
            raise Gone("The page is no longer open") from error
        if problem == "gone":
            raise Gone("This part of the page is no longer there")
        if problem:
            raise ValueError("This value does not fit the field")
        if (part := self.netce("partOf", go)) is not None:
            if not changes:
                return self.answer(self.netce("drawPart", part, self.address), 201)
            self.part, go = part, 0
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
        elif not self.tabs() - self.blank:
            raise Gone("The page has closed itself")
        address, status, *rest = self.read(room)
        return address, 201 if part is not None else status, *rest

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

        With pending_time, the text may also pause that long while the page waits for the network. Without it, text
        changes below 1% don't count, because clocks and counters never stop.
        """
        seen, size, since = 0, None, time.monotonic()
        moving, pending = None, set()  # Requests for a new page, and by scripts.
        while time.monotonic() < end and not self.interrupted:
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
                    if pending_time or (size or 0) < ENOUGH_TEXT:
                        since = time.monotonic()
                elif method == "Page.loadEventFired" or method == "Network.loadingFailed" and number == moving:
                    moving, since = None, max(since, time.monotonic() - QUIET_TIME / 2)
                    pending.clear()
            seen = len(self.events)
            if not moving and time.monotonic() - since >= max(quiet_time, pending_time if pending else 0):
                return
            tick = min(end, time.monotonic() + 0.15)
            while message := self.receive(tick):
                if "method" in message:
                    self.events.append(message)
            try:
                state, now = self.evaluate("[document.readyState, document.body?.innerText.length ?? 0]",
                                           timeout=max(end - time.monotonic(), COMMAND_TIME))
            except PageError:  # The page is moving to another address.
                state, now = "", -1
            if size is None or abs(now - size) > (0 if pending_time else size / 100):
                size, since = now, time.monotonic()
            quiet = time.monotonic() - since
            if moving and state == "interactive" and (now >= ENOUGH_TEXT and quiet >= quiet_time
                                                      or now and not pending and quiet >= SHORT_TIME):
                return

    def document(self):
        """The newest answer to a request for the page itself."""
        found = [e["params"]["response"] for e in self.events if e["method"] == "Network.responseReceived"
                 and e["params"]["type"] == "Document" and e["params"].get("frameId") == self.frame]
        return found[-1] if found else {"status": 200, "mimeType": "text/html"}

    def read(self, room):
        info = self.document()
        self.world = self.call("Page.createIsolatedWorld", self.session, frameId=self.frame)["executionContextId"]
        script = READ_PAGE.replace("ROOM,", f"{room},", 1).replace("FIRST,", f"{self.first},", 1)
        self.evaluate(script, contextId=self.world)
        try:
            shown = self.layout and self.evaluate(f"netce.layOut({', '.join(map(json.dumps, FONTS))})", contextId=self.world, timeout=LAYOUT_TIME)
        except PageError:  # It is too unusual for this.
            shown = False
        page = self.netce("drawPart", self.part, self.address) if shown else self.netce("read")
        if not page["url"].startswith(("http://", "https://")):  # Chrome's own error page.
            raise PageError("The page moved to an address that does not work")
        self.call("Network.disable", self.session)  # Nobody reads the events until the next input.
        return self.answer(page, info["status"], info["mimeType"])

    def answer(self, page, status, kind="text/html"):
        self.first = page["next"] if page["next"] < 9000 else 1
        self.part, self.address = page["part"], page["url"]
        return page["url"], status, kind, page["html"], page["images"] and (
            lambda: self.take_images(page["images"])) or None

    def take_large(self, what):
        """Returns the data of a picture that fills NetCE's screen: a number opens that image of the page, and "at" with
        a percentage the page itself. Anything else moves or zooms the last one. page.js explains it."""
        if not self.session:
            raise Gone("No page is open")
        if what.isdecimal():
            self.end_view()
            self.large_image, self.image_colors = int(what), b""
        elif what.startswith("at"):
            self.large_image = None
        return self.take_view(what) if self.large_image is None else self.take_large_image(self.large_image, what)

    def take_large_image(self, number, where):
        place = self.netce("enlarge", number, images.LARGE_W, images.LARGE_H, where)
        if not place:
            raise PageError("There is no such image")
        try:
            answer = self.call("Page.captureScreenshot", self.session, format="png",
                               clip={**dict(zip(("x", "y", "width", "height"), place)), "scale": 1})
        finally:
            self.netce("uncover")
        data, self.image_colors = images.encode_large(base64.b64decode(answer["data"]), self.image_colors)
        return data

    def take_view(self, where):
        if self.view_colors is None:
            self.call("Emulation.setDeviceMetricsOverride", self.session, width=VIEW_W, height=images.LARGE_H * VIEW_W // images.LARGE_W,
                      deviceScaleFactor=images.LARGE_W / VIEW_W, mobile=False)
            self.view_colors = b""
            time.sleep(0.3)  # Many pages change their layout with the width.
        place = dict(zip(("x", "y", "width", "height", "scale"), self.netce("scroll", where)))
        answer = self.call("Page.captureScreenshot", self.session, format="png", **{"clip": place} if place["scale"] > 1 else {})
        data, self.view_colors = images.encode_large(base64.b64decode(answer["data"]), self.view_colors)
        return data

    def end_view(self):
        """Gives the page its usual size back."""
        if self.view_colors is not None:
            self.view_colors = None
            self.set_size()
            try:
                self.netce("unhide")
            except PageError:  # The page has moved to another address by itself.
                pass

    def set_size(self):
        if self.layout:
            self.call("Emulation.setDeviceMetricsOverride", self.session, **LAYOUT)
        else:
            self.call("Emulation.clearDeviceMetricsOverride", self.session)

    def take_images(self, boxes):
        sheets = []
        try:
            end = time.monotonic() + IMAGE_TIME
            while not self.netce("ready") and time.monotonic() < end and not self.interrupted:
                time.sleep(0.05)
            for page in range(boxes[-1]["page"] + 1):
                if self.interrupted:
                    return
                self.netce("turn", page)
                answer = self.call("Page.captureScreenshot", self.session, format="png")
                sheets.append(base64.b64decode(answer["data"]))
        finally:
            try:
                self.netce("uncover")  # It would catch all clicks.
            except PageError:  # The page has just moved. The next input gets Gone.
                pass
        for data in images.encode_sheets(sheets, boxes):
            if self.interrupted:
                return
            yield data
