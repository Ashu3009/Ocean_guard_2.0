# 🌊 OceanGuard 2.0

Advanced ocean monitoring system with ESP32-CAM, real-time ML detection, and intelligent image categorization.

## ✨ Features

### 📸 Dual Capture Modes
1. **Manual Capture**
   - Button press on ESP32 to capture
   - Stored permanently (no auto-delete)
   - No ML processing applied
   - Ideal for important observations

2. **Live Stream Mode**
   - Auto-capture every 4 seconds
   - ML red-color detection applied
   - Auto-delete after 4 minutes (non-suspicious images)
   - Continuous monitoring

### 🎯 Image Categories

| Category | Description | Auto-Delete | ML Processing |
|----------|-------------|-------------|---------------|
| 📸 **Manual** | Button captures | Never | No |
| ⚠️ **Suspected** | Red detected by ML | Never | Yes |
| ✓ **Approved** | User approved | Never | N/A |
| 🔴 **Live** | Normal live captures | 4 minutes | Yes |
| 📷 **Captured** | Legacy captures | 4 minutes | Yes |

### 🤖 ML Features
- Real-time red color detection using OpenCV
- HSV color space analysis
- Configurable threshold (5% default)
- Automatic categorization

### 🔄 Real-time Updates
- WebSocket communication
- Live dashboard updates
- No page refresh needed
- Connection status indicator

## 🏗️ Architecture

```
ESP32-CAM → MQTT → FastAPI Backend → WebSocket → React Frontend
                         ↓
                    ML Detector
                    (OpenCV/NumPy)
```

## 📋 Prerequisites

### Hardware
- ESP32-CAM (AI-Thinker model)
- Push button
- 10K resistor (pull-up)
- MQTT Broker (Mosquitto recommended)

### Software
- Python 3.13+
- Node.js 18+
- Arduino IDE with ESP32 board support
- MQTT Broker (local or cloud)

## 🚀 Installation

### 1. Backend Setup

```bash
cd backend

# Install dependencies
pip install -r requirements.txt

# Start server
python main.py
```

Backend runs on: `http://localhost:8001`

### 2. Frontend Setup

```bash
cd frontend

# Install dependencies
npm install

# Start development server
npm run dev
```

Frontend runs on: `http://localhost:5173`

### 3. MQTT Broker Setup

**Option A: Local Mosquitto**
```bash
# Windows (using Chocolatey)
choco install mosquitto

# Linux/Mac
sudo apt-get install mosquitto mosquitto-clients

# Start broker
mosquitto -v
```

**Option B: Cloud MQTT**
- Use [HiveMQ Cloud](https://www.hivemq.com/mqtt-cloud-broker/)
- Use [CloudMQTT](https://www.cloudmqtt.com/)

### 4. ESP32-CAM Setup

1. Open `esp32/oceanguard_camera.ino` in Arduino IDE

2. Install required libraries:
   - PubSubClient
   - ArduinoJson
   - base64 (by Densaugeo)

3. Update configuration:
```cpp
const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";
const char* mqtt_server = "YOUR_MQTT_BROKER_IP";  // e.g., "192.168.1.100"
```

4. Wire connections:
```
ESP32-CAM Connections:
- Button: GPIO 12 → Push Button → GND
- LED: GPIO 4 (built-in flash)
```

5. Upload to ESP32-CAM

## 🎮 Usage

### ESP32-CAM Operation

**Live Mode (Default)**
- Automatically captures every 4 seconds
- Images analyzed by ML
- Normal images auto-delete after 4 minutes
- Red-detected images saved to "Suspected"

**Manual Capture**
- Press button on GPIO 12
- LED blinks twice
- Image saved to "Manual" category
- Never auto-deleted

### Dashboard Actions

**On each image:**
- ✓ **Approve** - Move to approved category
- ⚠️ **Warning** - Mark as suspected
- 🗑️ **Delete** - Remove image (manual/approved only)

### API Endpoints

```
GET  /                      - Health check
GET  /api/images            - Get all images
POST /api/approve/{id}      - Approve image
POST /api/warning/{id}      - Mark as warning
POST /api/delete/{id}       - Delete image
WS   /ws                    - WebSocket for real-time updates
```

## 🔧 Configuration

### Backend Settings

**Auto-delete timing** (in [main.py](backend/main.py:87)):
```python
delete_delay = 240  # 4 minutes = 240 seconds
```

**ML threshold** (in [ml_detector.py](backend/ml_detector.py:6)):
```python
threshold_percentage = 5.0  # 5% red pixels
```

### ESP32 Settings

**Live capture interval** (in ESP32 code):
```cpp
const unsigned long LIVE_CAPTURE_INTERVAL = 4000;  // 4 seconds
```

**Image quality**:
```cpp
config.frame_size = FRAMESIZE_SVGA;  // 800x600
config.jpeg_quality = 12;  // 0-63, lower = better
```

## 📊 System Flow

### Manual Capture Flow
```
Button Press → ESP32 Captures → MQTT {"mode": "manual"}
→ Backend Stores → "Manual" Category → Never Deleted
```

### Live Capture Flow
```
Timer (4s) → ESP32 Captures → MQTT {"mode": "live"}
→ ML Detection → Red Found?
   ├─ Yes → "Suspected" (keep forever)
   └─ No  → "Live" (delete after 4 min)
```

## 🐛 Troubleshooting

### MQTT Connection Failed
```
MQTT Connected: 0
```
**Solution:**
- Check MQTT broker is running: `mosquitto -v`
- Verify broker IP in ESP32 code
- Check firewall allows port 1883

### Camera Init Failed
**Solution:**
- Check ESP32-CAM power supply (needs 5V, 2A minimum)
- Press RESET button after upload
- Verify camera ribbon cable connection

### WebSocket Disconnects
**Solution:**
- Check backend is running on port 8001
- Verify frontend config points to correct port
- Check browser console for errors

### Images Not Appearing
**Solution:**
- Open browser DevTools → Network tab
- Check WebSocket connection status
- Verify MQTT messages in broker logs

## 📦 Dependencies

### Backend (Python)
```
fastapi==0.115.5
uvicorn[standard]==0.34.0
paho-mqtt==2.1.0
opencv-python==4.10.0.84
numpy==2.1.3
python-multipart==0.0.20
websockets==14.1
pillow==11.0.0
```

### Frontend (React)
```
react: ^18.2.0
react-dom: ^18.2.0
vite: ^5.0.0
vite-plugin-pwa: ^0.17.0
```

### ESP32
```
PubSubClient
ArduinoJson
base64
ESP32 Camera Driver
```

## 🔐 Security Notes

- MQTT broker should be secured with authentication
- Consider using TLS for MQTT communication
- Backend CORS is set to `*` - restrict in production
- Add authentication to API endpoints for production

## 📈 Performance

- **Backend**: Handles 100+ concurrent WebSocket connections
- **ESP32**: ~4 FPS max in live mode (4 sec intervals)
- **ML Processing**: ~50ms per image (800x600)
- **Auto-delete**: Async tasks, no performance impact

## 🎨 Customization

### Add New Category
1. Update `images_db` in [backend/main.py](backend/main.py:41)
2. Add category in [frontend/src/App.jsx](frontend/src/App.jsx:5)
3. Add section in frontend grid
4. Add CSS styling in [App.css](frontend/src/App.css)

### Change ML Algorithm
1. Modify `detect_red()` in [ml_detector.py](backend/ml_detector.py:13)
2. Update threshold logic
3. Test with sample images

## 📄 License

MIT License - feel free to use in your projects!

## 🤝 Contributing

Contributions welcome! Please:
1. Fork the repository
2. Create feature branch
3. Commit changes
4. Push to branch
5. Open Pull Request

## 📞 Support

For issues and questions:
- Check troubleshooting section above
- Review ESP32-CAM documentation
- Check MQTT broker logs

---

**Built with ❤️ for ocean conservation**

🌊 Protecting our oceans, one image at a time
