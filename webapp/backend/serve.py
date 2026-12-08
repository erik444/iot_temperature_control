"""serve.py: start the backend on Pi2, for IPv4 and IPv6 on one port.

Run: python3 /usr/lib/home-iot-web/serve.py   (the init script does this)

"uvicorn --host ::" gives an IPv6-only socket, because asyncio sets
IPV6_V6ONLY on IPv6 server sockets. This script makes one dual-stack
socket itself (IPv6, with IPv4 allowed) and gives it to uvicorn.
Without IPv6 in the kernel, it uses an IPv4 socket.
"""

import os
import socket

import uvicorn


def make_socket(port: int) -> socket.socket:
    if socket.has_dualstack_ipv6():
        return socket.create_server(("::", port), family=socket.AF_INET6, dualstack_ipv6=True)
    return socket.create_server(("0.0.0.0", port))


def main() -> None:
    port = int(os.environ.get("HOME_IOT_PORT", "8080"))
    sock = make_socket(port)
    config = uvicorn.Config("app:app", access_log=False, log_level="info")
    uvicorn.Server(config).run(sockets=[sock])


if __name__ == "__main__":
    main()
