@echo off
rem Heartbeat review: opens the workbench with the "Heartbeat review" list (review\heartbeat-review.csv).
cd /d "%~dp0.."
start "" "build\bin\Release\hmw-workbench.exe"
