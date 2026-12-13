"""A small, strict SIP reader and writer for the 112 desk (RFC 3261, RFC 8147)."""
from __future__ import annotations

from dataclasses import dataclass, field

MAX_DATAGRAM = 8192


class Malformed(ValueError):
    pass


@dataclass
class Part:
    headers: dict[str, str]
    body: bytes


@dataclass
class Message:
    start: str
    headers: dict[str, str]
    body: bytes
    parts: list[Part] = field(default_factory=list)

    @property
    def method(self) -> str:
        return "" if self.start.startswith("SIP/2.0") else self.start.split(" ", 1)[0]

    def part(self, content_type: str) -> Part | None:
        want = content_type.lower()
        return next((p for p in self.parts if p.headers.get("content-type", "").lower() == want), None)


def _headers(block: bytes) -> dict[str, str]:
    out: dict[str, str] = {}
    for raw in block.split(b"\r\n"):
        if not raw:
            continue
        name, sep, value = raw.decode("utf-8", "strict").partition(":")
        if not sep:
            raise Malformed(f"bad header line {raw[:40]!r}")
        out[name.strip().lower()] = value.strip()
    return out


def parse(data: bytes) -> Message:
    if len(data) > MAX_DATAGRAM:
        raise Malformed("datagram too large")
    head, sep, body = data.partition(b"\r\n\r\n")
    if not sep:
        raise Malformed("no header terminator")
    start, _, rest = head.partition(b"\r\n")
    try:
        start_line = start.decode("ascii")
        headers = _headers(rest)
        length = int(headers.get("content-length", len(body)))
    except (UnicodeDecodeError, ValueError) as exc:
        raise Malformed(str(exc)) from exc
    if not start_line.endswith("SIP/2.0") and not start_line.startswith("SIP/2.0"):
        raise Malformed("not SIP/2.0")
    if length != len(body):
        raise Malformed(f"Content-Length {length} but {len(body)} bytes")
    message = Message(start_line, headers, body)
    ctype = headers.get("content-type", "")
    if ctype.lower().startswith("multipart/mixed"):
        boundary = ctype.partition("boundary=")[2].strip('"; ')
        if not boundary:
            raise Malformed("multipart without boundary")
        message.parts = _multipart(body, boundary.encode("ascii"))
    return message


def _multipart(body: bytes, boundary: bytes) -> list[Part]:
    delimiter = b"--" + boundary
    if not body.startswith(delimiter) or (delimiter + b"--") not in body:
        raise Malformed("multipart body is not closed")
    inner = body[len(delimiter):body.index(delimiter + b"--")]
    parts = []
    # The MSD part is binary, so split only on a delimiter that starts a line.
    for chunk in inner.split(b"\r\n" + delimiter):
        chunk = chunk.removeprefix(b"\r\n").removesuffix(b"\r\n")
        head, sep, payload = chunk.partition(b"\r\n\r\n")
        if not sep:
            raise Malformed("part without headers")
        parts.append(Part(_headers(head), payload))
    return parts


CONTROL_TYPE = "application/EmergencyCallData.Control+xml"
MSD_TYPE = "application/EmergencyCallData.eCall.MSD"


def _control_body(element: str, cid: str) -> bytes:
    xml = ('<?xml version="1.0" encoding="UTF-8"?>'
           '<EmergencyCallData.Control xmlns="urn:ietf:params:xml:ns:EmergencyCallData:control">'
           f"{element}</EmergencyCallData.Control>")
    return (f"--desk\r\nContent-Type: {CONTROL_TYPE}\r\nContent-ID: <{cid}>\r\n"
            f"Content-Disposition: by-reference\r\n\r\n{xml}\r\n--desk--\r\n").encode()


def _build(start: str, headers: list[tuple[str, str]], body: bytes) -> bytes:
    lines = [start] + [f"{k}: {v}" for k, v in headers] + [f"Content-Length: {len(body)}", "", ""]
    return "\r\n".join(lines).encode() + body


def ok_with_ack(request: Message, msd_cid: str, received: bool, cid: str) -> bytes:
    """200 OK to an INVITE carrying the RFC 8147 acknowledgement of the MSD."""
    flag = "true" if received else "false"
    headers = [(n, request.headers[n.lower()]) for n in ("Via", "From", "To", "Call-ID", "CSeq")
               if n.lower() in request.headers]
    headers += [("Call-Info", f"<cid:{cid}>;purpose=EmergencyCallData.Control"),
                ("Content-Type", "multipart/mixed; boundary=desk")]
    return _build("SIP/2.0 200 OK", headers, _control_body(f'<ack received="{flag}" ref="{msd_cid}"/>', cid))


def info_request_msd(invite: Message, cseq: int, cid: str) -> bytes:
    """INFO asking the vehicle for an updated MSD, inside the same dialog."""
    contact = invite.headers.get("contact", "<sip:car@localhost>").strip("<>")
    headers = [("To", invite.headers.get("from", "")), ("From", invite.headers.get("to", "")),
               ("Call-ID", invite.headers["call-id"]), ("CSeq", f"{cseq} INFO"),
               ("Info-Package", "EmergencyCallData.eCall.MSD"),
               ("Call-Info", f"<cid:{cid}>;purpose=EmergencyCallData.Control"),
               ("Content-Type", "multipart/mixed; boundary=desk")]
    return _build(f"INFO {contact} SIP/2.0", headers,
                  _control_body('<request action="send-data" datatype="eCall.MSD"/>', cid))
