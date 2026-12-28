#!/usr/bin/env python3
"""Run from the v3-c project directory: python3 ~/stress_tlv.py

Build a loopback-only copy with the project's Makefile. The original source,
running server, port 2789 and production temperature.db are left alone.
"""
import argparse
import shutil
import socket
import sqlite3
import struct
import subprocess
import sys
import tempfile
import threading
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
from datetime import datetime, timedelta
from pathlib import Path


def build(directory):
    for name in ("Makefile", "packet.c", "packet.h"):
        shutil.copyfile(name, directory / name)
    source = Path("server_v1.c").read_bytes()
    if source.count(b"htonl(INADDR_ANY)") != 1:
        raise RuntimeError("无法确认监听地址，请检查 server_v1.c，已停止测试")
    (directory / "server_v1.c").write_bytes(
        source.replace(b"htonl(INADDR_ANY)", b"htonl(INADDR_LOOPBACK)"))
    subprocess.run(["make", "-B", "server"], cwd=directory, check=True)


def samples(device, count):
    start = datetime(2026, 1, 1)
    for i in range(count):
        stamp = (start + timedelta(seconds=i)).strftime("%Y-%m-%d %H:%M:%S")
        # Exercise zero bytes, signed values and ordinary positive readings.
        value = (0, -525, 1431, 2560, 2644)[i % 5]
        body = (b"\x01\x06" + device.encode("ascii") +
                b"\x02\x13" + stamp.encode("ascii") +
                b"\x03\x02" + struct.pack("!h", value))
        packet = bytes((0x10, len(body))) + body
        yield (device, stamp, value / 100.0), packet


def send_batch(address, records, barrier):
    errors = []
    barrier.wait(timeout=10)
    for i, (row, packet) in enumerate(records):
        try:
            with socket.create_connection(address, timeout=3) as sock:
                if i % 10 == 0:
                    # Split writes deliberately. TCP may still coalesce them.
                    sock.sendall(packet[:1])
                    time.sleep(0.005)
                    sock.sendall(packet[1:])
                else:
                    sock.sendall(packet)
                ack = sock.recv(1)
                if ack != b"1":
                    errors.append((row, "ACK=%r" % ack))
        except OSError as exc:
            errors.append((row, str(exc)))
        if len(errors) >= 3:
            break
    return i + 1, errors


def load_test(address, db, count):
    batches = [list(samples(device, count)) for device in ("TEST01", "TEST02")]
    expected = Counter(row for batch in batches for row, _ in batch)
    barrier = threading.Barrier(2)
    start = time.monotonic()
    with ThreadPoolExecutor(max_workers=2) as pool:
        jobs = [pool.submit(send_batch, address, b, barrier) for b in batches]
        results = [job.result() for job in jobs]
    elapsed = time.monotonic() - start
    errors = [e for _, failed in results for e in failed]
    attempts = sum(n for n, _ in results)
    with closing(sqlite3.connect(db.as_uri() + "?mode=ro", uri=True)) as conn:
        actual = Counter(conn.execute(
            "SELECT device_id, sample_time, temperature FROM temperature_records"))
    missing, extra = expected - actual, actual - expected
    print("计划 %d 条，尝试 %d 条，ACK %d 条，数据库 %d 条" %
          (2 * count, attempts, attempts - len(errors), sum(actual.values())))
    print("缺失 %d 条，多余或重复 %d 条，耗时 %.3f 秒" %
          (sum(missing.values()), sum(extra.values()), elapsed))
    for item in errors[:2]:
        print("发送失败", item)
    for label, rows in (("缺失示例", missing), ("多余示例", extra)):
        if rows:
            print(label, next(iter(rows)))
    return attempts == 2 * count and not errors and actual == expected


def wait_for_table(proc, db):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            raise RuntimeError("测试服务启动失败，退出码 %d" % proc.returncode)
        if db.exists():
            try:
                with closing(sqlite3.connect(db.as_uri() + "?mode=ro",
                                             uri=True, timeout=0.2)) as conn:
                    conn.execute("SELECT 1 FROM temperature_records LIMIT 0")
                return
            except sqlite3.OperationalError:
                pass
        time.sleep(0.03)
    raise RuntimeError("测试服务建表超时")


def fd_count(pid):
    try:
        return len(list(Path("/proc/%d/fd" % pid).iterdir()))
    except OSError:
        return None


def run(directory, count):
    build(directory)
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        address = probe.getsockname()
    db = directory / "temperature.db"
    proc = subprocess.Popen(["./server", "-p", str(address[1])], cwd=directory,
                            stdout=subprocess.DEVNULL)
    try:
        wait_for_table(proc, db)
        print("测试地址 %s:%d，每台设备 %d 条" % (*address, count))
        before = fd_count(proc.pid)
        ok = load_test(address, db, count)
        time.sleep(0.1)
        after = fd_count(proc.pid)
        print("空闲时 FD 数量（前/后） %s / %s" % (before, after))
        if proc.poll() is not None:
            raise RuntimeError("测试服务异常退出")
        if before is not None and after is not None and after > before:
            print("警告：文件描述符数量增加，请进一步检查")
        return ok
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--count", type=int, default=100, help="每台设备的上报数")
    args = parser.parse_args()
    if not 1 <= args.count <= 1000:
        parser.error("--count 应在 1 到 1000 之间")
    try:
        with tempfile.TemporaryDirectory(prefix="test-tlv-", dir=str(Path.cwd())) as d:
            ok = run(Path(d), args.count)
    except (OSError, RuntimeError, sqlite3.Error, subprocess.CalledProcessError) as e:
        print("测试未完成", e, file=sys.stderr)
        return 1
    print("TLV 上报与入库核对", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
