"""Verify database_web_format.js helpers and static route serving (R14)."""
from pathlib import Path
import shutil
import subprocess
import sys

STUDIO_DIR = Path(__file__).resolve().parents[1]
JS_PATH = STUDIO_DIR / 'database_web_format.js'
CSS_PATH = STUDIO_DIR / 'database_web.css'
HTML_PATH = STUDIO_DIR / 'database_web.html'


def test_html_wiring():
    html = HTML_PATH.read_text(encoding='utf-8')
    assert '<script src="/database_web_format.js"></script>' in html
    assert '<link rel="stylesheet" href="/database_web.css">' in html
    assert 'window.MSDbFormat' in html
    # Confirm the 40k-char line is an embedded PNG favicon, not JS/HTML logic.
    lines = html.splitlines()
    longest = max(lines, key=len)
    assert len(longest) > 30000 and 'data:image/png;base64,' in longest


def test_js_with_node_if_available():
    node = shutil.which('node')
    if not node:
        print('node not on PATH; skipping direct JS runtime check')
        return
    script = f"""
const fmt = require({str(JS_PATH)!r});
const assert = require('assert');

// Special HTML characters, Chinese text, and null/empty values
assert.strictEqual(fmt.escapeHtmlText(''), '');
assert.strictEqual(fmt.escapeHtmlText(null), '');
assert.strictEqual(fmt.escapeHtmlText(undefined), '');
assert.strictEqual(fmt.escapeHtmlText('乙醇 & <水> "测试" \\'A\\''),
                   '乙醇 &#38; &#60;水&#62; &#34;测试&#34; &#39;A&#39;');

// CAS formatting: empty, null, short, normal, Chinese noise, >10 digits
assert.strictEqual(fmt.formatCasDigits(''), '');
assert.strictEqual(fmt.formatCasDigits(null), '');
assert.strictEqual(fmt.formatCasDigits('641'), '641');
assert.strictEqual(fmt.formatCasDigits('64175'), '64-17-5');
assert.strictEqual(fmt.formatCasDigits('CAS: 7732-18-5 (水)'), '7732-18-5');
assert.strictEqual(fmt.formatCasDigits('1234567890123'), '1234567-89-0');

// CAS validation: valid (ethanol 64-17-5, water 7732-18-5), invalid check digit, empty, too short
assert.strictEqual(fmt.validateCasDigits('64-17-5').ok, true);
assert.strictEqual(fmt.validateCasDigits('7732-18-5').ok, true);
assert.strictEqual(fmt.validateCasDigits('64-17-6').ok, false);
assert.strictEqual(fmt.validateCasDigits('').ok, false);
assert.strictEqual(fmt.validateCasDigits('').msg, '');
assert.strictEqual(fmt.validateCasDigits('123').ok, false);
assert.ok(fmt.validateCasDigits('123').msg.includes('5~10'));
console.log('JS_RUNTIME_TESTS_PASSED');
"""
    subprocess.run([node, '-e', script], check=True)


def test_route_declared_in_service():
    svc = (STUDIO_DIR / 'database_service.py').read_text(encoding='utf-8')
    assert "path == '/database_web_format.js'" in svc
    assert "path == '/database_web.css'" in svc
    assert JS_PATH.is_file()
    assert CSS_PATH.is_file()


def main():
    test_html_wiring()
    test_route_declared_in_service()
    test_js_with_node_if_available()
    print('ALL DATABASE WEB FORMAT TESTS PASSED!')


if __name__ == '__main__':
    main()
