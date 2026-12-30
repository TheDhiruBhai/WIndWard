@echo off
rem Starts Windward with DirectX 12 instead of Vulkan. For PCs where the normal start fails.
start "" "%~dp0Builder.exe" -d3d12 %*
