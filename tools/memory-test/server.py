#!/usr/bin/env python3
"""server.py PORT CERT KEY: the servers for memory_test.exe, on this machine only.

PORT answers over plain HTTP with 100 of the 1000000 bytes it promises, then
resets the connection (/reset) or stays silent (any other path). PORT + 1 and
PORT + 2 speak TLS 1.2 and send data together with the end of the handshake:
900 bytes, and a whole answer. CERT has to be larger than 16 KB, for a client
that makes room for it. PORT + 3 answers with a TLS record that says it is
longer than any can be.
"""
import os
import socket
import ssl
import struct
import sys
import threading
import time


def plain(sock):
    request = sock.recv(4096)
    sock.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 1000000\r\n\r\n" + b"A" * 100)
    if request.startswith(b"GET /reset "):
        time.sleep(0.4)  # so that the client has read the 100 bytes
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
        sock.close()
    else:
        time.sleep(30)


def early(sock, data):
    incoming, outgoing = ssl.MemoryBIO(), ssl.MemoryBIO()
    tls = context.wrap_bio(incoming, outgoing, server_side=True)
    while True:
        try:
            tls.do_handshake()
            break
        except ssl.SSLWantReadError:
            if outgoing.pending:
                sock.sendall(outgoing.read())
            received = sock.recv(65536)
            if not received:
                return
            incoming.write(received)
    for start in range(0, len(data), 16384):
        tls.write(data[start:start + 16384])
    sock.sendall(outgoing.read())
    sock.recv(4096)


def long_record(sock):
    with context.wrap_socket(sock, server_side=True) as tls:
        tls.recv(4096)
        # past the TLS library, which would not send this
        with socket.socket(fileno=os.dup(tls.fileno())) as raw:
            raw.sendall(b"\x17\x03\x03\xff\xff" + b"x" * 40000)
            time.sleep(5)


def serve(port, answer):
    def run(sock):
        with sock:
            try:
                answer(sock)
            except OSError:
                pass

    listener = socket.create_server(("127.0.0.1", port), backlog=64)
    while True:
        threading.Thread(target=run, args=(listener.accept()[0],), daemon=True).start()


port = int(sys.argv[1])
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(sys.argv[2], sys.argv[3])
context.maximum_version = ssl.TLSVersion.TLSv1_2
threading.Thread(target=serve, args=(port, plain), daemon=True).start()
threading.Thread(target=serve, args=(port + 1, lambda sock: early(sock, b"E" * 900)), daemon=True).start()
body = bytes(i % 251 for i in range(40000))
answer = b"HTTP/1.1 200 OK\r\nContent-Length: 40000\r\n\r\n" + body
threading.Thread(target=serve, args=(port + 3, long_record), daemon=True).start()
serve(port + 2, lambda sock: early(sock, answer))
