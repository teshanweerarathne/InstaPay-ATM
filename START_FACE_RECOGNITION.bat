@echo off
cd /d "%~dp0"

if not exist "%~dp0FaceRecognition\firebase-key.json" (
  echo ERROR: firebase-key.json is missing.
  echo Put it inside the FaceRecognition folder and run this file again.
  pause
  exit /b 1
)

dir /b "%~dp0FaceRecognition\registered_users\user_*.jpg" >nul 2>nul
if errorlevel 1 (
  echo ERROR: No registered user photo was found.
  echo Put user_001.jpg inside FaceRecognition\registered_users.
  pause
  exit /b 1
)

call "%~dp0FaceRecognition\start_face.bat"
