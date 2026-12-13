"""The C encoder and an unrelated ASN.1 compiler must agree, field for field."""
import ctypes
import random

from bench import lab
from psap import msd

ALPHABET = "0123456789ABCDEFGHJKLMNPRSTUVWXYZ"
IMPACTS = ("unknown", "none", "front", "rear", "driverSide", "nonDriverSide", "other")
PROPULSION = msd._PROPULSION


class Msd(ctypes.Structure):
    _fields_ = [
        ("message_id", ctypes.c_uint8), ("automatic", ctypes.c_uint8), ("test_call", ctypes.c_uint8),
        ("position_trusted", ctypes.c_uint8), ("vehicle_type", ctypes.c_uint8), ("vin", ctypes.c_char * 18),
        ("propulsion", ctypes.c_uint8), ("timestamp", ctypes.c_uint32), ("latitude_mas", ctypes.c_int32),
        ("longitude_mas", ctypes.c_int32), ("direction_2deg", ctypes.c_uint8), ("has_n1", ctypes.c_uint8),
        ("has_n2", ctypes.c_uint8), ("has_passengers", ctypes.c_uint8), ("passengers", ctypes.c_uint8),
        ("n1_dlat", ctypes.c_int16), ("n1_dlon", ctypes.c_int16), ("n2_dlat", ctypes.c_int16),
        ("n2_dlon", ctypes.c_int16), ("has_oad", ctypes.c_uint8), ("impact_location", ctypes.c_uint8),
        ("has_rollover", ctypes.c_uint8), ("rollover", ctypes.c_uint8), ("dv_range_limit_kmh", ctypes.c_uint8),
        ("dvx_kmh", ctypes.c_int16), ("dvy_kmh", ctypes.c_int16),
    ]


def random_msd(rng: random.Random) -> Msd:
    edge = lambda lo, hi: rng.choice((lo, hi, rng.randint(lo, hi)))
    m = Msd()
    m.message_id = edge(0, 255)
    m.automatic, m.test_call, m.position_trusted = (rng.randint(0, 1) for _ in range(3))
    m.vehicle_type = edge(1, 13)
    m.vin = "".join(rng.choice(ALPHABET) for _ in range(17)).encode()
    m.propulsion = edge(0, 63)
    m.timestamp = edge(0, 2**32 - 1)
    m.latitude_mas = edge(-2**31, 2**31 - 1)
    m.longitude_mas = edge(-2**31, 2**31 - 1)
    m.direction_2deg = edge(0, 255)
    m.has_n1, m.has_n2, m.has_passengers, m.has_oad = (rng.randint(0, 1) for _ in range(4))
    if m.has_n1:
        m.n1_dlat, m.n1_dlon = edge(-512, 511), edge(-512, 511)
    if m.has_n2:
        m.n2_dlat, m.n2_dlon = edge(-512, 511), edge(-512, 511)
    if m.has_passengers:
        m.passengers = edge(0, 255)
    if m.has_oad:
        m.impact_location = edge(0, 6)
        m.dv_range_limit_kmh = edge(100, 255)
        m.dvx_kmh, m.dvy_kmh = edge(-255, 255), edge(-255, 255)
    return m


def test_two_thousand_messages_decode_identically():
    lib = lab.load()
    encode = lib.bx_msd_encode
    encode.argtypes = [ctypes.POINTER(Msd), ctypes.c_char_p, ctypes.c_size_t]
    rng = random.Random(20261213)
    for _ in range(2000):
        m = random_msd(rng)
        out = ctypes.create_string_buffer(140)
        n = encode(ctypes.byref(m), out, 140)
        assert n > 0
        got = msd.decode(out.raw[:n])
        assert got["message_id"] == m.message_id
        assert got["automatic"] == bool(m.automatic) and got["test_call"] == bool(m.test_call)
        assert got["vin"] == m.vin.decode()
        assert got["propulsion"] == [p for i, p in enumerate(PROPULSION) if m.propulsion >> i & 1]
        assert got["timestamp"] == m.timestamp
        assert (got["latitude_mas"], got["longitude_mas"]) == (m.latitude_mas, m.longitude_mas)
        assert got["passengers"] == (m.passengers if m.has_passengers else None)
        want = [[m.n1_dlat, m.n1_dlon]] * m.has_n1 + [[m.n2_dlat, m.n2_dlon]] * m.has_n2
        assert got["recent"] == want
        if m.has_oad:
            info = got["triggering_incident"]
            assert info["impact"] == IMPACTS[m.impact_location]
            assert (info["delta_vx_kmh"], info["delta_vy_kmh"]) == (m.dvx_kmh, m.dvy_kmh)
            assert info["range_limit_kmh"] == m.dv_range_limit_kmh
        else:
            assert got["triggering_incident"] is None


def test_every_crash_record_produces_a_message_the_desk_can_read():
    lib = lab.load()
    for record in lab.records():
        result = lab.run(lib, lab.pulse_of(record))
        decoded = msd.decode(bytes.fromhex(result["msd_hex"]))
        assert decoded["automatic"] is True, record["test_no"]
        assert decoded["vin"] == "WVWZZZ3CZWE000001"
        assert abs(decoded["latitude"] - 53.9082) < 1e-4


def test_a_reset_before_the_pulse_is_complete_sends_no_crash_measurement():
    """A half-measured speed change reads as a small crash, so none is sent."""
    lib = lab.load()
    for record in lab.records():
        whole = lab.run(lib, lab.pulse_of(record))
        cut = lab.run(lib, lab.pulse_of(record), reset_ms=whole["trigger_ms"] + 10)
        assert whole["injury_band"], record["test_no"]
        assert cut["incidents"] == 1 and cut["injury_band"] == "", record["test_no"]
        assert len(cut["msd_hex"]) < len(whole["msd_hex"]), record["test_no"]
