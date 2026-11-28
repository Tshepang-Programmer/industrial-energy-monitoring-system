from fastapi import APIRouter, HTTPException
from pydantic import BaseModel
from starlette.concurrency import run_in_threadpool

from app.esp32_serial import send_command


router = APIRouter(
    prefix="/api/icu",
    tags=["ICU Control"],
)


class DeviceControl(BaseModel):
    device: str
    state: str


@router.get("/status")
async def get_status():
    try:
        return await run_in_threadpool(send_command, "STATUS")
    except Exception as exc:
        raise HTTPException(
            status_code=503,
            detail=f"ESP32 communication failed: {exc}",
        ) from exc


@router.post("/control")
async def control_device(request: DeviceControl):
    device = request.device.lower().strip()
    state = request.state.lower().strip()

    if device not in {"fan", "bulb"}:
        raise HTTPException(
            status_code=400,
            detail="Device must be fan or bulb",
        )

    if state not in {"on", "off"}:
        raise HTTPException(
            status_code=400,
            detail="State must be on or off",
        )

    command = f"{device.upper()} {state.upper()}"

    try:
        result = await run_in_threadpool(send_command, command)
        return result

    except Exception as exc:
        raise HTTPException(
            status_code=503,
            detail=f"ESP32 communication failed: {exc}",
        ) from exc
