# MockStreamSource

独立的本地码流模拟源项目，用于联调，不和现有 Qt 工具工程混在一起。

## 能力

- `RTSP` 本地服务端模拟源
- `PS(TCP)` 本地服务端模拟源
- 自动生成测试卡视频和测试音频
- 不依赖当前主项目编译产物

## 目录

- `mock_stream_source.py`：主脚本
- `start_rtsp.cmd`：启动 RTSP 模拟源
- `start_ps_tcp.cmd`：启动 PS(TCP) 模拟源
- `start_all.cmd`：一键启动 RTSP + PS + 状态面板
- `start_all_file_loop.cmd`：指定本地视频文件并循环推流
- `stop_all.cmd`：一键停止全部窗口
- `status_panel.cmd`：同时查看 RTSP + PS 状态
- `status_panel.py`：状态面板脚本
- `pyproject.toml`：独立项目定义

## 环境要求

1. Python 3.10+
2. `ffmpeg`

当前脚本会按以下顺序查找 `ffmpeg`：

1. 命令行 `--ffmpeg`
2. 环境变量 `FFMPEG_PATH`
3. `MockStreamSource\tools\ffmpeg\bin\ffmpeg.exe`
4. 系统 `PATH`

## 快速开始

### 1. 启动 RTSP 模拟源

```bat
cd MockStreamSource
start_rtsp.cmd
```

默认输出：

- 地址：`rtsp://127.0.0.1:8554/live/test`
- 编码：`H.264 + AAC`

### 2. 启动 PS(TCP) 模拟源

```bat
cd MockStreamSource
start_ps_tcp.cmd
```

默认输出：

- 地址：`tcp://127.0.0.1:9700`
- 封装：`MPEG-PS`
- 编码：`MPEG-2 Video + MP2`

### 3. 一键启动全部模拟源

```bat
cd MockStreamSource
start_all.cmd
```

会同时打开：

- `RTSP` 模拟源窗口
- `PS(TCP)` 模拟源窗口
- `状态面板` 窗口

### 4. 一键停止全部模拟源

```bat
cd MockStreamSource
stop_all.cmd
```

### 5. 固定视频文件循环推流

```bat
cd MockStreamSource
start_all_file_loop.cmd D:\video\demo.mp4
```

也可以单独启动：

```bat
start_rtsp.cmd --input-file D:\video\demo.mp4 --loop-input
start_ps_tcp.cmd --input-file D:\video\demo.mp4 --loop-input
```

## 自定义参数

### RTSP

```bat
python mock_stream_source.py rtsp --port 8554 --path live/test --width 1920 --height 1080 --fps 25 --video-bitrate-kbps 4096
```

### RTSP 固定文件循环

```bat
python mock_stream_source.py rtsp --input-file D:\video\demo.mp4 --loop-input
```

### PS(TCP)

```bat
python mock_stream_source.py ps-tcp --port 9700 --width 1280 --height 720 --fps 25 --video-bitrate-kbps 2048
```

### PS(TCP) 固定文件循环

```bat
python mock_stream_source.py ps-tcp --input-file D:\video\demo.mp4 --loop-input
```

### 只打印命令

```bat
python mock_stream_source.py rtsp --dry-run
python mock_stream_source.py ps-tcp --dry-run
```

## 联调说明

### RTSP

适合：

- RTSP 拉流联调
- 本地播放器接入验证
- NVR / 平台 / SDK RTSP 接入验证

### PS(TCP)

适合：

- 需要 TCP 上承载 `PS` 封装的联调场景
- 平台侧自定义取流/转封装验证

## 备注

- `RTSP` 模式使用 `ffmpeg` 自带测试图和音频直接起本地服务。
- 提供了 `start_all.cmd` / `stop_all.cmd` 做一键启动和停止。
- 提供了 `status_panel.cmd` 同时查看 `RTSP + PS` 状态。
- 支持 `--input-file` + `--loop-input` 使用固定媒体文件循环推流。
- `PS(TCP)` 模式为了兼容 `MPEG-PS`，默认使用 `MPEG-2 Video + MP2`。
- 如果后续需要 `PS(UDP)`、`RTP/PS`、`GB28181` 风格推流，可在这个独立项目里继续扩展。
