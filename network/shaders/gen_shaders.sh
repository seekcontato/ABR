#!/bin/sh
# Regenera network/gpu_vulkan_shaders.h a partir dos .comp deste
# diretório. Requer glslangValidator (pacote glslang-tools).
# Uso: make shaders   (ou: sh network/shaders/gen_shaders.sh)
set -e
cd "$(dirname "$0")"
OUT=../gpu_vulkan_shaders.h
{
  echo '/* GERADO por network/shaders/gen_shaders.sh — NÃO EDITE.'
  echo ' * SPIR-V dos shaders compute do backend Vulkan (fontes .comp'
  echo ' * ao lado deste script). Regenerar: make shaders */'
  echo '#ifndef ABR_GPU_VULKAN_SHADERS_H'
  echo '#define ABR_GPU_VULKAN_SHADERS_H'
  echo '#include <stdint.h>'
  echo '#include <stddef.h>'
} > "$OUT"
for k in k_hidden k_logits k_softmax k_dh k_update k_emb; do
  glslangValidator -V "$k.comp" -o "$k.spv"
  od -A n -t u4 -v "$k.spv" | tr -s ' ' '\n' | grep -v '^$' > "$k.words"
  {
    echo "static const uint32_t ${k}_spv[] = {"
    paste -s -d, "$k.words" | sed 's/^/    /'
    echo '};'
    echo "static const size_t ${k}_spv_len = sizeof(${k}_spv);"
  } >> "$OUT"
  rm -f "$k.spv" "$k.words"
done
echo '#endif /* ABR_GPU_VULKAN_SHADERS_H */' >> "$OUT"
echo "gerado: $OUT"
