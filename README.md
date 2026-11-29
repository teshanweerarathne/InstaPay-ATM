# InstaPay-ATM

A prototype ATM that authenticates a withdrawal with **two factors: fingerprint + face recognition**. An ESP32 handles the fingerprint scanner and LCD, a Windows computer runs webcam face matching through **AWS Rekognition**, and **Firebase** coordinates the two.

## How prototype works

1. The LCD shows `PLACE FINGER`.
1. The customer places a registered finger on the DY50 scanner.
1. The ESP32 checks Firebase for an active withdrawal. If none exists, the LCD shows `NO ACTIVE WITHDRAWAL`.
1. If one exists, the LCD shows `LOOK AT CAMERA` and Firebase is set to `FACE_REQUIRED`.
1. The face recognition program sees `FACE_REQUIRED` and opens the webcam.
1. A photo is captured automatically once one face stays steady.
1. AWS Rekognition compares the live face with the registered photo for that user.
1. On a match, the backend completes the transaction and the LCD shows `WITHDRAWAL SUCCESSFUL`.

## Project structure

```
InstaPay-ATM/
├── Arduino/                    # ESP32 firmware (fingerprint_code.ino, secrets.h)
├── FaceRecognition/            # Webcam + AWS face matching, registered_users/
├── README_ATM_COMPUTER.txt     # Original setup notes for the ATM computer
├── SETUP_ATM.bat               # First-time Python and face recognition setup
├── START_FACE_RECOGNITION.bat  # Starts the face recognition listener
├── TEST_FACE_CAMERA_AWS.bat    # Tests webcam + AWS only
└── .gitignore
```

This computer does **not** run `DemoBankServer` or `InstaPrintBackend`. Those are separate services that share the same Firebase project.

## Hardware

* ESP32 Dev Module (ESP-WROOM-32)
* DY50 fingerprint scanner
* ST7920 128x64 LCD
* Webcam on the ATM computer
* USB data cable for the ESP32 (plus a CP210x or CH340 driver if Windows shows no COM port)

### Wiring

|Part|Pin|ESP32|
|---|---|---|
|DY50|TX|GPIO16|
|DY50|RX|GPIO17|
|DY50|GND|GND|
|LCD|E|GPIO18|
|LCD|R/W|GPIO23|
|LCD|RS|GPIO5|
|LCD|RST|GPIO4|
|LCD|PSB|GND|
|LCD|GND|common GND|

Power the DY50 and the LCD according to the voltage marked on your modules, and share a common ground between the ESP32, scanner and display.

## Requirements

* Windows 10/11, 64-bit
* Python 3.10 or 3.11, 64-bit (add to PATH)
* Arduino IDE 2.x
* AWS CLI v2
* Working webcam and internet connection
* Recommended: 4 GB RAM and 2 GB free storage

## Setup

### 1. Face recognition (ATM computer)

1. Clone or extract the project.
1. Double-click `SETUP_ATM.bat`.
1. Run `aws configure` and enter your access key, secret key and region (`ap-southeast-1`).
1. Copy `firebase-key.json` into `FaceRecognition\firebase-key.json`.
1. Add registered photos to `FaceRecognition\registered_users\`, where the fingerprint ID matches the face ID:
   * fingerprint 1 / face ID `001` → `user_001.jpg`
   * fingerprint 2 / face ID `002` → `user_002.jpg`
1. To test only the webcam and AWS, run `TEST_FACE_CAMERA_AWS.bat` and enter `001` when asked.

The AWS IAM user must be allowed to call `rekognition:CompareFaces`.

### 2. ESP32 firmware

1. In Arduino IDE, install the **ESP32** board package.
1. Install these libraries: **Adafruit Fingerprint Sensor Library**, **FirebaseClient** (by Mobizt), **U8g2**.
1. Open `Arduino/secrets.h` and replace every `YOUR_...` placeholder with:
   * Wi-Fi name and password (the network must provide 2.4 GHz)
   * Firebase Web API key and Realtime Database URL
   * ATM Firebase Authentication email and password
1. Open `Arduino/fingerprint_code.ino`, select **ESP32 Dev Module** and the correct COM port, then upload. Hold **BOOT** during connection if your board needs it.
1. Open Serial Monitor at **115200** baud for debugging.

## Running the ATM

1. Power the ESP32, DY50 and LCD.
1. Make sure the ATM computer is online.
1. Double-click `START_FACE_RECOGNITION.bat` and keep the window open.

Notes:

* The ATM computer and the backend computer can be on different Wi-Fi networks, as long as both use the same Firebase project and ATM ID `ATM0001`.
* Run only one face listener for `ATM0001` at a time.

## Security

* Never publish `firebase-key.json`.
* Never put AWS access keys in Python source files.
* Never commit `Arduino/secrets.h` after entering real credentials.

## Authors

* [teshanweerarathne](https://github.com/teshanweerarathne) (original repository)
* [kavinduMG](https://github.com/kavinduMG)
* [JanupaFernando]
* [SathsaraVihanga]
* [SeniruGunathilake]
* [DhanushaNethmal]
* [AshanDulanjana]
* [SanchenJayanidu]
* [Omidu]
