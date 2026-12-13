"""Decode an MSD with asn1tools, a decoder that shares no code with the vehicle."""
from __future__ import annotations

import pathlib

import asn1tools

_SPEC = asn1tools.compile_files(str(pathlib.Path(__file__).with_name("msd.asn")), "uper")

_PROPULSION = ("gasolineTankPresent", "dieselTankPresent", "compressedNaturalGas",
               "liquidPropaneGas", "electricEnergyStorage", "hydrogenStorage")


def decode(data: bytes) -> dict:
    """Return a flat, readable view of one MSD. Raises on malformed input."""
    message = _SPEC.decode("ECallMessage", data)
    body = message["msd"]["msdStructure"]
    vin = body["vehicleIdentificationNumber"]
    location = body["vehicleLocation"]
    out = {
        "format_version": message["id"],
        "message_id": body["messageIdentifier"],
        "automatic": body["control"]["automaticActivation"],
        "test_call": body["control"]["testCall"],
        "position_trusted": body["control"]["positionCanBeTrusted"],
        "vehicle_type": body["control"]["vehicleType"],
        "vin": vin["isowmi"] + vin["isovds"] + vin["isovisModelyear"] + vin["isovisSeqPlant"],
        "propulsion": [k for k in _PROPULSION if body["vehiclePropulsionStorageType"].get(k)],
        "timestamp": body["timestamp"],
        "latitude_mas": location["positionLatitude"],
        "longitude_mas": location["positionLongitude"],
        "latitude": round(location["positionLatitude"] / 3_600_000, 6),
        "longitude": round(location["positionLongitude"] / 3_600_000, 6),
        "heading_deg": None if body["vehicleDirection"] > 179 else body["vehicleDirection"] * 2,
        "passengers": body.get("numberOfPassengers"),
        "recent": [
            [body[k]["latitudeDelta"], body[k]["longitudeDelta"]]
            for k in ("recentVehicleLocationN1", "recentVehicleLocationN2") if k in body
        ],
        "triggering_incident": None,
    }
    extra = message["msd"].get("optionalAdditionalData")
    if extra and extra["oid"] == b"\x08\x01":
        info = _SPEC.decode("INCINFO", extra["data"])
        out["triggering_incident"] = {
            "impact": info["locationOfImpact"],
            "range_limit_kmh": info["deltaV"]["rangeLimit"],
            "delta_vx_kmh": info["deltaV"]["deltaVX"],
            "delta_vy_kmh": info["deltaV"]["deltaVY"],
        }
    return out
