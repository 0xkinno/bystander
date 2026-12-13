#!/usr/bin/env python3
"""The 112 desk stand-in: a SIP user agent server that decodes every eCall.

    python -m psap.desk --out evidence/dev/run1 --port 5060 --http 8090

It answers each INVITE with the RFC 8147 acknowledgement, keeps one incident
per incident id however many times the car calls, and writes every message to
desk.jsonl. The call-taker's actions (ask for new data, choose a dispatch
level) are HTTP posts. The desk never chooses a dispatch level itself.
"""
from __future__ import annotations

import argparse
import asyncio
import base64
import json
import pathlib
import time
import uuid

from psap import msd, sip

DISPATCH_LEVELS = ("assess", "ambulance", "ambulance and fire", "all services")


class Desk(asyncio.DatagramProtocol):
    def __init__(self, out: pathlib.Path):
        self.out = out
        out.mkdir(parents=True, exist_ok=True)
        self.log_path = out / "desk.jsonl"
        self.incidents: dict[str, dict] = {}
        self.invites: dict[str, tuple[sip.Message, tuple]] = {}
        self.transport: asyncio.DatagramTransport | None = None
        self.accept_after = 0.0  # fault injection: ignore datagrams before this
        self.mute = 0  # fault injection: take this many INVITEs without answering

    def log(self, event: str, **fields) -> None:
        record = {"t": round(time.time(), 3), "event": event, **fields}
        with self.log_path.open("a", encoding="utf-8", newline="\n") as f:
            f.write(json.dumps(record, separators=(",", ":")) + "\n")

    def connection_made(self, transport) -> None:
        self.transport = transport

    def datagram_received(self, data: bytes, addr: tuple) -> None:
        if time.time() < self.accept_after:
            self.log("dropped", reason="desk unreachable (injected)", bytes=len(data))
            return
        try:
            message = sip.parse(data)
        except sip.Malformed as exc:
            self.log("malformed", reason=str(exc), bytes=len(data))
            return
        if message.method == "INVITE":
            self.on_invite(message, addr)
        elif message.method == "INFO":
            self.on_info(message)
        elif message.start.startswith("SIP/2.0"):
            self.log("response", status=message.start, cseq=message.headers.get("cseq"))
        else:
            self.log("ignored", start=message.start)

    def _msd_of(self, message: sip.Message) -> tuple[dict, sip.Part]:
        part = message.part(sip.MSD_TYPE)
        if part is None:
            raise ValueError("no MSD body part")
        return msd.decode(part.body), part

    def on_invite(self, message: sip.Message, addr: tuple) -> None:
        incident_id = message.headers.get("x-bystander-incident", "")
        call_id = message.headers.get("call-id", "")
        cid = f"ack-{uuid.uuid4().hex[:12]}@desk"
        try:
            if len(incident_id) != 32 or not call_id.startswith(incident_id):
                raise ValueError("incident id does not match Call-ID")
            decoded, part = self._msd_of(message)
        except Exception as exc:  # anything undecodable is refused, never shown
            self.log("rejected", incident=incident_id, reason=str(exc))
            part = message.part(sip.MSD_TYPE)
            ref = part.headers.get("content-id", "<>").strip("<>") if part else ""
            self.transport.sendto(sip.ok_with_ack(message, ref, False, cid), addr)
            return
        new = incident_id not in self.incidents
        incident = self.incidents.setdefault(incident_id, {
            "incident": incident_id, "first_seen": round(time.time(), 3),
            "attempts": 0, "updates": 0, "dispatch": None,
        })
        incident["attempts"] += 1
        incident["urn"] = message.start.split(" ")[1]
        incident["msd"] = decoded
        incident["msd_hex"] = part.body.hex()
        self.invites[incident_id] = (message, addr)
        self.log("invite", incident=incident_id, new_incident=new, attempt=incident["attempts"],
                 cseq=message.headers.get("cseq"), msd=decoded,
                 msd_b64=base64.b64encode(part.body).decode())
        if self.mute > 0:
            self.mute -= 1
            self.log("unanswered", incident=incident_id, reason="no reply (injected)")
            return
        self.transport.sendto(sip.ok_with_ack(message, part.headers.get("content-id", "<>").strip("<>"),
                                              True, cid), addr)

    def on_info(self, message: sip.Message) -> None:
        incident_id = message.headers.get("x-bystander-incident", "")
        incident = self.incidents.get(incident_id)
        try:
            decoded, part = self._msd_of(message)
        except Exception as exc:
            self.log("rejected", incident=incident_id, reason=str(exc))
            return
        if incident is None:
            self.log("rejected", incident=incident_id, reason="update for an unknown incident")
            return
        incident["updates"] += 1
        incident["msd"] = decoded
        incident["msd_hex"] = part.body.hex()
        self.log("msd_update", incident=incident_id, msd=decoded)

    # ---- what the call-taker does -----------------------------------------
    def request_new_msd(self, incident_id: str) -> bool:
        if incident_id not in self.invites:
            return False
        invite, addr = self.invites[incident_id]
        cseq = 1000 + self.incidents[incident_id]["updates"]
        self.transport.sendto(sip.info_request_msd(invite, cseq, f"req-{uuid.uuid4().hex[:12]}@desk"), addr)
        self.log("call_taker_requested_msd", incident=incident_id)
        return True

    def set_dispatch(self, incident_id: str, level: str) -> bool:
        if incident_id not in self.incidents or level not in DISPATCH_LEVELS:
            return False
        self.incidents[incident_id]["dispatch"] = level
        self.log("call_taker_dispatch", incident=incident_id, level=level)
        return True


async def _http(desk: Desk, reader, writer) -> None:
    """Just enough HTTP for the local live desk page."""
    try:
        request = (await reader.readline()).decode("latin-1").split()
        length = 0
        while True:
            line = await reader.readline()
            if line in (b"\r\n", b""):
                break
            if line.lower().startswith(b"content-length:"):
                length = min(int(line.split(b":")[1]), 4096)
        body = await reader.readexactly(length) if length else b""
        method, path = (request + ["", ""])[:2]
        status, payload = 404, {"error": "not found"}
        if method == "GET" and path == "/incidents":
            status, payload = 200, list(desk.incidents.values())
        elif method == "POST" and path in ("/request-msd", "/dispatch"):
            # A JSON content type forces a CORS preflight, which is refused below,
            # so another web page cannot drive the desk.
            data = json.loads(body or b"{}")
            ok = (desk.request_new_msd(data.get("incident", "")) if path == "/request-msd"
                  else desk.set_dispatch(data.get("incident", ""), data.get("level", "")))
            status, payload = (200 if ok else 400), {"ok": ok}
        out = json.dumps(payload).encode()
        writer.write(f"HTTP/1.1 {status} X\r\nContent-Type: application/json\r\n"
                     f"Content-Length: {len(out)}\r\nConnection: close\r\n\r\n".encode() + out)
        await writer.drain()
    except (ValueError, asyncio.IncompleteReadError, ConnectionError):
        pass
    finally:
        writer.close()


async def serve(out: pathlib.Path, port: int, http_port: int, host: str = "127.0.0.1",
                mute: int = 0) -> None:
    loop = asyncio.get_running_loop()
    desk = Desk(out)
    desk.mute = mute
    await loop.create_datagram_endpoint(lambda: desk, local_addr=(host, port))
    server = await asyncio.start_server(lambda r, w: _http(desk, r, w), "127.0.0.1", http_port)
    desk.log("listening", sip=f"{host}:{port}", http=f"127.0.0.1:{http_port}")
    print(f"desk: SIP udp {host}:{port}, live view http://127.0.0.1:{http_port}/incidents", flush=True)
    async with server:
        await server.serve_forever()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=pathlib.Path, default=pathlib.Path(".private/desk"))
    parser.add_argument("--port", type=int, default=5060)
    parser.add_argument("--http", type=int, default=8090)
    parser.add_argument("--mute", type=int, default=0, help="INVITEs to receive without answering")
    args = parser.parse_args()
    asyncio.run(serve(args.out, args.port, args.http, mute=args.mute))
