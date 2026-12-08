"""config.py: settings of the home-iot-web backend.

Each setting comes from an environment variable. The defaults are the
values for Pi2. For tests on the Mac, set HOME_IOT_DB to a local file.
"""

import os
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Settings:
    db_path: Path
    static_dir: Path
    broker_host: str
    broker_port: int
    topic: str
    raw_retention_days: float
    commit_interval_s: float
    retention_interval_s: float
    log_to_syslog: bool


def load_settings() -> Settings:
    here = Path(__file__).parent
    env = os.environ.get
    return Settings(
        db_path=Path(env("HOME_IOT_DB", "/var/lib/home-iot-web/readings.db")),
        static_dir=Path(env("HOME_IOT_STATIC", str(here / "static"))),
        broker_host=env("HOME_IOT_BROKER_HOST", "127.0.0.1"),
        broker_port=int(env("HOME_IOT_BROKER_PORT", "1883")),
        topic=env("HOME_IOT_TOPIC", "+/sensor"),
        raw_retention_days=float(env("HOME_IOT_RAW_DAYS", "7")),
        commit_interval_s=float(env("HOME_IOT_COMMIT_S", "5")),
        retention_interval_s=float(env("HOME_IOT_RETENTION_S", "600")),
        log_to_syslog=env("HOME_IOT_SYSLOG", "0") == "1",
    )
