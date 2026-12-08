import socket

from serve import make_socket


def test_socket_accepts_ipv4_and_ipv6():
    sock = make_socket(0)  # port 0: the system picks a free port
    try:
        port = sock.getsockname()[1]
        hosts = ["127.0.0.1"]
        if socket.has_dualstack_ipv6():
            assert sock.family == socket.AF_INET6
            assert sock.getsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY) == 0
            hosts.append("::1")
        for host in hosts:
            with socket.create_connection((host, port), timeout=2):
                pass
    finally:
        sock.close()
