from app.esp32_serial import send_command

try:
    response = send_command("STATUS")
    print("ESP32 responded successfully:")
    print(response)

except Exception as error:
    print("ESP32 communication failed:")
    print(error)
