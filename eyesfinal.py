import cv2
import time
import math
import mediapipe as mp
import numpy as np
import serial   # ← NEW: Added for ESP32 communication

# --- Configuration ---
EYE_AR_THRESH = 0.25
EYE_CLOSED_TIME_THRESH = 3.0
MOUTH_AR_THRESH = 0.6
MAX_YAWNS_PER_MIN = 3
YAWN_TIME_THRESH = 1.5
STARING_TIME_THRESH = 10.0

# ================== ESP32 SERIAL CONFIG ==================
SERIAL_PORT = 'COM11'          # ←←← CHANGE THIS to your ESP32 port (COM5, COM3, /dev/ttyUSB0, etc.)
BAUD_RATE = 9600

# Initialize MediaPipe Face Mesh
mp_face_mesh = mp.solutions.face_mesh
face_mesh = mp_face_mesh.FaceMesh(
    max_num_faces=1,
    refine_landmarks=True,
    min_detection_confidence=0.5,
    min_tracking_confidence=0.5
)

LEFT_EYE_IDXS = [362, 385, 387, 263, 373, 380]
RIGHT_EYE_IDXS = [33, 160, 158, 133, 153, 144]
MOUTH_IDXS = [78, 308, 13, 14, 82, 87, 312, 317]

def euclidean_distance(point1, point2):
    x1, y1 = point1.ravel()
    x2, y2 = point2.ravel()
    return math.sqrt((x2 - x1)**2 + (y2 - y1)**2)

def calculate_ear(eye_landmarks, frame_w, frame_h):
    coords = []
    for lm in eye_landmarks:
        coords.append(np.array([lm.x * frame_w, lm.y * frame_h]))
    v1 = euclidean_distance(coords[1], coords[5])
    v2 = euclidean_distance(coords[2], coords[4])
    h = euclidean_distance(coords[0], coords[3])
    if h == 0: return 0
    return (v1 + v2) / (2.0 * h)

def calculate_mar(mouth_landmarks, frame_w, frame_h):
    coords = []
    for lm in mouth_landmarks:
        coords.append(np.array([lm.x * frame_w, lm.y * frame_h]))
    v1 = euclidean_distance(coords[2], coords[3])
    v2 = euclidean_distance(coords[4], coords[5])
    v3 = euclidean_distance(coords[6], coords[7])
    h = euclidean_distance(coords[0], coords[1])
    if h == 0: return 0
    return (v1 + v2 + v3) / (3.0 * h)

def main():
    # ================== SERIAL INITIALIZATION ==================
    ser = None
    try:
        ser = serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=0.1)
        print(f"✅ Connected to ESP32 on {SERIAL_PORT}")
        time.sleep(2)  # Wait for ESP32 to reset
    except Exception as e:
        print(f"❌ Could not connect to ESP32 on {SERIAL_PORT}: {e}")
        print("→ Make sure Arduino Serial Monitor is CLOSED and port is correct!")

    # Serial state tracking
    last_send_time = time.time()
    last_is_drowsy = False

    cap = cv2.VideoCapture(0)
    if not cap.isOpened():
        print("Error: Could not open webcam.")
        return

    eyes_closed_start_time = None
    status = "Eyes Open"
    color = (0, 255, 0)

    yawn_timestamps = []
    yawn_start_time = None
    yawn_counted = False
    last_blink_time = time.time()

    print("Press 'q' to quit.")
    window_initialized = False

    while cap.isOpened():
        success, image = cap.read()
        if not success:
            continue

        if window_initialized and cv2.getWindowProperty('Eye Recognition System', cv2.WND_PROP_VISIBLE) < 1:
            break

        frame_h, frame_w, _ = image.shape
        rgb_frame = cv2.cvtColor(image, cv2.COLOR_BGR2RGB)
        results = face_mesh.process(rgb_frame)

        ear = 0
        mar = 0

        if results.multi_face_landmarks:
            for face_landmarks in results.multi_face_landmarks:
                left_eye_lms = [face_landmarks.landmark[i] for i in LEFT_EYE_IDXS]
                right_eye_lms = [face_landmarks.landmark[i] for i in RIGHT_EYE_IDXS]
                mouth_lms = [face_landmarks.landmark[i] for i in MOUTH_IDXS]

                left_ear = calculate_ear(left_eye_lms, frame_w, frame_h)
                right_ear = calculate_ear(right_eye_lms, frame_w, frame_h)
                ear = (left_ear + right_ear) / 2.0
                mar = calculate_mar(mouth_lms, frame_w, frame_h)

                # Drawing code (unchanged)
                def get_coords_list(landmarks):
                    return np.array([(int(lm.x * frame_w), int(lm.y * frame_h)) for lm in landmarks], dtype=np.int32)

                def scale_contour(points, scale):
                    M = cv2.moments(points)
                    if M['m00'] == 0: return points
                    cx = int(M['m10'] / M['m00'])
                    cy = int(M['m01'] / M['m00'])
                    cnt_norm = points - [cx, cy]
                    cnt_scaled = cnt_norm * scale
                    return (cnt_scaled + [cx, cy]).astype(np.int32)

                left_eye_coords = scale_contour(get_coords_list(left_eye_lms), 1.3)
                right_eye_coords = scale_contour(get_coords_list(right_eye_lms), 1.3)
                cv2.polylines(image, [left_eye_coords], True, (255, 255, 0), 2)
                cv2.polylines(image, [right_eye_coords], True, (255, 255, 0), 2)
                mouth_coords = get_coords_list(mouth_lms)
                cv2.polylines(image, [mouth_coords], True, (0, 255, 255), 1)

                if len(face_landmarks.landmark) > 468:
                    left_iris = face_landmarks.landmark[468]
                    cv2.circle(image, (int(left_iris.x * frame_w), int(left_iris.y * frame_h)), 2, (0, 0, 255), -1)
                if len(face_landmarks.landmark) > 473:
                    right_iris = face_landmarks.landmark[473]
                    cv2.circle(image, (int(right_iris.x * frame_w), int(right_iris.y * frame_h)), 2, (0, 0, 255), -1)

        # --- Yawn Logic (unchanged) ---
        if mar > MOUTH_AR_THRESH:
            if yawn_start_time is None:
                yawn_start_time = time.time()
            if time.time() - yawn_start_time >= YAWN_TIME_THRESH and not yawn_counted:
                yawn_timestamps.append(time.time())
                yawn_counted = True
        else:
            yawn_start_time = None
            yawn_counted = False

        current_time = time.time()
        yawn_timestamps = [t for t in yawn_timestamps if current_time - t <= 60]
        recent_yawns = len(yawn_timestamps)

        # --- Drowsiness Logic ---
        if ear < EYE_AR_THRESH:
            if eyes_closed_start_time is None:
                eyes_closed_start_time = time.time()
            last_blink_time = time.time()
            current_duration = time.time() - eyes_closed_start_time
            if current_duration >= EYE_CLOSED_TIME_THRESH:
                status = "Sleeping"
                color = (0, 0, 255)
            else:
                status = "Eyes Open"
                color = (0, 255, 0)
        else:
            eyes_closed_start_time = None
            status = "Eyes Open"
            color = (0, 255, 0)

            if time.time() - last_blink_time > STARING_TIME_THRESH:
                cv2.putText(image, "I think you are not concentrated on the driving", (10, frame_h - 100),
                            cv2.FONT_HERSHEY_SIMPLEX, 0.7, (0, 0, 255), 2)

        # ================== NEW: SEND TO ESP32 ==================
        is_drowsy = (status == "Sleeping")
        if (is_drowsy != last_is_drowsy) or (current_time - last_send_time > 0.5):
            if ser is not None:
                try:
                    if is_drowsy:
                        ser.write(b'D')
                        print("📤 Sent 'D' → ESP32 slowing down car")
                    else:
                        ser.write(b'A')
                        print("📤 Sent 'A' → ESP32 normal speed restored")
                except Exception as e:
                    print(f"Serial write error: {e}")
            last_is_drowsy = is_drowsy
            last_send_time = current_time

        # --- Display Info (unchanged) ---
        cv2.putText(image, f"Status: {status}", (10, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.7, color, 2)
        cv2.putText(image, f"EAR: {ear:.2f}", (300, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.7, color, 2)
        cv2.putText(image, f"MAR: {mar:.2f}", (300, 60), cv2.FONT_HERSHEY_SIMPLEX, 0.7, (0, 255, 255), 2)
        cv2.putText(image, f"Yawns/min: {recent_yawns}", (10, 60), cv2.FONT_HERSHEY_SIMPLEX, 0.7, (0, 255, 255), 2)
        cv2.putText(image, f"No Blink: {int(time.time() - last_blink_time)}s", (10, 90),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.7, (200, 200, 200), 2)

        if recent_yawns >= MAX_YAWNS_PER_MIN:
            cv2.putText(image, "wake up!!! i think you need rest", (50, frame_h - 50),
                        cv2.FONT_HERSHEY_SIMPLEX, 1.0, (0, 0, 255), 3)

        cv2.imshow('Eye Recognition System', image)
        window_initialized = True

        if cv2.waitKey(5) & 0xFF == ord('q'):
            break

    cap.release()
    cv2.destroyAllWindows()
    if ser is not None:
        ser.close()

if __name__ == "__main__":
    main()