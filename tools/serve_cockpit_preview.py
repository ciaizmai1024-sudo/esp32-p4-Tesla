#!/usr/bin/env python3
"""Local test of the actual Cockpit page and online AMap SDK; does not build firmware."""
import argparse
from ipaddress import IPv4Address, IPv4Network
import re
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from build_cockpit import build


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=8765)
    parser.add_argument('--bind', default='127.0.0.1',
                        help='explicit IPv4 loopback or private LAN address (default: 127.0.0.1)')
    parser.add_argument('--test-sdk-eval', action='store_true',
                        help='diagnostic only: allow SDK eval inside the opaque map frame, not the parent')
    parser.add_argument('--test-o4-connect', action='store_true',
                        help='diagnostic only: allow HTTPS requests to o4.amap.com in the map frame connect-src')
    parser.add_argument('--test-o4-images', action='store_true',
                        help='diagnostic only: allow images from o4.amap.com in the map frame img-src')
    parser.add_argument('--test-amap-static-images', action='store_true',
                        help='diagnostic only: allow images from a.amap.com in the map frame img-src')
    args = parser.parse_args()
    try:
        bind = IPv4Address(args.bind)
    except ValueError:
        parser.error('--bind must be an IPv4 address')
    private = tuple(IPv4Network(net) for net in ('10.0.0.0/8', '172.16.0.0/12', '192.168.0.0/16'))
    if not bind.is_loopback and not any(bind in net for net in private):
        parser.error('--bind must be a loopback or a specific RFC1918 LAN address')
    _, cockpit, header, cockpit_csp = build()
    frame_csp = re.search(r'COCKPIT_AMAP_CSP\[\] = "([^"]+)"', header)[1]
    tile_blob = re.search(r'COCKPIT_AMAP_HTML_GZ\[\] PROGMEM = \{([^}]+)\}', header)[1]
    frame = bytes(int(x, 16) for x in re.findall(r'0x([\da-f]{2})', tile_blob))
    def allow_test(directive, source):
        nonlocal frame_csp
        def add(match):
            rule=match[0]
            return rule if source in rule.split() else rule+' '+source
        frame_csp=re.sub(r'\b'+directive+r' [^;]+',add,frame_csp,count=1)

    if args.test_sdk_eval:
        allow_test('script-src', "'unsafe-eval'")
    if args.test_o4_connect:
        allow_test('connect-src', 'https://o4.amap.com')
    if args.test_o4_images:
        allow_test('img-src', 'https://o4.amap.com')
    if args.test_amap_static_images:
        allow_test('img-src', 'https://a.amap.com')

    class Preview(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass  # Never log query strings, request bodies, or credentials.

        def respond(self, code, data, csp=None):
            self.send_response(code)
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Cross-Origin-Resource-Policy', 'same-origin')
            if csp:
                self.send_header('Content-Security-Policy', csp)
                self.send_header('Content-Type', 'text/html; charset=utf-8')
                self.send_header('Content-Encoding', 'gzip')
            else:
                self.send_header('Content-Type', 'application/json')
            self.send_header('Content-Length', str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def do_GET(self):
            path = self.path.split('?', 1)[0]
            if path == '/cockpit/amap-frame':
                self.respond(200, frame, frame_csp)
            elif path in ('/cockpit', '/cockpit/navigation', '/cockpit/map', '/cockpit/settings', '/cockpit/demo'):
                self.respond(200, cockpit, cockpit_csp)
            elif path.startswith('/api/v1/cockpit/'):
                self.respond(503, b'{"error":"no_device"}')
            else:
                self.respond(404, b'{}')

        def do_POST(self):
            # This preview exposes no device storage API. Enter a test key in
            # Cockpit Settings; it stays in the browser document's memory.
            self.respond(404, b'{"error":"no_device"}')

    with ThreadingHTTPServer((str(bind), args.port), Preview) as server:
        print(f'http://{bind}:{server.server_port}/cockpit/settings', flush=True)
        server.serve_forever()


if __name__ == '__main__':
    main()
