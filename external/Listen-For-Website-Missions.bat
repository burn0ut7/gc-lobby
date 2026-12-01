@echo off
setlocal
title GC Lobby website mission listener
py -3.12 "%~dp0source\mission-launcher\server_worker.py" --gc-lobby
if errorlevel 1 pause
