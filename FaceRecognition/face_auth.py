"""AWS Rekognition face verification for the InstaPrint ATM demo.

AWS credentials are intentionally NOT stored in this file.  Boto3 reads them
from the normal AWS credentials file created by ``aws configure``.
"""

from __future__ import annotations

import os
from pathlib import Path
from typing import Optional

from camera_capture import FaceCaptureError, capture_face_jpeg


class FaceServiceError(RuntimeError):
    """Raised when AWS or the camera cannot complete a verification attempt."""


class FaceVerificationSystem:
    def __init__(
        self,
        region: Optional[str] = None,
        registered_folder: str = "registered_users",
        similarity_threshold: Optional[float] = None,
    ) -> None:
        try:
            import boto3
        except ImportError as error:
            raise FaceServiceError(
                "boto3 is not installed. Run: python -m pip install boto3"
            ) from error

        self.base_dir = Path(__file__).resolve().parent
        self.registered_folder = self.base_dir / registered_folder
        self.region = region or os.getenv("AWS_REGION", "ap-southeast-1")
        self.threshold = float(
            similarity_threshold
            if similarity_threshold is not None
            else os.getenv("FACE_SIMILARITY_THRESHOLD", "85")
        )
        self.last_similarity: Optional[float] = None

        # Boto3 automatically reads the credentials configured on this laptop.
        self.rekognition = boto3.client(
            "rekognition",
            region_name=self.region,
        )

    @staticmethod
    def _normalise_face_id(face_id: object) -> str:
        value = str(face_id).strip()
        if not value:
            raise FaceServiceError("The face ID is empty.")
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
        raise FaceServiceError(
            f"No registered photo was found. Expected: {expected}"
        )

    def verify_identity(self, face_id: object) -> bool:
        """Compare a live webcam frame with the registered user's photo."""

        reference_photo = self._reference_photo(face_id)
        source_bytes = reference_photo.read_bytes()
        try:
            target_bytes = capture_face_jpeg()
        except FaceCaptureError as error:
            raise FaceServiceError(str(error)) from error
        self.last_similarity = None

        print("Checking the face with AWS Rekognition...")

        try:
            response = self.rekognition.compare_faces(
                SourceImage={"Bytes": source_bytes},
                TargetImage={"Bytes": target_bytes},
                SimilarityThreshold=self.threshold,
                QualityFilter="AUTO",
            )
        except Exception as error:
            raise FaceServiceError(
                f"AWS Rekognition could not complete the comparison: {error}"
            ) from error

        matches = response.get("FaceMatches", [])
        if not matches:
            print("FACE DENIED: The live face did not match the registered user.")
            return False

        self.last_similarity = max(
            float(match.get("Similarity", 0.0)) for match in matches
        )
        print(
            "FACE VERIFIED: "
            f"similarity {self.last_similarity:.2f}% "
            f"(required {self.threshold:.2f}%)."
        )
        return True


if __name__ == "__main__":
    print("--- InstaPrint AWS Face Test ---")
    entered_id = input("Enter face ID (example: 001): ").strip()

    try:
        verified = FaceVerificationSystem().verify_identity(entered_id)
    except FaceServiceError as error:
        print(f"ERROR: {error}")
    else:
        print("RESULT:", "VERIFIED" if verified else "DENIED")
