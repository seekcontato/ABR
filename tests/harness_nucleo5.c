/* ABR — harness do núcleo compacto 5M (não faz parte do `make test`:
 * materializa 5M/100M de sinapses).
 *
 * Demonstra: divisão 50/45/5, crescimento de 327.680 em 327.680 por
 * degrau, degraus = floor(sqrt(livros)), trava no teto (4 degraus /
 * 512 MiB) e reciclagem/poda.
 *
 * Compilar: cc -std=c11 -Wall -Wextra -O2 -I. -o /tmp/harness_nucleo5 \
 *           tests/harness_nucleo5.c core/nucleo5.c -lm
 */
#include <stdio.h>
#include <sys/resource.h>
#include "core/nucleo5.h"

static double mib(size_t b)
{
    return (double)b / 1048576.0;
}

int main(void)
{
    Nucleo5 n;
    int i;
    struct rusage ru;

    n5_init(&n);
    printf("== semeadura 5M\n");
    if (n5_semear(&n, 5000000) != 0) {
        printf("FALHOU semear\n");
        return 1;
    }
    printf("neurônios %zu | sinapses %zu | bytes %.2f MiB (est %.2f MiB)\n",
           n5_n_neuronios(&n), n5_n_sinapses(&n), mib(n5_bytes(&n)),
           mib(n5_bytes_estimados(5000000)));
    printf("regiões: ativação %zu/%zu | memória %zu/%zu | tokens %zu/%zu\n",
           n5_n_neuronios_regiao(&n, N5_ATIVACAO),
           n5_n_sinapses_regiao(&n, N5_ATIVACAO),
           n5_n_neuronios_regiao(&n, N5_MEMORIA),
           n5_n_sinapses_regiao(&n, N5_MEMORIA),
           n5_n_neuronios_regiao(&n, N5_TOKENS),
           n5_n_sinapses_regiao(&n, N5_TOKENS));

    printf("\n== crescimento por degraus (1 degrau = +327.680)\n");
    for (i = 1; i <= 5; i++) {
        size_t antes = n5_n_neuronios(&n);
        int rc = n5_crescer_degrau(&n);
        printf("degrau %d: rc=%d | +%zu neurônios | total %zu | %.2f MiB | travado=%d\n",
               i, rc, n5_n_neuronios(&n) - antes,
               n5_n_neuronios(&n), mib(n5_bytes(&n)), n.teto_travado);
        if (rc != 0)
            break;
    }

    printf("\n== livros -> degraus (sqrt)\n");
    printf("0 livros -> %zu | 1 -> %zu | 4 -> %zu | 9 -> %zu | 16 -> %zu | 200 -> %zu\n",
           n5_degraus_para_livros(0), n5_degraus_para_livros(1),
           n5_degraus_para_livros(4), n5_degraus_para_livros(9),
           n5_degraus_para_livros(16), n5_degraus_para_livros(200));

    printf("\n== reciclagem no teto\n");
    {
        int rec = n5_reciclar(&n);
        printf("reciclados %d | podadas %llu | neurônios %zu (não cresceu)\n",
               rec, (unsigned long long)n.podadas,
               n5_n_neuronios(&n));
    }

    /* Guarda de RAM com teto baixo: um degrau não cabe em 200 KB. */
    {
        Nucleo5 p;
        int rc;
        n5_init(&p);
        n5_set_ram_max(&p, 200 * 1024);
        n5_semear(&p, 2000);
        rc = n5_crescer_degrau(&p);
        printf("\n== guarda de RAM (teto 200 KB, núcleo de 2000): crescer rc=%d travado=%d neuronios=%zu\n",
               rc, p.teto_travado, n5_n_neuronios(&p));
        n5_free(&p);
    }

    getrusage(RUSAGE_SELF, &ru);
    printf("\nRSS final: %.0f MB\n", (double)ru.ru_maxrss / 1024.0);
    n5_free(&n);
    return 0;
}
