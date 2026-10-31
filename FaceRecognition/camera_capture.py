"""Automatic webcam capture used by both face-verification engines."""

from __future__ import annotations

import os
import time

import cv2


class FaceCaptureError(RuntimeError):
    pass


def capture_face_jpeg(window_title: str = "InstaPrint Face Verification") -> bytes:
    """Open the webcam and capture automatically after a stable face is seen."""

    camera_index = int(os.getenv("FACE_CAMERA_INDEX", "0"))
    timeout_seconds = float(os.getenv("FACE_CAPTURE_TIMEOUT_SECONDS", "25"))
    stable_frames_required = int(os.getenv("FACE_STABLE_FRAMES", "18"))

    camera = cv2.VideoCapture(camera_index, cv2.CAP_DSHOW)
    if not camera.isOpened():
        camera.release()
        camera = cv2.VideoCapture(camera_index)
    if not camera.isOpened():
        raise FaceCaptureError("The webcam could not be opened.")

    cascade = cv2.CascadeClassifier(
        cv2.data.haarcascades + "haarcascade_frontalface_default.xml"
    )
    if cascade.empty():
        camera.release()
        raise FaceCaptureError("OpenCV face detector could not be loaded.")

    print("Camera opened automatically. Look directly at the webcam.")
    print("The photo will be captured automatically. Press Q only to cancel.")

    started_at = time.monotonic()
    stable_frames = 0
    captured_frame = None

    try:
        while time.monotonic() - started_at < timeout_seconds:
            ok, frame = camera.read()
            if not ok:
                continue

            gray = cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY)
            faces = cascade.detectMultiScale(
                gray,
                scaleFactor=1.12,
                minNeighbors=6,
                minSize=(110, 110),
            )

            if len(faces) == 1:
                stable_frames += 1
                x, y, width, height = faces[0]
                cv2.rectangle(
                    frame,
                    (x, y),
                    (x + width, y + height),
                    (0, 255, 0),
                    2,
                )
                remaining = max(stable_frames_required - stable_frames, 0)
                text = "Hold still - scanning"
                if remaining <= 6:
                    text = "Capturing..."
            else:
                stable_frames = 0
                text = (
                    "Only one face must be visible"
                    if len(faces) > 1
                    else "Position your face inside the camera"
                )

            cv2.putText(
                frame,
                text,
                (16, 34),
                cv2.FONT_HERSHEY_SIMPLEX,
                0.68,
                (0, 255, 0),
                2,
            )
            cv2.imshow(window_title, frame)

            if stable_frames >= stable_frames_required:
                captured_frame = frame.copy()
                cv2.waitKey(250)
                break

            key = cv2.waitKey(1) & 0xFF
            if key in (ord("q"), ord("Q"), 27):
                raise FaceCaptureError("Face scan cancelled by the operator.")
    finally:
        camera.release()
        cv2.destroyAllWindows()

    if captured_frame is None:
        raise FaceCaptureError("No clear face was detected before the timeout.")

    ok, encoded = cv2.imencode(".jpg", captured_frame)
    if not ok:
        raise FaceCaptureError("The captured frame could not be encoded.")
    return encoded.tobytes()
