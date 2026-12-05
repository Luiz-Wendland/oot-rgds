# RG DS Plus P2: cold-start asset progress not visible on lower screen with prep hotfix 049977d

Historical physical/development report 6. Recorded 2026-12-05. Imported from the earlier development tracker; original results and limitations retained. This is not a current release test.

## Relato físico / bloqueio crítico P2.R.UI

Na geração inicial dos assets do OoT, com o hotfix de preparação `049977d` e runtime P2 `7db4f8c`, o painel inferior não mostrou o carregamento. A tela superior não permitiu distinguir trabalho em andamento de travamento. Relato semelhante no SM64. Relacionado a #5.

A sessão física [já registrada em #5](../../../evidence/oot-p2-7db4f8c-prep-hotfix-049977d-rgds-plus.log) é de cache válido, **não** de geração a frio. O teste SDL dummy anterior valida reconstrução, não os painéis. Nenhum acesso ao RG DS Plus nesta sessão de desenvolvimento; não há novas fotos nem log físico anexados.

## Auditoria e correção proposta

Commit 424b816 (historical reference):
- Mostrar etapa, contador/percentual quando conhecido, atividade independente e tempo decorrido no painel superior.
- Não suprimir UI física por EGL_PLATFORM=surfaceless herdado.
- Reavaliar uma única vez o marcador oficial de painel após o primeiro swap, além da tentativa na abertura do contexto. Registrar geometria, resultado e leitura de bl_power; não forçar brilho, escolher nomes de backlight ou escrever continuamente.
- Capturas separadas de ambas as áreas do framebuffer e teste GLES empilhado; política de firmware simulada. Isso não prova scanout físico.

## Reprodução segura no aparelho

Probe local (historical reference) e auditoria (historical reference).

1. Fechar a instalação principal. Confirmar que o ELF e scripts são os do hotfix 049977d. Usar o probe com `--installed /caminho/oot-rgds-plus --output-parent /caminho/separado --case lower-on`.
2. Com a tela de baixo inicialmente ligada, fotografar ambas as telas durante a geração e após transição para o jogo; sair normalmente.
3. Repetir com `--case lower-off` após estabelecer a condição pelo firmware. Cada execução cria um diretório de dados/cache vazio distinto. Nenhum comando de desligamento de backlight é executado pelo probe.
4. Conferir o estado do painel antes/depois, a barra real, o indicador durante operações sem contagem, a transição ao jogo e a segunda verificação de cache.
5. Anexar exclusivamente fotos/vídeo, `launch.log` e `report.json`. O relatório confere se arquivos da instalação principal ficaram inalterados. Nunca anexar ROM, cache, saves ou ELF.
6. Se a reprodução direta diferir do lançamento por Ports, repetir usando uma cópia isolada do layout Ports, sem tocar na instalação principal. A etiqueta lower-on/off é uma observação manual, não uma prova automática de iluminação.
7. Repetir a comparação com o candidato final da P2.R (opção `--variant candidate`, identidade registrada).

## Evidência
- [ ] Fotos físicas durante geração, painel inferior inicialmente ligado.
- [ ] Fotos físicas durante geração, painel inferior inicialmente apagado.
- [ ] Fotos físicas depois da transição ao jogo.
- [ ] Logs e relatórios das duas sessões frias e confirmação de cache reutilizado.
- [ ] Confirmação de preservação da ROM, cache principal, configurações e saves.
- [ ] Aprovação física do candidato.

Resultado esperado: a tela superior apresenta informação completa mesmo sem a inferior; quando ambas estiverem ativas, a inferior apresenta detalhes. A issue permanece aberta até aceitação no aparelho. O roadmap P2.R continua pelas etapas críticas, sem build ARM64 intermediária.
