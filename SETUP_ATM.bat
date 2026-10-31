@echo off
setlocal
cd /d "%~dp0"

echo ========================================
echo InstaPrint ATM computer setup
echo ========================================

where py >nul 2>nul
if errorlevel 1 (
  echo ERROR: Python was not found.
  echo Install Python 3.10 or 3.11 from python.org and enable Add Python to PATH.
  pause
  exit /b 1
)

py --version

echo.
echo Installing face-recognition packages...
py -m pip install -r "%~dp0FaceRecognition\requirements.txt"
if errorlevel 1 goto :failed

echo.
echo Checking Python modules...
py -c "import boto3, cv2, firebase_admin, dotenv; print('Face-recognition Python packages are ready.')"
if errorlevel 1 goto :failed

echo.
echo PYTHON SETUP COMPLETED SUCCESSFULLY.
echo Read README_ATM_COMPUTER.txt for Firebase, AWS and Arduino setup.
pause
exit /b 0

:failed
echo.
echo SETUP FAILED. Read the error shown above.
pause
exit /b 1
