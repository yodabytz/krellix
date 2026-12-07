"""Verify the daemon's process rankings from a deterministic ps sample."""

import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time


with tempfile.TemporaryDirectory(prefix="krelltop-daemon-") as directory:
    root = Path(directory)
    fixture = "--real-ps" not in sys.argv[2:]
    if fixture:
        ps = root / "ps"
        ps.write_text("#!/bin/sh\n"
                      "printf '%s 450 50 900000 self-sampler\\n' \"$$\"\n"
                      "printf '2147483647 350 1 8192 ps\\n'\n", encoding="ascii")
        ps.chmod(0o700)
    with socket.socket() as reservation:
        reservation.bind(("127.0.0.1", 0))
        port = reservation.getsockname()[1]
    config = root / "krellixd.conf"
    config.write_text(f"[server]\nlisten=127.0.0.1\nport={port}\n"
                      "[security]\nallow_hosts=127.0.0.1\n", encoding="ascii")
    with (root / "daemon.log").open("w+", encoding="utf-8") as log:
        args = [sys.argv[1], "--config", str(config)]
        # The CI guest may run as root; only this isolated loopback fixture opts in.
        if os.geteuid() == 0:
            args.append("--allow-root")
        daemon = subprocess.Popen(args, stdout=log, stderr=log,
                                  env={**os.environ, "PATH": f"{root}:{os.environ['PATH']}"})
        try:
            for _ in range(100):
                try:
                    conn = socket.create_connection(("127.0.0.1", port), timeout=3)
                    break
                except ConnectionRefusedError:
                    if daemon.poll() is not None:
                        raise RuntimeError("krellixd exited before listening")
                    time.sleep(0.05)
            else:
                raise RuntimeError("krellixd did not start")
            with conn, conn.makefile() as stream:
                for line in stream:
                    frame = json.loads(line)
                    if frame.get("type") == "sample":
                        break
                else:
                    raise RuntimeError("No process telemetry sample")
            if fixture:
                assert [(p["name"], p["cpu"]) for p in frame["top"]] == [("ps", 350)], frame["top"]
                print("PASS: daemon omitted its sampler and kept a different ps at 350%")
            else:
                assert frame["top"], "Daemon did not parse native ps output"
                print("PASS: daemon parsed native process data")
        except Exception:
            log.seek(0)
            print(log.read(), file=sys.stderr)
            raise
        finally:
            daemon.terminate()
            daemon.wait(timeout=5)
