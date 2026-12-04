#!/usr/bin/env python3
"""Envia um pacote UDP PUSH_DATA no formato Semtech GWMP para testar ponta a ponta
a pipeline Node-RED -> InfluxDB -> Grafana sem depender do rádio LoRa.

Exemplo de uso:
    python3 scripts/test_semtech_udp.py --distancia 30 --volume 830
"""
import argparse
import base64
import json
import random
import socket
import time


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="127.0.0.1", help="Host/IP do Node-RED (padrão: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=1700, help="Porta UDP do Node-RED (padrão: 1700)")
    parser.add_argument("--distancia", type=float, default=35.2, help="Distância em cm (padrão: 35.2)")
    parser.add_argument("--volume", type=float, default=580.0, help="Volume em mL (padrão: 580.0)")
    parser.add_argument("--rssi", type=int, default=-62, help="RSSI simulado em dBm (padrão: -62)")
    parser.add_argument("--snr", type=float, default=9.5, help="SNR simulado em dB (padrão: 9.5)")
    parser.add_argument("--gateway-eui", default="AA555A0000000000", help="EUI do gateway em hex (16 chars)")
    args = parser.parse_args()

    inner = json.dumps(
        {"distancia_cm": args.distancia, "volume_ml": args.volume},
        separators=(",", ":"),
    ).encode("utf-8")
    b64_data = base64.b64encode(inner).decode("ascii")

    semtech_json = json.dumps(
        {
            "rxpk": [
                {
                    "tmst": int(time.monotonic() * 1e6) & 0xFFFFFFFF,
                    "chan": 0,
                    "rfch": 0,
                    "freq": 903.9,
                    "stat": 1,
                    "modu": "LORA",
                    "datr": "SF7BW125",
                    "codr": "4/5",
                    "lsnr": args.snr,
                    "rssi": args.rssi,
                    "size": len(inner),
                    "data": b64_data,
                }
            ]
        },
        separators=(",", ":"),
    ).encode("utf-8")

    token_hi = random.randint(0, 255)
    token_lo = random.randint(0, 255)
    header = bytes([0x02, token_hi, token_lo, 0x00]) + bytes.fromhex(args.gateway_eui)
    packet = header + semtech_json

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sent = sock.sendto(packet, (args.host, args.port))

    print(f"Enviados {sent} bytes UDP PUSH_DATA para {args.host}:{args.port}")
    print(f"Payload interno: {inner.decode('utf-8')} (base64: {b64_data})")


if __name__ == "__main__":
    main()
