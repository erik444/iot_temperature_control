"""mqtt_bridge.py: receive sensor readings from mosquitto.

The paho-mqtt client runs in its own thread. For each valid message it
puts the reading in a buffer and calls on_reading(). The backend writes
the buffer to the database every few seconds with flush(). One write for
many readings gives fewer writes to the SD card.
"""

import json
import logging
import math
import threading
import time
from collections.abc import Callable
from typing import Any

import paho.mqtt.client as mqtt
from paho.mqtt.enums import CallbackAPIVersion

from config import Settings
from database import Reading, insert_readings

log = logging.getLogger("home_iot_web.mqtt")

# BMP280 measurement range. A value outside this range is a fault.
TEMP_MIN_C = -40.0
TEMP_MAX_C = 85.0


def parse_message(topic: str, payload: bytes, ts: float) -> Reading | None:
    """Return a Reading, or None if the topic or payload is not valid.

    Valid topic: "<node>/sensor". Valid payload: {"temperature_c": <number>}.
    """
    parts = topic.split("/")
    if len(parts) != 2 or parts[1] != "sensor" or not parts[0]:
        return None
    try:
        data = json.loads(payload)
    except (ValueError, UnicodeDecodeError):
        return None
    if not isinstance(data, dict):
        return None
    value = data.get("temperature_c")
    # bool is a subclass of int in Python, so exclude it.
    if isinstance(value, bool) or not isinstance(value, int | float):
        return None
    if not math.isfinite(value) or not TEMP_MIN_C <= value <= TEMP_MAX_C:
        return None
    return Reading(ts=ts, node=parts[0], temperature_c=float(value))


class MqttBridge:
    def __init__(self, settings: Settings, on_reading: Callable[[Reading], None]) -> None:
        self._settings = settings
        self._on_reading = on_reading
        self._lock = threading.Lock()
        self._buffer: list[Reading] = []
        self.connected = False
        self.received = 0
        self.rejected = 0
        self._client = mqtt.Client(CallbackAPIVersion.VERSION2, client_id="home-iot-web")
        self._client.reconnect_delay_set(min_delay=1, max_delay=30)
        self._client.on_connect = self._on_connect
        self._client.on_disconnect = self._on_disconnect
        self._client.on_message = self._on_message

    def start(self) -> None:
        # connect_async: the backend starts even when the broker is not ready yet.
        self._client.connect_async(self._settings.broker_host, self._settings.broker_port, 60)
        self._client.loop_start()

    def stop(self) -> None:
        self._client.disconnect()
        self._client.loop_stop()
        self.flush()

    def flush(self) -> int:
        """Write the buffered readings to the database. Return the number of rows."""
        with self._lock:
            rows, self._buffer = self._buffer, []
        if rows:
            insert_readings(self._settings.db_path, rows)
        return len(rows)

    def _on_connect(
        self, client: mqtt.Client, userdata: Any, flags: Any, reason_code: Any, properties: Any
    ) -> None:
        if reason_code.is_failure:
            log.warning("connect to broker failed: %s", reason_code)
            return
        self.connected = True
        client.subscribe(self._settings.topic)
        log.info("connected to broker, subscribed to %s", self._settings.topic)

    def _on_disconnect(
        self, client: mqtt.Client, userdata: Any, flags: Any, reason_code: Any, properties: Any
    ) -> None:
        self.connected = False
        log.warning("disconnected from broker: %s (will retry)", reason_code)

    def _on_message(self, client: mqtt.Client, userdata: Any, msg: mqtt.MQTTMessage) -> None:
        reading = parse_message(msg.topic, msg.payload, time.time())
        if reading is None:
            self.rejected += 1
            log.warning("rejected message on %s: %r", msg.topic, msg.payload[:80])
            return
        with self._lock:
            self._buffer.append(reading)
        self.received += 1
        self._on_reading(reading)
