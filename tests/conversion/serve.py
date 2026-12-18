#!/usr/bin/python3
"""Serve a directory over HTTPS, quietly.

    serve.py <directory> <tls directory with cert.pem and key.pem> [port]

The conversion test uses it, on port 443, to stand in for GitHub Pages.
"""

import functools
import http.server
import ssl
import sys


class Handler(http.server.SimpleHTTPRequestHandler):
    # Keep the connection open between requests, as GitHub Pages does.
    protocol_version = "HTTP/1.1"

    def log_message(self, format, *args):
        pass


class Server(http.server.ThreadingHTTPServer):
    def shutdown_request(self, request):
        # End TLS with a close_notify alert before closing the socket. APT
        # links OpenSSL 3, which reports a connection closed without one as
        # "unexpected eof while reading" and fails the download.
        try:
            request.settimeout(5)
            request.unwrap()
        except (OSError, ValueError):
            pass
        super().shutdown_request(request)


def main():
    root, tls, *port = sys.argv[1:]
    handler = functools.partial(Handler, directory=root)
    server = Server(("127.0.0.1", int(port[0]) if port else 443), handler)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(f"{tls}/cert.pem", f"{tls}/key.pem")
    server.socket = context.wrap_socket(server.socket, server_side=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
