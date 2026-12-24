@rem SPDX-License-Identifier: GPL-2.0-only
@rem Copyright (C) 2026 M. Gabriel Castiglia
@echo off
rem build.bat - a bridge from Eclipse to WSL. Only ASCII characters in this file.
setlocal
set TARGET_HOST=192.0.2.10
rem WSLENV: list of the Windows variables that are passed on to WSL
if defined WSLENV (set WSLENV=%WSLENV%:TARGET_HOST) else (set WSLENV=TARGET_HOST)
wsl -d <WSL_DISTRO> -u root ./14_build_and_deploy.sh %*
exit /b %ERRORLEVEL%
