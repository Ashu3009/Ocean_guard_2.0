import paho.mqtt.client as mqtt
import asyncio
from threading import Thread

class MQTTHandler:
    def __init__(self, callback):
        self.callback = callback
        self.client = mqtt.Client()
        self.client.on_connect = self.on_connect
        self.client.on_message = self.on_message
        self.loop = None

    def on_connect(self, client, userdata, flags, rc):
        print(f"MQTT Connected: {rc}")
        self.client.subscribe("oceanguard/images")

    def on_message(self, client, userdata, msg):
        """Receive image from ESP32"""
        try:
            # Try to parse JSON message with metadata
            import json
            message = json.loads(msg.payload.decode('utf-8'))

            # Decode base64 image
            import base64
            image_data = base64.b64decode(message.get('image', ''))
            mode = message.get('mode', 'live')  # 'manual' or 'live'

            print(f"Received {mode} image: {len(image_data)} bytes")

            # Process async with mode info
            if self.loop:
                asyncio.run_coroutine_threadsafe(
                    self.callback({'image': image_data, 'mode': mode}),
                    self.loop
                )
        except (json.JSONDecodeError, KeyError):
            # Fallback: raw binary image (backward compatibility)
            image_data = msg.payload
            print(f"Received legacy image: {len(image_data)} bytes")

            if self.loop:
                asyncio.run_coroutine_threadsafe(
                    self.callback({'image': image_data, 'mode': 'live'}),
                    self.loop
                )

    def start(self):
        """Start MQTT client"""
        self.loop = asyncio.get_event_loop()
        self.client.connect("localhost", 1883, 60)

        # Run in separate thread
        mqtt_thread = Thread(target=self.client.loop_forever)
        mqtt_thread.daemon = True
        mqtt_thread.start()

    def stop(self):
        """Stop MQTT client"""
        self.client.loop_stop()
        self.client.disconnect()
