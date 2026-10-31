@echo off
cd /d "%~dp0FaceRecognition"

echo This test opens the webcam and compares the live face using AWS.
echo Enter face ID 001 when requested to use registered_users\user_001.jpg.
echo.
py face_auth.py
pause
