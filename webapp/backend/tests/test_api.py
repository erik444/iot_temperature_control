from conftest import add_rows
from retention import run_retention


def test_health(client, bridges):
    data = client.get("/api/health").json()
    assert data["status"] == "ok"
    assert data["mqtt_connected"] is True
    assert data["raw_rows"] == 0
    assert bridges[0].started


def test_nodes_latest_value_per_node(client, settings, now):
    add_rows(
        settings.db_path,
        [(now - 20, "esp32", 20.0), (now - 2, "esp32", 21.5), (now - 3, "pi2", 23.0)],
    )
    data = client.get("/api/nodes").json()
    assert [(d["node"], d["temperature_c"]) for d in data] == [("esp32", 21.5), ("pi2", 23.0)]
    assert 1.5 <= data[0]["age_s"] <= 5


def test_readings_window_and_order(client, settings, now):
    add_rows(settings.db_path, [(now - 30, "a", 2.0), (now - 90, "a", 1.0), (now - 7200, "a", 0.0)])
    data = client.get("/api/readings", params={"node": "a", "minutes": 60}).json()
    assert [d["temperature_c"] for d in data] == [1.0, 2.0]


def test_readings_needs_node(client):
    assert client.get("/api/readings").status_code == 400


def test_readings_bad_minutes(client):
    assert client.get("/api/readings", params={"node": "a", "minutes": "x"}).status_code == 400


def test_history_joins_stored_and_new_minutes(client, settings, now):
    old = int(now // 60) * 60 - 600  # 10 minutes ago
    add_rows(settings.db_path, [(old + 1, "a", 10.0), (old + 2, "a", 12.0)])
    run_retention(settings.db_path, now=old + 120, raw_days=7)  # stores the old minute
    add_rows(settings.db_path, [(now - 1, "a", 30.0)])  # not stored yet
    data = client.get("/api/history", params={"node": "a", "hours": 1}).json()
    assert [round(d["avg"], 1) for d in data] == [11.0, 30.0]


def test_frontend_is_served(client):
    resp = client.get("/")
    assert resp.status_code == 200
    assert "dashboard" in resp.text
