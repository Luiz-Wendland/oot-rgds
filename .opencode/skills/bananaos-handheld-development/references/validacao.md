# Validação de software para handheld BananaOS

Este guia separa validação reproduzível de host, execução sob emulação/CI e
aceitação manual em hardware. Uma compilação bem-sucedida não prova ABI
correta, funcionamento no BananaOS nem compatibilidade física. Registre
sempre qual nível foi realmente executado; não transforme ausência de teste
em resultado positivo.

## 1. Preparar uma cross compilation reproduzível

1. Identifique a revisão exata do código, o alvo (por exemplo, AArch64), a
   versão do BananaOS/SDK e a toolchain Buildroot que o alvo requer.
2. Use o ambiente de compilação exportado pela toolchain correspondente.
   Em toolchains Buildroot é comum carregar `environment-setup` ou usar o
   prefixo `aarch64-buildroot-linux-gnu-`; os nomes exatos variam por SDK.
   Não misture headers, bibliotecas ou sysroot de máquinas diferentes.
3. Registre `CC`, `CFLAGS`, `CPPFLAGS`, `LDFLAGS`, `PKG_CONFIG_SYSROOT_DIR`
   e `PKG_CONFIG_LIBDIR` efetivos. Confirme que `pkg-config` consulta o
   sysroot do alvo, não bibliotecas do host. Não use `-march=native` para
   artefatos destinados ao handheld.
4. Faça build limpo e preserve a saída completa. A compilação deve falhar
   com status diferente de zero quando uma etapa falhar; não aceite um
   executável antigo que tenha permanecido no diretório de saída.
5. Registre a identidade do compilador e do linker (`--version`), o alvo,
   opções relevantes e hashes do código-fonte/artefato. Se o build depende
   de SDK privado, registre somente identificadores não secretos; nunca
   anexe credenciais, tokens, caminhos pessoais ou arquivos privados.

Exemplo de inspeção (substitua os nomes pelo prefixo real do SDK):

```sh
aarch64-buildroot-linux-gnu-gcc --version
aarch64-buildroot-linux-gnu-gcc -dumpmachine
aarch64-buildroot-linux-gnu-gcc -print-sysroot
```

Esses comandos identificam a toolchain; sozinhos não provam que o projeto
usou o compilador ou sysroot corretos. Confirme também o comando de build
efetivo ou o log detalhado.

## 2. Inspecionar ELF e ABI

Inspecione o executável final e, quando relevante, as bibliotecas que serão
instaladas junto dele:

```sh
file caminho/do/programa
readelf -h caminho/do/programa
readelf -l caminho/do/programa
readelf -d caminho/do/programa
readelf -A caminho/do/programa
```

Verifique objetivamente:

- classe ELF, endianness, tipo e máquina correspondem ao alvo esperado;
- interpretador ELF (`PT_INTERP`) e dependências dinâmicas existem na versão
  de BananaOS suportada, ou o binário é intencionalmente estático;
- atributos ARM, alinhamento e convenções de chamada são compatíveis com a
  CPU/ABI do alvo;
- não há dependências acidentais do host nem bibliotecas com SONAME ausente;
- símbolos/estruturas expostos entre módulos obedecem às declarações e
  tamanhos/offsets esperados. Para estruturas compartilhadas, prefira
  testemunhas compiladas com headers reais e verificações explícitas de
  `sizeof`, `_Alignof` e `offsetof`; uma inspeção de símbolos não prova toda
  a ABI.

Um ELF AArch64 correto não prova que o loader, driver gráfico, áudio,
entradas ou firmware do dispositivo o aceitam. QEMU também não comprova
equivalência física.

## 3. Empacotar sem material privado

Gere o pacote a partir de uma lista explícita de arquivos aprovados, em uma
área de saída descartável. Antes de publicar ou transferir:

- inclua apenas executável, recursos redistribuíveis, metadados e scripts
  necessários; respeite licenças e proveniência de cada componente;
- exclua ROMs, conteúdo extraído, assets de varejo, saves, caches, dumps,
  logs privados, credenciais, arquivos de configuração pessoal e árvores
  `donor/` ou equivalentes;
- examine nomes, tipos e conteúdo dos membros do arquivo. Um ZIP sem ROM
  pelo nome ainda pode conter payload derivado ou material privado;
- execute a verificação de fronteira do pacote do projeto e confirme que
  falhas de verificação interrompem o fluxo;
- calcule SHA-256 do pacote final e associe o hash à revisão e ao manifesto
  de build. Verificar o hash confirma identidade/integridade, não segurança,
  licença ou compatibilidade;
- inspecione o pacote final após a criação, não apenas a pasta de staging.

Não copie artefatos para o dispositivo nem execute instaladores como root
sem autorização explícita. Preserve dados existentes; teste instalação e
remoção apenas em diretório de teste descartável ou conforme procedimento
aprovado para o produto.

## 4. O que cada ambiente pode provar

| Ambiente | Evidência válida | Não prova |
|---|---|---|
| Host nativo | Lógica portátil, parser, serialização, fixtures determinísticas, sanitizers compatíveis | ABI ARM64, drivers, firmware, comportamento físico |
| Cross compilation | Compilabilidade e link para o alvo; inventário e dependências ELF | Execução ou funcionamento no handheld |
| QEMU | Execução funcional de código/fixtures ARM no modelo configurado; falhas reproduzíveis | GPU/DRM real, touchscreen, sleep, latência ou equivalência de firmware |
| CI | Repetição do que os jobs executam no commit identificado; artefatos e logs retidos | Hardware não incluído no runner, testes não executados, aprovação de release |
| Handheld físico | Comportamento observado naquela unidade, firmware, configuração e cenário registrados | Todos os modelos, firmware, jogos, cenas ou estabilidade de longa duração |

Relate um job de CI como sucesso apenas se todos os jobs obrigatórios do
commit exato concluíram com sucesso. “Build verde” não equivale a suíte
verde. Não descreva teste QEMU como teste no BananaOS.

## 5. Teste manual de ports

Só faça instalação/teste físico se solicitado e autorizado. Use cópia de
segurança dos dados necessários e um slot de save seguro; não exponha
ROMs/saves em logs ou evidências. Registre separadamente:

1. Identidade do pacote: revisão, SHA-256, versão do port, modelo do
   handheld e versão do BananaOS/firmware.
2. Primeira inicialização e inicialização subsequente, incluindo cache e
   configuração, sem apagar dados preexistentes.
3. Funções principais: imagem em cada display, controles/entrada, áudio,
   menus, suspensão/retomada e saída limpa, conforme aplicável.
4. Persistência: alteração reversível de configuração e save de teste,
   fechamento/reabertura e verificação da persistência.
5. Erros: comportamento esperado, resultado observado, log sanitizado e
   passos mínimos para reproduzir.

Teste uma dimensão por vez quando comparar versões. Não combine tracing,
instrumentação ou opções diagnósticas com medições de desempenho. Um teste
manual curto é smoke test, não certificação ampla nem resultado de FPS.

## 6. Modelo de registro de evidências

Copie e preencha este modelo. Use `não executado` ou `desconhecido` em vez
de inferir um resultado:

```text
Objetivo:
Revisão/commit:
Data e executor:
Alvo / modelo:
BananaOS / firmware:
Toolchain / versão / triplet:
Build command (sem segredos):
Flags relevantes / sysroot:
ELF: classe, máquina, tipo, interpreter, dependências:
Pacote: nome, SHA-256, resultado da inspeção de conteúdo:
Host: testes executados e resultado:
QEMU: configuração, testes executados e resultado:
CI: workflow/jobs, URL ou run ID, commit coberto:
Handheld: cenário e resultado (ou não executado):
Logs/artefatos: localização aprovada e sanitização:
Limitações conhecidas:
Conclusão restrita à evidência:
```

Remova de qualquer evidência compartilhável nomes de usuário, caminhos
locais, identificadores de conta, endereços, dados de saves, ROMs, conteúdo
privado e variáveis secretas. Não compartilhe logs brutos sem revisão.

## 7. Critérios objetivos para conclusão

Marque cada porta separadamente como **PASS**, **FAIL** ou **NÃO EXECUTADO**:

- **Build:** comando termina com sucesso em build limpo; executável é novo e
  corresponde ao alvo e à revisão documentados.
- **ELF/ABI:** classe/máquina/interpreter/dependências conferem com o
  contrato do alvo; testemunhas de ABI aplicáveis passam. Sem inspeção,
  resultado é não executado, não presumido.
- **Testes de host:** todos os fixtures relevantes executados; falha não foi
  mascarada, ignorada ou removida para obter verde.
- **QEMU/CI:** execução somente é afirmada para os testes realmente rodados;
  CI cobre o commit exato e todos os jobs requeridos passam.
- **Pacote:** inspeção do pacote final não encontra material privado ou
  conteúdo fora da allowlist; fronteira/licenças aplicáveis estão
  verificadas; hash e manifesto correspondem.
- **Hardware:** critérios do smoke test foram observados no aparelho
  identificado; resultado não é extrapolado para outros dispositivos.

Qualquer FAIL bloqueia a conclusão de aceitação correspondente. Um gate
ausente ou não executado permanece **NÃO EXECUTADO**. Não afrouxe critérios
nem remova regressões para converter falha em sucesso.

## 8. Exemplo específico: OoT RG DS Plus

Os itens abaixo são contratos deste port experimental, não requisitos
genéricos de todo software BananaOS:

- O monólito nativo visa um processo ARM64. O código do jogo conserva a ABI
  GNU C90 freestanding; o runtime/plataforma usa GNU C11. A lógica avança a
  20 Hz; apresentação 20/30/60 não muda essa cadência.
- Preserve o renderer GBI real, replay GLES/Panfrost, efeitos canônicos,
  ambos os displays, áudio e semântica de saves. Não declare equivalência de
  renderização apenas por compilar ou abrir uma janela.
- O pacote de candidato é **source-only/ROM-free**: não deve conter ROM,
  assets extraídos, saves nem payloads privados. Use a verificação de
  fronteira e os gates do branch, além da revisão do pacote final.
- A aceitação automatizada registrada no guia requer, para o commit exato,
  `real-donor-visual`, `native-donor-abi` e `p2-arm64-candidate` verdes,
  junto dos gates de paridade, ABI, fixtures e pacote. Isso não é teste de
  jogo completo nem aceitação física.
- `host`, AArch64 em QEMU e CI são evidências automatizadas distintas.
  Nenhuma substitui a aceitação no RG DS Plus. O histórico do monólito
  declara explicitamente pendente a validação física do RG DS Plus.
- O smoke test físico documentado inclui primeiro e segundo launch, jogo
  normal a 320x240/target 60 FPS, imagem superior e HUD/mapa inferior,
  áudio/controles, menu e retomada, save/relaunch. Esse alvo de apresentação
  não altera o contrato de lógica a 20 Hz. Só afirme os itens observados;
  o guia não exige varredura exaustiva de cenas nem certifica FPS.
- Há código derivado do donor cuja redistribuição não está autorizada pelas
  evidências atuais do repositório. Atribuição ou aviso não concede licença.
  Não publique código/pacote contendo esse material sem revisão e autorização
  de proveniência apropriadas. A existência de artefato de CI não resolve
  essa questão nem autoriza release.

Consulte `docs/development/native-monolith.md` e
`docs/development/native-monolith-guide.md` para o estado e os comandos
atuais do projeto. Este resumo não substitui esses contratos nem concede
autorização para builds em dispositivo, publicação ou release.
