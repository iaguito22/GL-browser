"""Probe GL's installed WebView2 using EME on loopback. No license server or user account."""
import pathlib

import issues_test as t

PAGE = b"""<!doctype html><meta charset=utf-8><title>Checking DRM</title><script>
const keys = ['com.microsoft.playready.recommendation', 'com.microsoft.playready',
              'com.widevine.alpha', 'org.w3.clearkey'];
Promise.all(keys.map(async key => {
    try {
        const access = await navigator.requestMediaKeySystemAccess(key, [{
            initDataTypes: ['cenc'],
            videoCapabilities: [{contentType: 'video/mp4; codecs="avc1.42E01E"'}]
        }]);
        const media = await access.createMediaKeys();
        media.createSession('temporary');
        return key + '=ready';
    } catch (e) { return key + '=' + e.name; }
})).then(status => document.title = 'EME ' + status.join(' '));
</script>"""


def page(self):
    self.send_response(200)
    self.send_header('Content-type', 'text/html')
    self.send_header('Content-Length', str(len(PAGE)))
    self.end_headers()
    self.wfile.write(PAGE)


if __name__ == '__main__':
    t.Pages.do_GET = page
    with t.App(str(pathlib.Path(__file__).with_name('GL-browser.exe')), tabs=('drm',)) as app:
        assert t.until(lambda: app.title().startswith('EME '), 15), app.title()
        for result in app.title().split()[1:5]:
            print(result)
