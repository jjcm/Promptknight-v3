"""Local Studio regression. All requests stay in memory, including the signed-in view."""
import argparse
from pathlib import Path
from urllib.parse import urlsplit

from playwright.sync_api import expect, sync_playwright

SITE = Path(__file__).resolve().parents[1] / "site"
QUESTION = "Why is the free queue so slow and why does the rapid tier cost so much?"


def studio(browser, output, width, height, signed_in, available):
    page = browser.new_page(viewport=dict(width=width, height=height))
    page.set_default_timeout(4500)
    errors, posts, photos = [], [], []
    page.on("pageerror", lambda e: errors.append(str(e)))
    queue = dict(price=500, canPay=available, test=False, offer="live-usd-500",
                 free=dict(online=True, waiting=12, seconds=31500),
                 rapid=dict(online=available, waiting=0, seconds=540))

    def respond(route):
        u = urlsplit(route.request.url)
        if u.hostname != 'studio.invalid' or route.request.method != "GET":
            posts.append(u.path)
            return route.abort()
        if u.path == '/v1/me':
            if signed_in:
                return route.fulfill(json=dict(id='qa', username='Player'))
            return route.fulfill(status=401, json={})
        if u.path == '/v1/queue':
            return route.fulfill(json=queue)
        if u.path == '/v1/skins':
            return route.fulfill(json=dict(queue=queue, skins=[]))
        file = (SITE / ('index.html' if u.path == '/studio' else u.path.lstrip('/'))).resolve()
        if file.name == 'jacobs-gpu.jpg':
            photos.append(file.name)
            if not file.is_file():
                # The real office photo ships with the site, outside Git.
                return route.fulfill(content_type="image/svg+xml", body=
                    '<svg width="1024" height="1365" xmlns="http://www.w3.org/2000/svg">'
                    '<rect width="1024" height="1365" fill="#142945"/></svg>')
        if file.is_file() and SITE in file.parents:
            return route.fulfill(path=file)
        return route.fulfill(status=404, json={})

    page.route('**/*', respond)
    page.goto('https://studio.invalid/studio')
    prompt = page.locator('#prompt')
    prompt.fill('An emerald sky manta in a wool hat')
    if available:
        page.locator('label.lane', has_text='Rapid').click()
    trigger = page.get_by_role('button', name='About free queue times and Rapid pricing')
    trigger.scroll_into_view_if_needed()
    page.evaluate('document.fonts.ready')
    if output:
        page.locator('#forge').screenshot(path=output/f'picker-{width}.png')
    assert not photos
    trigger.focus()
    page.keyboard.press("Enter")
    dialog = page.get_by_role('dialog', name=QUESTION)
    expect(dialog).to_be_visible()
    expect(dialog.locator('.videoCost')).to_have_text('$5.43')
    image = dialog.locator('img')
    image.evaluate('img=>img.decode()')
    assert image.evaluate('i=>i.naturalWidth===1024 && i.naturalHeight===1365')
    if output:
        page.screenshot(path=output/f'queue-{width}.png')
    too_wide = page.evaluate("""() => ['#forge','#dialog','.queuePicker','#lanes','.queueCopy','html',...Array.from(document.querySelectorAll('.lane'))]
        .map(q=>typeof q==='string'?document.querySelector(q):q)
        .filter(el=>el.scrollWidth>el.clientWidth+1)
        .map(el=>[el.id || el.className,el.clientWidth,el.scrollWidth])""")
    assert not too_wide, (width, too_wide)
    assert image.evaluate("""img=>{
        const pic=img.getBoundingClientRect(), modal=img.closest('dialog').getBoundingClientRect()
        return pic.left>=modal.left && pic.right<=modal.right && pic.top>=modal.top &&
          pic.bottom<=modal.top+img.closest('dialog').scrollHeight+1
    }"""), width
    page.keyboard.press("Escape")
    expect(dialog).not_to_be_visible()
    expect(trigger).to_be_focused()
    for close in ['button', 'backdrop']:
        trigger.click()
        expect(dialog).to_be_visible()
        if close == 'button':
            dialog.get_by_role('button', name='Close').click()
        else:
            page.mouse.click(1, 1)
        expect(dialog).not_to_be_visible()
    expect(prompt).to_have_value('An emerald sky manta in a wool hat')
    expect(page.locator('#lanes :checked')).to_have_value('rapid' if available else 'free')
    assert not (errors or posts), (errors, posts)
    print('OK', width, height, signed_in, available, flush=True)
    page.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--capture', type=Path)
    out = parser.parse_args().capture
    if out:
        out.mkdir(exist_ok=True, parents=True)
    with sync_playwright() as driver:
        chromium = driver.chromium.launch(channel="chrome")
        for w, h, user, rapid in [
            (1440, 900, True, True), (390, 844, False, True), (320, 568, True, False),
            (768, 1024, True, True), (1024, 640, False, True), (844, 390, False, False),
            (375, 667, True, True), (521, 760, True, True), (760, 720, False, False), (667, 375, True, True), (1280, 720, False, True),
        ]:
            studio(chromium, out, w, h, user, rapid)
        chromium.close()
