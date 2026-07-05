#!/usr/bin/env python3
"""Test clangd go-to-definition via LSP."""

from __future__ import annotations

import json
import subprocess
import sys
import threading
import time
from pathlib import Path
from queue import Empty, Queue

ROOT = Path(__file__).resolve().parents[1]
CLANGD = ROOT / "Tools/clangd/clangd_18.1.3/bin/clangd.exe"
MAIN = ROOT / "User/app/main.c"


def read_messages(stream, out: Queue) -> None:
    while True:
        header = {}
        while True:
            line = stream.readline()
            if not line:
                out.put(None)
                return
            line = line.decode("utf-8", errors="replace").strip()
            if not line:
                break
            if ":" in line:
                k, v = line.split(":", 1)
                header[k.strip().lower()] = v.strip()
        length = int(header.get("content-length", 0))
        if length <= 0:
            continue
        body = stream.read(length)
        if not body:
            out.put(None)
            return
        out.put(json.loads(body.decode("utf-8")))


def request(proc, msg_id: int, method: str, params: dict, inbox: Queue, timeout: float = 45.0):
    payload = {"jsonrpc": "2.0", "id": msg_id, "method": method, "params": params}
    body = json.dumps(payload).encode("utf-8")
    proc.stdin.write(f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body)
    proc.stdin.flush()
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            msg = inbox.get(timeout=0.5)
        except Empty:
            continue
        if msg is None:
            break
        if msg.get("id") == msg_id:
            if "error" in msg:
                raise RuntimeError(msg["error"])
            return msg.get("result")
    raise TimeoutError(f"timeout: {method}")


def notify(proc, method: str, params: dict) -> None:
    payload = {"jsonrpc": "2.0", "method": method, "params": params}
    body = json.dumps(payload).encode("utf-8")
    proc.stdin.write(f"Content-Length: {len(body)}\r\n\r\n".encode("ascii") + body)
    proc.stdin.flush()


def find_symbol_pos(text: str, symbol: str) -> tuple[int, int]:
    for i, line in enumerate(text.splitlines()):
        idx = line.find(symbol)
        if idx >= 0:
            return i, idx
    raise ValueError(f"symbol not found: {symbol}")


def norm_path(uri: str) -> str:
    p = uri
    if p.startswith("file:///"):
        p = p[8:]
    elif p.startswith("file://"):
        p = p[7:]
    return p.replace("\\", "/").lower()


def main() -> int:
    text = MAIN.read_text(encoding="utf-8")
    line, char = find_symbol_pos(text, "DHT11_Init")
    uri = MAIN.as_uri()

    proc = subprocess.Popen(
        [str(CLANGD), f"--compile-commands-dir={ROOT}", "--background-index", "--log=error"],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        cwd=str(ROOT),
    )
    inbox: Queue = Queue()
    threading.Thread(target=read_messages, args=(proc.stdout, inbox), daemon=True).start()

    try:
        request(
            proc,
            1,
            "initialize",
            {
                "processId": None,
                "rootUri": ROOT.as_uri(),
                "capabilities": {},
            },
            inbox,
        )
        notify(proc, "initialized", {})
        notify(
            proc,
            "textDocument/didOpen",
            {
                "textDocument": {
                    "uri": uri,
                    "languageId": "c",
                    "version": 1,
                    "text": text,
                }
            },
        )

        time.sleep(3)
        result = request(
            proc,
            2,
            "textDocument/definition",
            {
                "textDocument": {"uri": uri},
                "position": {"line": line, "character": char + 2},
            },
            inbox,
            timeout=60,
        )

        if not result:
            print("FAIL: null definition")
            return 1

        items = result if isinstance(result, list) else [result]
        ok = False
        for item in items:
            u = item.get("uri") or item.get("targetUri", "")
            r = item.get("range") or item.get("targetSelectionRange") or {}
            sl = r.get("start", {}).get("line", -1) + 1
            print(f"  -> {u} line {sl}")
            if "dht11/bsp_dht11.c" in norm_path(u):
                ok = True

        if ok:
            print("PASS")
            return 0
        print("FAIL: definition not in bsp_dht11.c")
        return 1
    finally:
        proc.terminate()


if __name__ == "__main__":
    sys.exit(main())
