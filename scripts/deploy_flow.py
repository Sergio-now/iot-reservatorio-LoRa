#!/usr/bin/env python3
"""Implanta nodered/flows.json no Node-RED via Admin API, injetando o INFLUXDB_TOKEN do .env
nas credenciais do nó de configuração do InfluxDB (o Node-RED grava em /data/flows_cred.json)."""
import argparse
import json
import pathlib
import sys
import urllib.error
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent


def load_env(path: pathlib.Path) -> dict:
    env = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if line and not line.startswith("#") and "=" in line:
            key, value = line.split("=", 1)
            env[key.strip()] = value.strip().strip('"').strip("'")
    return env


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--url", default="http://127.0.0.1:1880", help="URL do Node-RED")
    parser.add_argument("--env", default=str(ROOT / ".env"), help="Caminho do arquivo .env")
    parser.add_argument("--flows", default=str(ROOT / "nodered" / "flows.json"), help="Fluxo a implantar")
    parser.add_argument("--config-node", default="cfg_influxdb_v2", help="ID do nó de configuração do InfluxDB")
    args = parser.parse_args()

    env = load_env(pathlib.Path(args.env))
    token = env.get("INFLUXDB_TOKEN", "")
    if not token or token.startswith("gere_"):
        sys.exit("ERRO: defina um INFLUXDB_TOKEN válido no .env antes de implantar o fluxo.")

    flows = json.loads(pathlib.Path(args.flows).read_text(encoding="utf-8"))
    config_nodes = [n for n in flows if n.get("id") == args.config_node]
    if not config_nodes:
        sys.exit(f"ERRO: nó de configuração '{args.config_node}' não encontrado em {args.flows}.")
    for node in config_nodes:
        node["credentials"] = {"token": token}

    request = urllib.request.Request(
        args.url.rstrip("/") + "/flows",
        data=json.dumps(flows).encode("utf-8"),
        method="POST",
        headers={"Content-Type": "application/json", "Node-RED-Deployment-Type": "full"},
    )
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            print(f"Fluxo implantado com sucesso (HTTP {response.status}).")
    except urllib.error.HTTPError as exc:
        sys.exit(f"ERRO HTTP {exc.code}: {exc.read().decode(errors='replace')}")
    except urllib.error.URLError as exc:
        sys.exit(f"ERRO: não foi possível conectar ao Node-RED em {args.url}: {exc.reason}")


if __name__ == "__main__":
    main()
