import pytest

from mqtt_bridge import parse_message


def test_valid_message():
    r = parse_message("esp32-sensor-node/sensor", b'{"temperature_c":21.55}', 100.0)
    assert r is not None
    assert (r.ts, r.node, r.temperature_c) == (100.0, "esp32-sensor-node", 21.55)


def test_integer_value_is_accepted():
    r = parse_message("pi2-sensor-node/sensor", b'{"temperature_c":22}', 1.0)
    assert r is not None and r.temperature_c == 22.0


@pytest.mark.parametrize(
    "topic,payload",
    [
        ("esp32-sensor-node/status", b'{"temperature_c":21.0}'),  # wrong second level
        ("a/b/sensor", b'{"temperature_c":21.0}'),  # too many levels
        ("/sensor", b'{"temperature_c":21.0}'),  # empty node
        ("n/sensor", b"not json"),
        ("n/sensor", b"\xff\xfe"),  # not UTF-8
        ("n/sensor", b"[1, 2]"),  # not an object
        ("n/sensor", b'{"humidity":40}'),  # no temperature
        ("n/sensor", b'{"temperature_c":"21"}'),  # string
        ("n/sensor", b'{"temperature_c":true}'),  # bool
        ("n/sensor", b'{"temperature_c":NaN}'),
        ("n/sensor", b'{"temperature_c":200}'),  # out of sensor range
        ("n/sensor", b'{"temperature_c":-41}'),
    ],
)
def test_invalid_messages(topic, payload):
    assert parse_message(topic, payload, 1.0) is None
