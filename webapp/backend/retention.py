"""retention.py: keep the database small.

1. Average the raw readings of each finished minute into readings_1min.
2. Delete raw readings that are older than the retention time (7 days).

The backend runs run_retention() every 10 minutes.
"""

from pathlib import Path

from database import get_db

# Calculate the last hour again at each run. Then readings that arrive late
# (after a reconnect) still go into their minute.
RECALC_S = 3600


def run_retention(path: Path, now: float, raw_days: float) -> dict[str, int]:
    current_minute = int(now // 60) * 60
    with get_db(path) as db:
        last = db.execute("SELECT MAX(minute) FROM readings_1min").fetchone()[0]
        start = 0 if last is None else int(last) - RECALC_S
        cur = db.execute(
            """
            INSERT OR REPLACE INTO readings_1min (node, minute, avg, min, max, n)
            SELECT node, CAST(ts / 60 AS INTEGER) * 60 AS m,
                   AVG(temperature_c), MIN(temperature_c), MAX(temperature_c), COUNT(*)
            FROM readings
            WHERE ts >= ? AND ts < ?
            GROUP BY node, m
            """,
            (start, current_minute),
        )
        aggregated = cur.rowcount
        cur = db.execute("DELETE FROM readings WHERE ts < ?", (now - raw_days * 86400,))
        deleted = cur.rowcount
        db.commit()
    return {"minutes_written": aggregated, "raw_deleted": deleted}
