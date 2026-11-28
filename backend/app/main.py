from fastapi import FastAPI
from fastapi.middleware.cors import CORSMiddleware

from app.api.routes.devices import router as devices_router
from app.api.routes.readings import router as readings_router
from app.api.routes.icu import router as icu_router
from app.core.exceptions import global_exception_handler

app = FastAPI(
    title="Industrial Energy Monitoring System",
    description=(
        "IoT-based industrial energy monitoring and power quality analysis API"
    ),
    version="1.1.0",
)
app.include_router(icu_router)

app.add_middleware(
    CORSMiddleware,
    allow_origins=[
        "http://localhost:5173",
        "http://127.0.0.1:5173",
    ],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)

app.add_exception_handler(
    Exception,
    global_exception_handler,
)

# Register API routers

app.include_router(devices_router)
app.include_router(readings_router)
app.include_router(icu_router)


@app.get("/")
def root():
    return {"message": "Industrial Energy Monitoring API is running"}


@app.get("/health")
def health_check():
    return {"status": "healthy"}
