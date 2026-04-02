@echo off
@echo off
setlocal
python "%~dp0mock_stream_source.py" ps-tcp %*
