"""GestureVerse 3D - Hand Gesture Control (Final Control Design).

LEFT HAND (Player Movement Only):
  - OPEN PALM         : Move Commander Apex forward continuously
  - CLOSED FIST       : Immediately stop player movement
  - RAISE HAND UPWARD : Trigger one jump (edge-triggered, no repeat)

RIGHT HAND (Camera Rotation Only):
  - THUMB EXTENDED ALONE        : Smoothly rotate camera RIGHT
  - INDEX FINGER EXTENDED ALONE : Smoothly rotate camera LEFT
  - FULLY OPEN PALM             : Neutral (no rotation)
  - Other poses                 : No action

HUD Keys:
  - C       : Calibrate neutral hand height
  - + / =   : Increase sensitivity
  - -       : Decrease sensitivity
  - R       : Retry camera connection
  - Q / ESC : Quit
"""

from __future__ import annotations

import collections
import json
import math
import os
import socket
import time
import urllib.request
from dataclasses import dataclass

import cv2
import mediapipe as mp
from mediapipe.tasks.python import BaseOptions
from mediapipe.tasks.python import vision


UDP_HOST = "127.0.0.1"
UDP_PORT = 5055
MODEL_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "hand_landmarker.task")
MODEL_URL = "https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/1/hand_landmarker.task"

HAND_CONNECTIONS = [
    (0, 1), (1, 2), (2, 3), (3, 4),
    (0, 5), (5, 6), (6, 7), (7, 8),
    (5, 9), (9, 10), (10, 11), (11, 12),
    (9, 13), (13, 14), (14, 15), (15, 16),
    (13, 17), (17, 18), (18, 19), (19, 20),
    (0, 17),
]


@dataclass
class FinalGestureConfig:
    min_detection_confidence: float = 0.70
    min_tracking_confidence: float = 0.70
    min_handedness_score: float = 0.70
    sensitivity: float = 1.0
    jump_threshold_y: float = 0.14
    jump_cooldown: float = 0.65
    debounce_frames: int = 3
    smoothing_window: int = 4


class FinalGestureController:
    def __init__(self, cfg: FinalGestureConfig) -> None:
        self.cfg = cfg
        self.left_neutral_y = 0.58
        self.left_calibrated = False

        self.left_history: collections.deque[str] = collections.deque(maxlen=cfg.smoothing_window)
        self.right_history: collections.deque[str] = collections.deque(maxlen=cfg.smoothing_window)

        self.was_left_raised = False
        self.last_jump_t = 0.0

    def calibrate(self, left_y: float | None) -> None:
        if left_y is not None:
            self.left_neutral_y = left_y
            self.left_calibrated = True

    @staticmethod
    def _dist(a, b) -> float:
        return math.hypot(a.x - b.x, a.y - b.y)

    @staticmethod
    def _palm_y(lm) -> float:
        return (lm[0].y + lm[9].y) * 0.5

    @staticmethod
    def _is_finger_extended(lm, tip: int, pip: int) -> bool:
        return lm[tip].y < lm[pip].y - 0.02

    @classmethod
    def _is_thumb_extended(cls, lm) -> bool:
        return cls._dist(lm[4], lm[17]) > cls._dist(lm[3], lm[17]) * 1.18

    @classmethod
    def _classify_left(cls, lm) -> str:
        idx = cls._is_finger_extended(lm, 8, 6)
        mid = cls._is_finger_extended(lm, 12, 10)
        rng = cls._is_finger_extended(lm, 16, 14)
        pnk = cls._is_finger_extended(lm, 20, 18)
        if idx and mid and rng and pnk:
            return "OPEN_PALM"
        if not idx and not mid and not rng and not pnk:
            return "CLOSED_FIST"
        return "OTHER"

    @classmethod
    def _classify_right(cls, lm) -> str:
        thb = cls._is_thumb_extended(lm)
        idx = cls._is_finger_extended(lm, 8, 6)
        mid = cls._is_finger_extended(lm, 12, 10)
        rng = cls._is_finger_extended(lm, 16, 14)
        pnk = cls._is_finger_extended(lm, 20, 18)

        # Fully open palm -> neutral
        if idx and mid and rng and pnk:
            return "OPEN_PALM"
        # Thumb extended alone -> rotate RIGHT
        if thb and not idx and not mid and not rng and not pnk:
            return "THUMB_ONLY"
        # Index extended alone -> rotate LEFT
        if idx and not thb and not mid and not rng and not pnk:
            return "INDEX_ONLY"
        return "OTHER"

    def update(self, left_lm, right_lm, now: float) -> dict:
        left_ok = left_lm is not None
        right_ok = right_lm is not None

        # --- LEFT HAND: MOVEMENT ONLY ---
        move_fwd = 0.0
        jump = 0
        left_gesture = "LOST"

        if left_ok:
            ly = self._palm_y(left_lm)
            if not self.left_calibrated:
                self.left_neutral_y = ly
                self.left_calibrated = True

            raw_l = self._classify_left(left_lm)
            self.left_history.append(raw_l)
            if len(self.left_history) >= self.cfg.debounce_frames:
                smoothed_l = collections.Counter(self.left_history).most_common(1)[0][0]
            else:
                smoothed_l = "STABILIZING"

            if smoothed_l == "OPEN_PALM":
                move_fwd = 1.0
                left_gesture = "OPEN PALM (FORWARD)"
            elif smoothed_l == "CLOSED_FIST":
                move_fwd = 0.0
                left_gesture = "CLOSED FIST (STOP)"
            else:
                move_fwd = 0.0
                left_gesture = smoothed_l

            # Raise hand upward -> single jump
            jump_thresh = self.cfg.jump_threshold_y / max(0.4, self.cfg.sensitivity)
            is_raised = ly < (self.left_neutral_y - jump_thresh)
            if is_raised and not self.was_left_raised:
                if (now - self.last_jump_t) >= self.cfg.jump_cooldown:
                    jump = 1
                    self.last_jump_t = now
                    left_gesture = "RAISE HAND (JUMP!)"
            self.was_left_raised = is_raised
        else:
            self.left_history.clear()
            self.was_left_raised = False

        # --- RIGHT HAND: CAMERA ROTATION ONLY ---
        cam_yaw = 0.0
        right_gesture = "LOST"

        if right_ok:
            raw_r = self._classify_right(right_lm)
            self.right_history.append(raw_r)
            if len(self.right_history) >= self.cfg.debounce_frames:
                smoothed_r = collections.Counter(self.right_history).most_common(1)[0][0]
            else:
                smoothed_r = "STABILIZING"

            if smoothed_r == "THUMB_ONLY":
                cam_yaw = 1.0 * self.cfg.sensitivity
                right_gesture = "THUMB ONLY (CAM RIGHT)"
            elif smoothed_r == "INDEX_ONLY":
                cam_yaw = -1.0 * self.cfg.sensitivity
                right_gesture = "INDEX ONLY (CAM LEFT)"
            elif smoothed_r == "OPEN_PALM":
                cam_yaw = 0.0
                right_gesture = "OPEN PALM (NEUTRAL)"
            else:
                cam_yaw = 0.0
                right_gesture = smoothed_r
        else:
            self.right_history.clear()

        return {
            "left_ok": int(left_ok),
            "right_ok": int(right_ok),
            "move_fwd": round(move_fwd, 2),
            "jump": jump,
            "cam_yaw": round(cam_yaw, 3),
            "left_gesture": left_gesture,
            "right_gesture": right_gesture,
        }


def ensure_model() -> str:
    if not os.path.exists(MODEL_PATH):
        print(f"Downloading hand_landmarker.task to {MODEL_PATH}...")
        urllib.request.urlretrieve(MODEL_URL, MODEL_PATH)
    return MODEL_PATH


def draw_hand(frame, landmarks, label: str, color: tuple[int, int, int]) -> None:
    h, w = frame.shape[:2]
    pts = [(int(lm.x * w), int(lm.y * h)) for lm in landmarks]
    for a, b in HAND_CONNECTIONS:
        cv2.line(frame, pts[a], pts[b], color, 2)
    for px, py in pts:
        cv2.circle(frame, (px, py), 4, (255, 255, 255), -1)
    wx, wy = pts[0]
    cv2.putText(frame, label, (wx - 24, wy + 24), cv2.FONT_HERSHEY_SIMPLEX, 0.6, color, 2)


def draw_hud(frame, cam_ok: bool, pkt: dict, cfg: FinalGestureConfig, ctrl: FinalGestureController) -> None:
    h, w = frame.shape[:2]
    cv2.rectangle(frame, (0, 0), (w, 108), (16, 20, 28), -1)

    cam_col = (80, 230, 120) if cam_ok else (70, 70, 240)
    cv2.putText(frame, f"CAM: {'CONNECTED' if cam_ok else 'DISCONNECTED'}", (12, 22), cv2.FONT_HERSHEY_SIMPLEX, 0.54, cam_col, 2)
    cv2.putText(frame, f"UDP -> {UDP_HOST}:{UDP_PORT} | SENS:{cfg.sensitivity:.1f}x", (w - 330, 22), cv2.FONT_HERSHEY_SIMPLEX, 0.48, (180, 220, 255), 1)

    l_col = (80, 240, 180) if pkt["left_ok"] else (80, 90, 235)
    r_col = (255, 200, 70) if pkt["right_ok"] else (80, 90, 235)
    cv2.putText(frame, f"LEFT (MOVE): {pkt['left_gesture']}", (12, 50), cv2.FONT_HERSHEY_SIMPLEX, 0.52, l_col, 2)
    cv2.putText(frame, f"RIGHT (CAM): {pkt['right_gesture']}", (12, 76), cv2.FONT_HERSHEY_SIMPLEX, 0.52, r_col, 2)
    cv2.putText(frame, "C:Calibrate  +/-:Sens  R:Retry  Q:Quit", (12, 100), cv2.FONT_HERSHEY_SIMPLEX, 0.44, (165, 180, 195), 1)

    ly = int(ctrl.left_neutral_y * h)
    cv2.line(frame, (0, ly), (w // 2, ly), (80, 240, 180), 1)


def main() -> None:
    cfg = FinalGestureConfig()
    ctrl = FinalGestureController(cfg)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    model_path = ensure_model()
    options = vision.HandLandmarkerOptions(
        base_options=BaseOptions(model_asset_path=model_path),
        running_mode=vision.RunningMode.VIDEO,
        num_hands=2,
        min_hand_detection_confidence=cfg.min_detection_confidence,
        min_hand_presence_confidence=cfg.min_detection_confidence,
        min_tracking_confidence=cfg.min_tracking_confidence,
    )
    landmarker = vision.HandLandmarker.create_from_options(options)

    cap = cv2.VideoCapture(0)
    last_left_y: float | None = None
    start_ts = time.monotonic()

    try:
        while True:
            now = time.monotonic()
            cam_ok = cap is not None and cap.isOpened()
            frame = None

            if cam_ok:
                ret, frame = cap.read()
                if not ret or frame is None:
                    cam_ok = False

            left_lm = None
            right_lm = None

            if not cam_ok:
                import numpy as np

                frame = np.zeros((480, 640, 3), dtype="uint8")
                pkt = ctrl.update(None, None, now)
                draw_hud(frame, False, pkt, cfg, ctrl)
            else:
                frame = cv2.flip(frame, 1)
                rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
                mp_image = mp.Image(image_format=mp.ImageFormat.SRGB, data=rgb)
                timestamp_ms = int((now - start_ts) * 1000)
                res = landmarker.detect_for_video(mp_image, timestamp_ms)

                if res.hand_landmarks and res.handedness:
                    for lm, hd_list in zip(res.hand_landmarks, res.handedness):
                        if not hd_list:
                            continue
                        hd = hd_list[0]
                        if hd.score < cfg.min_handedness_score:
                            continue
                        if hd.category_name == "Right" and left_lm is None:
                            left_lm = lm
                            last_left_y = ctrl._palm_y(lm)
                            draw_hand(frame, lm, "LEFT", (80, 240, 180))
                        elif hd.category_name == "Left" and right_lm is None:
                            right_lm = lm
                            draw_hand(frame, lm, "RIGHT", (255, 200, 70))

                pkt = ctrl.update(left_lm, right_lm, now)
                draw_hud(frame, True, pkt, cfg, ctrl)

            payload = json.dumps(pkt).encode("utf-8")
            try:
                sock.sendto(payload, (UDP_HOST, UDP_PORT))
            except OSError:
                pass

            cv2.imshow("GestureVerse 3D - Hand Gesture Control", frame)
            key = cv2.waitKey(1) & 0xFF
            if key in (ord("q"), ord("Q"), 27):
                break
            elif key in (ord("c"), ord("C")):
                ctrl.calibrate(last_left_y)
            elif key in (ord("+"), ord("=")):
                cfg.sensitivity = min(2.5, round(cfg.sensitivity + 0.1, 1))
            elif key == ord("-"):
                cfg.sensitivity = max(0.4, round(cfg.sensitivity - 0.1, 1))
            elif key in (ord("r"), ord("R")):
                if cap is not None:
                    cap.release()
                cap = cv2.VideoCapture(0)
    finally:
        if cap is not None:
            cap.release()
        landmarker.close()
        sock.close()
        cv2.destroyAllWindows()


if __name__ == "__main__":
    main()
