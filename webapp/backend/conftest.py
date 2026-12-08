"""Test fixtures: a temporary database and a fake MQTT bridge."""

import time
from collections.abc import Callable, Iterator
from dataclasses import replace
from pathlib import Path

import pytest
from starlette.testclient import TestClient

import database
from app import create_app
from config import Settings, load_settings
from database import Reading


class FakeBridge:
    """Acts like MqttBridge, but without a broker. inject() acts like the paho thread."""

    def __init__(self, settings: Settings, on_reading: Callable[[Reading], None]) -> None:
        self.settings = settings
        self.on_reading = on_reading
        self.connected = True
        self.received = 0
        self.rejected = 0
        self.buffer: list[Reading] = []
        self.started = False

    def start(self) -> None:
        self.started = True

    def stop(self) -> None:
        self.flush()

    def flush(self) -> int:
        rows, self.buffer = self.buffer, []
        if rows:
            database.insert_readings(self.settings.db_path, rows)
        return len(rows)

    def inject(self, reading: Reading) -> None:
        self.buffer.append(reading)
        self.received += 1
        self.on_reading(reading)


@pytest.fixture
def settings(tmp_path: Path) -> Settings:
    static = tmp_path / "static"
    static.mkdir()
    (static / "index.html").write_text("<html>dashboard</html>")
    return replace(
        load_settings(),
        db_path=tmp_path / "test.db",
        static_dir=static,
        commit_interval_s=3600,
        retention_interval_s=3600,
    )


@pytest.fixture
def bridges() -> list[FakeBridge]:
    return []


@pytest.fixture
def client(settings: Settings, bridges: list[FakeBridge]) -> Iterator[TestClient]:
    def factory(s: Settings, on_reading: Callable[[Reading], None]) -> FakeBridge:
        b = FakeBridge(s, on_reading)
        bridges.append(b)
        return b

    app = create_app(settings, bridge_factory=factory)
    with TestClient(app) as c:  # "with" runs the lifespan (init_db, bridge start)
        yield c


@pytest.fixture
def now() -> float:
    return time.time()


def add_rows(db_path: Path, rows: list[tuple[float, str, float]]) -> None:
    database.insert_readings(db_path, [Reading(ts, node, t) for ts, node, t in rows])
