import argparse
import sys
from functools import lru_cache

import cv2

from picamera2 import MappedArray, Picamera2
from picamera2.devices import IMX500
from picamera2.devices.imx500 import NetworkIntrinsics, postprocess_nanodet_detection

last_detections = []


class Detection:
    def __init__(self, coords, category, conf, metadata):
        """Create a Detection object, recording the bounding box, category and confidence."""
        self.category = category
        self.conf = conf
        self.box = imx500.convert_inference_coords(coords, metadata, picam2)


def parse_detections(metadata: dict):
    """Parse the output tensor into a number of detected objects, scaled to the ISP output."""
    global last_detections
    bbox_normalization = intrinsics.bbox_normalization
    bbox_order = intrinsics.bbox_order
    threshold = args.threshold
    iou = args.iou
    max_detections = args.max_detections

    np_outputs = imx500.get_outputs(metadata, add_batch=True)
    input_w, input_h = imx500.get_input_size()
    if np_outputs is None:
        return last_detections
    if intrinsics.postprocess == "nanodet":
        boxes, scores, classes = postprocess_nanodet_detection(
            outputs=np_outputs[0], conf=threshold, iou_thres=iou, max_out_dets=max_detections
        )[0]
        from picamera2.devices.imx500.postprocess import scale_boxes

        boxes = scale_boxes(boxes, 1, 1, input_h, input_w, False, False)
    else:
        boxes, scores, classes = np_outputs[0][0], np_outputs[1][0], np_outputs[2][0]
        if bbox_normalization:
            boxes = boxes / input_h

        if bbox_order == "xy":
            boxes = boxes[:, [1, 0, 3, 2]]

    last_detections = [
        Detection(box, category, score, metadata) for box, score, category in zip(boxes, scores, classes) if score > threshold
    ]
    return last_detections


@lru_cache
def get_labels():
    labels = intrinsics.labels

    if intrinsics.ignore_dash_labels:
        labels = [label for label in labels if label and label != "-"]
    return labels



def draw_detections(request, stream="main"):
    labels = get_labels()

    with MappedArray(request, stream) as m:
        frame = m.array


        # Flame detection
        bgr = cv2.cvtColor(frame, cv2.COLOR_BGRA2BGR)
        hsv = cv2.cvtColor(bgr, cv2.COLOR_BGR2HSV)

        # Very bright yellow/orange pixels
        warm = cv2.inRange(
            hsv, (10, 90, 245), (28, 255, 255)
        )

        # Bright white flame core
        core = cv2.inRange(
            hsv, (0, 0, 250), (179, 80, 255)
        )

        kernel = cv2.getStructuringElement(
            cv2.MORPH_ELLIPSE, (3, 3)
        )

        mask = cv2.morphologyEx(
            warm, cv2.MORPH_CLOSE, kernel
        )

        contours, _ = cv2.findContours(
            mask, cv2.RETR_EXTERNAL,
            cv2.CHAIN_APPROX_SIMPLE
        )

        candidates = []

        for contour in contours:
            x, y, w, h = cv2.boundingRect(contour)

            if w * h < 4 or w * h > 2500:
                continue

            if h < 2 or h < w * 0.8:
                continue

            x1 = max(0, x - 4)
            y1 = max(0, y - 4)
            x2 = min(frame.shape[1], x + w + 4)
            y2 = min(frame.shape[0], y + h + 4)

            warm_pixels = cv2.countNonZero(
                warm[y:y+h, x:x+w]
            )

            core_pixels = cv2.countNonZero(
                core[y1:y2, x1:x2]
            )

            if warm_pixels < 2 or core_pixels < 1:
                continue


            candidates.append((x1, y1, x2, y2))

        # ============ FIRE STABILISATION ============

        import time

        now = time.monotonic()

        state = getattr(draw_detections, "fire_state", {
            "box": None,
            "last_seen": 0,
            "hits": 0
        })

        # Reset expired detections
        timeout = 0.6 if state["hits"] >= 2 else 0.35

        if now - state["last_seen"] > timeout:
            state["box"] = None
            state["hits"] = 0

        if candidates:

            old = state["box"]

            if old is None:

                # Select the largest flame candidate
                state["box"] = max(
                    candidates,
                    key=lambda b: (b[2]-b[0]) * (b[3]-b[1])
                )

                state["hits"] = 1
                state["last_seen"] = now

            else:

                # Match candidates to the previous flame
                cx = (old[0] + old[2]) / 2
                cy = (old[1] + old[3]) / 2

                def distance(b):
                    bx = (b[0] + b[2]) / 2
                    by = (b[1] + b[3]) / 2
                    return ((bx-cx)**2 + (by-cy)**2)**0.5

                new = min(candidates, key=distance)

                if distance(new) <= 25:

                    # Smooth bounding box coordinates
                    state["box"] = tuple(
                        0.65 * a + 0.35 * b
                        for a, b in zip(old, new)
                    )

                    state["hits"] += 1
                    state["last_seen"] = now

        # Display confirmed flame with persistence
        if (
            state["box"] is not None
            and state["hits"] >= 2
            and now - state["last_seen"] <= 0.6
        ):

            x1, y1, x2, y2 = map(int, state["box"])

            cv2.rectangle(
                frame, (x1, y1), (x2, y2),
                (0, 0, 255, 255), 2
            )

            cv2.putText(
                frame, "POSSIBLE FIRE",
                (x1, max(y1-8, 15)),
                cv2.FONT_HERSHEY_SIMPLEX,
                0.6, (0, 0, 255, 255), 2
            )

        draw_detections.fire_state = state


        # ============ STABILISED HUMAN DETECTION ============

        import time
        import math

        now = time.monotonic()

        state = getattr(draw_detections, "people_state", {
            "tracks": [],
            "previous_results": None
        })

        tracks = state["tracks"]

        # Remove expired detections
        tracks[:] = [
            t for t in tracks
            if now - t["last_seen"] <= (
                0.5 if t["hits"] >= 2 else 0.35
            )
        ]

        results = last_results

        # Only update tracks when new inference results arrive
        if results is not state["previous_results"]:

            state["previous_results"] = results
            candidates = []

            for detection in results or []:

                if labels[int(detection.category)] != "person":
                    continue

                x, y, w, h = map(float, detection.box)

                if w <= 0 or h <= 0:
                    continue

                candidates.append((x, y, w, h))

            # Match new detections to existing people
            matches = []

            for i, track in enumerate(tracks):

                ox, oy, ow, oh = track["raw_box"]

                for j, box in enumerate(candidates):

                    x, y, w, h = box

                    distance = math.hypot(
                        (x + w/2) - (ox + ow/2),
                        (y + h/2) - (oy + oh/2)
                    )

                    # Adaptive matching distance
                    limit = max(
                        25, 0.35 * max(ow, oh, w, h)
                    )

                    if distance <= limit:
                        matches.append(
                            (distance / limit, i, j)
                        )

            # Match closest detections first
            matches.sort()

            used_tracks = set()
            used_candidates = set()

            for distance, i, j in matches:

                if i in used_tracks or j in used_candidates:
                    continue

                track = tracks[i]
                new_box = candidates[j]

                # Exponential bounding box smoothing
                track["box"] = tuple(
                    0.65 * old + 0.35 * new
                    for old, new in zip(
                        track["box"], new_box
                    )
                )

                track["raw_box"] = new_box
                track["last_seen"] = now
                track["hits"] += 1

                # Smooth posture measurements
                ratio = new_box[2] / max(new_box[3], 1)

                track["ratios"].append(ratio)
                track["ratios"] = track["ratios"][-5:]

                used_tracks.add(i)
                used_candidates.add(j)

            # Register newly detected people
            for j, box in enumerate(candidates):

                if j in used_candidates:
                    continue

                x, y, w, h = box

                tracks.append({
                    "box": box,
                    "raw_box": box,
                    "last_seen": now,
                    "hits": 1,
                    "ratios": [w / max(h, 1)]
                })

        # ============ DISPLAY TRACKED PEOPLE ============

        for track in tracks:

            # Require two successful detections
            if track["hits"] < 2:
                continue

            x, y, w, h = map(int, track["box"])

            # Average the last five aspect ratios
            ratio = (
                sum(track["ratios"])
                / len(track["ratios"])
            )

            if ratio >= 1.25:

                label = "PERSON LYING DOWN"
                colour = (0, 165, 255, 255)

            elif ratio <= 0.65:

                label = "PERSON STANDING"
                colour = (0, 255, 0, 255)

            else:

                label = "PERSON - POSTURE UNKNOWN"
                colour = (0, 255, 255, 255)

            cv2.rectangle(
                frame,
                (x, y),
                (x+w, y+h),
                colour,
                2
            )

            cv2.putText(
                frame,
                label,
                (x, max(y-8, 15)),
                cv2.FONT_HERSHEY_SIMPLEX,
                0.6,
                colour,
                2
            )

        draw_detections.people_state = state


def get_args():
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--model",
        type=str,
        help="Path of the model",
        default="/usr/share/imx500-models/imx500_network_ssd_mobilenetv2_fpnlite_320x320_pp.rpk",
    )
    parser.add_argument("--fps", type=int, help="Frames per second")
    parser.add_argument("--bbox-normalization", action=argparse.BooleanOptionalAction, help="Normalize bbox")
    parser.add_argument(
        "--bbox-order", choices=["yx", "xy"], default="yx", help="Set bbox order yx -> (y0, x0, y1, x1) xy -> (x0, y0, x1, y1)"
    )
    parser.add_argument("--threshold", type=float, default=0.55, help="Detection threshold")
    parser.add_argument("--iou", type=float, default=0.65, help="Set iou threshold")
    parser.add_argument("--max-detections", type=int, default=10, help="Set max detections")
    parser.add_argument("--ignore-dash-labels", action=argparse.BooleanOptionalAction, help="Remove '-' labels ")
    parser.add_argument("--postprocess", choices=["", "nanodet"], default=None, help="Run post process of type")
    parser.add_argument(
        "-r",
        "--preserve-aspect-ratio",
        action=argparse.BooleanOptionalAction,
        help="preserve the pixel aspect ratio of the input tensor",
    )
    parser.add_argument("--labels", type=str, help="Path to the labels file")
    parser.add_argument("--print-intrinsics", action="store_true", help="Print JSON network_intrinsics then exit")
    return parser.parse_args()


if __name__ == "__main__":
    args = get_args()

    # This must be called before instantiation of Picamera2
    imx500 = IMX500(args.model)
    intrinsics = imx500.network_intrinsics
    if not intrinsics:
        intrinsics = NetworkIntrinsics()
        intrinsics.task = "object detection"
    elif intrinsics.task != "object detection":
        print("Network is not an object detection task", file=sys.stderr)
        exit()

    # Override intrinsics from args
    for key, value in vars(args).items():
        if key == 'labels' and value is not None:
            with open(value, 'r') as f:
                intrinsics.labels = f.read().splitlines()
        elif hasattr(intrinsics, key) and value is not None:
            setattr(intrinsics, key, value)

    # Defaults
    if intrinsics.labels is None:
        with open("assets/coco_labels.txt", "r") as f:
            intrinsics.labels = f.read().splitlines()
    intrinsics.update_with_defaults()

    if args.print_intrinsics:
        print(intrinsics)
        exit()

    picam2 = Picamera2(imx500.camera_num)
    config = picam2.create_preview_configuration(controls={"FrameRate": intrinsics.inference_rate}, buffer_count=12)

    config["main"]["format"] = "XRGB8888"
    imx500.show_network_fw_progress_bar()
    picam2.start(config, show_preview=True)

    if intrinsics.preserve_aspect_ratio:
        imx500.set_auto_aspect_ratio()

    last_results = None
    picam2.pre_callback = draw_detections
    while True:
        last_results = parse_detections(picam2.capture_metadata())
