
from http.server import BaseHTTPRequestHandler, HTTPServer
from datetime import datetime
from pathlib import Path
import wave
import webrtcvad
from pathlib import Path

from faster_whisper import WhisperModel

# ==========================================
# AUDIO CONFIGURATION
# ==========================================

SAMPLE_RATE = 16000
CHANNELS = 1
SAMPLE_WIDTH = 2

# ==========================================
# WEBRTC VAD CONFIGURATION
# ==========================================

FRAME_MS = 20
FRAME_BYTES = SAMPLE_RATE * FRAME_MS // 1000 * SAMPLE_WIDTH

VAD_MODE = 2
PADDING_FRAMES = 15
START_RATIO = 0.8
SILENCE_FRAMES = 30

vad = webrtcvad.Vad(VAD_MODE)
recording_number = 0

FOLDER = Path(__file__).parent
RECORDS_FOLDER = FOLDER / "records"
RECORDS_FOLDER.mkdir(exist_ok=True)

latest_original_file = None

# ==========================================
# WHISPER CONFIGURATION
# ==========================================

MODEL_SIZE = "base"

print("\nLoading Whisper model...")

model = None

try:
    model = WhisperModel(
        MODEL_SIZE,
        device="cpu",
        compute_type="int8"
    )
    print("Whisper is ready!")
except Exception as e:
    print("Whisper could not load:", e)
    print("Audio recording will still work.")

# Save files beside this Python script.
FOLDER = Path(__file__).parent


# ==========================================
# SAVE WAV
# ==========================================

def save_wav(filename, audio):
    with wave.open(str(filename), "wb") as wav:
        wav.setnchannels(CHANNELS)
        wav.setsampwidth(SAMPLE_WIDTH)
        wav.setframerate(SAMPLE_RATE)
        wav.writeframes(audio)


# ==========================================
# SPEECH DETECTION
# ==========================================

def detect_speech(audio):
    frames = []

    for i in range(0, len(audio) - FRAME_BYTES + 1, FRAME_BYTES):
        frames.append(audio[i:i + FRAME_BYTES])

    segments = []
    candidate = []
    speech_segment = []

    triggered = False
    silence_count = 0

    for frame in frames:
        is_speech = vad.is_speech(frame, SAMPLE_RATE)

        if not triggered:
            candidate.append((frame, is_speech))

            if len(candidate) > PADDING_FRAMES:
                candidate.pop(0)

            voiced = sum(1 for _, state in candidate if state)

            if (
                len(candidate) == PADDING_FRAMES
                and voiced >= int(PADDING_FRAMES * START_RATIO)
            ):
                triggered = True
                speech_segment = [f for f, _ in candidate]
                candidate.clear()
                silence_count = 0

        else:
            speech_segment.append(frame)

            if is_speech:
                silence_count = 0
            else:
                silence_count += 1

            if silence_count >= SILENCE_FRAMES:
                remove_count = silence_count - PADDING_FRAMES

                if remove_count > 0:
                    speech_segment = speech_segment[:-remove_count]

                if speech_segment:
                    segments.append(b"".join(speech_segment))

                speech_segment = []
                candidate.clear()
                triggered = False
                silence_count = 0

    if triggered and speech_segment:
        remove_count = max(0, silence_count - PADDING_FRAMES)

        if remove_count:
            speech_segment = speech_segment[:-remove_count]

        if speech_segment:
            segments.append(b"".join(speech_segment))

    return segments


# ==========================================
# AUTOMATIC TRANSCRIPTION
# ==========================================

def transcribe_audio(audio_file):
    if model is None:
        print("Whisper is not loaded.")
        return

    print("\n========== WHISPER TRANSCRIPTION ==========")
    print("Transcribing:", audio_file.name)

    try:
        segments, info = model.transcribe(
            str(audio_file),
            beam_size=1,
            vad_filter=False
        )

        transcription_parts = []

        print("Detected language:", info.language)
        print("\n--- TRANSCRIPTION ---")

        for segment in segments:
            text = segment.text.strip()

            if text:
                print(text)
                transcription_parts.append(text)

        transcription = " ".join(transcription_parts).strip()

        print("\n--- COMPLETE TEXT ---")
        print(transcription if transcription else "[No text recognized]")

        text_file = audio_file.parent / "transcription.txt"
        text_file.write_text(transcription, encoding="utf-8")

        print("Saved text:", text_file)

    except Exception as e:
        print("TRANSCRIPTION ERROR:", repr(e))

    print("===========================================\n")


# ==========================================
# ESP32 AUDIO RECEIVER
# ==========================================

class AudioReceiver(BaseHTTPRequestHandler):

    def do_POST(self):
        global recording_number, latest_original_file

        if self.path != "/upload":
            self.send_error(404)
            return

        size = int(self.headers.get("Content-Length", 0))

        if size <= 0:
            self.send_error(400, "Empty recording")
            return

        audio = self.rfile.read(size)

        if len(audio) != size:
            self.send_error(400, "Incomplete recording")
            return

        recording_number += 1

        timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        prefix = f"{timestamp}_{recording_number:03d}"

        # Create a separate folder for this recording.
        record_folder = RECORDS_FOLDER / prefix
        record_folder.mkdir(parents=True, exist_ok=True)

        # Save original recording.
        original_file = record_folder / "original.wav"
        save_wav(original_file, audio)

        latest_original_file = original_file

        # Detect speech.
        segments = detect_speech(audio)
        speech_audio = b"".join(segments)

        print("\n========== AUDIO RECEIVED ==========")
        print("Recording folder:", record_folder)
        print("Original: original.wav")
        print(f"Original duration: {size / (SAMPLE_RATE * 2):.2f} seconds")

        speech_file = None

        if speech_audio:
            speech_file = record_folder / "speech.wav"
            save_wav(speech_file, speech_audio)

            duration = len(speech_audio) / (SAMPLE_RATE * 2)

            print("Speech: speech.wav")
            print(f"Detected speech: {duration:.2f} seconds")
            print(f"Speech segments: {len(segments)}")
        else:
            print("No speech detected.")

        print("====================================\n")

        # Respond to ESP32 before transcription.
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b"Audio received!")
        self.wfile.flush()

        # Automatically transcribe.
        if speech_file is not None:
            transcribe_audio(speech_file)

    def do_GET(self):
        global latest_original_file

        if self.path != "/latest":
            self.send_error(404)
            return

        if latest_original_file is None or not latest_original_file.exists():
            self.send_error(404, "No recording available")
            return

        try:
            audio = latest_original_file.read_bytes()

            self.send_response(200)
            self.send_header("Content-Type", "audio/wav")
            self.send_header("Content-Length", str(len(audio)))
            self.end_headers()

            self.wfile.write(audio)

            print(
                "\nSent recording to ESP32:",
                latest_original_file.parent.name
            )

        except Exception as e:
            print("DOWNLOAD ERROR:", repr(e))
            self.send_error(500, "Could not send audio")

    def log_message(self, format, *args):
        print(f"HTTP: {args[0]}")


# ==========================================
# START SERVER
# ==========================================

server = HTTPServer(("0.0.0.0", 8001), AudioReceiver)

print("====================================")
print(" ROBOT AUTOMATIC AUDIO TRANSCRIBER")
print(" Listening on port 8001")
print(" Waiting for ESP32 recordings...")
print("====================================")

server.serve_forever()
