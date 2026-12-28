#!/usr/bin/env bash
# Mide la memoria (PSS) de un programa abierto, sumando todos sus procesos.
# El PSS reparte la memoria compartida entre los programas que la usan.
#
#   ./medir-memoria.sh                 mide DOCText Plus
#   ./medir-memoria.sh DOCText         mide DOCText
#   ./medir-memoria.sh DOCText 0       lo mismo, sin esperar
#
# Espera 60 segundos de reposo, hace tres medidas y da la media.
# Solo lee: no cambia nada.
set -euo pipefail
export LC_ALL=C

nombre="${1:-doctextplus}"
espera="${2:-60}"
nombre="${nombre,,}"

# Procesos cuyo ejecutable se llama exactamente así (o con «-linux» al final).
raices=()
for d in /proc/[0-9]*; do
    exe="$(readlink "$d/exe" 2>/dev/null)" || continue
    exe="${exe% (deleted)}"
    exe="${exe##*/}"
    exe="${exe,,}"
    if [[ "${exe%-linux}" == "${nombre%-linux}" ]]; then
        raices+=("${d#/proc/}")
    fi
done
if (( ${#raices[@]} == 0 )); then
    echo "No hay ningún programa abierto que se llame «$nombre»." >&2
    exit 1
fi

# Los procesos de partida y todos sus hijos (WebKit abre varios), sin repetir.
arbol() {
    ps -e -o pid=,ppid= | awk -v raices="${raices[*]}" '
        { padre[$1] = $2 }
        END {
            n = split(raices, r, " ")
            for (i = 1; i <= n; i++) dentro[r[i]] = 1
            do {
                cambio = 0
                for (p in padre)
                    if (!(p in dentro) && (padre[p] in dentro)) { dentro[p] = 1; cambio = 1 }
            } while (cambio)
            for (p in dentro) if (p in padre) print p
        }' | sort -n
}

if (( espera > 0 )); then
    echo "Esperando $espera segundos. No toques el programa…"
    sleep "$espera"
fi

suma=0
for vuelta in 1 2 3; do
    total=0
    (( vuelta == 1 )) && echo "Procesos:"
    for pid in $(arbol); do
        if ! kb="$(awk '/^Pss:/ {print $2}' "/proc/$pid/smaps_rollup" 2>/dev/null)" || [[ -z "$kb" ]]; then
            [[ -d "/proc/$pid" ]] || continue
            echo "No se puede leer el proceso $pid: la medida no sería completa." >&2
            exit 1
        fi
        total=$(( total + kb ))
        if (( vuelta == 1 )); then
            printf '  %-18s %7.1f MB\n' "$(cat "/proc/$pid/comm" 2>/dev/null || echo '?')" \
                "$(awk -v k="$kb" 'BEGIN {print k * 1024 / 1e6}')"
        fi
    done
    if (( total == 0 )); then
        echo "El programa se ha cerrado durante la medida." >&2
        exit 1
    fi
    awk -v v="$vuelta" -v k="$total" 'BEGIN {printf "Medida %d: %.1f MB\n", v, k * 1024 / 1e6}'
    suma=$(( suma + total ))
    (( vuelta < 3 )) && sleep 5
done
awk -v k="$suma" 'BEGIN {printf "MEDIA: %.1f MB\n", k * 1024 / 3 / 1e6}'
