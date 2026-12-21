/* Adapter de prevvia do Kaleido — versão forte de interposição.
 *
 * Fornece uma definicao forte de KaleidoScope_ProcessPlayerPreRender que
 * interpoe a definicao weak do doador quando vinculado junto. Delegao ao
 * adapter nativo (rgds_kaleido_process_player_prerender, em
 * port/native_kaleido.c) passando o ponteiro do preRender do jogador do
 * doador, obtido pelo acessor definido no mesmo TU do doador via bind
 * header (native_kaleido_preview_bind.h, forçado apenas em
 * z_kaleido_scope.c).
 *
 * Comportamento do adapter nativo: pula Sleep_Msec (sleep=0), pula
 * PreRender_ApplyFilters (filter=0), preserva PreRender_Destroy (destroy=1)
 * com o ponteiro correto (&sPlayerPreRender do doador).
 *
 * Nao inclui native_kaleido_preview_bind.h aqui para evitar definicao
 * multipla de rgds_kaleido_preview_player_pre_render_ptr (definida apenas
 * no bind header, incluido so no TU do doador). Declaracoes locais:
 */

#include "gfx.h"
#include "prerender.h"
#include "native_kaleido.h"

/* Declarante local do acessor (definido no doador.o via bind header). */
extern PreRender *rgds_kaleido_preview_player_pre_render_ptr(void);

/* Versao forte de interposicao: substitui a definicao weak do doador. */
void KaleidoScope_ProcessPlayerPreRender(void) {
    rgds_kaleido_process_player_prerender(
        rgds_kaleido_preview_player_pre_render_ptr());
}
