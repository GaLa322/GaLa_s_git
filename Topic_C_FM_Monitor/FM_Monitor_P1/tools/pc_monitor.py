#!/usr/bin/env python3
"""FM_Monitor P7 PC 监测端（仅 Python 标准库）。

用法：
    python pc_monitor.py --port 5000

电脑和 ESP-01S 必须接入同一个 2.4 GHz 局域网。串口/命令行输入：
    status       -> 发送 {"cmd":"status"}
    scan         -> 发送 {"cmd":"scan"}（先收 ack，约 30 s 后收 scan）
    reboot       -> 发送 {"cmd":"reboot"}
    其它文本     -> 原样追加换行发送（可直接输入 JSON）

设备上行均为“一行一个 JSON”（NDJSON）；本工具把收到的每行原样打印并加 [device] 前缀。
按 Ctrl+C 退出并释放端口。防火墙首次询问时允许专用网络。
"""

import argparse
import json
import socket
import sys
import threading
import time


class Monitor:
    def __init__(self, host: str, port: int) -> None:
        self.host = host
        self.port = port
        self.server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.server.bind((host, port))
        self.server.listen(1)
        self.server.settimeout(0.5)
        self.client = None
        self.client_lock = threading.Lock()
        self.stop_event = threading.Event()
        self._log(f"listening on {host}:{port}（等待 ESP-01S TCP 连接）")

    @staticmethod
    def _log(message: str) -> None:
        # flush：保证 Windows 重定向/管道时也能实时看到输出
        print(message, flush=True)

    def serve(self) -> None:
        while not self.stop_event.is_set():
            try:
                conn, addr = self.server.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            conn.settimeout(0.5)
            with self.client_lock:
                self.client = conn
            self._log(f"[tcp] connected from {addr[0]}:{addr[1]}")
            self._handle_client(conn)
            with self.client_lock:
                if self.client is conn:
                    self.client = None
            try:
                conn.close()
            except OSError:
                pass
            self._log("[tcp] disconnected; waiting for ESP-01S to reconnect")

    def _handle_client(self, conn: socket.socket) -> None:
        pending = b""
        while not self.stop_event.is_set():
            try:
                data = conn.recv(4096)
            except socket.timeout:
                continue
            except OSError:
                break
            if not data:
                break
            pending += data
            while b"\n" in pending:
                raw_line, pending = pending.split(b"\n", 1)
                line = raw_line.decode("utf-8", errors="replace").strip()
                if not line:
                    continue
                if line.startswith("[") or line.startswith("busy"):
                    # ESP-01S 的 AT 应答不属于 JSON，原样显示，便于发现模块状态
                    self._log(f"[esp-at] {line}")
                    continue
                self._log(f"[device] {line}")
                try:
                    obj = json.loads(line)
                    if isinstance(obj, dict):
                        kind = obj.get("type", "?")
                        if kind == "scan":
                            peaks = obj.get("peaks", [])
                            self._log(f"[summary] scan: points={obj.get('points')} peaks={len(peaks)}")
                        elif kind == "error":
                            self._log(f"[summary] error: {obj.get('message')}")
                except (ValueError, TypeError):
                    pass
        if pending.strip():
            self._log("[device] " + pending.decode("utf-8", errors="replace").strip())
        self._log("[tcp] connection closed by peer")

    def send_text(self, text: str) -> None:
        text = text.strip()
        if not text:
            return
        if text.startswith("{"):
            payload = text
        elif text in ("status", "scan", "reboot"):
            payload = json.dumps({"cmd": text}, separators=(",", ":"))
        else:
            payload = text.replace("\\n", "\n")
        with self.client_lock:
            conn = self.client
            if conn is None:
                self._log("[cmd] ESP is not connected; nothing sent")
                return
            try:
                conn.sendall((payload + "\n").encode("utf-8"))
                self._log(f"[sent] {payload}")
            except OSError as exc:
                self._log(f"[cmd] send failed: {exc}")

    def close(self) -> None:
        self.stop_event.set()
        with self.client_lock:
            if self.client is not None:
                try:
                    self.client.close()
                except OSError:
                    pass
                self.client = None
        try:
            self.server.close()
        except OSError:
            pass


def main() -> int:
    parser = argparse.ArgumentParser(description="FM_Monitor P7 TCP 监测端")
    parser.add_argument("--host", default="0.0.0.0", help="监听地址（默认所有网卡）")
    parser.add_argument("--port", type=int, default=5000, help="TCP 端口（默认 5000）")
    parser.add_argument("--no-stdin", action="store_true", help="不读取键盘命令，只接收设备数据")
    args = parser.parse_args()

    # Windows 终端/重定向使用 UTF-8，避免中文乱码
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
        sys.stdin.reconfigure(encoding="utf-8", errors="replace")
    except (AttributeError, ValueError):
        pass

    try:
        monitor = Monitor(args.host, args.port)
    except OSError as exc:
        print(f"cannot listen on {args.host}:{args.port}: {exc}", file=sys.stderr)
        return 1

    worker = threading.Thread(target=monitor.serve, name="tcp-server", daemon=True)
    worker.start()
    try:
        if args.no_stdin:
            while not monitor.stop_event.is_set():
                time.sleep(1)
        else:
            for raw in sys.stdin:
                monitor.send_text(raw)
    except KeyboardInterrupt:
        pass
    finally:
        monitor.close()
        print("stopped", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
