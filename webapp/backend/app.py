"""app.py: the home-iot-web backend (Starlette).

Run on the Mac:
    HOME_IOT_DB=./dev.db venv/bin/uvicorn app:app --port 8080
Run on Pi2: /etc/init.d/home-iot-web starts it as user homeiot on port 8080.
nftables on Pi2 redirects port 80 to 8080.

Routes:
    GET /api/health                      status and counters
    GET /api/nodes                       latest value of each node
    GET /api/readings?node=N&minutes=60  raw readings (maximum 6 hours)
    GET /api/history?node=N&hours=168    1-minute averages
    WS  /ws/live                         each new reading as JSON
    /                                    the built React frontend
"""

import asyncio
import contextlib
import logging
import logging.handlers
import time
from collections.abc import AsyncIterator, Awaitable, Callable
from contextlib import asynccontextmanager
from dataclasses import asdict
from typing import Any, Protocol

from starlette.applications import Starlette
from starlette.requests import Request
from starlette.responses import JSONResponse
from starlette.routing import Mount, Route, WebSocketRoute
from starlette.staticfiles import StaticFiles
from starlette.websockets import WebSocket, WebSocketDisconnect

import database
from config import Settings, load_settings
from database import Reading
from mqtt_bridge import MqttBridge
from retention import run_retention

log = logging.getLogger("home_iot_web")

MAX_RAW_MINUTES = 360
MAX_HISTORY_HOURS = 24 * 365


class Bridge(Protocol):
    """What the app needs from the MQTT side. Tests give a fake bridge."""

    connected: bool
    received: int
    rejected: int

    def start(self) -> None: ...
    def stop(self) -> None: ...
    def flush(self) -> int: ...


BridgeFactory = Callable[[Settings, Callable[[Reading], None]], Bridge]


class LiveHub:
    """Sends each reading to all open WebSocket connections.

    Each connection has its own queue. A slow client loses old readings,
    but it does not slow down the others.
    """

    def __init__(self) -> None:
        self._queues: set[asyncio.Queue[Reading]] = set()

    def subscribe(self) -> "asyncio.Queue[Reading]":
        q: asyncio.Queue[Reading] = asyncio.Queue(maxsize=100)
        self._queues.add(q)
        return q

    def unsubscribe(self, q: "asyncio.Queue[Reading]") -> None:
        self._queues.discard(q)

    def publish(self, reading: Reading) -> None:
        for q in self._queues:
            with contextlib.suppress(asyncio.QueueFull):
                q.put_nowait(reading)


async def _every(seconds: float, job: Callable[[], Awaitable[None]]) -> None:
    while True:
        await asyncio.sleep(seconds)
        try:
            await job()
        except Exception:
            log.exception("periodic job failed")


def _int_param(request: Request, name: str, default: int, low: int, high: int) -> int:
    raw = request.query_params.get(name)
    if raw is None:
        return default
    value = int(raw)  # ValueError -> 400 in the handler
    return max(low, min(high, value))


def create_app(settings: Settings, bridge_factory: BridgeFactory = MqttBridge) -> Starlette:
    hub = LiveHub()
    started = time.time()
    state: dict[str, Any] = {}

    @asynccontextmanager
    async def lifespan(app: Starlette) -> AsyncIterator[None]:
        database.init_db(settings.db_path)
        loop = asyncio.get_running_loop()

        def on_reading(reading: Reading) -> None:
            # Called in the paho thread. Give the reading to the event loop.
            loop.call_soon_threadsafe(hub.publish, reading)

        bridge = bridge_factory(settings, on_reading)
        state["bridge"] = bridge
        bridge.start()

        async def flush() -> None:
            await asyncio.to_thread(bridge.flush)

        async def retention() -> None:
            result = await asyncio.to_thread(
                run_retention, settings.db_path, time.time(), settings.raw_retention_days
            )
            log.info("retention: %s", result)

        tasks = [
            asyncio.create_task(_every(settings.commit_interval_s, flush)),
            asyncio.create_task(_every(settings.retention_interval_s, retention)),
        ]
        log.info("started, database %s", settings.db_path)
        try:
            yield
        finally:
            for task in tasks:
                task.cancel()
            await asyncio.to_thread(bridge.stop)

    def health(request: Request) -> JSONResponse:
        bridge: Bridge = state["bridge"]
        return JSONResponse(
            {
                "status": "ok",
                "mqtt_connected": bridge.connected,
                "messages_received": bridge.received,
                "messages_rejected": bridge.rejected,
                "uptime_s": round(time.time() - started),
                **database.row_counts(settings.db_path),
            }
        )

    def nodes(request: Request) -> JSONResponse:
        now = time.time()
        rows = database.latest_per_node(settings.db_path)
        for row in rows:
            row["age_s"] = round(now - row["ts"], 1)
        return JSONResponse(rows)

    def readings(request: Request) -> JSONResponse:
        node = request.query_params.get("node")
        if not node:
            return JSONResponse({"error": "parameter 'node' is required"}, status_code=400)
        try:
            minutes = _int_param(request, "minutes", 60, 1, MAX_RAW_MINUTES)
        except ValueError:
            return JSONResponse({"error": "'minutes' must be an integer"}, status_code=400)
        since = time.time() - minutes * 60
        return JSONResponse(database.raw_readings(settings.db_path, node, since))

    def history(request: Request) -> JSONResponse:
        node = request.query_params.get("node")
        if not node:
            return JSONResponse({"error": "parameter 'node' is required"}, status_code=400)
        try:
            hours = _int_param(request, "hours", 168, 1, MAX_HISTORY_HOURS)
        except ValueError:
            return JSONResponse({"error": "'hours' must be an integer"}, status_code=400)
        since = time.time() - hours * 3600
        return JSONResponse(database.minute_history(settings.db_path, node, since))

    async def live(websocket: WebSocket) -> None:
        await websocket.accept()
        queue = hub.subscribe()
        try:
            while True:
                reading = await queue.get()
                await websocket.send_json(asdict(reading))
        except WebSocketDisconnect:
            pass
        finally:
            hub.unsubscribe(queue)

    routes = [
        Route("/api/health", health),
        Route("/api/nodes", nodes),
        Route("/api/readings", readings),
        Route("/api/history", history),
        WebSocketRoute("/ws/live", live),
        # Last, so it does not hide the routes above. check_dir=False: the
        # API also works on the Mac before the frontend is built.
        Mount("/", app=StaticFiles(directory=settings.static_dir, html=True, check_dir=False)),
    ]
    app = Starlette(routes=routes, lifespan=lifespan)
    app.state.hub = hub
    return app


def _setup_logging(settings: Settings) -> None:
    logger = logging.getLogger("home_iot_web")
    logger.setLevel(logging.INFO)
    if settings.log_to_syslog:
        # On Pi2, start-stop-daemon discards stdout, so log to syslog.
        handler: logging.Handler = logging.handlers.SysLogHandler(address="/dev/log")
        handler.setFormatter(logging.Formatter("home-iot-web: %(name)s: %(message)s"))
    else:
        handler = logging.StreamHandler()
        handler.setFormatter(logging.Formatter("%(asctime)s %(name)s %(levelname)s %(message)s"))
    logger.addHandler(handler)


_settings = load_settings()
_setup_logging(_settings)
app = create_app(_settings)
