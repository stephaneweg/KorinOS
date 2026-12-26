#!/usr/bin/env python3
"""Donne une adresse privée de plus à la boucle locale (Linux, root) : loaddr.py [adresse]"""
import fcntl, socket, struct, sys
a = sys.argv[1] if len(sys.argv) > 1 else "10.77.0.1"
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
for req, v in ((0x8916, a), (0x891C, "255.255.255.255")):
    fcntl.ioctl(s, req, struct.pack("16sHH4s8x", b"lo:1", socket.AF_INET, 0, socket.inet_aton(v)))
