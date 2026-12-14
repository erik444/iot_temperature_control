"""Tests for the database queries (results and query plans)."""

import database
from conftest import add_rows


def test_latest_per_node_many_nodes_and_rows(settings):
    database.init_db(settings.db_path)
    rows = []
    for node in ["c", "a", "b"]:
        rows += [(1000.0 + i, node, float(i)) for i in range(50)]
    # An older row that comes last: the newest ts must win, not the insert order.
    rows.append((900.0, "a", 99.0))
    add_rows(settings.db_path, rows)
    got = database.latest_per_node(settings.db_path)
    assert [(r["node"], r["ts"], r["temperature_c"]) for r in got] == [
        ("a", 1049.0, 49.0),
        ("b", 1049.0, 49.0),
        ("c", 1049.0, 49.0),
    ]


def test_latest_per_node_empty_table(settings):
    database.init_db(settings.db_path)
    assert database.latest_per_node(settings.db_path) == []


def test_latest_per_node_does_not_scan_the_table(settings):
    """The query must use index searches only. A full scan was 348 ms on the Pi2 (Phase 6)."""
    database.init_db(settings.db_path)
    with database.get_db(settings.db_path) as db:
        plan = [r[3] for r in db.execute("EXPLAIN QUERY PLAN " + database.LATEST_PER_NODE_SQL)]
    assert not any(step.startswith("SCAN readings") for step in plan), plan
