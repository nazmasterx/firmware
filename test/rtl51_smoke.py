"""Run the shipped web UI against an isolated rtl51 instance and power cycle it.

Needs a default-config firmware image, rtl51 with -write-flash, and Playwright
with Chromium. All traffic is local. No physical switch or remote URL argument.
"""
import argparse
from contextlib import contextmanager
from pathlib import Path
import signal
import socket
import subprocess
import tempfile
import time

from playwright.sync_api import sync_playwright


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def blank_flash(image):
    code = image.read_bytes()
    require(len(code) == 524288, "expected a 512 KiB RTLPlayground application image")
    flash = bytearray(b"\xff" * 0x200000)
    flash[:len(code)] = code
    flash[0x1fc000:0x1fc006] = bytes.fromhex("020000000001")
    return flash


@contextmanager
def boot(exe, source, output):
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        address = "127.0.0.1:" + str(sock.getsockname()[1])
    log = source.with_suffix(".log")
    args = [exe, "boot", "-http", address, "-write-flash", output, source]
    with log.open("wb") as serial:
        proc = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=serial, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 150
            while b"Setting netmask:" not in log.read_bytes():
                require(proc.poll() is None, "rtl51 exited before initialisation")
                require(time.monotonic() < deadline, "rtl51 startup timed out")
                time.sleep(0.2)
            yield "http://" + address
        except Exception:
            print(log.read_text(errors="replace")[-1000:])
            raise
        finally:
            if proc.poll() is None:
                proc.send_signal(signal.SIGINT)
            try:
                proc.wait(timeout=15)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
                raise
            proc.stdin.close()
    require(proc.returncode == 0 and output.stat().st_size == 0x200000, "flash export failed")


def wait_for(page, condition):
    # The shipped UI uses a restrictive CSP. Poll from the test runner.
    deadline = time.monotonic() + 60
    while not page.evaluate(condition):
        require(time.monotonic() < deadline, "timed out waiting for " + condition)
        page.wait_for_timeout(150)


def login(page, host):
    page.set_default_timeout(60000)
    page.goto(host + "/login.html")
    page.fill("#pwd", "1234")
    page.click("#lb")
    page.wait_for_selector("#nv-lag", state="attached")
    wait_for(page, "S.n >= 3 && S.info.hw_ver")


def command(page, text):
    result = page.evaluate("s => api('/cmd', {method:'POST', body:s})", text)
    require(result["ok"], "command rejected: " + text)


def get(page, endpoint):
    return page.evaluate("s => getJSON(s)", endpoint)


def verify(page):
    vlan = get(page, "/vlan.json?vid=22")
    require(set(vlan["tagged_members"]) == {2, 3}, "VLAN 22 members")
    group = get(page, "/lag.json")["lags"][0]
    require(group["type"] == "lacp" and set(group["members"]) == {2, 3}, "LACP candidates")
    require(int(group["hash"], 16) == 0x7e, "L2/L3/L4 hash")


def configure(page):
    command(page, "vlan 22 2t 3t")
    page.click("#nv-lag")
    wait_for(page, "lacpCfg[1] === false")
    page.select_option("#lgm1", "lacp")
    page.check("#lg1p2")
    page.check("#lg1p3")
    if page.locator("#lgPreset1").count():
        page.uncheck("#lg1hdport")
        page.click("#lgPreset1")
    else:
        page.uncheck("#lg1hspa")
        for field in ("smac", "dmac", "sip", "dip", "sport", "dport"):
            page.check("#lg1h" + field)
    with page.expect_response(lambda r: r.url.endswith("/cmd") and
                               "laghash" in (r.request.post_data or "")) as applied:
        page.locator("#lagwrap .card").first.locator(".pri").click()
    require(applied.value.ok, "apply hash")
    verify(page)
    page.click("#saveBtn")
    editor = page.locator("#mbody textarea")
    lines = editor.input_value().strip().splitlines()
    for line in ("vlan 22 2t 3t", "lag 1 lacp 2 3", "laghash 1 smac dmac sip dip sport dport"):
        require(line in lines, "missing in preview: " + line)
    with page.expect_response(lambda r: "/cmd_log_clear" in r.url) as saved:
        page.click("#mfoot .pri")
    require(saved.value.ok, "clear log after save")
    wait_for(page, "!S.dirty")
    require(not page.evaluate("getText('/cmd_log')").strip(), "log was not cleared")


def run(args):
    with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
        folder = Path(tmp)
        (folder / "0.bin").write_bytes(blank_flash(args.image))
        browser = pw.chromium.launch(executable_path=args.chromium)
        try:
            for n in range(2):
                with boot(args.rtl51, folder / f"{n}.bin", folder / f"{n+1}.bin") as host:
                    page = browser.new_page(locale="en-GB")
                    errors = []
                    page.on("pageerror", lambda err: errors.append(str(err)))
                    try:
                        login(page, host)
                        print("Boot", n+1, page.evaluate("S.info.hw_ver"), page.evaluate("S.n"), "ports")
                        if n == 0:
                            configure(page)
                        else:
                            verify(page)
                            page.click("#nv-lag")
                            page.wait_for_selector("#lg1p2:checked")
                            require(page.is_checked("#lg1p3") and page.input_value("#lgm1") == "lacp",
                                    "saved group missing in browser")
                            require(page.is_checked("#lg1hdport") and not page.is_checked("#lg1hspa"),
                                    "saved hash missing in browser")
                        require(not errors, errors)
                    finally:
                        page.context.close()
        finally:
            browser.close()
    print("PASS: UI apply, flash readback and cold restart with VLAN, LACP and hash intact")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--rtl51", default="rtl51")
    parser.add_argument("--chromium", help="path to a local Chromium executable")
    run(parser.parse_args())
