"""database.py: SQLite access for the home-iot-web backend.

Usage:
    from database import get_db

    with get_db(path) as db:
        rows = db.execute("SELECT * FROM readings").fetchall()

Same pattern as obc_app/backend/database.py, but the caller gives the
path. The tests then use a temporary file.
"""

import sqlite3
from collections.abc import Iterator, Sequence
from contextlib import contextmanager
from dataclasses import dataclass
from pathlib import Path
from typing import Any

SCHEMA_PATH = Path(__file__).parent / "schema.sql"


@dataclass(frozen=True)
class Reading:
    ts: float
    node: str
    temperature_c: float


@contextmanager
def get_db(path: Path) -> Iterator[sqlite3.Connection]:
    conn = sqlite3.connect(path, timeout=10)
    conn.row_factory = sqlite3.Row
    try:
        yield conn
    finally:
        conn.close()


def init_db(path: Path) -> None:
    """Make the folder and the tables. WAL mode lets readers work during a write."""
    path.parent.mkdir(parents=True, exist_ok=True)
    with get_db(path) as db:
        db.execute("PRAGMA journal_mode=WAL")
        db.executescript(SCHEMA_PATH.read_text())


def insert_readings(path: Path, rows: Sequence[Reading]) -> None:
    """Write many readings in one transaction (one SD card write for all)."""
    with get_db(path) as db:
        db.executemany(
            "INSERT INTO readings (ts, node, temperature_c) VALUES (?, ?, ?)",
            [(r.ts, r.node, r.temperature_c) for r in rows],
        )
        db.commit()


# Latest reading of each node, with one index search for each node.
# The "nodes" part is a skip scan: it finds the next node name with one
# search in the index (node, ts), and does not read all rows.
# The old query "SELECT node, MAX(ts) ... GROUP BY node" read each row of the table.
# Phase 6 measured it on the Pi2 with 96,433 rows: 348 ms. This query: 0.3 ms.
LATEST_PER_NODE_SQL = """
WITH RECURSIVE nodes(node) AS (
    SELECT MIN(node) FROM readings
    UNION ALL
    SELECT (SELECT MIN(node) FROM readings WHERE node > nodes.node)
    FROM nodes WHERE nodes.node IS NOT NULL
)
SELECT r.node, r.ts, r.temperature_c
FROM nodes
JOIN readings r ON r.rowid = (
    SELECT rowid FROM readings WHERE node = nodes.node ORDER BY ts DESC LIMIT 1
)
ORDER BY r.node
"""


def latest_per_node(path: Path) -> list[dict[str, Any]]:
    with get_db(path) as db:
        rows = db.execute(LATEST_PER_NODE_SQL).fetchall()
    return [dict(r) for r in rows]


def raw_readings(path: Path, node: str, since: float) -> list[dict[str, Any]]:
    with get_db(path) as db:
        rows = db.execute(
            "SELECT ts, temperature_c FROM readings WHERE node = ? AND ts >= ? ORDER BY ts",
            (node, since),
        ).fetchall()
    return [dict(r) for r in rows]


def minute_history(path: Path, node: str, since: float) -> list[dict[str, Any]]:
    """1-minute averages since a time.

    The retention job writes readings_1min every 10 minutes. The newest
    minutes are not in that table yet, so this query also averages the raw
    rows after the last stored minute.
    """
    with get_db(path) as db:
        rows = db.execute(
            """
            SELECT minute, avg, min, max FROM readings_1min
            WHERE node = :node AND minute >= :since
            UNION ALL
            SELECT CAST(ts / 60 AS INTEGER) * 60 AS minute,
                   AVG(temperature_c), MIN(temperature_c), MAX(temperature_c)
            FROM readings
            WHERE node = :node
              AND ts >= MAX(:since, COALESCE(
                    (SELECT MAX(minute) + 60 FROM readings_1min WHERE node = :node), 0))
            GROUP BY minute
            ORDER BY minute
            """,
            {"node": node, "since": since},
        ).fetchall()
    return [dict(r) for r in rows]


def row_counts(path: Path) -> dict[str, int]:
    with get_db(path) as db:
        raw = db.execute("SELECT COUNT(*) FROM readings").fetchone()[0]
        minute = db.execute("SELECT COUNT(*) FROM readings_1min").fetchone()[0]
    return {"raw_rows": int(raw), "minute_rows": int(minute)}
