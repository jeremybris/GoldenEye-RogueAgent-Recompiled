@echo off
rem Builds the SDK's symbol scanner and writes config\game.toml (first set-up only: it replaces that file)
setlocal
call "%~dp0env.bat" || exit /b 1
cd /d "%~dp0.."
cmake --preset release || exit /b 1
cmake --build out\build\release --target xbe_symbols xbe_recomp || exit /b 1
if not exist config mkdir config
out\build\release\xbe_symbols.exe assets\default.xbe sdk\xdk --library GoldenEyeRA.dll --out config\game.toml
