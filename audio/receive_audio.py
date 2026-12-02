from http.server import BaseHTTPRequestHandler, HTTPServer
import wave
import math
import struct

SAMPLE_RATE = 16000
FRAME_MS = 20
FRAME_SIZE = SAMPLE_RATE * FRAME_MS // 1000

# VAD settings
SILENCE_DURATION_MS = 600
PADDING_MS = 300
MIN_SPEECH_MS = 200


def save_wav(filename, samples):
    audio = struct.pack(
        "<" + "h" * len(samples),
        *samples
    )

    with wave.open(filename, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(SAMPLE_RATE)
        wav.writeframes(audio)


def apply_noise_gate(samples):
    calibration_size = SAMPLE_RATE // 2
    calibration = samples[:calibration_size]

    if not calibration:
        return samples

    noise_rms = math.sqrt(
        sum(x * x for x in calibration) / len(calibration)
    )

    threshold = max(250, noise_rms * 1.8)

    print(f"Background level: {noise_rms:.0f}")
    print(f"Gate threshold: {threshold:.0f}")

    output = []
    previous_gain = 0.60

    attack = 0.7
    release = 0.25

    for start in range(0, len(samples), FRAME_SIZE):
        frame = samples[start:start + FRAME_SIZE]

        if not frame:
            continue

        rms = math.sqrt(
            sum(x * x for x in frame) / len(frame)
        )

        if rms < threshold:
            target_gain = 0.60

        elif rms < threshold * 2:
            target_gain = 0.60 + (
                0.40 * (rms - threshold) / threshold
            )

        else:
            target_gain = 1.0

        smoothing = (
            attack if target_gain > previous_gain
            else release
        )

        gain = (
            previous_gain * (1 - smoothing)
            + target_gain * smoothing
        )

        previous_gain = gain

        for sample in frame:
            value = int(sample * gain)
            value = max(-32768, min(32767, value))
            output.append(value)

    return output


def detect_speech(samples):

    # Calculate RMS for every 20 ms frame.
    levels = []

    for start in range(0, len(samples), FRAME_SIZE):
        frame = samples[start:start + FRAME_SIZE]

        if len(frame) < FRAME_SIZE:
            break

        rms = math.sqrt(
            sum(x * x for x in frame) / len(frame)
        )

        levels.append(rms)

    if not levels:
        return []

    # Estimate background from the quietest 30% of frames.
    sorted_levels = sorted(levels)

    quiet_count = max(1, len(sorted_levels) * 3 // 10)

    background = sum(
        sorted_levels[:quiet_count]
    ) / quiet_count

    # Speech must be sufficiently louder than background.
    threshold = max(400, background * 2.0)

    print(f"VAD background: {background:.0f}")
    print(f"VAD threshold: {threshold:.0f}")

    # Detect frames above threshold.
    active = [level > threshold for level in levels]

    # Fill short gaps between speech frames.
    max_gap = SILENCE_DURATION_MS // FRAME_MS

    i = 0

    while i < len(active):
        if active[i]:
            i += 1
            continue

        start = i

        while i < len(active) and not active[i]:
            i += 1

        gap_length = i - start

        if (
            gap_length <= max_gap
            and start > 0
            and i < len(active)
        ):
            active[start:i] = [True] * gap_length

    # Find continuous speech segments.
    padding = PADDING_MS // FRAME_MS
    minimum_frames = MIN_SPEECH_MS // FRAME_MS

    segments = []
    i = 0

    while i < len(active):

        if not active[i]:
            i += 1
            continue

        start = i

        while i < len(active) and active[i]:
            i += 1

        end = i

        if end - start >= minimum_frames:

            start = max(0, start - padding)
            end = min(len(active), end + padding)

            segments.append((
                start * FRAME_SIZE,
                min(end * FRAME_SIZE, len(samples))
            ))

    return segments


def extract_speech(samples, segments):

    speech = []

    for start, end in segments:
        speech.extend(samples[start:end])
        return speech


class AudioReceiver(BaseHTTPRequestHandler):

    def do_POST(self):

        size = int(self.headers["Content-Length"])
        audio = self.rfile.read(size)

        sample_count = len(audio) // 2

        samples = list(struct.unpack(
            "<" + "h" * sample_count,
            audio[:sample_count * 2]
        ))

        # 1. Save original recording.
        save_wav("microphone_original.wav", samples)

        # 2. Apply existing noise gate.
        gated = apply_noise_gate(samples)

        save_wav("microphone_gated.wav", gated)

        # 3. Detect speech.
        segments = detect_speech(gated)

        # 4. Extract detected speech.
        speech = extract_speech(gated, segments)

        save_wav("microphone_speech.wav", speech)

        print("\n===== VAD RESULTS =====")
        print(f"Received: {size} bytes")
        print(f"Speech segments: {len(segments)}")

        for index, (start, end) in enumerate(segments):
            duration = (end - start) / SAMPLE_RATE

            print(
                f"Segment {index + 1}: "
                f"{start / SAMPLE_RATE:.2f}s - "
                f"{end / SAMPLE_RATE:.2f}s "
                f"({duration:.2f}s)"
            )

        print("Saved original recording.")
        print("Saved gated recording.")
        print("Saved detected speech.")

        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"VAD processing complete!")


server = HTTPServer(("0.0.0.0", 8001), AudioReceiver)

print("Waiting for ESP32 microphone recording...")
server.serve_forever()