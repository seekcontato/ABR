/* Bloco de push constants comum aos 6 shaders (24 bytes).
 * Incluído via #include no topo de cada .comp — o gen_shaders.sh
 * compila a partir deste diretório para o include resolver.
 * O struct C equivalente (gpu_vulkan.c) tem EXATAMENTE este layout:
 * int32 dim, context, pos, vocab; float wsum, lr. */
layout(push_constant) uniform Push {
    int dim;
    int context;
    int pos;
    int vocab;
    float wsum;
    float lr;
} pc;
