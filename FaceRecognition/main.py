"""Firebase listener for the InstaPrint ATM face-verification stage.

Expected transaction states:
    PENDING -> FACE_REQUIRED -> FACE_PROCESSING -> FACE_VERIFIED or FACE_FAILED

The bank backend, not this webcam program, must convert FACE_VERIFIED into a
completed/dispensed withdrawal.
"""

from __future__ import annotations

import os
import secrets
import time
from pathlib import Path
from typing import Any, Dict, Optional, Tuple

import firebase_admin
from firebase_admin import credentials, db
from dotenv import load_dotenv

from face_auth import FaceServiceError, FaceVerificationSystem
from local_auth import LocalFaceError, LocalFaceVerification


BASE_DIR = Path(__file__).resolve().parent
load_dotenv(BASE_DIR / ".env")

ATM_ID = os.getenv("ATM_ID", "ATM0001").strip().upper()
DATABASE_URL = os.getenv(
    "FIREBASE_DATABASE_URL",
    "https://instaprint-atm-cb8ba-default-rtdb."
    "asia-southeast1.firebasedatabase.app/",
)
FIREBASE_KEY_FILE = Path(
    os.getenv("FIREBASE_KEY_FILE", str(BASE_DIR / "firebase-key.json"))
)
POLL_SECONDS = float(os.getenv("FACE_POLL_SECONDS", "1"))
USE_LOCAL_FALLBACK = os.getenv(
    "USE_LOCAL_FACE_FALLBACK", "false"
).strip().lower() in {"1", "true", "yes", "on"}


def now_ms() -> int:
    return int(time.time() * 1000)


def initialise_firebase() -> None:
    if not FIREBASE_KEY_FILE.is_file():
        raise RuntimeError(
            "firebase-key.json was not found beside main.py. "
            "Copy the Firebase service-account JSON file into this folder."
        )

    try:
        firebase_admin.get_app()
    except ValueError:
        firebase_admin.initialize_app(
            credentials.Certificate(str(FIREBASE_KEY_FILE)),
            {"databaseURL": DATABASE_URL},
        )


def normalise_fingerprint_id(value: Any) -> int:
    fingerprint_id = int(value)
    if not 1 <= fingerprint_id <= 127:
        raise ValueError("Fingerprint ID must be between 1 and 127.")
    return fingerprint_id


def claim_face_request(
    username: str,
    withdrawal_id: str,
) -> Optional[str]:
    """Atomically claim one FACE_REQUIRED request for this camera."""

    token = secrets.token_hex(12)
    active_ref = db.reference(f"activeWithdrawals/{username}")

    def claim(current: Any) -> Any:
        if not isinstance(current, dict):
            return current
        if (
            current.get("status") != "FACE_REQUIRED"
            or str(current.get("withdrawalId") or "") != withdrawal_id
        ):
            return current

        current["status"] = "FACE_PROCESSING"
        current["faceProcessingAt"] = now_ms()
        current["faceProcessingByAtm"] = ATM_ID
        current["faceProcessingToken"] = token
        return current

    claimed = active_ref.transaction(claim)
    if (
        isinstance(claimed, dict)
        and claimed.get("faceProcessingToken") == token
    ):
        return token
    return None


def finish_face_request(
    username: str,
    withdrawal_id: str,
    token: str,
    status: str,
    method: Optional[str] = None,
    reason: Optional[str] = None,
) -> bool:
    """Finish only the request claimed by this running process."""

    active_ref = db.reference(f"activeWithdrawals/{username}")
    finished_at = now_ms()

    def finish(current: Any) -> Any:
        if not isinstance(current, dict):
            return current
        if (
            current.get("status") != "FACE_PROCESSING"
            or current.get("faceProcessingToken") != token
            or str(current.get("withdrawalId") or "") != withdrawal_id
        ):
            return current

        current["status"] = status
        current["faceCheckedAt"] = finished_at
        current["faceVerifiedByAtm"] = ATM_ID
        current["faceProcessingToken"] = None

        if method:
            current["faceVerificationMethod"] = method
        if reason:
            current["faceFailureReason"] = reason
        else:
            current.pop("faceFailureReason", None)
        return current

    final_record = active_ref.transaction(finish)
    completed = (
        isinstance(final_record, dict)
        and final_record.get("status") == status
        and final_record.get("faceProcessingToken") is None
    )

    if completed:
        db.reference(f"withdrawals/{withdrawal_id}").update(
            {
                "faceStatus": status,
                "faceCheckedAt": finished_at,
                "faceVerificationMethod": method,
                "faceFailureReason": reason,
            }
        )
    return completed


def get_verified_identity(
    username: str,
    active: Dict[str, Any],
) -> Tuple[int, object, str]:
    fingerprint_id = normalise_fingerprint_id(
        active.get("verifiedFingerprintId")
        or active.get("fingerprintId")
    )

    mapping = db.reference(
        f"fingerprintMappings/{fingerprint_id}"
    ).get()
    if not isinstance(mapping, dict) or mapping.get("active") is not True:
        raise RuntimeError("The fingerprint mapping is missing or disabled.")

    mapped_username = str(
        mapping.get("username") or mapping.get("userId") or ""
    ).strip().lower()
    if mapped_username != username:
        raise RuntimeError(
            "The verified fingerprint does not belong to this user."
        )

    # Optional Firebase faceId lets a bank use a different photo number.
    # Without it, fingerprint 1 uses registered_users/user_001.jpg.
    face_id = mapping.get("faceId") or f"{fingerprint_id:03d}"
    display_name = str(
        mapping.get("displayName") or active.get("displayName") or username
    )
    return fingerprint_id, face_id, display_name


def verify_one_request(
    username: str,
    active: Dict[str, Any],
    aws_system: FaceVerificationSystem,
    local_system: Optional[LocalFaceVerification],
) -> None:
    withdrawal_id = str(active.get("withdrawalId") or "").strip()
    if not withdrawal_id:
        return

    token = claim_face_request(username, withdrawal_id)
    if token is None:
        return

    try:
        fingerprint_id, face_id, display_name = get_verified_identity(
            username,
            active,
        )
        print("\n========================================")
        print(f"FACE REQUIRED FOR: {display_name}")
        print(f"Fingerprint ID: {fingerprint_id}")
        print(f"Withdrawal: {withdrawal_id}")
        print("========================================")

        try:
            verified = aws_system.verify_identity(face_id)
            method = "AWS_REKOGNITION"
        except FaceServiceError as aws_error:
            if local_system is None:
                raise RuntimeError(str(aws_error)) from aws_error

            print(f"AWS unavailable: {aws_error}")
            print("Trying the offline DeepFace fallback...")
            try:
                verified = local_system.verify_identity(face_id)
                method = "DEEPFACE_OFFLINE"
            except LocalFaceError as local_error:
                raise RuntimeError(
                    f"AWS failed ({aws_error}); "
                    f"offline fallback failed ({local_error})."
                ) from local_error

        if verified:
            finish_face_request(
                username,
                withdrawal_id,
                token,
                "FACE_VERIFIED",
                method=method,
            )
            print("FACE VERIFIED. Waiting for the bank backend approval.")
        else:
            finish_face_request(
                username,
                withdrawal_id,
                token,
                "FACE_FAILED",
                method=method,
                reason="The live face did not match the registered user.",
            )
            print("FACE FAILED. The withdrawal was not approved.")

    except Exception as error:
        print(f"Face verification error: {error}")
        finish_face_request(
            username,
            withdrawal_id,
            token,
            "FACE_ERROR",
            reason=str(error),
        )


def listen_for_face_requests() -> None:
    initialise_firebase()
    aws_system = FaceVerificationSystem()
    local_system = (
        LocalFaceVerification() if USE_LOCAL_FALLBACK else None
    )

    print("========================================")
    print(" InstaPrint Face Verification Online")
    print(f" ATM: {ATM_ID}")
    print(" Waiting for Firebase status: FACE_REQUIRED")
    print("========================================")

    while True:
        try:
            active_requests = db.reference("activeWithdrawals").get() or {}
            if not isinstance(active_requests, dict):
                active_requests = {}

            for username_key, active in active_requests.items():
                if not isinstance(active, dict):
                    continue
                if active.get("status") != "FACE_REQUIRED":
                    continue

                request_atm = str(
                    active.get("verifiedByAtm") or active.get("atmId") or ""
                ).strip().upper()
                if request_atm != ATM_ID:
                    continue

                username = str(username_key).strip().lower()
                if username:
                    verify_one_request(
                        username,
                        active,
                        aws_system,
                        local_system,
                    )
        except Exception as error:
            print(f"Firebase listener error: {error}")

        time.sleep(POLL_SECONDS)


if __name__ == "__main__":
    try:
        listen_for_face_requests()
    except KeyboardInterrupt:
        print("\nInstaPrint face listener stopped.")
    except Exception as error:
        print(f"STARTUP ERROR: {error}")
