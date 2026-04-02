from __future__ import annotations

import argparse
import os
import socket
import subprocess
import time

DEFAULT_RTSP_PATH = "live/test"
DEFAULT_RTSP_PORT = 8554
DEFAULT_PS_TCP_PORT = 9700


def is_port_open(port: int) -> bool:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.settimeout(0.3)
        return sock.connect_ex(("127.0.0.1", port)) == 0


def count_processes(image_name: str) -> int:
    result = subprocess.run(
        ["tasklist", "/FI", f"IMAGENAME eq {image_name}", "/FO", "CSV", "/NH"],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="ignore",
        check=False,
    )
    lines = [line.strip() for line in result.stdout.splitlines() if line.strip()]
    return sum(1 for line in lines if not line.startswith("INFO:"))


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Mock stream status panel")
    parser.add_argument("--rtsp-port", type=int, default=DEFAULT_RTSP_PORT)
    parser.add_argument("--rtsp-path", default=DEFAULT_RTSP_PATH)
    parser.add_argument("--ps-port", type=int, default=DEFAULT_PS_TCP_PORT)
    parser.add_argument("--refresh-seconds", type=float, default=1.0)
    parser.add_argument("--once", action="store_true")
    return parser


def clear_screen() -> None:
    os.system("cls")


def render(args: argparse.Namespace) -> None:
    rtsp_path = args.rtsp_path.strip("/") or DEFAULT_RTSP_PATH
    rtsp_url = f"rtsp://127.0.0.1:{args.rtsp_port}/{rtsp_path}"
    ps_url = f"tcp://127.0.0.1:{args.ps_port}"

    clear_screen()
    print("Mock Stream Status Panel")
    print("=" * 64)
    print(time.strftime("Updated: %Y-%m-%d %H:%M:%S"))
    print()
    print("[RTSP]")
    print(f"  URL      : {rtsp_url}")
    print(f"  Port     : {'OPEN' if is_port_open(args.rtsp_port) else 'CLOSED'}")
    print()
    print("[PS(TCP)]")
    print(f"  URL      : {ps_url}")
    print(f"  Port     : {'OPEN' if is_port_open(args.ps_port) else 'CLOSED'}")
    print()
    print("[Processes]")
    print(f"  ffmpeg   : {count_processes('ffmpeg.exe')}")
    print(f"  python   : {count_processes('python.exe') + count_processes('python3.12.exe')}")
    print(f"  mediamtx : {count_processes('mediamtx.exe')}")
    print()
    print("Press Ctrl+C to close.")


def main() -> int:
    args = build_parser().parse_args()
    if args.once:
        render(args)
        return 0

    try:
        while True:
            render(args)
            time.sleep(max(0.2, args.refresh_seconds))
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    raise SystemExit(main())
