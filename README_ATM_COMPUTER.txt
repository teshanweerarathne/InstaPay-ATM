INSTAPRINT ATM COMPUTER
======================

THIS COMPUTER HAS:
1. Webcam and AWS face recognition
2. ESP32 with DY50 fingerprint scanner
3. ST7920 LCD display
4. Arduino IDE for uploading and debugging the ESP32

It does NOT run DemoBankServer or InstaPrintBackend.

COMPUTER REQUIREMENTS
---------------------
- Windows 10 or Windows 11, 64-bit
- Python 3.10 or 3.11, 64-bit
- Arduino IDE 2.x
- AWS CLI v2
- Working webcam
- Internet connection
- USB data cable for the ESP32
- ESP32 USB driver if Windows does not show a COM port (usually CP210x or CH340)
- Recommended: at least 4 GB RAM and 2 GB free storage

HARDWARE
--------
- ESP32 Dev Module / ESP-WROOM-32
- DY50 fingerprint scanner
- ST7920 128x64 LCD
- Common ground between the ESP32, fingerprint scanner and display

FIRST-TIME PYTHON AND FACE SETUP
--------------------------------
1. Extract this ZIP completely.
2. Install Python and select "Add Python to PATH".
3. Install AWS CLI v2.
4. Double-click SETUP_ATM.bat.
5. Open CMD and run:
       aws configure
6. Enter the AWS Access Key, Secret Key and region:
       ap-southeast-1
7. Copy firebase-key.json into:
       FaceRecognition\firebase-key.json
8. Put registered photos into FaceRecognition\registered_users:
       fingerprint 1 / face ID 001 -> user_001.jpg
       fingerprint 2 / face ID 002 -> user_002.jpg
9. To test only the webcam and AWS, double-click TEST_FACE_CAMERA_AWS.bat and
   enter 001 when requested.

AWS PERMISSION REQUIRED
-----------------------
The AWS IAM user used on this computer must be allowed to call:
    rekognition:CompareFaces

ARDUINO IDE SETUP
-----------------
1. Install the ESP32 board package.
2. Install these Arduino libraries:
       Adafruit Fingerprint Sensor Library
       FirebaseClient by Mobizt
       U8g2
3. Open Arduino\secrets.h and replace every YOUR_... placeholder with:
       Wi-Fi name
       Wi-Fi password
       Firebase Web API key
       Firebase Realtime Database URL
       ATM Firebase Authentication email
       ATM Firebase Authentication password
4. The Wi-Fi used by the ESP32 must provide 2.4 GHz access.
5. Open Arduino\fingerprint_code.ino.
6. Select board: ESP32 Dev Module.
7. Select the correct COM port.
8. Upload the firmware. Hold BOOT during connection if your board requires it.
9. Open Serial Monitor at 115200 baud for debugging.

DY50 WIRING
-----------
DY50 TX  -> ESP32 GPIO16
DY50 RX  -> ESP32 GPIO17
DY50 GND -> ESP32 GND
Connect scanner power according to the voltage marked on your DY50 module.

LCD SIGNAL WIRING
-----------------
LCD E   -> ESP32 GPIO18
LCD R/W -> ESP32 GPIO23
LCD RS  -> ESP32 GPIO5
LCD RST -> ESP32 GPIO4
LCD PSB -> GND
LCD GND -> common GND
Connect LCD power according to your module specification.

STARTING THE ATM EACH TIME
--------------------------
1. Power the ESP32, DY50 and LCD.
2. Connect this computer to the internet.
3. Double-click START_FACE_RECOGNITION.bat.
4. Keep the face-recognition command window open.
5. Arduino IDE and Serial Monitor are optional after the firmware is uploaded.

EXPECTED OPERATION
------------------
1. LCD displays PLACE FINGER.
2. The customer places a registered finger on the DY50.
3. ESP32 checks Firebase for an active withdrawal.
4. If none exists, LCD displays NO ACTIVE WITHDRAWAL.
5. If one exists, LCD displays LOOK AT CAMERA.
6. The face program sees FACE_REQUIRED in Firebase and opens the webcam.
7. The photo is captured automatically after one face stays steady.
8. AWS compares the live face with the correct registered image.
9. If it matches, the backend completes the transaction.
10. LCD displays WITHDRAWAL SUCCESSFUL.

CONNECTION NOTES
----------------
- This computer does not need the backend computer's local IP address.
- Both computers can use different Wi-Fi networks.
- Both must use the same Firebase project and ATM ID ATM0001.
- Do not run more than one face listener for ATM0001 during the demo.

SECURITY
--------
- Never send or upload firebase-key.json publicly.
- Never place AWS access keys inside Python source files.
- Never publish Arduino\secrets.h after entering real credentials.
