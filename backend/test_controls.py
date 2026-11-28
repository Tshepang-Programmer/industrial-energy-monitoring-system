from app.esp32_serial import send_command


def main():
    try:
        print("Turning fan ON...")
        print(send_command("FAN ON"))

        input("Check the fan. Press Enter to turn it OFF...")

        print(send_command("FAN OFF"))

        input("Press Enter to test the bulb...")

        print("Turning bulb ON...")
        print(send_command("BULB ON"))

        input("Check the bulb. Press Enter to turn it OFF...")

        print(send_command("BULB OFF"))

        print("Control tests completed.")

    except Exception as error:
        print(f"Control test failed: {error}")


if __name__ == "__main__":
    main()
