#!/usr/bin/env python3
import time
with open("/config/ht_relay.log", "a") as f:
    f.write("ht_relay.py START\n")
    f.flush()
    while True:
        f.write("heartbeat\n")
        f.flush()
        time.sleep(2)
