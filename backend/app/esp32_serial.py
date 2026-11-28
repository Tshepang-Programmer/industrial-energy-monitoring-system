import json
import threading
import time

import serial


# ESP32 USB serial configuration
ESP32_PORT = "COM11"
ESP32_BAUD = 115200
RESPONSE_TIMEOUT = 5.0

_serial_connection = None
_serial_lock = threading.Lock()


def get_serial_connection():
    """Open and reuse the ESP32 serial connection."""
    global _serial_connection

    if _serial_connection is None or not _serial_connection.is_open:
        _serial_connection = serial.Serial(
            port=ESP32_PORT,
            baudrate=ESP32_BAUD,
            timeout=0.2,
            write_timeout=2,
        )

        # Opening the port may reset the ESP32.
        time.sleep(3)
        _serial_connection.reset_input_buffer()

    return _serial_connection


def send_command(command: str) -> dict:
    """Send a command and wait for the ESP32's JSON response."""

    allowed_commands = {
        "STATUS",
        "FAN ON",
        "FAN OFF",
        "BULB ON",
        "BULB OFF",
    }

    command = command.strip().upper()

    if command not in allowed_commands:
        raise ValueError(f"Unsupported ESP32 command: {command}")

    with _serial_lock:
        connection = get_serial_connection()

        # Discard old serial output before sending the command.
        connection.reset_input_buffer()

        connection.write((command + "\n").encode("utf-8"))
        connection.flush()

        deadline = time.monotonic() + RESPONSE_TIMEOUT

        while time.monotonic() < deadline:
            raw_line = connection.readline()

            if not raw_line:
                continue

            line = raw_line.decode(
                "utf-8",
                errors="replace",
            ).strip()

            # Ignore ordinary diagnostic messages.
            if not line.startswith("{") or not line.endswith("}"):
                continue

            try:
                response = json.loads(line)
            except json.JSONDecodeError:
                continue

            # Accept only a response that looks like a command reply.
            if response.get("ok") is True:
                return response

            if "error" in response:
                raise RuntimeError(response["error"])

        raise TimeoutError(
            f"No JSON response received from ESP32 "
            f"for command '{command}' within "
            f"{RESPONSE_TIMEOUT} seconds."
        )


def close_serial_connection():
    """Close the serial connection when shutting down."""
    global _serial_connection

    with _serial_lock:
        if _serial_connection is not None and _serial_connection.is_open:
            _serial_connection.close()

        _serial_connection = None
