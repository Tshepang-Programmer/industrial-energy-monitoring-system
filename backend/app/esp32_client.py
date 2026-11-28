import json
import threading
import time

import serial


ESP32_PORT = "COM11"
ESP32_BAUD = 115200

_serial = None
_lock = threading.Lock()


def get_serial_connection():
    """Open the serial connection once and reuse it."""
    global _serial

    if _serial is None or not _serial.is_open:
        _serial = serial.Serial(
            port=ESP32_PORT,
            baudrate=ESP32_BAUD,
            timeout=0.5,
        )

        # Opening the port may reset the ESP32.
        time.sleep(3)
        _serial.reset_input_buffer()

    return _serial


def send_command(command: str) -> dict:
    """Send a command and return the ESP32's JSON response."""
    with _lock:
        connection = get_serial_connection()

        # Remove old input so we don't mistake log messages
        # for the response to this command.
        connection.reset_input_buffer()

        connection.write((command + "\n").encode("utf-8"))
        connection.flush()

        deadline = time.monotonic() + 5

        while time.monotonic() < deadline:
            line = connection.readline().decode("utf-8", errors="ignore").strip()

            # The ESP32 prints diagnostic logs too.
            # Its command responses are JSON.
            if line.startswith("{") and line.endswith("}"):
                try:
                    response = json.loads(line)

                    if "ok" in response:
                        return response

                except json.JSONDecodeError:
                    continue

        raise TimeoutError(f"No valid response from ESP32 for command: {command}")
