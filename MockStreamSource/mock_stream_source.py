# -*- coding: utf-8 -*-
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Sequence

PROJECT_DIR = Path(__file__).resolve().parent
DEFAULT_RTSP_PATH = "live/test"
DEFAULT_RTSP_PORT = 8554
DEFAULT_PS_TCP_PORT = 9700


def resolve_ffmpeg(explicit_path: str | None) -> str:
    candidates: list[Path] = []
    if explicit_path:
        candidates.append(Path(explicit_path).expanduser())

    env_path = os.environ.get("FFMPEG_PATH")
    if env_path:
        candidates.append(Path(env_path).expanduser())

    candidates.extend([
        PROJECT_DIR / "tools" / "ffmpeg" / "bin" / "ffmpeg.exe",
        PROJECT_DIR.parent / "tools" / "ffmpeg" / "bin" / "ffmpeg.exe",
    ])

    for candidate in candidates:
        if candidate.is_file():
            return str(candidate)

    ffmpeg_in_path = shutil.which("ffmpeg")
    if ffmpeg_in_path:
        return ffmpeg_in_path

    raise FileNotFoundError(
        "ffmpeg not found. Install ffmpeg and add it to PATH, set FFMPEG_PATH, or place ffmpeg.exe under "
        f"{PROJECT_DIR / 'tools' / 'ffmpeg' / 'bin'}")


def build_generated_input_args(width: int, height: int, fps: int, audio_rate: int) -> list[str]:
    return [
        "-hide_banner",
        "-loglevel",
        "info",
        "-re",
        "-f",
        "lavfi",
        "-i",
        f"testsrc2=size={width}x{height}:rate={fps}",
        "-re",
        "-f",
        "lavfi",
        "-i",
        f"sine=frequency=1000:sample_rate={audio_rate}",
        "-map",
        "0:v:0",
        "-map",
        "1:a:0",
    ]


def build_file_input_args(input_file: Path, loop_input: bool) -> list[str]:
    args = [
        "-hide_banner",
        "-loglevel",
        "info",
    ]
    if loop_input:
        args.extend(["-stream_loop", "-1"])

    args.extend([
        "-re",
        "-i",
        str(input_file),
        "-map",
        "0:v:0",
        "-map",
        "0:a:0?",
    ])
    return args


def build_input_args(args: argparse.Namespace, audio_rate: int) -> list[str]:
    if args.input_file:
        return build_file_input_args(Path(args.input_file), args.loop_input)
    return build_generated_input_args(args.width, args.height, args.fps, audio_rate)


def build_rtsp_args(args: argparse.Namespace) -> list[str]:
    rtsp_path = args.path.strip("/") or DEFAULT_RTSP_PATH
    listen_url = f"rtsp://0.0.0.0:{args.port}/{rtsp_path}"
    return build_input_args(args, 8000) + [
        "-pix_fmt",
        "yuv420p",
        "-c:v",
        "libx264",
        "-preset",
        "ultrafast",
        "-tune",
        "zerolatency",
        "-profile:v",
        "baseline",
        "-level",
        "3.1",
        "-g",
        str(args.fps),
        "-keyint_min",
        str(args.fps),
        "-sc_threshold",
        "0",
        "-x264-params",
        "repeat-headers=1",
        "-b:v",
        f"{args.video_bitrate_kbps}k",
        "-maxrate",
        f"{args.video_bitrate_kbps}k",
        "-bufsize",
        f"{args.video_bitrate_kbps * 2}k",
        "-c:a",
        "aac",
        "-ac",
        "1",
        "-ar",
        "8000",
        "-b:a",
        "64k",
        "-f",
        "rtsp",
        "-rtsp_transport",
        "tcp",
        "-listen",
        "1",
        listen_url,
    ]


def build_ps_tcp_args(args: argparse.Namespace) -> list[str]:
    listen_url = f"tcp://0.0.0.0:{args.port}?listen=1"
    return build_input_args(args, 48000) + [
        "-pix_fmt",
        "yuv420p",
        "-c:v",
        "mpeg2video",
        "-g",
        str(args.fps),
        "-bf",
        "0",
        "-b:v",
        f"{args.video_bitrate_kbps}k",
        "-maxrate",
        f"{args.video_bitrate_kbps}k",
        "-bufsize",
        f"{args.video_bitrate_kbps}k",
        "-c:a",
        "mp2",
        "-ac",
        "2",
        "-ar",
        "48000",
        "-b:a",
        "128k",
        "-f",
        "mpeg",
        listen_url,
    ]


def format_command(command: Sequence[str]) -> str:
    return subprocess.list2cmdline(list(command))


def describe_source(args: argparse.Namespace) -> str:
    if args.input_file:
        source = Path(args.input_file)
        suffix = " (loop)" if args.loop_input else ""
        return f"File: {source}{suffix}"
    return "Generated: testsrc2 + sine"


def print_launch_summary(args: argparse.Namespace) -> None:
    if args.mode == "rtsp":
        path = args.path.strip("/") or DEFAULT_RTSP_PATH
        print(f"\nRTSP mock source is ready.")
        print(f"Client URL: rtsp://127.0.0.1:{args.port}/{path}")
        print("Codec: H.264 + AAC")
        print(f"Source: {describe_source(args)}")
        return

    print("\nPS(TCP) mock source is ready.")
    print(f"Client URL: tcp://127.0.0.1:{args.port}")
    print("Container: MPEG-PS")
    print("Codec: MPEG-2 Video + MP2")
    print(f"Source: {describe_source(args)}")


def run_ffmpeg(ffmpeg: str, ffmpeg_args: Sequence[str], dry_run: bool) -> int:
    command = [ffmpeg, *ffmpeg_args]
    print("\nCommand:")
    print(format_command(command))

    if dry_run:
        return 0

    process = subprocess.Popen(command)
    try:
        return process.wait()
    except KeyboardInterrupt:
        print("\nStopping mock source...")
        process.terminate()
        try:
            return process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            return process.wait()


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Local RTSP / PS mock stream source")
    parser.add_argument("mode", choices=["rtsp", "ps-tcp"], help="output mode")
    parser.add_argument("--ffmpeg", help="path to ffmpeg.exe")
    parser.add_argument("--input-file", help="local media file to stream instead of generated source")
    parser.add_argument("--loop-input", action="store_true", help="loop the input file forever")
    parser.add_argument("--width", type=int, default=1280, help="video width, default 1280")
    parser.add_argument("--height", type=int, default=720, help="video height, default 720")
    parser.add_argument("--fps", type=int, default=25, help="frame rate, default 25")
    parser.add_argument("--video-bitrate-kbps", type=int, default=2048, help="video bitrate in kbps, default 2048")
    parser.add_argument("--dry-run", action="store_true", help="print ffmpeg command only")
    parser.add_argument("--port", type=int, help="listen port")
    parser.add_argument("--path", default=DEFAULT_RTSP_PATH, help="RTSP path, default live/test")
    return parser


def normalize_defaults(args: argparse.Namespace) -> None:
    if args.port is None:
        args.port = DEFAULT_RTSP_PORT if args.mode == "rtsp" else DEFAULT_PS_TCP_PORT


def validate_args(args: argparse.Namespace) -> None:
    if not args.input_file:
        return

    input_path = Path(args.input_file).expanduser()
    if not input_path.is_file():
        raise FileNotFoundError(f"input file not found: {input_path}")

    args.input_file = str(input_path)


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()
    normalize_defaults(args)

    try:
        validate_args(args)
    except FileNotFoundError as exc:
        print(str(exc), file=sys.stderr)
        return 2

    try:
        ffmpeg = resolve_ffmpeg(args.ffmpeg)
    except FileNotFoundError as exc:
        if not args.dry_run:
            print(str(exc), file=sys.stderr)
            return 2
        ffmpeg = args.ffmpeg or os.environ.get("FFMPEG_PATH") or "ffmpeg"

    ffmpeg_args = build_rtsp_args(args) if args.mode == "rtsp" else build_ps_tcp_args(args)
    print_launch_summary(args)
    return run_ffmpeg(ffmpeg, ffmpeg_args, args.dry_run)


if __name__ == "__main__":
    raise SystemExit(main())
