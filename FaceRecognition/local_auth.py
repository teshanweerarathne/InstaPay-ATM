"""Offline DeepFace fallback for the InstaPrint ATM face demo."""

from __future__ import annotations

import os
import tempfile
from pathlib import Path
from typing import Optional

from camera_capture import FaceCaptureError, capture_face_jpeg


class LocalFaceError(RuntimeError):
    """Raised when local verification cannot be completed."""


class LocalFaceVerification:
    def __init__(self, registered_folder: str = "registered_users") -> None:
        self.base_dir = Path(__file__).resolve().parent
        self.registered_folder = self.base_dir / registered_folder
        self.last_distance: Optional[float] = None

    @staticmethod
    def _normalise_face_id(face_id: object) -> str:
        value = str(face_id).strip()
        if not value:
            raise LocalFaceError("The face ID is empty.")
        return f"{int(value):03d}" if value.isdigit() else value

    def _reference_photo(self, face_id: object) -> Path:
        normalised = self._normalise_face_id(face_id)
        candidates = [
            self.registered_folder / f"user_{normalised}.jpg",
            self.registered_folder / f"User_{normalised}.jpg",
            self.base_dir / f"user_{normalised}.jpg",
            self.base_dir / f"User_{normalised}.jpg",
        ]

        for candidate in candidates:
            if candidate.is_file():
                return candidate

        expected = self.registered_folder / f"user_{normalised}.jpg"
        raise LocalFaceError(
            f"No registered photo was found. Expected: {expected}"
        )

    def verify_identity(self, face_id: object) -> bool:
        """Return True for a match and False for a genuine mismatch."""

        try:
            from deepface import DeepFace
        except ImportError as error:
            raise LocalFaceError(
                "DeepFace is not installed. Run: "
                "python -m pip install deepface"
            ) from error

        reference_photo = self._reference_photo(face_id)
        temporary_name = None
        self.last_distance = None

        try:
            with tempfile.NamedTemporaryFile(
                prefix="instaprint_face_",
                suffix=".jpg",
                delete=False,
            ) as temporary_file:
                temporary_name = temporary_file.name

            live_photo = Path(temporary_name)
            try:
                live_photo.write_bytes(
                    capture_face_jpeg("InstaPrint Offline Face Verification")
                )
            except FaceCaptureError as error:
                raise LocalFaceError(str(error)) from error

            print("Checking the face with the offline model...")
            result = DeepFace.verify(
                img1_path=str(reference_photo),
                img2_path=str(live_photo),
                model_name=os.getenv("DEEPFACE_MODEL", "VGG-Face"),
                detector_backend=os.getenv(
                    "DEEPFACE_DETECTOR", "opencv"
                ),
                enforce_detection=True,
            )

            distance = result.get("distance")
            if distance is not None:
                self.last_distance = float(distance)

            verified = bool(result.get("verified", False))
            print(
                "FACE VERIFIED by the offline model."
                if verified
                else "FACE DENIED by the offline model."
            )
            return verified
        except LocalFaceError:
            raise
        except Exception as error:
            raise LocalFaceError(
                f"The offline face engine could not verify the image: {error}"
            ) from error
        finally:
            if temporary_name:
                Path(temporary_name).unlink(missing_ok=True)


if __name__ == "__main__":
    print("--- InstaPrint Offline Face Test ---")
    entered_id = input("Enter face ID (example: 001): ").strip()

    try:
        verified = LocalFaceVerification().verify_identity(entered_id)
    except LocalFaceError as error:
        print(f"ERROR: {error}")
    else:
        print("RESULT:", "VERIFIED" if verified else "DENIED")
