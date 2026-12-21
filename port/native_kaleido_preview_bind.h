#ifndef RGDS_NATIVE_KALEIDO_PREVIEW_BIND_H
#define RGDS_NATIVE_KALEIDO_PREVIEW_BIND_H

/*
 * Binding restrito de prevvia do Kaleido, forcado apenas em
 * z_kaleido_scope.c (checkout privado do doador, nao editado).
 *
 * Constatacoes sobre o objeto real do doador (z_kaleido_scope.c,
 * linhas 936 e 965-969):
 *   - static PreRender sPlayerPreRender;   (tentative definition, BSS)
 *   - void KaleidoScope_ProcessPlayerPreRender(void) {
 *       Sleep_Msec(50);
 *       PreRender_ApplyFilters(&sPlayerPreRender);
 *       PreRender_Destroy(&sPlayerPreRender);
 *     }
 *   - Sleep_Msec, PreRender_ApplyFilters, PreRender_Destroy sao U
 *     (definidos noutro TU do doador).
 *
 * Consequencia: nao e possivel substituir o corpo do doador sem edita-lo,
 * pois o corpo referencia sPlayerPreRender (static). Este header:
 *   1. Declara uma tentative definition estatica compatível de
 *      sPlayerPreRender, que funde-se com a existente no mesmo TU
 *      (z_kaleido_scope.c), nao causando redefinicao.
 *   2. Expõe um acessor global no mesmo TU que retorna &sPlayerPreRender,
 *      visível de outros TUs (adapter em link separado).
 *   3. Marca KaleidoScope_ProcessPlayerPreRender como weak, permitindo
 *      sobrescrita por versao forte do adapter em links separados.
 */

#include "gfx.h"
#include "prerender.h"

/* Declaracao tentative static compatível com a do doador (linha 936).
 * Sem inicializador => tentative definition; funde-se com a existente
 * no mesmo TU, nao causa redefinicao. */
static PreRender sPlayerPreRender;

/* Acessor global no mesmo TU: expõe o ponteiro para o preRender do jogador.
 * Definido aqui; incluido apenas em z_kaleido_scope.c (via forced-include),
 * gera um único símbolo global visível do adapter em links separados. O acesso
 * a sPlayerPreRender (static do doador) só é possível dentro desse mesmo TU. */
PreRender *rgds_kaleido_preview_player_pre_render_ptr(void) {
    return &sPlayerPreRender;
}

/* Marca o simbolo do doador como weak para permitir sobrescrita por
 * versao forte do adapter (definida em native_kaleido_preview_adapter.c). */
#pragma weak KaleidoScope_ProcessPlayerPreRender
extern void KaleidoScope_ProcessPlayerPreRender(void);

#endif /* RGDS_NATIVE_KALEIDO_PREVIEW_BIND_H */
