from fastapi import FastAPI, WebSocket, File, UploadFile, Form
from fastapi.middleware.cors import CORSMiddleware
from contextlib import asynccontextmanager
import asyncio
import json
import base64
from datetime import datetime, timedelta
from typing import Dict, List, Optional
import uvicorn

from ml_detector import RedDetector
from storage_manager import StorageManager

# Storage Manager
storage = StorageManager()

@asynccontextmanager
async def lifespan(app: FastAPI):
    """Lifespan event handler for startup and shutdown"""
    global images_db

    # Startup
    print("Starting OceanGuard Backend...")
    print("HTTP Upload Mode - No MQTT needed!")

    # Load existing images from storage
    print("Loading images from storage...")
    images_db = storage.get_all_images()
    total_images = sum(len(images_db[cat]) for cat in images_db)
    print(f"Loaded {total_images} images from storage")

    # Cleanup expired images
    storage.cleanup_expired_images()

    yield

    print("OceanGuard Backend stopped")

app = FastAPI(lifespan=lifespan)

# CORS
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)

# Storage - Updated with manual and live captures
images_db: Dict[str, dict] = {
    "approved": {},      # Admin approved - safe
    "suspected": {},     # ML detected - red color detected
    "warned": {},        # Admin issued warning - coastguard action needed
    "captured": {},      # ML detected - normal captures (auto-delete 4 min)
    "manual": {},        # Manual captures - never auto-delete
    "live": {}           # Live mode - auto-delete 4 min
}

# WebSocket connections
active_connections: List[WebSocket] = []

# ML Detector
detector = RedDetector()

# Capture trigger flag for ESP32 remote capture
capture_trigger = {"should_capture": False, "triggered_at": None}


async def process_image(image_data: bytes, capture_mode: str = "live"):
    """Process incoming image (from HTTP upload or ESP32)"""
    timestamp = datetime.now()
    image_id = f"img_{int(timestamp.timestamp() * 1000)}"

    # Determine processing based on mode
    if capture_mode == "manual":
        # Manual capture - no ML, no auto-delete
        category = "manual"
        red_percentage = 0.0
        auto_delete = False
        delete_delay = None

    elif capture_mode == "live":
        # Live capture - apply ML detection
        has_red, red_percentage = detector.detect_red(image_data)

        if has_red:
            category = "suspected"
            auto_delete = False
            delete_delay = None
        else:
            category = "live"
            auto_delete = True
            delete_delay = 240  # 4 minutes
    else:
        # Default: treat as captured
        has_red, red_percentage = detector.detect_red(image_data)
        category = "suspected" if has_red else "captured"
        auto_delete = category == "captured"
        delete_delay = 240 if auto_delete else None

    # Store metadata
    image_obj = {
        "id": image_id,
        "timestamp": timestamp.isoformat(),
        "red_percentage": red_percentage,
        "category": category,
        "mode": capture_mode,
        "auto_delete": auto_delete
    }

    # Save to persistent storage
    storage.save_image(image_id, category, image_data, image_obj)

    # Add to in-memory cache with base64 for WebSocket broadcast
    image_obj_with_data = image_obj.copy()
    image_obj_with_data["image"] = base64.b64encode(image_data).decode('utf-8')
    images_db[category][image_id] = image_obj_with_data

    # Broadcast to connected clients
    await broadcast_update({
        "type": "new_image",
        "category": category,
        "data": image_obj_with_data
    })

    # Schedule auto-delete if needed
    if auto_delete and delete_delay:
        asyncio.create_task(auto_delete_image(image_id, category, delete_delay))

    return image_obj


async def auto_delete_image(image_id: str, category: str, delay_seconds: int):
    """Auto delete image after delay"""
    await asyncio.sleep(delay_seconds)

    if image_id in images_db.get(category, {}):
        # Delete from storage
        storage.delete_image(image_id, category)

        # Delete from memory
        del images_db[category][image_id]

        await broadcast_update({
            "type": "delete_image",
            "category": category,
            "image_id": image_id
        })


async def broadcast_update(message: dict):
    """Send update to all connected WebSocket clients"""
    for connection in active_connections:
        try:
            await connection.send_json(message)
        except:
            active_connections.remove(connection)


@app.get("/")
async def root():
    return {"status": "OceanGuard Backend Running"}


@app.get("/api/images")
async def get_images():
    """Get all images"""
    return images_db


@app.post("/api/upload")
async def upload_image(
    file: UploadFile = File(...),
    mode: str = Form(default="live")
):
    """
    Upload image endpoint for ESP32 and web uploads

    Args:
        file: Image file (JPEG)
        mode: 'manual' or 'live' (default: 'live')
    """
    try:
        # Read image data
        image_data = await file.read()

        # Process image
        result = await process_image(image_data, mode)

        print(f"Uploaded {mode} image: {result['id']} ({len(image_data)} bytes)")

        return {
            "status": "success",
            "image_id": result["id"],
            "category": result["category"],
            "red_percentage": result["red_percentage"]
        }

    except Exception as e:
        print(f"✗ Upload error: {e}")
        return {"status": "error", "message": str(e)}


@app.post("/api/approve/{image_id}")
async def approve_image(image_id: str):
    """Move image to approved"""
    for category in ["suspected", "captured", "live", "manual"]:
        if image_id in images_db[category]:
            # Move in storage
            storage.move_image(image_id, category, "approved")

            # Move in memory
            img = images_db[category].pop(image_id)
            img["category"] = "approved"
            img["auto_delete"] = False
            images_db["approved"][image_id] = img

            await broadcast_update({
                "type": "move_image",
                "from_category": category,
                "to_category": "approved",
                "data": img
            })
            return {"status": "approved"}

    return {"error": "Image not found"}


@app.post("/api/warning/{image_id}")
async def mark_warning(image_id: str):
    """Move image to warned (official warning issued)"""
    for category in ["suspected", "captured", "approved", "live", "manual"]:
        if image_id in images_db[category]:
            # Move in storage
            storage.move_image(image_id, category, "warned")

            # Move in memory
            img = images_db[category].pop(image_id)
            img["category"] = "warned"
            img["auto_delete"] = False
            images_db["warned"][image_id] = img

            await broadcast_update({
                "type": "move_image",
                "from_category": category,
                "to_category": "warned",
                "data": img
            })
            return {"status": "warned"}

    return {"error": "Image not found"}


@app.post("/api/delete/{image_id}")
async def delete_image(image_id: str):
    """Manually delete an image"""
    for category in images_db.keys():
        if image_id in images_db[category]:
            # Delete from storage
            storage.delete_image(image_id, category)

            # Delete from memory
            del images_db[category][image_id]

            await broadcast_update({
                "type": "delete_image",
                "category": category,
                "image_id": image_id
            })
            return {"status": "deleted"}

    return {"error": "Image not found"}


@app.post("/api/trigger-capture")
async def trigger_capture():
    """Trigger ESP32 to capture an image remotely"""
    global capture_trigger
    capture_trigger["should_capture"] = True
    capture_trigger["triggered_at"] = datetime.now().isoformat()
    print("Remote capture triggered from frontend")
    return {"status": "triggered", "message": "ESP32 will capture on next check"}


@app.get("/api/check-trigger")
async def check_trigger():
    """ESP32 polls this to check if it should capture"""
    global capture_trigger
    should_capture = capture_trigger["should_capture"]

    if should_capture:
        # Reset flag after ESP32 reads it
        capture_trigger["should_capture"] = False
        print("ESP32 checked trigger: capture requested")
        return {"capture": True}

    return {"capture": False}


@app.websocket("/ws")
async def websocket_endpoint(websocket: WebSocket):
    """WebSocket for real-time updates"""
    await websocket.accept()
    active_connections.append(websocket)

    # Send current state
    await websocket.send_json({
        "type": "initial_state",
        "data": images_db
    })

    try:
        while True:
            await websocket.receive_text()
    except:
        active_connections.remove(websocket)


if __name__ == "__main__":
    uvicorn.run(app, host="0.0.0.0", port=8001)
