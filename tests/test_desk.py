"""The car's SIP messages (C) against the desk (Python), over the real parsers."""
import ctypes
import json
import random

from bench import lab
from psap import msd
from psap.desk import Desk
from tests.cross.test_msd_cross import random_msd

INCIDENT = "6f1c429a0d3e4b719255c8147a209be2"


class Call(ctypes.Structure):
    _fields_ = [("local_ip", ctypes.c_char_p), ("local_port", ctypes.c_int), ("caller", ctypes.c_char_p),
                ("incident_hex", ctypes.c_char * 33), ("cseq", ctypes.c_uint32), ("automatic", ctypes.c_int),
                ("latitude_deg", ctypes.c_double), ("longitude_deg", ctypes.c_double)]


class Wire:
    def __init__(self):
        self.sent = []

    def sendto(self, data, addr):
        self.sent.append(data)


def car(cseq=1):
    return Call(b"10.0.2.15", 5062, b"+353000000000", INCIDENT.encode(), cseq, 1, 53.8541, -9.2985)


def build(lib, function, call, payload):
    out = ctypes.create_string_buffer(2048)
    n = function(ctypes.byref(call), payload, len(payload), out, len(out))
    assert n > 0
    return out.raw[:n]


def payload(lib) -> bytes:
    return bytes.fromhex(lab.run(lib, lab.pulse_of(lab.records()[0]))["msd_hex"])


def make(tmp_path):
    lib = lab.load()
    for name in ("bx_sip_invite", "bx_sip_info_msd"):
        getattr(lib, name).argtypes = [ctypes.POINTER(Call), ctypes.c_char_p, ctypes.c_size_t,
                                       ctypes.c_char_p, ctypes.c_size_t]
    lib.bx_sip_parse.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p]
    desk = Desk(tmp_path)
    desk.connection_made(Wire())
    return lib, desk


def events(desk):
    return [json.loads(line) for line in desk.log_path.read_text().splitlines()]


def test_two_attempts_are_one_incident_and_the_car_accepts_the_ack(tmp_path):
    lib, desk = make(tmp_path)
    data = payload(lib)
    for attempt in (1, 2):
        desk.datagram_received(build(lib, lib.bx_sip_invite, car(attempt), data), ("car", 5062))
    assert list(desk.incidents) == [INCIDENT]
    assert desk.incidents[INCIDENT]["attempts"] == 2
    assert desk.incidents[INCIDENT]["msd"] == msd.decode(data)
    reply = desk.transport.sent[-1]
    assert lib.bx_sip_parse(reply, len(reply), INCIDENT.encode()) == 1  # BX_SIP_OK_ACKED
    assert lib.bx_sip_parse(reply, len(reply), b"0" * 32) == 0


def test_call_taker_request_and_update(tmp_path):
    lib, desk = make(tmp_path)
    data = payload(lib)
    desk.datagram_received(build(lib, lib.bx_sip_invite, car(), data), ("car", 5062))
    assert desk.request_new_msd(INCIDENT)
    request = desk.transport.sent[-1]
    assert lib.bx_sip_parse(request, len(request), INCIDENT.encode()) == 4  # BX_SIP_REQUEST_MSD
    desk.datagram_received(build(lib, lib.bx_sip_info_msd, car(2), data), ("car", 5062))
    assert desk.incidents[INCIDENT]["updates"] == 1
    assert desk.set_dispatch(INCIDENT, "ambulance") and not desk.set_dispatch(INCIDENT, "autopilot")


def test_garbage_and_forgeries_open_nothing(tmp_path):
    lib, desk = make(tmp_path)
    good = build(lib, lib.bx_sip_invite, car(), payload(lib))
    rng = random.Random(3)
    for _ in range(400):
        broken = bytearray(good)
        for _ in range(rng.randint(1, 40)):
            broken[rng.randrange(len(broken))] = rng.randrange(256)
        desk.datagram_received(bytes(broken[: rng.randint(0, len(broken))]), ("x", 1))
    desk.datagram_received(b"INVITE urn:service:sos.ecall.automatic SIP/2.0\r\nContent-Length: 0\r\n\r\n", ("x", 1))
    assert all(i == INCIDENT for i in desk.incidents) or not desk.incidents
    assert any(e["event"] == "malformed" for e in events(desk))


def test_injected_outage_drops_datagrams(tmp_path):
    lib, desk = make(tmp_path)
    desk.accept_after = 2**40
    desk.datagram_received(build(lib, lib.bx_sip_invite, car(), payload(lib)), ("car", 5062))
    assert not desk.incidents and not desk.transport.sent
