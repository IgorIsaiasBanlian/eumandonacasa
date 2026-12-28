#!/usr/bin/env python3
"""Comprime ferramentas/pagina.html e gera TrueExpert_RemoteAutomation_V5/pagina.h.

Uso:  python3 ferramentas/gerar_pagina.py            (gera o arquivo)
      python3 ferramentas/gerar_pagina.py --conferir (falha se estiver desatualizado)

Copyright (C) 2026 Igor Isaias Banlian
SPDX-License-Identifier: GPL-3.0-only
"""
import gzip
import re
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
ORIGEM = RAIZ / "ferramentas" / "pagina.html"
DESTINO = RAIZ / "TrueExpert_RemoteAutomation_V5" / "pagina.h"


def enxugar(html: str) -> str:
    """Tira comentários de bloco e recuos. Não mexe em mais nada."""
    html = re.sub(r"<!--.*?-->", "", html, flags=re.S)
    html = re.sub(r"/\*.*?\*/", "", html, flags=re.S)
    linhas = (linha.strip() for linha in html.splitlines())
    return "\n".join(linha for linha in linhas if linha) + "\n"


def gerar() -> str:
    pagina = enxugar(ORIGEM.read_text(encoding="utf-8")).encode("utf-8")
    dados = bytearray(gzip.compress(pagina, 9, mtime=0))
    dados[9] = 255  # "sistema desconhecido": mesmo resultado em qualquer computador
    linhas = [
        "  " + ",".join(str(b) for b in dados[i : i + 24]) for i in range(0, len(dados), 24)
    ]
    return (
        "// Gerado por ferramentas/gerar_pagina.py. Não edite: mude ferramentas/pagina.html.\n"
        f"// {len(pagina)} bytes, {len(dados)} depois do gzip.\n"
        "// SPDX-License-Identifier: GPL-3.0-only\n"
        "#pragma once\n\n#include <avr/pgmspace.h>\n\n"
        "static const uint8_t PAGINA_GZ[] PROGMEM = {\n" + ",\n".join(linhas) + "\n};\n"
    )


def conteudo(texto: str) -> bytes:
    """HTML guardado num pagina.h (compara o conteúdo, não a versão do zlib)."""
    corpo = texto.split("PROGMEM = {", 1)[1].split("}", 1)[0]
    return gzip.decompress(bytes(int(n) for n in corpo.split(",")))


if __name__ == "__main__":
    novo = gerar()
    if "--conferir" in sys.argv:
        if not DESTINO.exists() or conteudo(DESTINO.read_text(encoding="utf-8")) != conteudo(novo):
            sys.exit("pagina.h está desatualizado: rode python3 ferramentas/gerar_pagina.py")
        print("pagina.h está em dia")
    else:
        DESTINO.write_text(novo, encoding="utf-8", newline="\n")
        print(novo.splitlines()[1][3:])
