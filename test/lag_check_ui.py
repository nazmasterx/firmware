"""Run with Python Playwright and Chromium. All switch replies are local fixtures."""
import os
from pathlib import Path
from urllib.parse import urlsplit

from playwright.sync_api import sync_playwright


def check(page, n):
    html = Path(os.getenv("HTML_DIR", Path(__file__).resolve().parents[1] / "html"))
    ports = [dict(port=p, name="", enabled=True) for p in range(1, n + 1)]
    traffic = [dict(port=p, link="DOWN", rxG="0x0", txG="0x0") for p in range(1, n + 1)]
    groups = [dict(lagNum=g, type="static", members=[], hash="0x06") for g in range(4)]
    data = {"/ports.json": ports, "/traffic.json": traffic,
            "/lag.json": dict(lags=groups, ports=[])}
    members = [dict(port=p, pvid=1, mode=0, filter=True, allow=1, tag="-", link="DOWN")
               for p in (n, 2)]
    mismatch = dict(vid=4094, ports=[dict(members[0], tag="T"), dict(members[1], tag="U")])
    reply = mismatch
    requests, writes, delayed, errors = [], [], [], []

    def respond(route):
        url = urlsplit(route.request.url)
        if url.path in ("/index.html", "/app.js"):
            return route.fulfill(path=html / url.path[1:])
        if url.path == "/lagcheck.json":
            requests.append(url.query)
            if reply is None:
                delayed.append(route)
                return
            return route.fulfill(json=reply)
        if route.request.method == "POST":
            writes.append((url.path, route.request.post_data))
            return route.fulfill(body="")
        return route.fulfill(json=data.get(url.path, {}))

    page.on("pageerror", lambda err: errors.append(str(err)))
    page.route("**/*", respond)
    page.set_default_timeout(8000)
    page.goto("http://switch.invalid/index.html#lag")
    page.wait_for_function("lacpCfg[1] === false")
    page.evaluate("lagPoller.stop(); statusPoller.stop()")
    apply = page.locator("#lagwrap .card").first.locator("button.pri")
    page.select_option("#lgm1", "lacp")
    page.check("#lg1p2")
    page.check(f"#lg1p{n}")
    page.click("#lgCheck1")
    page.wait_for_function("$('lgReport1').textContent.includes('4094')")
    assert not writes and not page.is_visible("#mback")
    apply.click()
    page.wait_for_selector("#mback.show")
    assert "4094" in page.inner_text("#mbody")
    page.click("#mfoot button:not(.pri)")
    page.evaluate("lagLoad()")
    assert not writes and page.input_value("#lgm1") == "lacp"
    assert page.is_checked("#lg1p2") and page.is_checked(f"#lg1p{n}")

    # An incomplete response must never silently approve this group.
    reply = dict(vid=0, ports=members[:1])
    apply.click()
    page.wait_for_function("$('lgReport1').textContent === t('lag_retry')")
    assert not writes and not page.is_visible("#mback")

    # Hold a matching reply until the operator has selected a third port.
    reply = None
    with page.expect_request("**/lagcheck.json?*"):
        apply.click()
    page.check("#lg1p3")
    delayed.pop().fulfill(json=dict(vid=0, ports=members))
    page.evaluate("lagLoad()")
    assert not writes and not page.is_visible("#mback") and page.is_checked("#lg1p3")
    page.uncheck("#lg1p3")

    reply = dict(vid=0, ports=members)
    with page.expect_response("**/lag.json"):
        apply.click()
    assert writes == [("/cmd", f"lag 1 lacp 2 {n}"), ("/cmd", "laghash 1 smac dmac")], writes
    assert requests == [f"mask={2 | (1 << (n - 1))}"] * 5, requests
    assert not errors, errors
    print(f"PASS {n} ports, Check, Cancel, incomplete reply, changed draft and Apply")


if __name__ == "__main__":
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=os.environ.get("CHROMIUM"))
        for size in (6, 9):
            tab = browser.new_page(locale="en-GB")
            check(tab, size)
            tab.context.close()
        browser.close()
