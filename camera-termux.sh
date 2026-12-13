#!/data/data/com.termux/files/usr/bin/sh
# ABR — captura de câmera no Termux (VM fase 4)
#
# Tira fotos em laço com termux-camera-photo, converte para PPM
# e coloca na pasta de quadros que o `abr visao --fluxo` observa.
# É código próprio alimentando o ABR com sinais — nenhum modelo
# externo entra no cérebro (regra do Sergio: não misturar
# modelos; o próprio ABR é o modelo).
#
# Limite honesto: foto em laço NÃO é vídeo 30fps. O
# termux-camera-photo leva alguns segundos por foto; a cadência
# real é ~1 quadro a cada poucos segundos.
#
# Uso:
#   sh camera-termux.sh [pasta] [intervalo_segundos] [camera]
# Padrão: pasta=quadros, intervalo=3, camera=0 (traseira).
# Encerra com Ctrl+C.
set -u

PASTA="${1:-quadros}"
INTERVALO="${2:-3}"
CAMERA="${3:-0}"

# --- checagens: nunca falhar em silêncio ---
if ! command -v termux-camera-photo >/dev/null 2>&1; then
    echo "ERRO: termux-camera-photo nao encontrado." >&2
    echo "Instale no Termux:  pkg install termux-api" >&2
    echo "E instale o app Termux:API (mesma fonte do Termux:" >&2
    echo "F-Droid ou GitHub), depois de permissao de camera" >&2
    echo "ao Termux:API em Configuracoes > Apps > Termux:API" >&2
    echo "> Permissoes > Camera. Ver CAMERA.md." >&2
    exit 1
fi

# Conversor JPEG -> PPM, na ordem de preferencia.
CONVERSOR=""
if command -v ffmpeg >/dev/null 2>&1; then
    CONVERSOR="ffmpeg"
elif command -v convert >/dev/null 2>&1; then
    CONVERSOR="convert"
elif command -v magick >/dev/null 2>&1; then
    CONVERSOR="magick"
elif command -v python3 >/dev/null 2>&1 && \
     python3 -c 'import PIL' >/dev/null 2>&1; then
    CONVERSOR="python3-pil"
fi
if [ -z "$CONVERSOR" ]; then
    echo "ERRO: nenhum conversor JPEG->PPM encontrado." >&2
    echo "Instale um deles no Termux (escolha um):" >&2
    echo "  pkg install ffmpeg" >&2
    echo "  pkg install imagemagick" >&2
    echo "  pkg install python && pip install pillow" >&2
    exit 1
fi
echo "camera-termux: conversor = $CONVERSOR"

mkdir -p "$PASTA" || {
    echo "ERRO: nao consegui criar a pasta '$PASTA'" >&2
    exit 1
}

converter() {
    # $1 = jpg de entrada, $2 = ppm de saida (temporario)
    case "$CONVERSOR" in
        ffmpeg)
            ffmpeg -v error -y -i "$1" \
                -vf scale=320:-2 "$2" ;;
        convert)
            convert "$1" -resize 320x "$2" ;;
        magick)
            magick "$1" -resize 320x "$2" ;;
        python3-pil)
            python3 - "$1" "$2" <<'PYEOF'
import sys
from PIL import Image
img = Image.open(sys.argv[1]).convert("RGB")
img.thumbnail((320, 320))
img.save(sys.argv[2])
PYEOF
            ;;
    esac
}

echo "camera-termux: fotografando a cada ${INTERVALO}s para" \
     "'$PASTA' (camera $CAMERA). Ctrl+C encerra."
echo "camera-termux: em outro terminal, rode o cerebro e a visao:"
echo "  ./abr servir            # plugins em 127.0.0.1:8081"
echo "  ./abr visao 8081 --fluxo $PASTA"

N=0
while :; do
    N=$((N + 1))
    # Nome com contador: ordem alfabetica = ordem no tempo.
    BASE=$(printf 'q%06d' "$N")
    JPG="$PASTA/.${BASE}.jpg"
    TMP="$PASTA/.${BASE}.ppm.tmp"
    PPM="$PASTA/${BASE}.ppm"
    if termux-camera-photo -c "$CAMERA" "$JPG" 2>/dev/null \
       && [ -s "$JPG" ]; then
        if converter "$JPG" "$TMP" && [ -s "$TMP" ]; then
            # Rename atomico: o fluxo so ve quadro completo.
            mv "$TMP" "$PPM"
            echo "camera-termux: quadro $PPM"
        else
            echo "AVISO: conversao falhou para $JPG" \
                 "(conversor $CONVERSOR); quadro pulado" >&2
            rm -f "$TMP"
        fi
        rm -f "$JPG"
    else
        echo "AVISO: termux-camera-photo falhou (permissao de" \
             "camera do Termux:API? app instalado? camera" \
             "$CAMERA existe?); tentando de novo em" \
             "${INTERVALO}s" >&2
        rm -f "$JPG" "$TMP"
    fi
    sleep "$INTERVALO"
done
