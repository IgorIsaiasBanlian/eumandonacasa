#!/usr/bin/env python3
"""Manda um comando para a V5 pela rede, com a mesma assinatura que a página usa.

Uso:  python3 ferramentas/comando.py http://192.168.1.99 admin status
      python3 ferramentas/comando.py http://192.168.1.99 admin l1
      python3 ferramentas/comando.py http://192.168.1.99 admin s1=1-1830-2300

A senha é pedida na hora (ou lida da variável de ambiente CASA_SENHA).

Copyright (C) 2026 Igor Isaias Banlian
SPDX-License-Identifier: GPL-3.0-only
"""
import getpass
import hashlib
import hmac
import json
import os
import sys
import urllib.error
import urllib.request


def pedir(url: str) -> tuple[int, dict]:
    try:
        with urllib.request.urlopen(url, timeout=10) as r:
            return r.status, json.load(r)
    except urllib.error.HTTPError as e:
        return e.code, json.load(e)


def comando(base: str, usuario: str, senha: str, cmd: str) -> tuple[int, dict]:
    chave = f"{usuario}:{senha}".encode()
    for _ in range(256):
        chave = hashlib.sha256(chave).digest()
    _, s = pedir(f"{base}/?n")
    for _ in range(4):
        instante = max(s["c"], s["u"] + 1)
        texto = f"{s['n']}:{instante}:{cmd}".encode()
        assinatura = hmac.new(chave, texto, "sha256").hexdigest()[:32]
        codigo, r = pedir(f"{base}/?{cmd}&n={s['n']}&c={instante}&k={assinatura}")
        if codigo != 409:  # 409: outro aparelho passou na frente; assina de novo
            break
        s = r
    return codigo, r


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    senha = os.environ.get("CASA_SENHA") or getpass.getpass("Senha: ")
    codigo, resposta = comando(sys.argv[1].rstrip("/"), sys.argv[2], senha, sys.argv[3])
    print(json.dumps(resposta, ensure_ascii=False, indent=2))
    sys.exit(codigo != 200)
