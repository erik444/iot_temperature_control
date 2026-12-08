import database
from database import Reading


def test_websocket_gets_injected_reading(client, bridges):
    with client.websocket_connect("/ws/live") as ws:
        bridges[0].inject(Reading(ts=123.0, node="esp32", temperature_c=21.25))
        assert ws.receive_json() == {"ts": 123.0, "node": "esp32", "temperature_c": 21.25}


def test_flush_on_shutdown_writes_buffer(settings, client, bridges):
    bridges[0].inject(Reading(ts=1.0, node="esp32", temperature_c=20.0))
    client.__exit__(None, None, None)  # runs the lifespan shutdown -> bridge.stop() -> flush
    assert database.row_counts(settings.db_path)["raw_rows"] == 1
