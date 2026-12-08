import database
from conftest import add_rows
from retention import run_retention

DAY = 86400
T0 = 1_800_000_000  # a fixed time, at a minute boundary


def test_aggregates_finished_minutes_only(settings):
    database.init_db(settings.db_path)
    add_rows(
        settings.db_path,
        [
            (T0 + 1, "a", 20.0),
            (T0 + 30, "a", 22.0),
            (T0 + 61, "a", 30.0),  # next minute
            (T0 + 125, "a", 99.0),  # current minute, not finished
        ],
    )
    result = run_retention(settings.db_path, now=T0 + 130, raw_days=7)
    assert result["minutes_written"] == 2
    with database.get_db(settings.db_path) as db:
        rows = [dict(r) for r in db.execute("SELECT * FROM readings_1min ORDER BY minute")]
    assert rows[0] == {"node": "a", "minute": T0, "avg": 21.0, "min": 20.0, "max": 22.0, "n": 2}
    assert rows[1]["minute"] == T0 + 60 and rows[1]["n"] == 1


def test_deletes_raw_rows_older_than_retention(settings):
    database.init_db(settings.db_path)
    now = T0 + 10 * DAY
    add_rows(settings.db_path, [(now - 8 * DAY, "a", 20.0), (now - 6 * DAY, "a", 21.0)])
    result = run_retention(settings.db_path, now=now, raw_days=7)
    assert result["raw_deleted"] == 1
    counts = database.row_counts(settings.db_path)
    assert counts["raw_rows"] == 1
    # The deleted reading is still in the 1-minute table.
    assert counts["minute_rows"] == 2


def test_run_twice_gives_same_result(settings):
    database.init_db(settings.db_path)
    add_rows(settings.db_path, [(T0 + 5, "a", 20.0), (T0 + 65, "b", 25.0)])
    run_retention(settings.db_path, now=T0 + 200, raw_days=7)
    run_retention(settings.db_path, now=T0 + 200, raw_days=7)
    assert database.row_counts(settings.db_path)["minute_rows"] == 2
