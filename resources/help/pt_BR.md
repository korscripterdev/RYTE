# Primeiros passos

O RYTE é um editor de código nativo. Tudo já vem integrado: não há extensões para instalar.

- **Abrir uma pasta**: Arquivo › Abrir pasta… (Ctrl+K Ctrl+O), arraste uma pasta para a janela ou escolha uma em *Recentes* na página de boas-vindas. A pasta vira o workspace: explorador, pesquisa, Git, servidores de linguagem, ferramentas de build e terminal trabalham dentro dela.
- **Abrir um arquivo**: clique no explorador, use a abertura rápida (Ctrl+P), Arquivo › Abrir arquivo… (Ctrl+O) ou arraste-o para a janela.
- **Encontrar qualquer comando**: a paleta de comandos (Ctrl+Shift+P) lista todos os comandos com seus atalhos. Digite algumas letras para filtrar.
- **Mudar qualquer coisa**: Configurações (Ctrl+,) tem todas as opções; o Theme Studio muda a aparência do RYTE.
- O RYTE lembra a pasta, os arquivos, o layout e o tamanho da janela e os restaura na próxima vez (*Configurações › Workbench › Restaurar sessão*).

## Agentes, correções de compilação e MCP

- **Espaço de trabalho de IA**: abra *IA: Abrir espaço de agentes*, adicione um agente, atribua uma tarefa e escolha CLI e modelo. Use **Conectar conta** e **Verificar conexão**. O login é oficial do provedor; seus agentes compartilham a conta CLI atual. **Iniciar equipe** executa as tarefas em ordem; **Encaminhar resultado…** passa resultados. **Trocar agente** muda a conversa; **Chat de IA padrão** volta ao chat por API.
- **Agente de compilação: Compilar e corrigir com IA** compila, envia erros à IA e repete até o limite configurado. Abra o projeto, configure a IA e confira as permissões de arquivos e comandos. **Agente de compilação: Parar** cancela.
- **CLI de IA: Dar ferramentas do RYTE aos agentes (MCP)…** copia o comando para a CLI oficial. Execute uma vez no terminal. `ryte-mcp` fornece ferramentas de texto e análise de executáveis, lendo apenas dentro da pasta de trabalho do agente; não concede todas as permissões do RYTE.
- **Tela da IA** — a IA testa no seu próprio RYTE: as ferramentas `app_start`, `app_screenshot`, `app_click`, `app_type`, `app_key`, `app_scroll`, `app_drag`, `app_command`, `app_open`, `app_wait` e `app_stop` (no chat de IA e no `ryte-mcp` para Claude Code, Gemini CLI e Codex) iniciam uma cópia oculta do RYTE (fora da tela, com configurações próprias), olham para ela, clicam ou digitam e recebem uma imagem a cada passo. Ela nunca move seu mouse nem digita nas suas janelas. A aba **Tela da IA** abre sozinha ao lado do seu código e mostra essa cópia ao vivo, onde clicou por último e cada passo; **Parar o RYTE da IA** a encerra (*IA: ver a tela da IA* abre a aba). O chat de IA pergunta uma vez por conversa, porque dentro dessa cópia a IA pode fazer o que o RYTE faz, como editar arquivos da pasta que abrir. `app` escolhe o executável do RYTE, então dá para testar uma compilação nova. Só o próprio RYTE pode ser controlado (incluindo telas, fluxos e jogos do Dev Studio executados nele); outros programas não. Os modelos do chat de IA precisam aceitar imagens; as três mais recentes são enviadas.
- **A IA joga seus apps** (macOS e Windows): as ferramentas `win_start` (um .app, um executável ou um comando de shell como `cargo run`), `win_screenshot`, `win_click`, `win_type`, `win_key` (`hold_ms` segura uma tecla, para jogos), `win_scroll`, `win_drag`, `win_wait` e `win_stop` deixam a IA compilar um programa, abri-lo, olhar a janela e clicar e pressionar teclas nela. O RYTE adiciona uma tela invisível e coloca a janela do programa lá, então ela não aparece na sua tela, e as teclas vão só para esse programa. O macOS não deixa a entrada do mouse chegar a um único programa, então a cada clique o ponteiro pula para a tela invisível e volta na hora (alguns centésimos de segundo); depois o programa volta para trás do seu app, então sua digitação não é interrompida. Nenhuma máquina virtual é usada: nada de disco extra e só a memória do próprio programa. Você assiste ao vivo na aba **Tela da IA**, traz a janela para a sua tela com **Mostrar a janela** e para com **Parar o app**; fechar o RYTE também o fecha. O chat de IA pergunta uma vez por chat. No Espaço de trabalho de IA, defina o **Acesso** de um agente como **Compilar, executar e jogar apps**: ele executa comandos sem perguntar, recebe essas ferramentas pelo `ryte-mcp` (CLIs do Claude, Gemini e Codex) e é instruído a abrir programas com janela só com `win_start`; use só em pastas confiáveis. O programa roda neste computador com as suas permissões. O macOS precisa permitir ao RYTE **Gravação de Tela** e **Acessibilidade** em Ajustes do Sistema › Privacidade e Segurança; a primeira tentativa abre os pedidos. Um RYTE recompilado pode precisar ser permitido de novo. Para o Gemini, o RYTE se instala como extensão do Gemini (`~/.gemini/extensions/ryte`) quando um agente assim começa; o Gemini só a usa em pastas confiáveis, e apagar essa pasta a remove. Se um agente assim abrir por conta própria um programa com janela em vez de usar win_start, o RYTE também move essa janela para a tela invisível, então ela nunca aparece na sua. No Windows, o RYTE move a janela para fora de todos os monitores em vez de adicionar uma tela, e envia cliques e teclas como mensagens de janela, então o ponteiro não salta e nenhuma permissão extra é necessária; a captura pode sair preta em algumas janelas de jogos com GPU/DirectX, e jogos que leem entrada bruta podem não receber as teclas.

## Programação em par WebRTC

Requer Qt WebEngine. No menu Colaborar ou no Lab do raio, o anfitrião abre o projeto, escolhe **Hospedar programação em par WebRTC…**, inicia a sessão e clica em **Criar convite**. O convidado escolhe **Entrar na programação em par WebRTC…**, cola o token e clica em **Criar resposta**. Envie a resposta de volta em particular; o anfitrião cola, clica em **Conectar com a resposta** e aprova o convidado. Arquivos, edições simultâneas e cursores usam um canal criptografado. A lista compartilhada abre mais arquivos; Sair da sessão desconecta. Fechar a janela antes da conexão cancela; depois a sessão continua.

Não há relay público. Atrás de NAT, configure STUN/TURN e as credenciais TURN antes de criar tokens; elas não são salvas. Tokens contêm endereços e acesso à pasta: compartilhe em particular. Após cinco minutos sem conexão ou uma falha, crie novos tokens. Um anfitrião e um convidado; sem compartilhamento de terminal, áudio ou vídeo. A colaboração TCP é separada e precisa de SSH/VPN em redes não confiáveis.

## Adições de jogos e estilos de interface

- Salve a cena e escolha **Novo plugin de comportamento…** no menu de mais da barra. Edite e salve `plugins/<nome>.js`, depois escolha a entrada **(plugin)** em Adicionar comportamento. `RyteEngine.defineBehavior` define campos e callbacks `update(entity, settings, dt, game)` / `collide(entity, settings, other, game)`. Reinicie a reprodução após editar. Plugins entram nas exportações HTML e desktop; compartilhe sua pasta junto da cena. API: `docs/GAME-ENGINE.md`, Plugins.
- As configurações de cena controlam a escuridão; **Luz** adiciona cor, raio e brilho, sem sombras de paredes. Paralaxe define movimento de câmera (0 = tela, 1 = normal); repetição de sprites cria fundos contínuos. Travar camadas impede seleção e arrasto. Busca de caminho segue objetos nomeados evitando células sólidas do mapa.
- Na **Linha do tempo**, escolha o instante, mova o objeto e adicione chaves dos valores atuais; a interpolação é linear. Arraste imagens dos **Recursos** para a cena ou dê duplo clique para mudar um sprite. Exportação desktop inclui player, cena e recursos; sem Qt empacotado pelas ferramentas, o destino precisa de Qt instalado.
- **Copiar estilo** guarda cores, borda, cantos, fonte e sombra. Selecione os destinos e **Colar estilo**; um Desfazer restaura tudo.


## Abrindo arquivos

| O que você abre | Onde abre |
|---|---|
| Código-fonte e texto | O editor de código com destaque para mais de 350 linguagens |
| Imagens (png, jpg, gif, bmp, webp, ico, icns, tiff, tga…) | O visualizador de imagens |
| SVG | Você escolhe: o visualizador de imagens ou o editor de código (*Arquivos › Abrir arquivos SVG*). O clique direito alterna com **Abrir como código** / **Abrir como imagem** |
| PDF | O visualizador de PDF |
| Fontes (ttf, otf, ttc, woff, woff2) | O visualizador de fontes |
| Áudio (mp3, wav, ogg, opus, flac, aac, m4a, wma, aiff…) | O player de áudio |
| Vídeo (mp4, mkv, webm, avi, mov, wmv, flv, mpg…) | O player de vídeo |
| Arquivos binários ou ilegíveis | Uma página de aviso com **Abrir mesmo assim** |

Arquivos maiores que *Arquivos › Maior arquivo a abrir* não são abertos como texto.

## Workspace Home e projetos .ryproj

- **Workspace Home** é a página inicial: Novo projeto (modelos: vazio, C++ com CMake, Python, página web), Abrir projeto, abrir pasta ou arquivo, Restaurar última sessão, projetos recentes com pesquisa, Configurações e Extensões. *Ajuda › Boas-vindas* a mostra de novo.
- *Configurações › Workbench › Inicialização* escolhe o que aparece ao iniciar: Workspace Home, Último projeto (mesmo com Restaurar sessão desligado), Code Studio (editor vazio) ou Projeto escolhido (*Projeto inicial*: um .ryproj, uma pasta ou um .code-workspace).
- Um arquivo **.ryproj** descreve o projeto para todos os Studios: nome, tipo, id, pastas de código, cenas, recursos e documentos, configurações de build por plataforma, plugins e dependências. É JSON feito para controle de versão; não guarda layout, chats de IA nem backups, nem senhas, tokens ou chaves de API (essas chaves são descartadas). Abra com clique duplo ou *Arquivo › Abrir projeto…*. Os caminhos devem ficar dentro do projeto; um arquivo de um RYTE mais novo é recusado e um antigo é atualizado, guardando o original como `.v0.bak`. Abrir um projeto não executa nem instala nada: os plugins listados são apenas mostrados.
- *Arquivo › Projeto: criar .ryproj para esta pasta* transforma uma pasta existente em projeto; só o arquivo novo é gravado.

## Studios

**Code**, **Dev** e **Designer** no topo trocam de Studio (também *Exibir › Studio* e a paleta de comandos). A troca vai para a última aba daquele Studio; nada é fechado nem recarregado, então cursores, zoom e alterações não salvas ficam. O Studio destacado segue a aba ativa.
- **Code Studio**: o editor e todo o resto do RYTE.
- **Espaço de trabalho do Dev Studio**: ao escolher **Dev**, as ferramentas de código dão lugar à barra lateral própria do Dev Studio. Ela mostra a pasta aberta como projeto — **Telas** (`.ryui`), **Fluxos** (`.ryflow`), **Cenas** (`.ryscene`) e **Recursos** (imagens, sons, `plugins/*.js`) — com **Executar** (executa a tela aberta como app, o fluxo aberto ou joga a cena aberta) e **+ Tela / + Fluxo / + Cena**, que criam um arquivo na pasta do projeto e o abrem. A página inicial pergunta *O que você vai criar?* com blocos para uma tela de app, um fluxo e um jogo 2D, além dos seus arquivos Dev recentes. Ao escolher **Code**, a barra de atividades e as visões laterais voltam.
- **Estúdio Hackable** (o botão **Hackable**, *Estúdio: Estúdio Hackable*, Ctrl+Alt+4): engenharia reversa e análise de segurança num só espaço, para software seu ou que você possa analisar. A barra lateral lista os programas da pasta aberta (ELF, PE e Mach-O pelo cabeçalho, além de .jar, .class, .apk e .dex; clique duas vezes para reverter um) e as ferramentas: **Reversão**, **Hex**, **Segredos**, **Vulnerabilidades**, **Semgrep**, **Histórico do Git**, **Java / JAR** e **APK**. A página inicial pergunta *O que você vai desmontar?* com blocos dessas ferramentas e os programas recentes. O espaço de engenharia reversa, as visões binárias e o editor hexadecimal abrem nele; ao escolher **Code**, as ferramentas de código voltam.
- **Dev Studio › Designer de UI** (`.ryui`): adicione texto, botões, caixas, campos e imagens e arraste-os (encaixam numa grade de 8 pixels; com Alt, livremente); edite à direita nome, texto, posição, tamanho, fonte, cores, borda, raio do canto, opacidade e rotação; ordene as camadas; desfaça e refaça; escolha um tamanho de tela; **Visualizar** ou **Exportar HTML…** grava uma página independente ao lado do arquivo.
- **Designer Studio › Pixel Studio** (PNG): lápis (B), borracha (E), linha (L), preencher (G) e conta-gotas (I); o botão direito apaga; paleta e qualquer cor com transparência, desenho espelhado, grade de pixels, zoom (Ctrl+roda), desfazer e refazer. *Designer Studio: abrir imagem no Pixel Studio…* edita a imagem na tela.
  - **Camadas e quadros**: a lista *Camadas* à direita (marque para mostrar ou ocultar, clique duas vezes para renomear, + − ↑ ↓); abaixo da tela, navegue pelos quadros, **+ Quadro** copia o atual, **Papel vegetal** mostra o quadro anterior esmaecido, **Reproduzir** no fps escolhido e **Exportar folha de sprites…** coloca todos os quadros lado a lado em um PNG. Camadas e quadros são salvos em um arquivo **.rypix**; salvar uma imagem com camadas como PNG pergunta antes (*Salvar como .rypix* ou *Mesclar em PNG*). Até 64 camadas, 256 quadros e 12000×12000.
  - **Desenho e edição**: a caixa de tamanho do pincel define a espessura do lápis e da borracha; com mesa digitalizadora, a pressão o afina. **Selecionar** (M) arrasta um retângulo (um clique limpa); **Mover** (V) arrasta os pixels selecionados ou a camada inteira. **Editar** reúne Selecionar tudo (Ctrl+A), Desmarcar (Ctrl+Shift+A), Copiar, Recortar, Colar (os pixels colados chegam selecionados, prontos para mover), Apagar pixels, Inverter horizontal/verticalmente, Girar 90° no sentido horário (seleção ou tela quadrada) e **Tamanho da tela…** (a imagem fica no canto superior esquerdo ou centralizada). Cada camada tem **Opacidade** e modo de **Mesclagem** (Normal, Multiplicação, Divisão, Sobreposição, Adição, Escurecer, Clarear). **Exportar GIF…** grava um GIF animado em loop com todos os quadros; GIF permite 255 cores por quadro e não tem semitransparência, e o RYTE avisa quando precisou mesclar cores.
- **Extras do designer de UI**: *Gradiente até* (com *Ângulo do gradiente*) dá ao fundo um gradiente linear e *Desfoque da sombra* uma sombra suave; ambos aparecem na prévia e no HTML exportado.
- **Layout do designer de UI**: Ctrl+clique (⌘+clique no macOS) ou arrastar em área vazia seleciona vários elementos (também Ctrl/Shift+clique na lista de camadas); ao arrastar, eles se movem juntos. **Alinhar** os alinha (esquerda, centros, direita, topo, meio, base; um só se alinha à tela) ou distribui três ou mais por igual; **Organizar** os coloca em linha, coluna ou grade com o espaçamento escolhido. **Âncora (horizontal / vertical)** diz o que um elemento mantém quando o tamanho da tela muda: a margem esquerda ou direita, a posição em relação ao centro ou as duas bordas (esticar). Mudar o tamanho da tela (inclusive *Personalizado…*) move os elementos ancorados; o HTML exportado acompanha a janela do navegador quando há algo ancorado, e **Exportar QML…** (*Dev Studio: Exportar QML…*) grava um arquivo Qt Quick com as mesmas âncoras, gradientes e sombras, que roda com `qml`. Arraste o quadrado no canto inferior direito de um elemento selecionado para redimensioná-lo (alinhado à grade; Alt redimensiona livremente) e clique com o botão direito na tela para Duplicar, Excluir, Para frente, Para trás, Alinhar e Organizar.
- **Chats de IA por Studio**: o chat de IA acompanha o Studio (o título mostra *DEV STUDIO* ou *DESIGNER STUDIO*) e cada Studio guarda seus próprios chats; o histórico (🕘) lista os chats do Studio atual com busca, *Renomear chat…* e *Excluir chat*. No Dev Studio a IA vê o design de UI aberto e pode alterá-lo: mostra as alterações (elementos adicionados, alterados, removidos) e só as aplica se você concordar (com *Configurações › IA › Permissão: editar arquivos* em *Permitir tudo* não pergunta); tudo é desfeito de uma vez. No Designer Studio a IA vê o tamanho e as cores da imagem e dá conselhos; ela não desenha.
Documentos, planilhas, slides, modelos 3D, desenhos CAD, som, vídeo e cenas de jogo abrem nos próprios editores (veja *Editores* abaixo); com *Configurações › Escritório, 3D e CAD › Editar documentos, planilhas, slides, 3D e CAD* desligado, documentos, 3D e desenhos abrem nos visualizadores somente leitura descritos em *Fluxos, documentos…*.

## Central de recuperação e .rypack

- A **Central de recuperação** (*Arquivo › Espaço de trabalho: Central de recuperação*, ou o link no Workspace Home) guarda **snapshots** do projeto inteiro. Ao abrir um projeto `.ryproj`, o RYTE salva um automaticamente (no máximo uma vez por hora; *Configurações › Workbench*); **Criar ponto de controle…** salva um com o nome que você escolher, e pontos de controle nunca são removidos automaticamente. Escolha um snapshot para ver o que foi alterado, excluído ou é novo desde então; clique duas vezes em um arquivo para ver as diferenças. **Restaurar arquivos selecionados** ou **Restaurar projeto inteiro** salva antes o estado atual como snapshot e então devolve os arquivos; arquivos adicionados depois nunca são excluídos. **Verificar danos** confere cada arquivo armazenado. Os snapshots ficam em `.ryte/snapshots` dentro do projeto (fora do Git), e cada conteúdo é guardado uma única vez.
- **.rypack**: *Arquivo › Espaço de trabalho: Exportar projeto como .rypack…* empacota o projeto em um arquivo para mover ou compartilhar. Primeiro mostra o que entra; ficam de fora dados do Git, saída de build, pastas de dependências, links, snapshots e arquivos que parecem segredos (`.env`, chaves, certificados). *Espaço de trabalho: Importar .rypack…* (ou abrir um .rypack) pergunta onde colocá-lo, informa quais arquivos existentes seriam substituídos, verifica cada caminho, tamanho e soma SHA-256 antes de gravar qualquer coisa e não executa nada; depois o projeto abre.
- **Alterações da IA e backups na Central de recuperação**: os arquivos que o chat de IA criou, editou ou excluiu neste projeto aparecem na mesma linha do tempo dos snapshots (marcados com ✦); clique duplo mostra antes e depois, e **Desfazer alteração da IA** devolve o arquivo (perguntando antes se ele mudou de novo). **Backup › Fazer backup…** copia os snapshots novos para uma pasta escolhida (uma pasta sincronizada como iCloud Drive, Dropbox ou OneDrive, um compartilhamento de rede ou um disco); depois disso, cada snapshot automático também é copiado para lá. **Trazer do backup…** traz snapshots de volta a um projeto após verificar o SHA-256 de cada arquivo.

## Log Center

- **Log Center** (*Arquivo › Espaço de trabalho: Log Center*, Ctrl+Alt+Shift+L) mostra o que o RYTE registra: comandos, estúdios e espaços de trabalho, compilações, salvamento de arquivos, solicitações de IA (nunca o conteúdo), extensões, solicitações de rede, snapshots, mensagens do Qt, memória e CPU, e falhas. Os eventos chegam ao vivo. **Pausar** congela a visualização, mas o registro continua. **Limpar** esvazia a visualização; os arquivos guardam tudo. A lista de sessões abre sessões anteriores e arquivos compactados.
- **Encontrar:** filtre por nível, categoria, estúdio, projeto e horário. Pesquise texto ou uma expressão regular (Ctrl+F), diferenciando maiúsculas ou não; as correspondências ficam destacadas. **Estatísticas** conta eventos por nível, categoria, módulo e minuto; clique em uma barra para filtrar. F2 marca um evento, F4 abre o código-fonte, e você pode copiar eventos como texto ou JSON.
- **Detalhes:** os campos, os dados estruturados em árvore, o rastreamento de pilha (clique duas vezes em um quadro para abri-lo) e os eventos relacionados.
- **Logs geral e privado:** o log geral (ativado) guarda os mesmos eventos ocultando seu nome de usuário, caminhos, endereços IP e de e-mail, nomes de projeto, chaves e tokens. É o log para compartilhar. O log privado completo (desativado) guarda tudo. Só a sua conta pode lê-lo, e as partes antigas são arquivadas criptografadas com uma chave do repositório de chaves do sistema. O RYTE pede seu consentimento antes de ativá-lo. **Comparar** mostra um evento nos dois logs. Senhas e chaves nunca são gravadas, apenas o tamanho e o formato.
- **Arquivos:** ficam na pasta de logs (o botão de pasta, ou *Configurações › Log › Pasta de logs*): `full/general`, `full/private`, um arquivo por categoria e por projeto, relatórios de falha e diagnósticos. Os logs mudam de arquivo por tamanho e por dia, sessões encerradas são compactadas, e logs antigos são removidos após o período de retenção ou acima do limite de tamanho (*Configurações › Log*, aplicado na hora). **Exportar** salva o que os filtros mantêm como TXT, LOG, JSONL, JSON, CSV, HTML ou um ZIP com um relatório de diagnóstico. O RYTE nunca envia logs para lugar nenhum; um arquivo para compartilhar só existe quando você o exporta.
- **Falhas:** uma falha deixa um relatório com os últimos eventos em `crashes/`. Se o RYTE parou sem ser fechado, a próxima inicialização registra o que aconteceu por último. *⋯ › Relatórios de falha…* os abre.
- **Comandos:** `COMMAND.LOG.OPEN`, `COMMAND.LOG.SEARCH "texto" regex=true`, `COMMAND.LOG.FILTER WARNING`, `COMMAND.LOG.EXPORT log.html`, `COMMAND.LOG.SESSION.LIST`, `COMMAND.LOG.CRASH.OPEN` e outros; `COMMAND.LOG.HELP` lista todos. As extensões escrevem com `ryte.log`.

## Fluxos, documentos, 3D, desenhos, som e Android

- **Studios**: **Ctrl+Alt+1 / 2 / 3** mudam para Code, Dev e Designer; *Studio: Abrir o Dev (Designer) Studio em nova janela* abre esse Studio ao lado. Imagens, fontes, sons, vídeos, modelos 3D e desenhos abrem no Designer Studio; designs de UI e fluxos, no Dev Studio (*Configurações › Workbench › O Studio acompanha o arquivo*). Clique no estúdio em que você já está para abrir a página inicial: os botões **Novo …** criam um arquivo na hora (na pasta aberta, ou em Documentos) — *Nova cena de jogo*, *Novo desenho vetorial (SVG)*, *Novo design de UI*, *Nova pixel art* e mais.
- **Contêineres e telas do designer de UI**: *Organizar › Agrupar em contêiner de linha / coluna / com quebra* coloca os elementos selecionados numa caixa que os posiciona em ordem (*Layout dos filhos*, *Espaçamento*, *Preenchimento*); mover a caixa move o que há dentro, e contêineres podem ser aninhados. *Ao clicar, ir para* liga um elemento a outro `.ryui` da mesma pasta: a prévia e o HTML exportado abrem essa tela, o React chama `onNavigate(screen)` e o QML emite `navigate(screen)`. **Exportar React…** grava um componente de função `.jsx`.
- **Ferramentas do Pixel Studio**: **Pincel** (P) pinta traços suaves com antialias; **Laço** (Q) seleciona qualquer forma; **Varinha** (W) seleciona uma área de uma cor dentro da *Tolerância* (sem *Contíguo*: essa cor em todo lugar); Shift adiciona à seleção e *Editar › Inverter seleção* a inverte. *Editar › Transformar…* (Ctrl+T) redimensiona e gira a seleção em qualquer ângulo (nítido ou suave), *Ajustar cores…* muda brilho, contraste e saturação com prévia; há também *Inverter cores*, *Tons de cinza* e *Desfocar…*. *Carregar paleta…* lê paletas GIMP `.gpl`, JASC `.pal` e `.hex`. GIFs animados abrem com todos os quadros e voltam a ser salvos como GIF.
- **Fluxos** (*Dev Studio: Novo fluxo*, `.ryflow`): um programa desenhado em passos — Imprimir, Definir variável, Se, Enquanto, Fim — ligados arrastando dos pontos de um passo até o seguinte. As expressões são Python (`x + 1`, `'Oi ' + name`, `x % 2 == 0`, `len()`, `round()`…). **Executar** (F5), **Passo** (F10), **Ponto de interrupção** (F9) e **Parar** executam aqui; a aba Executar mostra o que foi impresso e cada variável, e o passo atual fica destacado. **Blocos** mostra o mesmo programa como blocos aninhados (se / então / senão, enquanto); **Exportar Python…** grava um script que imprime o mesmo.
- **Shaders** (*Dev Studio: Novo shader*, `.ryshader`): monte um fragment shader com nós — `uv`, `time`, `float`, `color`, matemática (`mix`, `add`, `mul`, `sin`, `fract`, `length`) e um `output` — ligando a saída de um nó à entrada de outro. O grafo vira GLSL e roda ao vivo sobre um quad enquanto você edita; **Copiar GLSL** e **Exportar…** gravam o arquivo `.frag`.
- **Documentos** (somente leitura): **.docx**, **.hwpx** e **.hwp** (HWP 5, sem senha nem documentos de distribuição) mostram texto, títulos, negrito / itálico, listas e tabelas; **.xlsx**, cada planilha como tabela; **.pptx**, o texto de cada slide. **Exportar…** salva Markdown, HTML ou CSV. Imagens, layout de página e design de slides não são mostrados.
- **Modelos 3D**: **.obj**, **.stl** e **.ply** abrem em um visualizador: arraste para girar, roda para ampliar, clique duplo para redefinir; **Aramado** e **Exportar PNG…**. Só a forma é lida.
- **Desenhos CAD**: **.dxf** (DXF de texto) mostra linhas, círculos, arcos, polilinhas, elipses, pontos e texto nas cores das camadas; arraste para mover, roda para ampliar em direção ao mouse, ligue e desligue camadas, **Exportar…** em SVG ou PNG. Hachuras, cotas e blocos aparecem como não desenhados.
- **Som e vídeo**: *Designer Studio: Mostrar forma de onda* desenha um som; arraste sobre ele e **Recortar a seleção…** salva esse trecho. *Designer Studio: Cortar som ou vídeo…* corta com exatidão qualquer som ou vídeo. Todos os formatos (WAV, MP3, M4A, FLAC, OGG, Opus, MP4, MOV…) são lidos e gravados dentro do RYTE: nada precisa ser instalado.
- **Android** (*Android: Dispositivos e Logcat*): os dispositivos e emuladores que o adb vê, um logcat ao vivo com nível mínimo e filtro de texto, **Instalar APK…** e **Captura de tela** (salva em Imagens e aberta). Precisa do adb das platform-tools do SDK Android.
- **Ferramentas de APK** (apktool): clique direito num `.apk` › **Decodificar APK (apktool)** o descompacta ao lado (manifesto, recursos, smali); clique direito na pasta decodificada › **Compilar APK (apktool)** gera `dist/<nome>-unsigned.apk` e, se houver as build-tools do SDK Android (zipalign, apksigner) e `~/.android/debug.keystore`, alinha e assina com a chave de depuração como `dist/<nome>.apk`. O mesmo está em *Android: Decodificar APK (apktool)…* e *Android: Compilar APK da pasta decodificada (apktool)…*. O apktool vem de apktool.org (`brew install apktool`).

## Editores: documentos, planilhas, slides, 3D, CAD, som, vídeo e jogos

Arquivos novos: *Designer Studio: novo documento… / nova planilha… / nova apresentação… / novo desenho CAD… / nova cena 3D… / novo projeto de vídeo…* e *Dev Studio: nova cena de jogo…*. Todos os editores têm desfazer e refazer e salvam com Ctrl+S.
- **Documentos** (.docx; também abre .doc, .hwp, .hwpx, .odt, .rtf, .html, .md e .txt): estilos de parágrafo (Título, Título 1–6, Citação, Código), fonte e tamanho, negrito, itálico, sublinhado, tachado, subscrito e sobrescrito, cor do texto e realce, alinhamento, espaçamento entre linhas e de parágrafo, marcadores e numeração, recuo, tabelas (linhas, colunas, mesclar e dividir células), imagens, links, quebras de página, caracteres especiais, localizar e substituir e contagem de palavras. Salva .docx e exporta PDF, ODT, HTML, Markdown e texto. Formatos que o RYTE não grava (.doc, .hwp, .hwpx, .rtf) pedem um novo arquivo ao salvar.
- **Planilhas** (.xlsx, .xlsm; também abre .xls): fórmulas com cerca de 140 funções (SUM, IF, VLOOKUP, XLOOKUP, SUMIFS, COUNTIFS, TEXT, datas, texto e estatística), barra de fórmulas com caixa de nome, formatos de número, fontes, cores, bordas, alinhamento, quebra de texto, células mescladas, largura das colunas, preencher abaixo / à direita e séries, AutoSoma, inserir e excluir linhas e colunas (as fórmulas acompanham), classificar, filtrar, localizar e substituir, gráficos (colunas, linhas, pizza, barras; salvos em PNG) e várias planilhas. Copiar e colar desloca as referências relativas. Salva .xlsx, CSV, TSV e HTML.
- **Apresentações** (.pptx; do .ppt só o texto): slides com layouts e temas, caixas de texto, formas e imagens; arrastar, redimensionar com snap, clique duplo para editar o texto; anotações do orador; **Apresentar** (F5 desde o início, Shift+F5 a partir deste slide) com transições esmaecer, empurrar e varredura; exportar PDF, imagens PNG de cada slide e uma estrutura em Markdown.
- **3D** (.glb, .gltf, .obj, .stl, .ply, .fbx e .ryscene3d): objetos com posição, rotação, escala e cor; arraste para girar, arraste com o direito para deslocar, roda para zoom; **G / R / S** movem, giram e escalam a seleção arrastando, **X / Y / Z** travam um eixo, F ajusta; primitivas (cubo, esfera, cilindro, cone, toro, plano); importar modelos; ferramentas de malha (unir, inverter normais, origem ao centro, baixar até o chão, aplicar transformação). Salva GLB, glTF, OBJ (com MTL), STL, PLY e .ryscene3d; FBX é somente leitura.
- **CAD** (.dxf; .dwg pelo ODA File Converter gratuito ou LibreDWG, definido em *Configurações › Escritório, 3D e CAD › Conversor DWG*): desenhar linhas, polilinhas, retângulos, círculos, arcos, texto e pontos; snap na grade e em extremidades, pontos médios e centros, orto (F8), pontos digitados (`x,y` ou `@dx,dy`), medir; selecionar com clique ou caixa e arrastar para mover (Ctrl copia); mover, copiar, girar, escalar, espelhar e matriz retangular; camadas (mostrar, cor, atual). Exporta DXF R12, DWG, SVG, PNG e PDF.
- **Editor de áudio** (WAV, MP3, M4A/AAC, FLAC, OGG Vorbis, Opus, WMA, WavPack e o som de vídeos, tudo lido dentro do RYTE; *Configurações › Áudio e vídeo › Abrir som no editor de áudio*): visões de forma de onda e espectral, zoom, seleções e marcadores, gravação do microfone, recortar, copiar, colar, colar mixando, silêncio e aparar; efeitos com prévia: amplificar, normalizar (pico ou RMS), fades, inverter no tempo, inverter fase, remover DC, velocidade, esticar o tempo e alterar o tom mantendo o outro, EQ paramétrico, compressor, limitador rígido, noise gate, redução de ruído (capture antes um perfil de ruído), reverb, eco, pan, largura estéreo, mono, trocar canais e conversão de taxa de amostragem; geradores de tom e ruído; estatísticas com loudness LUFS e análise de frequência. Salva WAV, MP3, M4A (AAC) e FLAC; um formato que ele não grava (Opus, WMA…) é salvo como novo arquivo.
- **Editor de vídeo** (.ryvideo; *Designer Studio: editar este vídeo no editor de vídeo* começa um a partir de um vídeo): faixas de vídeo e áudio, clipes da lista de mídia, mover, aparar, dividir (S), fechar lacunas, snap, silenciar e ocultar faixas, títulos e cartões de cor, fades, brilho, contraste, saturação, velocidade, volume e transições; prévia de quadros e prévia rápida a partir da agulha; exporta MP4 (H.264 com som AAC), um GIF animado, um PNG de um quadro ou só o som (WAV, MP3, M4A, FLAC).
- **Pixel Studio › Foto**: desfoque, máscara de nitidez, ruído, mediana, relevo, bordas, pixelizar, vinheta, desfoque de movimento e pintura a óleo; níveis, curvas, matiz / saturação, equilíbrio de cores, exposição, vibração, temperatura / tonalidade, limiar, posterizar, sépia e níveis automáticos; gradientes, correção, texto, tamanho da imagem e recorte para a seleção. Imagens de até 12000×12000.

**Compatibilidade de mídia.** Os editores usam o plugin FFmpeg do Qt quando disponível. Instalações do Qt apenas com backend nativo precisam de `ffmpeg` e `ffprobe` no PATH para exportação, metadados e leitura de quadros (no macOS, também se verifica o Homebrew). A edição WAV e a exportação GIF/PNG são integradas. A alternativa lê vídeo por uma conexão local com buffer limitado e usa espaço temporário para o áudio na exportação de vídeo com som. Cancelamentos ou erros do codificador preservam o arquivo de destino existente.

- **Editor vetorial** (SVG): clique direito num `.svg` › **Editar no editor vetorial**, *Designer Studio: Editar SVG no editor vetorial…* ou *Designer Studio: Novo desenho vetorial…*. **Selecionar** (V) uma forma e arrastá-la, seus nós (quadrados) ou alças de curva (círculos); Delete remove o nó escolhido, ou a forma se nenhum nó estiver escolhido. **Caneta** (P): clique para cantos, arraste para curvas suaves, clique no primeiro nó para fechar, Enter ou clique duplo termina. **Preenchimento…**, **Sem preenchimento**, **Contorno…** e a espessura estilizam a seleção; a roda dá zoom, o botão do meio move, e toda alteração pode ser desfeita. Retângulos, círculos, elipses, linhas e polígonos viram caminhos ao serem editados; grupos e suas transformações, gradientes, texto e estilos ficam como estavam. A IA e as extensões também o editam (kind `vector`). Shift+clique adiciona formas: arraste uma para mover todas, **Combinar** (*Unir*, *Subtrair a da frente da de trás*, *Manter a sobreposição*; curvas viram muitos segmentos curtos) ou **Align** (alinhar; uma só se alinha à página). Formas dentro de `<svg>` aninhados são editadas no lugar. **Texto** (T) coloca um texto com um clique; arraste para mover e dê clique duplo (ou clique com a ferramenta Texto) para mudar as palavras. **Layers** (camadas), à direita, lista as formas de cima para baixo: escolha uma, traga para frente, envie para trás ou oculte.
- **Cenas de jogo** (Dev Studio, `.ryscene`): o motor de jogos 2D próprio do RYTE. Coloque objetos (formas, sprites, texto) e dê a eles componentes: um corpo com gravidade, um colisor, uma câmera ou *fixo na tela* para um HUD. Adicione comportamentos prontos (jogador de plataforma ou visão de cima, girar, mover, seguir, atravessar a tela, destruir fora da tela, piscar, gerador, coletável, dano), escreva eventos sem código — ao *iniciar*, *a cada quadro*, *tecla pressionada / mantida*, *colide com uma tag*, *clique* ou *a cada N segundos*, opcionalmente *somente se* uma expressão for verdadeira, fazer *definir / somar a uma variável, mover, mover para, definir velocidade, impulso, girar, gerar a partir de modelo, destruir, tocar som, definir texto, mostrar, ocultar, trocar de cena, reiniciar* — ou escreva JavaScript por objeto (`onStart`, `onUpdate`, `onCollide`, `onKey`, `onClick`). **Jogar** (F5) roda dentro do RYTE e Esc para; **Exportar jogo…** cria uma página HTML5 com o jogo, o motor e todos os recursos, uma pasta de app web (PWA) que os jogadores podem instalar e usar offline quando está num servidor HTTPS, ou um zip para o itch.io; antes verifica se falta algum recurso. Uma folha de sprites pode ter animações nomeadas (*Animações*: `idle 0-3, run 4-9@12, jump 10-12 once`); *Animação inicial* escolhe a primeira e a ação *Reproduzir animação* troca de clipe. Um **Mapa de blocos** desenha uma fase a partir de linhas de caracteres (paredes `#` colidem; cor por caractere), **Partículas** fazem fogo, fumaça ou faíscas (*Explosão de partículas* lança muitas de uma vez), e *Tocar música*, *Parar música* e *Definir volume da música* controlam uma música de fundo em loop. *Animar um valor (tween)* move, escala, gira ou esmaece um objeto suavemente pelos segundos indicados, com uma curva (ease in / out, bounce, back). *Tremer a tela* treme a câmera, *Definir velocidade do jogo* dá câmera lenta ou pausa (0), e *Salvar o jogo* / *Carregar o jogo salvo* guardam as variáveis entre execuções (nos dados do RYTE; num jogo exportado, no armazenamento do navegador). As expressões podem chamar `random(a, b)`, `randint(a, b)`, `min`, `max`, `abs`, `floor`, `ceil`, `round`, `sqrt`, `clamp(v, a, b)`, `sin` e `cos` (graus), `atan2(y, x)`, `distance(x1, y1, x2, y2)` e `count("tag")`.
- **Depurar jogos**: enquanto um jogo roda, **Pausar** (F6) e **Avançar quadro** (F10, 1/60 s) o seguram. Selecione um evento e clique em **● Ponto de parada** para pausar o jogo quando esse evento for executado (também durante o jogo); os eventos executados no último quadro ficam destacados e a aba **Inspeção** mostra as variáveis e a posição e velocidade do objeto selecionado. O chat de IA pode ler o jogo em execução (tempo, variáveis, posições, quais eventos rodaram) e pausá-lo ou avançá-lo quadro a quadro. *Configurações › IA › Permissão: alterar editores do Studio* (também em ⋯ › Permissões do chat) define o que a IA pode fazer com uma cena de jogo, um design de UI ou outro editor do Studio aberto: *Somente leitura*, *Perguntar sempre* ou *Permitir tudo*; cada alteração que ela faz vai para o Centro de logs (categoria AI).
- **Pintar mapas de blocos**: *Adicionar › Mapa de blocos (fase)* coloca uma fase; selecione-a e abra a aba **Blocos**. Escolha um bloco, ative **Pintar blocos** e clique ou arraste na cena: **Pincel** pinta bloco a bloco, **Preencher** preenche a área contígua do mesmo bloco e **Apagar** limpa; cada traço é um passo de desfazer, e arrastar com o botão direito continua movendo a vista. **+ Bloco de cor…** adiciona um bloco colorido e **Sólido (bloqueia)** faz o bloco selecionado barrar corpos. Com uma *Imagem do conjunto de blocos* em Propriedades, **Cortar em … blocos** a divide pelo tamanho do bloco, e qualquer bloco dela pode ser pintado.
- **Animador (estados de animação)**: um sprite com *Animações* pode trocar de clipe sozinho pela aba **Animador**: cada linha diz *From* (ou *Qualquer*), *To* e *When* (uma condição como `speed > 10`, `!grounded` ou `hurt == 1`; vazia espera terminar um clipe tocado uma vez). As linhas são verificadas de cima para baixo a cada quadro e vale a primeira que corresponde. O diagrama mostra os estados e setas e, durante o jogo, destaca a animação que está tocando.
- **Luzes, paralaxe, caminhos, quadros-chave e recursos**: *Cena › Configurações da cena…* tem *Escuridão para luzes*; objetos com o componente **Luz** iluminam a escuridão ao redor (cor, raio, brilho), no RYTE e nos jogos exportados. *Paralaxe* nas propriedades move um objeto mais devagar que a câmera (0 fica na tela, 0,5 metade da velocidade) e *Repetir para os lados* em um sprite cria um fundo infinito. O comportamento **Encontrar caminho até** anda até um objeto pelo nome contornando os blocos sólidos de um mapa; scripts podem chamar `game.findPath(x1, y1, x2, y2)`. *Cena › Bloquear camadas…* impede escolher ou arrastar na cena os objetos dessas camadas (a lista ainda os seleciona). A aba **Linha do tempo** grava chaves de posição, giro, tamanho e esmaecimento: clique na faixa para escolher um tempo, mova ou altere o objeto e clique em *Chave com valores atuais*; *Tamanho* e *Repetir* definem a reprodução. A aba **Recursos** mostra as imagens e sons da cena: arraste uma imagem para a cena para colocá-la ou clique duas vezes para dá-la ao sprite selecionado.
- **Programa para desktop**: *Exportar jogo… › Programa para desktop* cria um programa que roda o jogo em sua própria janela (F11 tela cheia) — um `.app` no macOS e, nos outros sistemas, uma pasta com o programa e uma pasta `game`. Quando o `macdeployqt` ou `windeployqt` é encontrado, as bibliotecas do Qt são copiadas para rodar em outros computadores; caso contrário (e no Linux), é preciso ter o Qt 6 instalado.
- **Designs de UI como apps**: *Dev Studio: executar app* abre o `.ryui` como uma janela real. *Dev Studio: configurações da janela do app…* escolhe janela sem moldura, barra de título própria, cor e espessura da borda, cantos arredondados, redimensionável, sempre no topo e opacidade; *Editar script do app…* e *Editar script de clique da seleção…* adicionam JavaScript (`app.text`, `app.setText`, `app.value`, `app.show` / `hide`, `app.navigate`, `app.message`, `app.setTitle`, `app.close`, `app.vars`).

## Janelas, projetos e o iniciador

- **Nova janela**: *Arquivo › Nova janela* (**Ctrl+Shift+N**) ou, no macOS, clique com o botão direito no RYTE no Dock › **Nova janela**. Cada janela é independente e começa na página inicial, onde **Novo projeto…** pede um lugar e um nome e abre a nova pasta.
- **Modo de arquivo único**: abrir um arquivo sozinho (clique duplo, *Abrir com › RYTE*, `ryte --gui file.html`) sem nenhuma pasta aberta torna a janela um *Projeto indefinido*: só esse arquivo é editado ali, e abrir, soltar ou abrir rapidamente qualquer outra coisa é recusado, com a opção de sair do modo ou abrir em uma nova janela. *Arquivo › Sair do modo de arquivo único* o encerra; *Configurações › Workbench › Modo de arquivo único* o desliga.
- **Assistente de configuração**: na primeira execução, o RYTE pergunta o idioma, o tema, a fonte e o tamanho do editor e os atalhos de teclado (VS Code, JetBrains ou Sublime Text). *Ajuda › Assistente de configuração…* o executa de novo.
- **Iniciador** (o botão ⚡ ao lado da caixa de pesquisa, **Ctrl+Alt+Shift+T**): uma única pesquisa em todas as configurações, temas, o Estúdio de temas, comandos e editores abertos; o resto vira uma pesquisa no Google. Pesquisar no texto dos arquivos do projeto continua sendo **Ctrl+Shift+F**.

## Verificação de recursos e visualização de shaders

- Ao abrir a pasta, suas imagens e sons são verificados (*Exibir › Recursos: verificar tamanhos e resoluções* verifica de novo): arquivos acima do tamanho recomendado para celular e web, imagens com mais de 2048 pixels de lado e, em projetos Unity, Godot ou Unreal e pastas textures / sprites, texturas cujos lados não são potência de dois. Eles aparecem em Problemas com um botão **Compactar**: imagens são reduzidas (para potências de dois, se isso foi relatado) e recodificadas; sons são recodificados dentro do RYTE (WAV em 16 bits 44,1 kHz, MP3 e M4A a 128 kbit/s). O original fica guardado na pasta de dados do RYTE (asset-backups). Os limites ficam em *Configurações › Recursos*.
- **Visualização de shaders**: ▶ em um arquivo .frag, .glsl, .hlsl, .fx ou .shader do Unity (ou *Exibir › Shader: abrir visualização ao vivo*) o desenha ao lado do editor e redesenha enquanto você digita. Alterne entre esfera, cubo e sprite, uma textura xadrez, UV ou alfa (ou sua própria imagem), uma luz de visualização, a rotação e o fundo; erros de compilação aparecem por cima. Funcionam GLSL, `mainImage` do Shadertoy, HLSL e programas de fragmento ShaderLab: HLSL e ShaderLab são traduzidos para GLSL, com os padrões de Properties, `_Time` e a textura conectados. Arquivos include do motor (funções UnityCG e afins) não estão disponíveis, e todas as texturas usam a da visualização.

# Workbench e layout

A janela é formada por painéis arredondados:

- **Barra de atividades** (à esquerda): Explorador, Pesquisa, Controle do código-fonte, Projeto, Executar e Depurar, e embaixo o Theme Studio e as Configurações. Clique de novo no ícone ativo para ocultar a barra lateral.
- **Ferramentas de desenvolvimento** (o botão `</>` à esquerda da caixa de pesquisa, no topo): um menu com *Codificar / decodificar* (Base64, URL, hex, JWT…), Jupyter, o profiler, a cobertura, o cliente de banco de dados, Docker, dev containers, desenvolvimento remoto, colaboração, o emulador de reversing e o analisador de pacotes.
- **Kits de desenvolvimento** (os sete botões à direita de `</>`): bancada de API, mapa do código, teste de carga, editor de traduções, tarefas agendadas, dependências e gravação de tela. Cada um também é um comando da paleta de comandos.
- **Barra lateral principal**: mostra a visão escolhida na barra de atividades.
- **Área de edição**: abas dos arquivos abertos. Divida com Ctrl+\ para ver arquivos lado a lado; cada divisão é um *grupo de editores*. Arraste uma aba ou arquivos para a borda esquerda, direita, superior ou inferior de um editor para dividi-lo ali.
- **Barra lateral secundária**: a estrutura do arquivo atual.
- **Painel**: Terminal, Saída, Problemas, Referências e Console de Depuração.
- **Barra de status**: branch do Git, problemas, posição do cursor, recuo, codificação, linguagem, interpretador Python, estado do servidor de linguagem e tema. Clique em um item para agir sobre ele.

## Botões de layout

Os quatro botões no canto superior direito alternam a barra lateral principal (Ctrl+B), o painel (Ctrl+J) e a barra lateral secundária (Ctrl+Alt+B). O primeiro abre **Personalizar layout**: mostrar ou ocultar cada parte, barra lateral à esquerda ou direita, painel embaixo, à esquerda ou à direita, Modo Zen (Ctrl+K Z) e tela cheia (F11).

## Abas

Arraste abas para reordená-las; tire uma da barra e solte em outro grupo para movê-la, ou na borda de um editor para dividir. Clique com o botão direito para Fechar, Fechar outros, Dividir à direita, Copiar caminho e Revelar no explorador. Um ponto (●) indica alterações não salvas. Ctrl+PgDown e Ctrl+PgUp trocam de aba; Ctrl+W fecha.

Quando as abas não cabem, a barra rola (roda do mouse ou setas) e as abas mantêm o título completo; as bordas esmaecem onde há mais abas escondidas, e ▾ à direita lista todos os editores abertos. *Área de trabalho › Largura da aba › Encolher quando lotado* estreita as abas primeiro.

Ctrl+K Ctrl+W fecha todos os editores e Ctrl+K U fecha os salvos. **Ctrl+Shift+T** reabre o último editor fechado. **Ctrl+R** (Abrir recente) lista pastas e arquivos recentes; Arquivo › Nova janela (Ctrl+Shift+N) abre outra janela.

## Locais recentes, abas de rascunho e alterações não salvas

- **Ctrl+Tab** (Control+Tab no macOS) lista os últimos lugares que você editou, com uma prévia do código. Segure Ctrl e pressione Tab para descer (Shift+Tab para subir); solte para ir até lá.
- **Abas de rascunho** (Arquivo › Nova aba de rascunho…) são notas que o RYTE guarda sem um arquivo. Escolha uma linguagem para ter cores de sintaxe; elas voltam depois de reiniciar. *Abrir aba de rascunho…* lista e *Excluir aba de rascunho* remove.
- **Hot exit**: o RYTE fecha sem perguntar sobre alterações não salvas e as traz de volta na próxima inicialização, inclusive arquivos sem título (*Arquivos › Hot Exit*).
- **Arrastar e soltar**: solte arquivos em um editor para abri-los, ou em uma borda para abri-los em uma nova divisão. Com **Shift** pressionado, os caminhos (relativos ao arquivo) são inseridos naquele ponto; soltos no terminal, os caminhos são digitados entre aspas.

## Paleta de comandos e abertura rápida

- **Ctrl+P** — encontra um arquivo pelo nome. Digite `:` e um número para ir a uma linha.
- **Ctrl+Shift+P** — executa qualquer comando.
- **Ctrl+Shift+O** — vai para um símbolo (função, classe…) do arquivo atual.
- **Ctrl+G** — vai para uma linha.
- O coreano pode ser buscado só pelas consoantes iniciais: `ㅍㅇㅇㄱ` encontra *파일 열기* (paleta de comandos, abertura rápida e configurações).
- Ao gravar um atalho, e na paleta de comandos quando a interface não está em coreano, o método de entrada muda para inglês e volta depois (*Workbench › Mudar para entrada em inglês*).

A caixa de pesquisa no topo da janela (*central de comandos*) também abre a abertura rápida.

## Console de comandos: tudo pelo teclado

- **Ctrl+Alt+;** abre o console de comandos (*Exibir › Console de comandos*), também sobre uma caixa de diálogo aberta. Digite `COMMAND.HELP` para os grupos de comandos, `COMMAND.SEARCH "save all"` para achar um, **Tab** para completar nomes e argumentos, **↑ ↓** para o histórico.
- Todo comando de menu tem um nome: *Arquivo › Salvar tudo* é `COMMAND.FILE.SAVE_ALL`, *Git: Pull* é `COMMAND.GIT.PULL`. Os nomes ignoram maiúsculas, e o fim de um nome basta quando é único (`COMMAND.SAVE_ALL`). Argumentos com espaços vão entre aspas, e `nome=valor` também vale.
- **Ctrl+Shift+Alt+;** (ou `COMMAND.GUI.INSPECT`) põe um número em tudo o que dá para usar na tela. Depois `COMMAND.CLICK 12`, `COMMAND.INPUT 23 "texto"`, `COMMAND.SETVALUE 31 75`, `COMMAND.TOGGLE 42`, `COMMAND.FOCUS 5` e `COMMAND.INSPECT 15` agem nele. Se a tela mudou, o número recusa em vez de acertar outra coisa.
- Botões de diálogo vão pela função, não pelo texto: `COMMAND.CLICK.OK`, `COMMAND.CLICK.CANCEL`, `COMMAND.CLICK.YES`. `COMMAND.GUICLOSE.CURRENT` fecha o diálogo ou pop-up da frente como Cancelar.
- `COMMAND.CURSOR.MOVE`, `COMMAND.CURSOR.CLICK`, `COMMAND.CURSOR.DRAG` e `COMMAND.CURSOR.SCROLL` movem um ponteiro próprio dentro das janelas do RYTE (nunca em outro lugar da tela) para telas de desenho e janelas de visualização. `COMMAND.INPUT.TEXT` e `COMMAND.INPUT.KEY CTRL+S` digitam texto e pressionam teclas.
- Várias linhas entre `COMMAND.BEGIN` e `COMMAND.END`, ou coladas de uma vez, rodam como uma macro, um passo por vez (**Esc** para). `COMMAND.MACRO.RECORD nome` anota o que você executa, menus e atalhos incluídos; `MACRO.RUN`, `MACRO.PREVIEW`, `MACRO.DEBUG` e `MACRO.EDIT` usam isso. As macros conhecem `SET`, `$variáveis`, `REPEAT`, `IF`, `FUNCTION`/`CALL`, `WAIT` e `ON.ERROR CONTINUE`.
- `COMMAND.ALIAS`, `COMMAND.FAVORITE` e `COMMAND.HISTORY` guardam seus nomes curtos e linhas. *Ajuda › Ajuda dos comandos* percorre todos os comandos, e `COMMAND.HELP.EXPORT arquivo.md` grava a referência inteira. `COMMAND.SYSTEM.COVERAGE` informa até onde os comandos chegam.
- Comandos de menu rodam exatamente como pelo menu, com as mesmas perguntas e o mesmo Desfazer. Texto digitado e valores de configurações ficam fora do histórico salvo e do log.

# Explorador

- Clique em uma pasta para abri-la — a seta gira para baixo — e clique de novo para fechá-la.
- Um clique abre o arquivo (ou dois cliques, ver *Explorador › Abrir com um clique*).
- Botão direito: Novo arquivo, Nova pasta, Renomear, Mover para a lixeira, Copiar caminho, Copiar caminho relativo, Revelar no Explorador de Arquivos/Finder e Abrir no terminal.
- Arraste arquivos e pastas para movê-los (com uma confirmação que pode ser desativada).
- Os nomes de arquivos mostram o estado como no VS Code: **vermelho** quando o arquivo tem erros, **amarelo** quando tem avisos e, caso contrário, a cor do Git. Um selo após o nome mostra o número de problemas e a letra do Git — **M** modificado, **U** não rastreado, **A** adicionado, **D** excluído, **R** renomeado, **!** conflito (ex.: `2, M`). As pastas recebem um ponto e a cor do conteúdo. Os editores abertos e as abas usam as mesmas cores (*Explorador › Selos de decoração*, *Problemas › Problemas nos nomes de arquivos*, *Área de trabalho › Cores / Selos de decoração nas abas*).
- Arquivos ocultos, nomes excluídos (*Arquivos › Excluir*, curingas permitidos), ordem, ícones, recuo e espaçamento estão em Configurações › Explorador.

- **EDITORES ABERTOS** (acima da pasta) lista os arquivos abertos por grupo de editores; ● marca os não salvos e × os fecha.
- **LINHA DO TEMPO** (abaixo da pasta) mostra o histórico local e os commits do Git do arquivo ativo. Clique em uma entrada para compará-la com o arquivo atual; clique com o botão direito para restaurá-la.
- Clique com o botão direito em um arquivo › **Selecionar para comparar** e depois em outro › **Comparar com '…'** para abri-los no editor de diferenças.

**Workspaces com várias raízes**: *Arquivo › Adicionar pasta ao workspace…* coloca várias pastas em uma janela (ou abra várias pastas de uma vez, ou um arquivo `.code-workspace` do VS Code com *Abrir workspace de arquivo…*). Cada pasta tem sua própria árvore com cabeçalho; clique com o botão direito no cabeçalho para adicionar ou remover pastas, localizar na pasta ou abrir um terminal. *Salvar workspace como…* grava um arquivo `.code-workspace`; a pesquisa, a Abertura rápida e o editor de pesquisa abrangem todas as pastas.
- **Expandir tudo e capturas**: o botão ⌄ (ou *Explorador: expandir todas as pastas*) abre todas as pastas exceto as de *Manter fechadas ao expandir tudo* (`node_modules`, `.git`, `build`… por padrão; clique direito numa pasta › *Excluir de expandir tudo*). Clique direito › *Ocultar no modo de captura* marca arquivos e pastas que *Exibir: alternar modo de captura* oculta (aparecem esmaecidos com o modo desligado). O botão de imagem abre *Captura da árvore de pastas*: desmarque entradas, expanda ou recolha pastas, veja a prévia e copie ou salve como PNG.

# Editando código

## Básico

Desfazer Ctrl+Z, Refazer Ctrl+Y, Recortar/Copiar/Colar Ctrl+X/C/V. Sem seleção, Recortar e Copiar pegam a linha inteira. Tab e Shift+Tab aumentam e diminuem o recuo das linhas selecionadas.

- **Mover linha**: Alt+Cima / Alt+Baixo. **Copiar linha**: Shift+Alt+Baixo. **Excluir linha**: Ctrl+Shift+K.
- **Comentar**: Ctrl+/ alterna comentário de linha e Shift+Alt+A comentário de bloco, no estilo da linguagem.
- **Fechamento automático**: colchetes e aspas se fecham sozinhos; digitar o caractere de fechamento o pula; Backspace entre um par apaga os dois; digitar um colchete com seleção a envolve.
- **Recuo automático**: Enter mantém o recuo e aumenta após `{` ou `:`; `}` diminui o próprio recuo.
- O **recuo** é detectado ao abrir o arquivo (tabulações ou espaços e sua largura).
- **Transformar**: menu Editar › Maiúsculas, Minúsculas, Maiúsculas iniciais, Ordenar linhas.
- **Formatar documento** (Shift+Alt+F) usa o servidor de linguagem; *Formatar ao salvar* faz isso a cada salvamento.

## Vários cursores e seleções

- Alt+clique adiciona um cursor (ou Ctrl+clique, ver *Modificador de vários cursores*).
- Ctrl+Alt+Cima / Baixo adiciona um cursor na linha de cima ou de baixo.
- Ctrl+D seleciona a próxima ocorrência; Ctrl+Shift+L seleciona todas.
- **Alt+Shift+arrastar** faz uma seleção retangular (de coluna).
- Tudo o que você digita vale para cada cursor. Esc volta a um cursor só.

## Localizar e substituir

Ctrl+F abre a barra de busca e Ctrl+H adiciona Substituir. Ative *Diferenciar maiúsculas* (Aa) e *Expressão regular* (.*). Enter vai para a próxima ocorrência e Shift+Enter para a anterior. Todas são destacadas e contadas. Pesquise em todo o workspace com Ctrl+Shift+F.

## Dobramento, minimapa e guias

- Clique nas setas da margem ou use Ctrl+Shift+[ e Ctrl+Shift+] para recolher e expandir; Ctrl+K Ctrl+0 recolhe tudo e Ctrl+K Ctrl+J expande tudo.
- O minimapa à direita mostra o arquivo inteiro; clique ou arraste para rolar.
- Guias de recuo, réguas, espaços visíveis, números de linha (normais, relativos, a cada 10) e o destaque da linha atual estão em Configurações › Editor.

## Zoom

Ctrl+= e Ctrl+- mudam o tamanho da fonte do editor; Ctrl+0 restaura. Ctrl+roda faz o mesmo. Alt+roda rola mais rápido.

## Seleções, linhas e colchetes

- **Expandir / Reduzir seleção** (Shift+Alt+Right / Left) amplia a seleção para a palavra, a string, os colchetes, a linha e o bloco. **Selecionar linha** é Ctrl+L.
- **Copiar linha acima / abaixo** (Shift+Alt+Up / Down), **Inserir linha abaixo / acima** (Ctrl+Enter / Ctrl+Shift+Enter), **Unir linhas**, **Duplicar seleção**.
- Editar › **Linhas**: ordenar crescente ou decrescente, inverter, excluir duplicadas, remover espaços à direita, converter recuo em espaços ou tabulações.
- Editar › **Transformar**: MAIÚSCULAS, minúsculas, Título, snake_case, camelCase, PascalCase e kebab-case.
- **Ir para colchete** (Ctrl+Shift+\) pula para o colchete correspondente; *Selecionar até o colchete* seleciona o conteúdo. *Alternar modo de seleção de coluna* deixa retangulares as seleções com o mouse e Shift+setas.

## Emmet

Em arquivos HTML, CSS e semelhantes, digite uma abreviação e pressione **Tab**: `ul>li.item$*3` vira uma lista de três itens, `!` uma página HTML, `.box` um div e `m10` `margin: 10px;`. Suporta `>`, `+`, `^`, `*N`, numeração com `$`, `#id`, `.class`, `[attr]`, `{text}`, grupos e `lorem`. Desative com *Emmet: Expandir com Tab*.

## Rolagem fixa e cores de colchetes

Ao rolar, as linhas que abrem a classe, a função e os blocos atuais ficam no topo do editor; clique em uma para ir até ela (*Rolagem fixa*). Os colchetes são coloridos pelo nível de aninhamento e os de fechamento sem par aparecem como erros (*Colorização de pares de colchetes*).

## Codificações, fim de linha e EditorConfig

- Clique na codificação da barra de status para **Reabrir com codificação** ou **Salvar com codificação**: UTF-8, UTF-8 com BOM, UTF-16, Windows 1252, ISO 8859-1/15, EUC-KR, Shift JIS, GBK, Big5 e outras. Com *Adivinhar codificação* ativado, um arquivo que não é UTF-8 válido abre na codificação que melhor combina com os bytes, e um aviso informa qual.
- Clique em LF/CRLF para mudar o fim de linha e no recuo para alternar entre tabulações e espaços, mudar o tamanho ou detectá-lo de novo.
- Arquivos **.editorconfig** são seguidos: `indent_style`, `indent_size`, `tab_width`, `end_of_line`, `charset`, `trim_trailing_whitespace` e `insert_final_newline` (*Arquivos › EditorConfig*).

# Conveniências

## Abas e grupos

- Um clique no explorador abre uma **aba de visualização** (título em itálico) que o próximo clique reutiliza; clique duplo, edição ou Ctrl+K Enter a mantêm (*Workbench › Abas de visualização*).
- O clique do meio fecha uma aba; clique duplo ou do meio na área vazia da barra cria um arquivo novo. Ctrl/⌘+clique e Shift+clique selecionam várias abas para fechar ou arrastar juntas.
- Arquivos com o mesmo nome mostram a pasta que os diferencia (`index.ts · src`). Passe o mouse sobre uma aba para ver as primeiras linhas do arquivo.
- Clique com o botão direito numa aba: **cor da aba**, *Bloquear grupo* (editores novos abrem em outro), *Abrir em nova janela* (ou arraste a aba para fora da janela) e *Dividir para baixo*. Abas fixadas mostram só o ícone.
- O botão ▾ lista as abas de um grupo. Ctrl+1…9 vão para uma aba (9 é a última). Clique duplo na linha entre grupos os iguala; *Inverter layout do editor* (Shift+Alt+0) troca linhas e colunas.
- Configurações de *Workbench*: abas em várias linhas, abas da mesma largura, limite de editores abertos, ampliar o grupo ativo. A divisão volta após reiniciar e Ctrl+Shift+T reabre um grupo fechado.

## Ajudas para digitar

- Parênteses e aspas fechados para você ficam esmaecidos até você passar por eles; o botão { } da barra de status liga e desliga o fechamento automático.
- Enter dentro de uma string a divide do jeito que a linguagem junta strings; Enter num comentário o continua. Linhas em branco perdem o recuo deixado nelas.
- Ctrl+; põe ou tira `;` no fim das linhas. *Organizar vírgulas finais* e *Reindentar seleção* arrumam listas e blocos colados.
- Erros de digitação conhecidos são corrigidos ao digitar (`teh` → `the`); Desfazer traz de volta o que você digitou. Adicione os seus em *Editor › Correções próprias*.
- *Editor › Passos de desfazer* desfaz por palavra ou por pausa; *Arquivo › Histórico de desfazer…* volta a qualquer passo. *Reverter arquivo* também pode ser desfeito.
- O botão **AB** de Substituir preserva maiúsculas: `foo` → `bar`, `Foo` → `Bar`, `FOO` → `BAR`.

## Copiar e colar

- Ctrl+C sem seleção faz a linha copiada piscar. O código copiado mantém as cores de sintaxe em documentos e e-mails. *Copiar sem recuo* e *Copiar referência…* (caminho:linha, Markdown, link remoto) ficam em Ferramentas › Arquivos.
- Depois de colar, um botãozinho oferece: texto simples, recuo ajustado ou original, como string ou **JSON como tipos** (TypeScript, Python, Go, Rust, C#, Java, Kotlin, Swift, C++).
- No Markdown, colar um link sobre texto selecionado cria `[texto](link)`, células de planilha viram tabela e texto formatado da web vira Markdown.
- Arquivos copiados no gerenciador de arquivos são colados como caminhos relativos no editor e como arquivos no explorador (lá Ctrl+C / Ctrl+V copiam arquivos).

## Mais copiar, colar e arrastar

- Com vários cursores, colar tantas linhas quanto cursores dá a cada cursor sua linha. Uma captura colada no Markdown pede um nome de arquivo; texto colado que parece senha ou chave de API gera um aviso.
- **Alt+soltar** um arquivo de código sobre o código insere a linha `#include` / `import` / `require`; imagens soltas em HTML ou CSS viram `<img>` / `url()`. Ao arrastar texto selecionado aparece onde ele cai; com Alt ele é copiado em vez de movido. Uma aba solta no terminal digita o caminho, no Finder / Explorador copia o arquivo. Texto arrastado para uma pasta do explorador vira um arquivo novo.
- **Códigos de cor** (`#e53935`, `rgb()`, `hsl()`) têm uma pequena amostra na frente; clique para escolher uma cor e o código acompanha, na mesma notação (*Editor › Amostras de cor*).

## Encontrando o caminho

- Ctrl+F com várias linhas selecionadas busca só dentro delas (≡). A barra de busca mostra `3 / 27`, a barra de rolagem marca resultados e problemas e, ao passar o mouse, mostra o código naquela altura. A barra de busca pode ser arrastada e lembra suas opções por arquivo. Esc duas vezes limpa os destaques.
- Depois de ir a uma definição, `← arquivo:linha` na barra de status leva de volta; clique em `Ln, Col` para ir a uma linha. F8 / Shift+F8 mostram o problema abaixo da linha. Alt+F3 / Shift+Alt+F3 vão para a próxima / anterior ocorrência da palavra.
- Ctrl+P lista primeiro os arquivos recentes e entende `main.cpp:42`, `main.cpp@run` e pedaços de caminho como `ui/main`. Em Ir para símbolo (Ctrl+Shift+O), `:` agrupa por tipo. Ctrl+Shift+; leva o teclado à trilha de navegação. Um clique numa linha fixa vai ao fim do bloco; Ctrl+clique, ao início.
- A Busca (Ctrl+Shift+F) tem chips para arquivos abertos, arquivos alterados e a pasta atual; clique duplo num resultado altera a linha ali mesmo. Linhas alteradas desde que o arquivo foi aberto têm uma marca fina na margem.

## Arquivos

- No explorador, digite para ir a um nome (consoantes iniciais coreanas também) e aperte **Espaço** para uma prévia sem abrir aba. Arquivos novos sugerem a extensão comum da pasta; renomear seleciona o nome sem a extensão. Clique direito: *Duplicar*, *Expandir / Recolher tudo*, *Adicionar aos favoritos*, *Converter* finais de linha ou codificação. Os botões no topo recolhem pastas, mostram arquivos ocultos e excluídos, seguem o arquivo ativo e mudam a ordem (também por tamanho). Com vários arquivos selecionados aparece uma barra com Copiar, Comparar, Preparar e Lixeira. Arquivos alterados há pouco ganham um ponto.
- Renomear um arquivo oferece atualizar as linhas de import que o citam. Abrir um arquivo fora do workspace oferece adicionar a pasta dele. Arquivos grandes podem abrir somente leitura. Arquivos somente leitura mostram 🔒 e salvam com *Salvar como*. Se um arquivo muda no disco enquanto você tem alterações não salvas, uma barra oferece Comparar, Manter as minhas e Usar a versão do disco. Salvar recria uma pasta apagada.

## Mais ajudas de edição

- **Ctrl+Alt+'** alterna as aspas da string do cursor (' → " → `) e corrige os escapes. *Trocar os colchetes ou aspas ao redor…* troca `( )` por `[ ]`, `" "` etc.; *Remover os colchetes ou aspas ao redor* os tira. **Ctrl+Alt+I** seleciona dentro dos colchetes ou aspas mais próximos, e de novo inclui os colchetes.
- **Ctrl+Alt+T** (*Alternar valor*) inverte o valor no cursor: `true` ↔ `false`, `on` ↔ `off`, `left` ↔ `right`, `==` ↔ `!=`, `&&` ↔ `||` … (adicione os seus em *Editor › Valores próprios para alternar*). *Duplicar e comentar o original* mantém uma cópia comentada acima. *Envolver com…* envolve as linhas selecionadas em `if`, `for`, `try`, uma região ou uma tag da linguagem do arquivo.
- **Macros**: Ctrl+Alt+R inicia e para a gravação do que você digita no editor (a barra de status mostra ● durante a gravação), Ctrl+Alt+P a reproduz como um só passo de desfazer.
- Movimento: Ctrl+Alt+← / → (⌃⌥ no macOS) andam por partes de palavras camelCase e snake_case; com Shift selecionam, com Backspace / Delete apagam. Ctrl+↑ / ↓ (⌃PageUp / ⌃PageDown no macOS) rolam uma linha sem mover o cursor. Ctrl+K L põe a linha do cursor no centro, no topo e na base. Ir para a linha (Ctrl+G) também aceita `50%`, `+10`, `-5` e `$`.
- Recolhimento: Ctrl+K Ctrl+1 … 5 recolhem aquele nível, Ctrl+K Ctrl+/ recolhe comentários de bloco, Ctrl+K Ctrl+- recolhe tudo exceto em volta do cursor, Ctrl+K Ctrl+L alterna o recolhimento no cursor. Ctrl+K Ctrl+P vai para a linha que abre o bloco externo.
- Ir: Alt+F5 / Shift+Alt+F5 para a próxima / anterior alteração (Git), Ctrl+F8 / Ctrl+Shift+F8 só para o próximo / anterior erro, **Alt+O** entre cabeçalho e fonte C/C++, *Ir para o arquivo de teste ou de implementação* entre `foo.ts` e `foo.test.ts`, `util.py` e `test_util.py` …
- Configurações: *Descer depois de comentar*, *Formatar ao colar*, *Aparar só as linhas alteradas*, *Conversão de números ao passar o mouse* (hexadecimal, binário, octal e caractere), *Modo foco* (escurece tudo exceto o bloco do cursor).

## Itens numerados, mosaico e capturas de código

- **Itens numerados** (*Ferramentas › Itens numerados*, nas linhas selecionadas ou no arquivo inteiro): *Renumerar a partir de 1* corrige uma lista depois que um item foi apagado ou movido (1. 3. 4. vira 1. 2. 3., e uma lista que começa em 123 passa a começar em 1); *Renumerar mantendo o primeiro número* conta a partir de onde a lista começa. Listas aninhadas contam separadamente. *Verificar numeração* lista números pulados, repetidos ou fora de ordem sem mudar nada; *Mudar estilo…* alterna entre 1. 1) (1) a. A. i. I. 가. ① 1번; *Inverter a ordem* inverte os itens (com as linhas abaixo deles). Markdown e texto simples usam todas as linhas; no código só mudam comentários e o texto de uma string como `print("2. …")`, então o código em si nunca é tocado. Datas como `2024. 3. 15.`, títulos, blocos de código e listas de um único item ficam como estão.
- **Mosaico** (*Mosaico na seleção* no menu de contexto do editor ou na paleta): cobre o código selecionado na tela para capturas, transmissões e compartilhamento de tela. O texto continua no arquivo e pode ser editado; o mosaico acompanha as edições. Clique com o botão direito de novo para *Remover mosaico*, ou use *Remover todos os mosaicos*.
- **Capturas de código** (*Captura de código…*): as linhas selecionadas (ou o arquivo) como imagem com cores, números de linha e moldura de janela. Desenhe por cima com lápis, caneta, pincel, marca-texto, retângulo, elipse, seta e texto, e arraste um mosaico sobre o que quiser esconder; Ctrl+Z desfaz. Os mosaicos e segredos ocultos do editor continuam ocultos na imagem. **Copiar** coloca na área de transferência, **Salvar PNG…** salva.

## Arquivos compactados e programas

- **Converter som e vídeo** (*Designer Studio: Converter som ou vídeo…*, ou *Converter…* em arquivos e pastas no explorador): solte ou adicione vários arquivos, escolha o formato — MP3, M4A, OGG, Opus, FLAC, WAV, AIFF, WMA, MP4, MOV, MKV, WebM, AVI, M4V ou GIF — e a qualidade, e clique em **Converter**. *Manter os fluxos* reempacota MP4 / MOV / MKV / M4V sem recodificar (rápido, sem perda). Arquivos existentes nunca são sobrescritos; clique duplo em um concluído para mostrá-lo. Usa o ffmpeg quando instalado (todos os formatos), com os codificadores que ele tiver; sem ffmpeg, o som é convertido pelo codec próprio do RYTE.
- **Arquivos compactados** (.zip, .7z, .rar, .tar, .tar.gz, .tar.xz, .tar.bz2, .tar.zst, .iso, .cab, .xar, .cpio, .lzh, .deb, .rpm) abrem como lista dos seus arquivos: **Extrair tudo…**, **Extrair seleção…**, e clique duplo abre um arquivo no RYTE. No explorador, clique com o botão direito em um arquivo compactado para *Extrair aqui* ou *Extrair para…*, e em quaisquer arquivos ou pastas para *Compactar…* (ZIP, 7z, tar.gz, tar.xz, tar.bz2, tar ou ISO). Arquivos ZIP podem ter senha: **AES-256** (abrem no 7-Zip, WinZip, Keka e RYTE) ou **ZipCrypto** (fraca, mas qualquer descompactador abre). O RYTE pede a senha quando um ZIP precisa. A extração nunca grava fora da pasta escolhida. Formatos além de ZIP usam o bsdtar, incluído no macOS e no Windows 10 ou posterior; no Linux instale libarchive-tools.
- **Executar e Abrir com**: clique com o botão direito em um programa ou instalador no explorador para **Executar** (.app, .pkg, .dmg no macOS; .exe, .msi, .bat no Windows; .AppImage, .deb, .run e executáveis no Linux; scripts; um programa do Windows pelo Wine, se instalado). O RYTE pergunta antes de iniciar qualquer coisa. **Abrir com…** (explorador, ou a paleta para o arquivo aberto) abre o arquivo em outro programa; *Executar programa…* escolhe um para executar.
- **Empacotar um programa**: *Empacotar programa como app ou instalador…* (ou clique direito em um programa ou sua pasta › **Empacotar como app ou instalador…**) cria a partir de um programa compilado um **.app** e um **.dmg** do macOS, um **.deb** do Debian/Ubuntu, um **.pkg.tar.zst** do Arch ou um instalador **.exe** do Windows. Escolha o arquivo, ou a pasta e o programa a iniciar nela, depois o nome, a versão, o identificador, a descrição, o mantenedor e um ícone PNG opcional. Pacotes Linux instalam em `/opt/<nome>` com um comando em `/usr/bin` e um item de menu. O .dmg precisa do macOS (hdiutil), o .pkg.tar.zst precisa do zstd e o .exe precisa do NSIS (`makensis`). Um programa só roda no sistema para o qual foi compilado.

## Mais sobre arquivos, terminal e Git

- Menu Arquivo: *Novo arquivo da área de transferência* (a linguagem é adivinhada), *Novo arquivo ao lado do arquivo ativo…*, *Reabrir editor fechado…* (uma lista), *Abrir com o aplicativo padrão*, *Copiar conteúdo do arquivo* (também nas abas e no Explorador), *Comparar seleção com a área de transferência*, *Imprimir…* e *Exportar como HTML…*. Ao salvar um arquivo sem título, é sugerido um nome a partir do primeiro título, classe ou linha.
- Editar › *Copiar código como imagem* / *Salvar código como imagem…* desenham a seleção (ou um arquivo curto) com suas cores. Exibir › *Alternar sempre visível*, *Alternar painel maximizado* (ou clique duplo em uma guia do painel).
- No terminal, **Ctrl+F** busca na saída, histórico incluído. *Terminal: abrir saída no editor*, *salvar saída como…* e *inserir caminho do arquivo ativo* ficam no menu Terminal.
- A barra de status mostra quem alterou por último a linha do cursor e quando (clique para ver o commit). Menu Git: *mostrar o commit da linha atual*, *copiar hash do commit*, *preparar / remover da preparação o arquivo atual*, *descartar alterações do arquivo atual*, *preparar as linhas selecionadas* (só as alterações que tocam a seleção), *comparar arquivo com um branch…*. Editar › *Corrigir tudo* pede ao servidor de linguagem as correções automáticas.

## Barra de status, paleta e painéis

- Ao selecionar uma palavra, aparece quantas vezes ela ocorre no arquivo. *Temporizador de foco: iniciar / parar* conta 25 minutos de foco e depois uma pausa (durações em *Workbench*); clique no tempo para ver opções.
- Na paleta de comandos, `=` e um cálculo (`=1920/3`) mostra o resultado; Enter o copia.
- Localizar (Ctrl+F): **Alt+Enter** coloca um cursor em cada ocorrência; ⋯ copia as ocorrências ou as linhas correspondentes. O painel Problemas tem filtro, botão só erros e *Copiar todos os problemas*; o menu de contexto do painel Saída o abre no editor, copia tudo, quebra linhas ou limpa.
- *Ir › Nomear este marcador…* dá ao marcador um nome que a lista de marcadores mostra.

# Dados, HTTP, testes e sessões

## Tabelas, árvores JSON, bytes e bancos de dados

- *Exibir › Abrir como tabela (CSV / TSV)* mostra o arquivo ativo como tabela ao lado. Ordene clicando no cabeçalho (números ordenam como números), filtre todas as colunas ou uma, mude o delimitador e se a primeira linha é cabeçalho. Editar uma célula muda só aquele campo no arquivo; o status mostra a soma e a média dos números selecionados. *Copiar como TSV* e *Mostrar a linha no arquivo* ficam no menu de contexto.
- *Exibir › Abrir como árvore (JSON)* mostra JSON (comentários e vírgulas finais permitidos) como árvore. Busque com próximo / anterior, copie o caminho (`$.items[0].name`), o valor ou a chave, edite um valor ou vá até ele no arquivo. Enquanto o texto é inválido, a última árvore válida fica e o erro é mostrado.
- Arquivos binários abrem no **editor hex** (também *Abrir no editor hex* em qualquer arquivo). Digite dígitos hex ou, após **Tab**, texto; bytes alterados ficam coloridos até salvar. Ctrl+F busca hex ou texto, Ctrl+G vai a um deslocamento; o inspetor lê os bytes do cursor como inteiros, floats e UTF-8 em little ou big endian. Arquivos acima de 512 MB abrem somente leitura.
- Executáveis e bibliotecas (**ELF**, **PE** .exe / .dll, **Mach-O** incluindo universais) abrem no **inspetor de binários**: formato, arquitetura, ponto de entrada e SHA-256 no topo, e abas de seções (com entropia; em vermelho acima de 7,2 indica empacotado, compactado ou criptografado), símbolos, importações, exportações, bibliotecas vinculadas e strings (ASCII e UTF-16). Cada aba tem filtro, ordena por qualquer coluna e copia as linhas selecionadas; clique duplo numa linha mostra seus bytes no editor hex. *Abrir para engenharia reversa…* no topo abre no espaço de engenharia reversa (abaixo).
- Arquivos `.db`, `.sqlite` e `.sqlite3` abrem como **banco de dados**: tabelas, views e índices com contagem de linhas; a aba Dados filtra com WHERE e edita linhas (*Salvar alterações* / *Reverter*), Estrutura mostra colunas e SQL, e a aba SQL executa a instrução do cursor com **Ctrl+Enter**.

## Notebooks do Jupyter

- Arquivos `.ipynb` abrem como **notebook**: células de código, Markdown e brutas, cada uma com seu próprio editor. Um arquivo `.ipynb` vazio vira um notebook novo com uma célula de código.
- **Shift+Enter** executa a célula e vai para a próxima (adicionando uma no fim), **Ctrl+Enter** executa e fica, **Alt+Enter** executa e adiciona uma célula abaixo. *Executar tudo*, *Interromper*, *Reiniciar* e *Limpar saídas* ficam no topo; ▶ ↑ ↓ e a lixeira de cada célula a executam, movem e excluem, e o menu muda o tipo.
- As células rodam em um único processo Python que guarda as variáveis, com o interpretador escolhido em *Python: Select Interpreter*. O RYTE traz seu próprio kernel pequeno, então não é preciso instalar o Jupyter; só notebooks Python são executados.
- Abaixo de cada célula: o texto impresso, erros com a linha da célula, resultados (tabelas HTML como as do pandas, Markdown, imagens PNG / JPEG / SVG) e figuras do matplotlib. `input()` pergunta em uma caixa de diálogo, `display()` mostra mais de um resultado. As saídas são salvas no arquivo no formato do Jupyter.
- Células Markdown aparecem renderizadas depois de Shift+Enter ou Esc; clique duas vezes para editá-las de novo.

## Cliente de banco de dados

- *Ferramentas › Banco de dados: abrir o cliente de banco de dados* abre uma aba **Banco de dados** para servidores **PostgreSQL** e **MySQL / MariaDB**. *Nova conexão…* pede host, porta, usuário, senha e banco; a senha vai para o chaveiro do sistema (Chaveiro do macOS, Gerenciador de Credenciais do Windows, Secret Service) e o resto para `databases.json` na pasta de dados do RYTE.
- O RYTE fala com o servidor pelo próprio cliente de linha de comando, `psql` ou `mysql` / `mariadb`, então os métodos de login deles (SCRAM, TLS, `~/.pgpass`, arquivos de opções) funcionam. Instale as ferramentas cliente se faltarem (no macOS: `brew install libpq` ou `brew install mysql-client`).
- À esquerda aparecem esquemas, tabelas (views têm um olho) e colunas com seus tipos; clique duas vezes em uma tabela para ver as primeiras 1000 linhas.
- O editor SQL tem realce; **Ctrl+Enter** executa a instrução no cursor ou a seleção (entende `;` dentro de strings, comentários e corpos `$$`). Os resultados mostram até 10.000 linhas; NULL aparece em itálico. *Exportar CSV…* salva a grade.
- As linhas de uma tabela com chave primária podem ser editadas: clique duas vezes em uma célula, ou clique direito › *Definir como NULL*; células alteradas ficam destacadas e *Salvar alterações* (Ctrl+S) grava tudo em uma transação (*Reverter* desfaz).

## Docker

- *Ferramentas › Docker: abrir contêineres e imagens* abre uma aba **Docker**. Ela usa o comando `docker`, então funciona com o que ele estiver configurado: Docker Desktop, OrbStack, Colima, um `DOCKER_HOST` remoto ou um contexto.
- **Contêineres** lista cada contêiner com imagem, estado e portas, agrupados pelo projeto do Compose; os em execução têm uma marca verde de reprodução. Selecione um ou mais para *Iniciar*, *Parar*, *Reiniciar* ou *Remover* (remover pergunta antes). *Logs* acompanha o log em um terminal, e *Shell* (ou clique duplo) abre bash, ou sh, dentro de um contêiner em execução.
- **Imagens** lista as imagens com o tamanho; *Remover* apaga as selecionadas.
- *Compose up* (`up -d --build`) e *Compose down* rodam em um terminal com o `compose.yaml` / `docker-compose.yml` do workspace.
- As listas são atualizadas a cada 3 segundos enquanto a aba está visível.

## Capturas de pacotes

- Abrir um arquivo `.pcap` ou `.pcapng` (do tcpdump ou Wireshark) mostra seus pacotes: hora, origem, destino, protocolo, tamanho e um resumo. O RYTE decodifica quadros Ethernet, VLAN, loopback e Linux cooked, IPv4, IPv6, ARP, TCP, UDP, ICMP, consultas e respostas DNS, linhas de requisição e status HTTP e o nome do servidor em um Client Hello TLS.
- O filtro aceita palavras que devem coincidir todas: um protocolo (`tcp`, `dns`, `tls` …), `ip.addr==`, `ip.src==`, `ip.dst==`, `tcp.port==`, `udp.port==`, `port==` ou qualquer texto; `!` na frente nega uma palavra (`tcp !http`).
- Selecionar um pacote mostra suas camadas e campos; selecionar um campo destaca seus bytes no dump hexadecimal.
- **Seguir fluxo TCP** mostra a conversa TCP do pacote selecionado como texto, as duas direções em ordem e sem retransmissões. O RYTE lê capturas; ele não captura.

## Portas, perfis de ambiente, logs e mais

- **Portas**: *Portas: mostrar portas em escuta e processos* lista as portas TCP em que programas deste computador escutam (3000, 8080 …) com o processo, o PID e o usuário, atualizada a cada 3 segundos. Filtre por porta, processo ou PID; **Parar processo** pede ao programa que saia e **Forçar encerramento** o para na hora (os dois perguntam antes). Use quando uma porta estiver "já em uso".
- **Perfis de ambiente**: coloque `.env.dev`, `.env.staging`, `.env.prod` … na pasta do projeto e escolha um com *Ambiente: trocar perfil…* ou o item `env:` da barra de status. Terminais, builds, testes e depurações iniciados depois recebem `.env` mais o arquivo escolhido; ferramentas de IA e o Git não. Um perfil chamado prod, production ou live aparece em vermelho e pergunta antes da troca. `{{$dotenv NAME}}` em requisições .http também usa o perfil escolhido.
- **Logs filtrados**: *Exibir › Abrir como log filtrado* mostra um log ou qualquer arquivo de texto grande, somente leitura, com só as linhas que você quer: palavras para mostrar e para ocultar (separadas por vírgulas), ou só erros e avisos, que ficam coloridos. Clique duas vezes em uma linha para abri-la no editor. O arquivo não é alterado.
- **Itens fixados da área de transferência**: *Fixar um item da área de transferência…* mantém um trecho copiado no topo de *Colar do histórico da área de transferência* (Ctrl+Alt+V), mesmo após reiniciar; *Desafixar um item da área de transferência…* o remove.
- **Sobras antes de um commit**: quando as linhas preparadas adicionam notas TODO / FIXME ou saídas de depuração (console.log, debugger, print(, dbg!, var_dump, breakpoint()), o RYTE as lista e pergunta antes do commit. Desative com `git.checkLeftovers`.
- **WebSocket**: no Ambiente de API escolha *WebSocket* (ou digite um endereço `ws://` / `wss://` e clique em Carregar), conecte, escreva uma mensagem em Corpo e clique em Enviar; mensagens enviadas e recebidas aparecem com a hora.
- **O botão de caixa**, no fim da barra superior, reúne tudo isso em um menu, com *Verificar sobras nos commits* para ligar ou desligar a verificação.

## Laboratório: área de gráficos, viagem no tempo e chamadas em 3D

O botão de raio, no fim da barra superior, reúne essas ferramentas e também *Colaborar* para programação em par.

- **Área de gráficos** (*Gráficos: abrir área de gráficos*): escreva uma fórmula de x por linha (`y = a*sin(k*x - w*t)`). Os outros nomes viram controles deslizantes de -10 a 10, e ▶ faz `t` contar segundos para a curva se mover. Arraste para mover, use a roda para zoom em torno do mouse e clique duas vezes para redefinir. Trigonometria em radianos.
- **Viagem no tempo para Python** (*Viagem no tempo: gravar este arquivo Python*): roda o arquivo `.py` aberto e grava cada linha executada com suas variáveis locais. A aba abre abaixo do código; arraste o controle ou use as setas para ir e voltar, e o editor acompanha a linha. Valores alterados ficam coloridos; clique duas vezes em uma variável para ir à linha que a alterou por último; ↑ volta para onde a função foi chamada. Se o programa travou, começa na linha que lançou a exceção. *Salvar rastro…* guarda a execução em um arquivo `.trace` e *Viagem no tempo: abrir rastro…* o abre de novo. Só os seus arquivos são gravados (não as bibliotecas), os valores aparecem como texto (`repr`) e a gravação para depois de 100.000 linhas.
- **Chamadas em 3D** (uma aba do **Mapa do código**): as 300 funções mais conectadas como uma nuvem; funções que se chamam ficam próximas e a cor indica o arquivo. Arraste para girar, roda para zoom, clique em uma função para ver o que ela chama (laranja) e quem a chama (azul), clique duas vezes para abri-la.

## Requisições HTTP

- Num arquivo `.http` ou `.rest`, escreva `MÉTODO URL`, cabeçalhos, uma linha em branco e o corpo; separe requisições com `###`. `@nome = valor` define uma variável usada como `{{nome}}`; `{{$uuid}}`, `{{$timestamp}}`, `{{$randomInt}}`, `{{$processEnv NOME}}` e `{{$dotenv NOME}}` são embutidos, e `< arquivo.json` envia um arquivo como corpo.
- Clique em ▶ no canto superior direito do editor ou use **Ctrl+Alt+Enter** para enviar a requisição do cursor. A resposta abre ao lado com status, tempo e tamanho; JSON é formatado e imagens são exibidas. *Copiar requisição como curl* e *Colar curl como requisição* convertem nos dois sentidos.

## Grafo do Git e rebase interativo

- *Git › Mostrar grafo* desenha os branches como faixas com rótulos de branches e tags. Busque, mostre todos os branches ou só o atual, e escolha um commit para ver a mensagem e os arquivos alterados (clique duplo num arquivo para o diff). Clique com o botão direito num commit para fazer checkout, criar branch ou tag, cherry-pick, revert, reset (soft / mixed / hard) ou iniciar um rebase dali.
- *Git › Rebase interativo…* lista os commits após a base escolhida. Mude cada ação (pick, reword, squash, fixup, drop) pela caixa de seleção ou pelas teclas p r s f d, e mova commits com **Alt+↑ / ↓**. Alterações sem commit são guardadas e trazidas de volta. Se um conflito parar o rebase, resolva e use *Continuar rebase*, *Pular commit no rebase* ou *Abortar rebase*.

## Scripts e testes

- A seção **SCRIPTS** do Explorador lista os scripts de package.json (executados com npm, pnpm, yarn ou bun conforme o arquivo de lock), Makefile, justfile, Taskfile, composer.json e deno.json, além de comandos cargo e go. Clique duplo para executar no terminal; *Executar script…* escolhe um na paleta.
- O painel **Testes** encontra testes de pytest, Go, Rust, Jest / Vitest e CTest. Execute todos, um arquivo ou um teste, repita com *Executar testes que falharam* e selecione um teste para ver sua saída. Ao terminar, uma notificação mostra os totais.
- **Java e Kotlin:** o painel Testes também encontra testes JUnit (`@Test`, `@ParameterizedTest`) e os executa por módulo com o wrapper do Gradle ou o Maven do projeto; os resultados vêm dos relatórios XML do JUnit. Erros do Maven e do compilador Kotlin vão para o painel Problemas. *Java: Tarefas do Gradle ou Maven…* lista tarefas ou goals para executar, e *Java: Mostrar árvore de dependências* mostra as dependências em um terminal.

## Sessões

- *Arquivo › Sessões › Salvar abas como…* salva as abas abertas e o layout com um nome; *Trocar…* fecha as abas e abre as da sessão, *Excluir…* remove uma.
- Com *Abas seguem o branch do Git* (ativado por padrão), trocar de branch guarda as abas do branch que você deixa e reabre as que você tinha no outro.

# Depuração, segurança e GitHub

## Pontos de interrupção, logpoints e valores embutidos

- Clique com o botão direito na margem de pontos de interrupção (à esquerda dos números de linha) para *Adicionar ponto de interrupção condicional…*, *Adicionar logpoint…*, *Editar*, *Desativar* e *Remover*. Uma condição só para quando a expressão é verdadeira, uma contagem de acertos só em certos acertos (`5`, `>= 10`, `% 3`), e um logpoint escreve a mensagem no console de depuração sem parar, com as `{expressões}` preenchidas. Logpoints são losangos, condicionais têm uma barra e os desativados são vazados.
- Durante a pausa, os valores das variáveis locais aparecem no fim das linhas da função atual que as usam (configuração *Valores embutidos*).

## Cobertura de código

- *Executar › Cobertura: carregar relatório…* lê o relatório de cobertura gerado pelos seus testes: **LCOV** (`lcov.info`: lcov, `llvm-cov export -format=lcov`, gcovr, Jest, c8, nyc, cargo llvm-cov), **Cobertura XML** (`coverage.xml`: pytest-cov, coverage.py, gcovr, .NET coverlet) ou um perfil do **Go** (`go test -coverprofile=coverage.out`). Os relatórios encontrados no workspace aparecem dos mais recentes para os mais antigos.
- *Cobertura: executar o arquivo Python atual* e *Cobertura: executar testes Python (pytest)* rodam o Python com o rastreador de linhas do próprio RYTE, então não é preciso instalar nada. Só contam os arquivos do workspace, não ambientes virtuais nem site-packages.
- A aba **Cobertura** lista cada arquivo com sua porcentagem, linhas cobertas e linhas de código (ordenável, com filtro); clique duas vezes em um arquivo para abri-lo na primeira linha que nunca rodou. Nos editores, as linhas executadas ficam verdes e as nunca executadas vermelhas; *Mostrar nos editores* desliga isso, e fechar a aba remove.
- O relatório é observado: rode os testes de novo no terminal e a aba e os editores são atualizados.

## Perfil de desempenho

- *Executar › Criar perfil do arquivo Python atual* executa o arquivo `.py` aberto com o amostrador do RYTE, que registra a pilha mais ou menos a cada milissegundo (menos na prática por causa do bloqueio do Python entre threads); não é preciso instalar nada. *Executar › Criar perfil de programa…* pede um programa e seus argumentos e o amostra com `/usr/bin/sample` no macOS ou `perf` no Linux; compile com informações de depuração (`-g`) para ver arquivos e linhas.
- O resultado abre em uma aba. **Gráfico de chamas**: cada bloco é uma função, tão largo quanto sua parte das amostras, com o que ela chamou embaixo. Clique em um bloco para ampliar, de novo ou Esc (ou *Redefinir zoom*) para reduzir, clique duas vezes para abrir o código; a dica mostra as amostras totais e próprias. **Funções** lista cada função por tempo próprio (*Próprio*) e incluindo o que chamou (*Total*); clique duas vezes em uma linha para abri-la. **Saída** mostra o que o programa imprimiu.
- *Procurar uma função* destaca os blocos correspondentes e filtra a lista. *Parar* encerra o programa e mostra o que foi amostrado até então. No Windows não é possível criar perfil de programas nativos.

## launch.json

- *Executar › Depurar: selecionar e iniciar a depuração…* lista as configurações de `.vscode/launch.json`: `debugpy` / `python`, `lldb-dap` / `cppdbg` / `gdb` e `coreclr`, com `launch` ou `attach`, substituições por sistema e variáveis como `${workspaceFolder}` e `${file}`. Um `preLaunchTask` do tasks.json roda antes e a depuração começa se ele der certo. F5 inicia a configuração escolhida por último na pasta; escolha *Arquivo atual* para voltar.
- *Depurar: abrir launch.json* cria um para a linguagem do arquivo ativo.

## GitHub

- *Git › GitHub › Pull requests…* e *Issues…* listam os abertos do repositório `origin`. Uma aba mostra descrição, comentários, branches e rótulos, com *Abrir no navegador*, *Fazer checkout* (num branch local `pr-N`) e *Copiar link*. *Criar pull request…* envia o branch quando preciso e abre a página de comparação do GitHub.
- Repositórios públicos não precisam de nada. Para os privados defina `GH_TOKEN` (ou `GITHUB_TOKEN`) ou entre com a CLI do GitHub (`gh auth login`); o RYTE nunca guarda o token.

## Segurança

- **Segredos**: chaves de API, tokens, chaves privadas e senhas no código são marcados como avisos e mostrados como pontos até o cursor ou o mouse estar na linha. Antes de um commit as linhas preparadas são verificadas e o RYTE pergunta antes de um segredo entrar no histórico. *Ferramentas › Segurança › Mover segredo para .env* reescreve a linha para ler uma variável de ambiente e adiciona `.env` ao `.gitignore`; *Procurar segredos no espaço de trabalho* e *no histórico do Git* vão além. Marque um falso alarme com `ryte:ignore-secret` ou liste caminhos em `.ryte/secrets-ignore`.
- **Código arriscado**: regras embutidas apontam SQL montado com strings, `eval`, `pickle`, `yaml.load`, `shell=True`, `innerHTML`, `strcpy`, hashes rápidos de senha e verificações de certificado desligadas, com o risco e um exemplo seguro. Com o Semgrep instalado, *Executar o Semgrep* verifica mais (configuração *Regras do Semgrep*). Adicione `ryte:ignore-security` a uma linha para pulá-la.
- **Dependências**: *Verificar vulnerabilidades nas dependências* lê os arquivos de lock (npm, pnpm, yarn, pip, Poetry, Pipenv, Cargo, Go, Composer) e consulta as versões exatas no OSV.dev. O relatório agrupa os avisos por gravidade com as versões corrigidas; o menu executa a atualização no terminal. Só nomes e versões de pacotes são enviados.

## Edição de terminal (ryte)

`ryte` é o RYTE no terminal, para sessões SSH, servidores e quem não quer usar o mouse. `ryte` ou `ryte arquivo:linha` abre uma IDE só de teclado: explorador, pesquisa nos arquivos, Git, estrutura, abas, editores divididos, localizar e substituir, terminal integrado, cores de sintaxe e o mesmo settings.json deste app. Imagens são desenhadas com células coloridas ou descritas em palavras.

**F1** mostra todos os comandos, **F10** abre os menus, **Ctrl+P** vai para um arquivo, **F6** alterna entre barra lateral, editor e painel, **Ctrl+J** mostra o terminal. Os tamanhos também mudam pelo teclado: Alt+Shift+←/→ para a barra lateral, Ctrl+Alt+↑/↓ para o painel.

Com um subcomando, é uma caixa de ferramentas para scripts: `ryte settings get/set`, `hex`, `inspect` (ELF / PE / Mach-O), `strings`, `hash`, `json`, `csv`, `search --replace`, `diff`, `git`, `image`, `run`, `tasks` e mais. `ryte --help` lista todos; `ryte --list-args` mostra os 298 argumentos.

Como obter: o instalador do Windows pode colocá-lo no PATH; o pacote Debian instala `ryte` e `ryte-gui`; no macOS, rode *Ajuda › Comando do shell: instalar o comando 'ryte' no PATH*. `ryte --gui` abre este app.

## Chat de IA

O botão ✦ da barra de atividades (**Ctrl+Alt+A**, menu **IA**) abre um chat com o serviço de IA que você escolher: Anthropic (Claude), OpenAI, Google AI Studio (Gemini), OpenRouter, NVIDIA NIM, xAI (Grok), Ollama neste computador ou qualquer servidor compatível com OpenAI adicionado em *Configurações › IA › Provedores de IA*. Digite você mesmo o nome do modelo ou toque no botão de lista para pedir ao serviço os modelos dele. *IA: Definir chave de API…* guarda as chaves no chaveiro do sistema (Chaves do macOS, Gerenciador de Credenciais do Windows, Secret Service no Linux), nunca no settings.json; a variável de ambiente do provedor também funciona.

As respostas chegam aos poucos. A IA pode ler, listar e pesquisar arquivos da pasta aberta, carregar skills e chamar ferramentas MCP; ela pergunta antes de gravar um arquivo, executar um comando ou ler fora da pasta. Os chats são salvos e voltam pelo histórico (botão do relógio). *IA: Explicar a seleção* e *IA: Corrigir a seleção* enviam o código selecionado.

**/** lista os comandos: /new, /history, /model, /provider, /system (o prompt do sistema em Configurações › IA), /skills, /mcp, /key, /export e /help. Seus comandos e skills usam a estrutura do Claude Code, então os existentes funcionam como estão: comandos são arquivos Markdown em `.claude/commands` (ou *IA: Abrir pasta de comandos*) em que `$ARGUMENTS` é substituído; skills são pastas com um `SKILL.md` em `.claude/skills`, `~/.claude/skills` ou *IA: Abrir pasta de skills*. Os servidores MCP ficam em *Configurações › IA › Servidores MCP* no mesmo formato do Claude Desktop.

*IA: Abrir Claude Code / Gemini CLI / Codex CLI no terminal* inicia essas ferramentas na pasta aberta e oferece instalá-las (com npm) quando faltam. *Configurações › IA › Recursos de IA* desativa todos os recursos de IA.

**O que a IA pode fazer.** O botão de escudo define separadamente gravar, editar e excluir arquivos e executar comandos: **Perguntar sempre** (padrão), **Deixar o RYTE julgar o risco** (arquivos da pasta aberta e comandos de leitura, compilação e teste rodam; arquivos fora da pasta, chaves, configurações, dados do Git, excluir arquivos que a IA não criou e comandos arriscados continuam perguntando) ou **Permitir tudo** (um aviso pede confirmação). As mesmas configurações estão em *Configurações › IA › Permissões*.

**Ferramentas do RYTE para a IA.** Além de arquivos e comandos, a IA pode usar as ferramentas de texto do RYTE (decodificar Base64, Hex, URL e JWT, hashes, conversões JSON / CSV / YAML…), ler executáveis (formato, seções, importações, strings, desmontagem), converter áudio e vídeo com o ffmpeg em um arquivo novo ao lado do original e gravar a própria janela do RYTE (nunca outros apps) por até dois minutos em GIF ou MP4. Converter segue a permissão de gravar arquivos; gravar tem a sua, *Gravar a janela do RYTE*, que pergunta a menos que você permita. **⋯ › Permissões › Dar acesso total à IA…** permite tudo de uma vez após um aviso, e **Perguntar antes de tudo** desfaz isso; cada conversão e gravação também vai para o Centro de logs.

**O que a IA mudou.** O botão de divisão lista cada arquivo que a IA gravou, editou ou excluiu e cada comando que executou, neste chat ou em todos. Dê dois cliques em uma mudança para ver a comparação lado a lado; com o botão direito, desfaça uma mudança, tudo a partir daquela mensagem ou o chat inteiro (um arquivo que você alterou depois pergunta antes de ser sobrescrito), ou vá ao chat. O botão de terminal mostra os comandos do chat, em execução e concluídos, com a saída ao vivo e um botão Parar. O botão de salvar exporta o chat em Markdown ou JSON, com suas mudanças e comandos.

- **A IA trabalha em todos os Studios**: com um documento, planilha, slides, cena 3D, desenho, som, vídeo ou imagem aberto, a IA o lê (`studio_state`) e o altera (`studio_apply`) — pode desenhar pixel art pixel a pixel, preencher uma planilha, escrever slides ou editar um som, e criar um novo (`studio_create`). O chat mostra a qual editor ela se conecta e o que aplicou; você vê as operações antes (Configurações › IA › Permissão: editar arquivos), e uma alteração se desfaz em um passo.
- **SSH pelo chat de IA**: com hosts SSH salvos (Ferramentas › Máquinas remotas), a IA pode executar comandos neles (`ssh_run`) com o seu login SSH. Cada conexão aparece no chat, e *Permissão: executar comandos em hosts SSH* escolhe entre perguntar sempre, deixar o RYTE julgar (comandos só de leitura como `uptime`, `df` ou `systemctl status` rodam, os demais perguntam) ou permitir tudo.
- **Perguntas com respostas para escolher**: quando a decisão é sua, a IA pergunta com botões acima da caixa de entrada. Clique em um, ou digite sua resposta e pressione Enter; *Parar* avisa a IA que não houve resposta. As respostas aparecem em Markdown formatado.

## CLIs de programação com IA

*AI CLI: Iniciar agente…* inicia Claude Code, Codex CLI, Gemini CLI, OpenCode, Aider, Cursor CLI, GitHub Copilot CLI, Goose, Kimi Code CLI, Kiro CLI, Cline CLI ou Continue CLI em um terminal próprio com o nome dele. Como é a própria CLI, tudo o que ela oferece funciona como sempre — skills, servidores MCP, comandos com barra, configurações e login. CLIs não instaladas mostram o comando de instalação (**Instalar em um terminal** o executa depois de perguntar).

- **Vários agentes ao mesmo tempo**: marque *Trabalhar em um worktree Git próprio* e o agente ganha uma pasta separada (ao lado do projeto, em `<projeto>-agents/`) e um branch (`ryte/<cli>-<hora>`), então dois agentes nunca editam os mesmos arquivos. O RYTE sugere isso quando outro agente já trabalha na pasta, e pergunta antes de iniciar um segundo ali sem ele.
- **Revisar e mesclar**: *AI CLI: Agentes e worktrees…* lista cada branch de agente com os arquivos alterados (clique duplo abre a versão do agente). **Mesclar no branch atual…** faz commit do que o agente deixou sem commit e mescla; conflitos ficam para o editor de mesclagem. **Remover…** apaga a pasta e o branch, e pergunta antes se algum trabalho for perdido.
- **Alterações do espaço de trabalho de IA**: antes de agentes que podem editar arquivos começarem (*AI: Open Agent Workspace*), o RYTE salva um snapshot do projeto. Quando terminam, a aba **Alterações** lista todos os arquivos que diferem dele (incluindo suas próprias edições na pasta). **Revisar** abre um arquivo no editor de diferenças, onde **Reverter esta alteração** desfaz uma alteração por vez; **Reverter arquivo** e **Reverter tudo** devolvem os arquivos (os criados pelos agentes vão para a lixeira); **Manter tudo** aceita as alterações. Antes de reverter, o estado atual é salvo na Central de recuperação.
- **Enviar código**: *AI CLI: Enviar seleção ao agente* digita a seleção, com arquivo e linhas, em um agente em execução; acrescente sua pergunta e pressione Enter.

## Desenvolvimento de sistemas operacionais

*Ferramentas › Desenvolvimento de SO* reúne o que o trabalho com kernels precisa:

- **Executar no QEMU…**: escolha a máquina (i386, x86_64, aarch64, riscv64, arm), um kernel (`-kernel`), uma imagem de disco ou uma ISO, a memória e a linha de comando do kernel. A porta serial aparece em um terminal próprio, então um `printf` na COM1 aparece lá; há opções para parar em triple fault em vez de reiniciar e registrar interrupções.
- **Depurar no QEMU…**: o QEMU aguarda no stub GDB (porta 1234) e o gdb — ou o lldb, sem gdb — se conecta com os símbolos do kernel e todos os pontos de interrupção do editor (F9), e continua.
- **Verificar cabeçalho Multiboot…**: encontra um cabeçalho Multiboot 1 ou 2 e o verifica como o GRUB e o QEMU — posição e alinhamento, checksum, flags ou tags, campos de endereço — e diz o que um carregador recusaria.
- **Decodificar entrada GDT ou IDT…**: cole descritores como valores de 64 bits, palavras `dw` ou um dump de memória e leia base, limite, tipo, privilégio e flags, ou o manipulador, seletor e IST de uma porta.
- **Novo projeto de kernel…**: um kernel Multiboot que inicia — `boot.S`, `kernel.c` (saída na tela e na serial), `linker.ld`, um `Makefile` com `run`, `debug` e `iso`, e `grub.cfg`. Compila com i686-elf-gcc, ou clang com ld.lld.

## Máquinas remotas: SSH, SFTP e FTP

*Ferramentas › Máquinas remotas › Remoto: Hosts SSH, SFTP e FTP…* guarda seus hosts (nome, `usuário@host:porta`, uma chave SSH opcional, a pasta inicial) e navega pelos arquivos deles.

- **Terminal** abre uma sessão SSH com o OpenSSH do sistema, então cores, chaves de `~/.ssh`, o agente SSH e `~/.ssh/config` funcionam. A senha é digitada lá: o RYTE nunca guarda senhas SSH. No macOS e no Linux esse login é compartilhado com a lista de arquivos por dez minutos.
- **Arquivos**: navegar (clique duplo em uma pasta), **Baixar…**, **Enviar…**, **Nova pasta…**, **Renomear…**, **Excluir…**. Clique duplo em um arquivo abre uma cópia no RYTE; salvar a envia de novo.
- **FTP e FTPS** usam o curl; a senha é pedida quando necessário e pode ser lembrada no chaveiro do sistema. Ela chega ao curl por um arquivo temporário privado, nunca pela linha de comando.
- **Chaves**: *Remoto: Gerar chave SSH…* cria uma chave ed25519 (a frase secreta é digitada no terminal), e *Remoto: Copiar chave SSH para o host…* a instala com ssh-copy-id, para os próximos logins não pedirem senha.

## Pastas remotas via SSH

- *Ferramentas › Máquinas remotas › Remoto: abrir pasta remota via SSH…* escolhe um host SSH salvo e uma pasta nele. O RYTE mantém uma cópia da pasta neste computador (na sua pasta de dados) e a abre como workspace, então o explorador, a busca, a edição e os servidores de linguagem rodam na velocidade local.
- As alterações são sincronizadas nos dois sentidos com `rsync` usando o mesmo login OpenSSH do terminal: o que você altera, adiciona ou apaga aqui é enviado em poucos segundos; as alterações do servidor chegam a cada 15 segundos e quando você volta ao RYTE. *Remoto: sincronizar a pasta remota agora* sincroniza na hora. Um arquivo alterado dos dois lados fica com a cópia mais nova; arquivos alterados aqui e ainda não enviados nunca são sobrescritos.
- `.git`, `node_modules`, ambientes virtuais e caches não são copiados: rode git, builds e testes no servidor com *Remoto: abrir terminal na pasta remota*, que abre um shell lá, na pasta.
- O servidor precisa de `rsync` (a maioria das distribuições Linux tem). O login nunca espera senha: use uma chave SSH ou entre uma vez em *Remoto: Hosts SSH, SFTP e FTP…* › *Terminal* (o login fica compartilhado por 10 minutos).
- **As ferramentas rodam no servidor**: servidores de linguagem, tarefas (*Executar tarefa*, build, testes) e comandos de execução iniciam na pasta remota do host, onde estão os compiladores e bibliotecas do projeto, e os caminhos dos arquivos são mapeados para a cópia local (os erros em Problemas abrem o arquivo certo). Os arquivos que você acabou de salvar são enviados antes. O host precisa ter o servidor de linguagem instalado (por exemplo `clangd`, `pyright-langserver`, `rust-analyzer`); o Java continua neste computador. *Configurações › Execução e compilação › Executar as ferramentas onde o código está* desliga isso.

## Dev containers

- Uma pasta com `.devcontainer/devcontainer.json` (ou `.devcontainer.json`) abre no seu contêiner com *Dev Container: reabrir no contêiner*: o RYTE compila o Dockerfile ou baixa a imagem, inicia o contêiner com a pasta montada em `workspaceFolder` (padrão `/workspaces/<pasta>`), executa `postCreateCommand` uma vez e, a partir daí, servidores de linguagem, tarefas e execuções funcionam dentro dele. *Dev Container: abrir terminal no contêiner* abre um shell lá. As mensagens do docker vão para Saída.
- Chaves suportadas: `image`, `build` (`dockerfile`, `context`, `args`), `workspaceFolder`, `remoteUser` / `containerUser`, `containerEnv`, `remoteEnv`, `forwardPorts` (publicadas em 127.0.0.1), `runArgs`, `postCreateCommand`, `overrideCommand`, além de `${localWorkspaceFolder}`, `${containerWorkspaceFolder}`, `${localEnv:NOME}`. Configurações do Docker Compose e Dev Container Features não são suportadas.
- *Dev Container: reconstruir o contêiner* remove o contêiner e o cria de novo; *Dev Container: reabrir localmente* o para e volta a rodar tudo neste computador. Se, ao abrir a pasta, o contêiner já estiver rodando, o RYTE o usa de novo. É preciso ter Docker Desktop, OrbStack ou Colima.

## Coedição

- *Ferramentas › Colaborar: Hospedar uma sessão…* compartilha a pasta aberta e mostra o endereço deste computador, uma porta e um código de sessão. Os outros escolhem *Colaborar: Entrar em uma sessão…*, digitam o endereço e o código, e você permite cada um.
- Todos digitam no mesmo arquivo ao mesmo tempo; as edições são combinadas ao chegar e nada do que alguém digita se perde. O cursor e a seleção de cada pessoa aparecem na cor dela, com o nome ao passar o mouse.
- Os arquivos abertos no anfitrião são compartilhados na hora; um convidado abre outros com *Colaborar: Abrir um arquivo compartilhado…*. Salvar em um convidado (Ctrl+S) salva o arquivo do anfitrião. *Colaborar: Sair da sessão* encerra; o convidado fica com os arquivos como cópias.
- A conexão não é criptografada e funciona na rede local. Pela internet, use um túnel SSH ou uma VPN.

## Engenharia reversa

*Arquivo › Engenharia reversa: abrir para engenharia reversa…* (ou **Reversão** no Estúdio Hackable, ou o botão do inspetor de binários) pede um arquivo e a CPU: x86 (16, 32 ou 64 bits), ARM, Thumb, ARM64, MIPS, RISC-V ou PowerPC. A arquitetura do cabeçalho já vem selecionada; arquivos sem cabeçalho (firmware, shellcode) são lidos como código bruto a partir do deslocamento 0.

- As **funções** à esquerda listam, como no IDA, todas as funções encontradas no binário: nome, segmento, endereço inicial, tamanho, blocos básicos e atributos (E entrada, X exportada, S símbolo, L folha, T thunk, N não retorna, R laços). Além do ponto de entrada, símbolos e exportações, o RYTE segue as chamadas e procura inícios de funções em segundo plano. Filtre por nome, endereço ou segmento, ordene por qualquer coluna e dê **dois cliques** (ou Enter) em uma função para ir ao seu código.
- **Desmontagem** (Capstone) mostra cada bloco básico. Clique duas vezes num desvio ou chamada para segui-lo, **Esc** volta e **G** vai para um endereço ou nome.
- **Grafo** (**Espaço**) desenha o fluxo de controle: verde é o desvio tomado, vermelho a continuação. Arraste para mover, Ctrl+roda para ampliar.
- **Descompilar (F5)** transforma a função em C com o descompilador do Ghidra. Ele roda como um programa separado (`ryte-decompile`), então pode demorar um pouco em funções grandes e não consegue derrubar o RYTE. Tipos e nomes são palpites (`param_1`, `uVar1`), como no Ghidra.
- **Strings** lista o texto das seções do arquivo com o número de lugares que usam cada uma; clique duplo vai ao código que a usa (ou lista os lugares quando há vários). A desmontagem mostra a string ou o nome para onde uma instrução aponta: `; "access denied"`, também quando o ARM64 forma o endereço com `adrp` + `add`.
- **X** lista as referências cruzadas ao que está sob o cursor: quem chama uma função, salta para um rótulo ou lê uma string ou variável global. Enter vai até lá; **Esc** volta.
- **N** renomeia uma função, rótulo ou endereço de dados, **;** adiciona um comentário à linha, **Y** define o protótipo C de uma função (`int check(const char *key)`) e **Shift+F1** edita tipos C (structs, enums, typedefs) para os protótipos. Os nomes aparecem na lista de funções, na desmontagem, no grafo e no C descompilado; um protótipo dá ao C descompilado os nomes e tipos dos parâmetros. Tipos C padrão (`int`, `unsigned long`, `size_t`, `double`, `uint32_t` …) são traduzidos para o Ghidra; um struct que aponta para si mesmo (`struct node *next` dentro de `struct node`) não é suportado pelo analisador do Ghidra, e o que ele não consegue usar aparece como comentário `// Não aplicado` acima do C. As mesmas ações estão em *Ir › Engenharia reversa* e na paleta de comandos.
- Nomes, comentários, protótipos, tipos e a CPU escolhida são salvos na hora em `<arquivo>.ryteidb` ao lado do binário (JSON, pode ir para o Git), ou na pasta de dados do RYTE quando essa pasta não pode ser gravada. Um banco de dados que não pode ser lido nunca é sobrescrito.
- **Scanner de memória** (*Engenharia reversa: Scanner de memória*): encontre um valor na memória de um programa em execução e vá afunilando — escolha um tipo (Int32/Int64/Float/Double), informe o valor, um endereço inicial e um tamanho, **Primeiro escaneamento**, e então **Próximo escaneamento** mantém os endereços cujo valor *é igual / aumentou / diminuiu / mudou / sem mudança*. Dê um duplo clique num resultado para definir um novo valor, ou marque **Congelar** para continuar gravando-o. Lê e grava pelo depurador, então execute o programa com o depurador do RYTE e pause-o primeiro (sem permissão extra do sistema).
- **Info** é o inspetor de binários; **Executar** roda o arquivo no terminal, **Depurar** abre no lldb ou gdb e **Hex** mostra os bytes da função.
- **Emular (Shift+F9)** executa o código a partir da instrução do cursor sem executar o programa: instruções inteiras x86-64 e ARM64 sobre uma cópia da memória do arquivo e uma pilha própria. Clique duas vezes em um registrador no painel para dar argumentos à função e use as teclas de depuração: **F7** uma instrução, **F8** pula uma chamada, **Ctrl+F7** até o retorno, **F9** até um ponto de interrupção ou o retorno, **Ctrl+F2** para. O log mostra o que cada instrução alterou. Chamadas a funções importadas são ignoradas e retornam 0; ponto flutuante, chamadas de sistema e a maioria das instruções vetoriais param a emulação com um aviso.

*Engenharia reversa: descompilar JAR ou classe…* descompila arquivos `.jar`, `.war` e `.class` com **Vineflower** ou **CFR** (ambos incluídos) e abre os fontes Java como pasta do espaço de trabalho. Usa o Java instalado no computador (11 ou mais recente); se não houver, o RYTE oferece instalá-lo (Homebrew, winget, apt ou dnf) ou diz onde obtê-lo.

Faça engenharia reversa só de arquivos que você tem permissão para analisar.

## Extensões, arquivos grandes e atualizações

- Extensões podem trazer gramáticas TextMate (`.tmLanguage.json`) para linguagens sem definição no RYTE e temas de ícones de arquivo: escolha um em *Exibir › Preferências: tema de ícones de arquivo…*.
- Linhas maiores que *Linha mais longa para destacar* (20 000 caracteres) não são coloridas, e arquivos muito grandes são coloridos de cima para baixo enquanto você já trabalha, então arquivos minificados e de vários megabytes abrem rápido.
- *Ajuda › Verificar atualizações…* procura uma versão nova no GitHub (também uma vez por dia ao iniciar; configuração *Verificar atualizações*) e abre a página de download. Nada é instalado automaticamente.

# Menu Ferramentas

O menu **Ferramentas** reúne mais de 200 utilitários. A maioria age sobre a seleção; sem seleção, usa a palavra, a linha ou o documento inteiro, conforme a ferramenta. Todas também estão na paleta de comandos (Ctrl+Shift+P) e podem ganhar um atalho em Atalhos de teclado.

- **Maiúsculas e minúsculas**: CONSTANT_CASE, dot.case, path/case, Train-Case, flatcase, caixa de frase, inverter, primeira letra maiúscula ou minúscula (as mais comuns ficam em Editar › Transformar).
- **Codificar / decodificar**: Base64, URL, entidades HTML, strings JSON, `\uXXXX`, hexadecimal, ROT13, escape de expressões regulares e decodificação de JWT.
- **Hash**: MD5, SHA-1, SHA-256, SHA-512, SHA3-256 e CRC32 da seleção.
- **Inserir**: UUID, data e hora, carimbos de data/hora Unix, números, strings e senhas aleatórias, Lorem Ipsum, números em sequência (um por cursor), nome ou caminho do arquivo, faixas de comentário; conversão carimbo ↔ data.
- **Linhas**: ordenar (sem diferenciar maiúsculas, naturalmente com números, por comprimento), embaralhar, remover linhas vazias, numerar, adicionar prefixo ou sufixo, unir ou dividir com um separador, manter ou excluir linhas com um texto, excluir instruções de depuração (`console.log`, `print`…), contar duplicadas, alinhar por `=` ou qualquer texto, inverter, ordenar palavras, quebrar ou desfazer a quebra de parágrafos na régua.
- **Espaços e Unicode**: remover e juntar espaços, normalização NFC, remover acentos ou caracteres invisíveis, largura total ↔ meia largura, aspas retas, códigos dos caracteres e estatísticas da seleção.
- **JSON / CSV / XML**: formatar, minificar ou ordenar JSON (a formatação mantém a ordem das chaves), JSON → YAML, CSV ↔ JSON, CSV → tabela Markdown, TSV ↔ CSV, formatar ou minificar XML e CSS, palavras-chave SQL em maiúsculas, string de consulta → JSON.
- **Números e unidades**: calcular uma expressão (`2*(3+4)` ou `sqrt(2)`), soma e média, decimal ↔ hexadecimal / binário / octal, px ↔ rem, cor hexadecimal ↔ rgb().
- **Markdown**: negrito, itálico, tachado e código, links, imagens, títulos, listas, listas de tarefas, citações, tabelas (inserir e formatar) e sumário.
- **Edição**: incrementar ou decrementar o número no cursor (Ctrl+Alt+= / Ctrl+Alt+-), cursores no fim das linhas (Shift+Alt+I), desfazer cursor (Ctrl+U), selecionar palavra ou parágrafo, excluir tudo à esquerda ou à direita, transpor caracteres, inserir um comentário de documentação para a função abaixo (Ctrl+Alt+D), escolher uma cor, **colar do histórico da área de transferência** (Ctrl+Alt+V), colar como string JSON e inserir um símbolo.
- **Marcadores**: alternar (Ctrl+Alt+K), próximo (Ctrl+Alt+L), anterior (Ctrl+Alt+J), listar e limpar. Os marcadores aparecem como uma fita na margem e acompanham o texto.
- **HTML e Emmet**: envolver a seleção com uma abreviação (`ul>li*` envolve cada linha), remover uma tag, ir para a tag correspondente e renomear um par de tags. Digitar `>` fecha a tag, e renomear uma tag de abertura renomeia a de fechamento enquanto você digita.
- **Navegação**: Voltar / Avançar (Alt+Esquerda / Alt+Direita) pelos lugares para onde você pulou, o último local editado (Ctrl+K Ctrl+Q), localizar a próxima ou a anterior ocorrência da seleção (Ctrl+F3 / Ctrl+Shift+F3), abrir o caminho ou link no cursor e localizar comentários TODO / FIXME.
- **Abas do editor**: fechar editores à direita ou à esquerda, fixar uma aba (ela fica quando as outras são fechadas), mover abas, maximizar o editor.
- **Arquivos**: duplicar, renomear ou excluir o arquivo ativo, novo arquivo a partir da seleção ou com uma linguagem, salvar sem formatar (Ctrl+K S), copiar o nome do arquivo, uma referência de linha (`caminho:linha`) ou um bloco de código Markdown, estatísticas do arquivo.
- **Git**: copiar o nome do branch, copiar ou abrir a URL do arquivo no GitHub / GitLab, preparar, remover da preparação ou descartar tudo, desfazer ou corrigir o último commit, sincronizar, fetch e prune, criar, excluir e enviar tags, mesclar, fazer rebase, excluir ou renomear branches, adicionar ao `.gitignore`, o grafo de commits e o histórico de um arquivo.
- **Alternâncias**: ligue ou desligue rapidamente espaços, números de linha, dicas embutidas, salvamento automático, rolagem fixa, cores dos colchetes, sugestões embutidas, CodeLens, realce semântico, guias de recuo, decoradores de cor, realce de espaços à direita e de TODO, rolagem de máquina de escrever, formatar ao salvar, fechamento automático de tags, edição vinculada de tags, contagem de palavras e somente leitura.

**Decorações** (Configurações › Editor): as cores `#hex` e `rgb()` são sublinhadas na própria cor, TODO / FIXME / NOTE nos comentários são realçados, os espaços à direita podem ser sombreados, as guias de recuo podem ser arco-íris e a rolagem de máquina de escrever mantém a linha do cursor no meio.

# Kits de desenvolvimento

Os botões à direita de `</>`, no topo, abrem estas abas. Cada um também tem um comando na paleta de comandos.

- **Bancada de API**: abre um arquivo OpenAPI / Swagger (YAML ou JSON; o arquivo aberto é usado se for um), um endpoint GraphQL (o esquema é obtido por introspecção) ou um servidor gRPC (pelo `grpcurl`, por reflexão do servidor ou um arquivo `.proto`). Escolha uma operação: método, URL, cabeçalhos e um corpo de exemplo são preenchidos pela descrição. **Iniciar servidor simulado** responde a cada operação com sua resposta de exemplo em `127.0.0.1` (porta 4010 por padrão), para um front-end rodar antes de o back-end existir.
- **Mapa do código**: classes com suas classes base, uma lista de chamadas com chamadores e chamados em grafo, dependências de arquivos por includes e imports, complexidade de funções (ramificações contadas; acima de 10 em amarelo, acima de 20 em vermelho) e funções que parecem sem uso. Ele lê o texto-fonte, então é uma estimativa: funções com o mesmo nome são unidas e chamadas por ponteiros ou reflexão não são vistas. Clique duas vezes para ir ao código; Ctrl+roda amplia um grafo.
- **Teste de carga**: envia requisições de 1–200 usuários simultâneos por até 10 minutos e desenha ao vivo requisições por segundo, tempo de resposta e erros; no fim mostra a mediana, 90% e 99% dos tempos de resposta e os códigos de status. Servidores fora deste computador e da sua rede local pedem confirmação antes. Teste apenas servidores que você administra ou tem permissão para testar.
- **Editor de traduções**: abre arquivos `.json`, `.arb`, `.po` e Qt `.ts` como uma tabela, junto com os outros idiomas ao lado do arquivo. Traduções faltando são marcadas; **Só faltando** esconde o resto. **Preencher faltantes com IA** traduz até 40 textos faltantes da coluna selecionada com o modelo do chat de IA; confira e depois salve. Arquivos sem mudanças são gravados de volta byte a byte.
- **Tarefas agendadas**: digite uma expressão cron para lê-la em palavras e ver as cinco próximas execuções. Edite como tabela o crontab deste computador ou de um host SSH (Ferramentas › Máquinas remotas) e salve, e liste os timers do systemd (Linux) e abra seus arquivos de unidade.
- **Dependências**: lista os pacotes de `package.json` (com o arquivo de lock), `requirements.txt`, `pyproject.toml`, `Cargo.toml`, `go.mod`, `vcpkg.json` e `FetchContent` do CMake. **Verificar online** pergunta aos registros de pacotes as licenças e versões mais novas, e ao osv.dev as vulnerabilidades conhecidas (só nomes e versões são enviados); pacotes vulneráveis ficam vermelhos e os desatualizados amarelos. **Exportar SBOM…** salva um arquivo CycloneDX 1.5 JSON.
- **Gravação de tela**: grava a janela do RYTE ou a área do editor a 10 quadros por segundo por até 2 minutos; clique no botão de novo para parar e salvar como GIF ou MP4. Precisa do `ffmpeg`. Só a janela do RYTE é gravada, não outros apps.

# Comparar arquivos

O editor de diferenças mostra duas versões lado a lado e destaca linhas e caracteres alterados; F7 e Shift+F7 vão para a próxima alteração e a anterior. O lado direito é editável quando é um arquivo. Abra-o por:

- Arquivo › **Comparar**: o arquivo ativo com a versão salva (Ctrl+K D), com a área de transferência (Ctrl+K C) ou com outro arquivo.
- Controle do código-fonte: clique em um arquivo alterado (árvore de trabalho ou preparado).
- Explorador: *Selecionar para comparar* e *Comparar com '…'*; entradas da linha do tempo.

*Editor de diferenças › Ignorar espaços no início e no fim* oculta alterações apenas de espaços.

# Atalhos de teclado

**Ctrl+K Ctrl+S** abre o editor de atalhos de teclado. Pesquise pelo nome do comando ou pela tecla, ou clique em **Gravar teclas** e pressione uma combinação para ver o que a usa. Clique duas vezes em um comando (ou botão direito › Alterar associação de teclas) e pressione até duas combinações, como Ctrl+K Ctrl+X; conflitos aparecem antes de confirmar. Com o botão direito você adiciona, remove ou redefine uma associação, ou copia o ID do comando. Suas associações ficam em `keybindings.json` (*Abrir atalhos de teclado (JSON)*), no mesmo formato do VS Code; um `-` antes do comando remove uma tecla padrão.

# Histórico local

Sempre que você salva, o RYTE guarda uma cópia do arquivo. A seção LINHA DO TEMPO do Explorador lista essas cópias com os commits do Git do arquivo: clique para comparar e use o botão direito para restaurar ou excluir o histórico. O número de cópias e o tamanho máximo do arquivo ficam em Configurações › Arquivos (*Histórico local*).

# Inteligência de código

O RYTE inicia um servidor de linguagem para as linguagens que conhece e o baixa na primeira vez que for necessário:

| Linguagem | Servidor |
|---|---|
| C, C++, Objective-C | clangd |
| Python | basedpyright |
| C# | csharp-ls |
| Java | Eclipse JDT LS (precisa de um JDK) |
| Kotlin | Kotlin Language Server |

Com o servidor em execução você tem:

- **Sugestões** ao digitar e com Ctrl+Space, incluindo snippets.
- **Ajuda de assinatura** ao digitar argumentos.
- **Informações** ao deixar o mouse sobre o código.
- **Diagnósticos**: erros e avisos sublinhados, marcados na margem e listados no painel Problemas (Ctrl+Shift+M). F8 vai para o próximo.
- **Ir para definição** (F12 ou Ctrl+clique), **Localizar todas as referências** (Shift+F12), **Renomear símbolo** (F2) e **Correção rápida** (Ctrl+.).
- **Estrutura** e **trilha de navegação**.

A barra de status mostra o estado de cada servidor. *Executar › Reiniciar servidor de linguagem* o reinicia. Em Configurações › Servidores de linguagem você pode desativá-los, indicar seu próprio executável ou passar argumentos. Sem servidor, o RYTE ainda sugere palavras do documento e palavras-chave.

- **Ir para declaração**, **Ir para definição de tipo** e **Ir para implementações** (Ctrl+F12) estão no menu Ir e no menu de contexto do editor.

**Realce semântico, dicas embutidas e CodeLens**: com um servidor de linguagem, os nomes são coloridos conforme o que são (tipos, funções, macros, símbolos obsoletos riscados), os nomes de parâmetros e tipos inferidos aparecem no código como pequenas dicas cinzas, e CodeLens (referências, implementações, executar) aparecem após as declarações — clique para usar. **Hierarquia de chamadas e de tipos**: *Ir › Mostrar hierarquia de chamadas* (Shift+Alt+H) lista quem chama a função sob o cursor no painel *Hierarquia*; o botão alterna para as chamadas que ela faz. *Mostrar hierarquia de tipos* faz o mesmo com supertipos e subtipos. *Ir para símbolo no workspace…* (Ctrl+T) pesquisa todos os símbolos que o servidor de linguagem conhece. Cada um pode ser desativado em Configurações › Editor.

## IntelliSense

A lista de sugestões abre enquanto você digita (ou com Ctrl+Espaço) e **combina de forma flexível**: digite as letras de um nome em ordem — `gEBI` encontra `getElementById` e `calT` encontra `calculateTotal`. As letras que combinam são realçadas e a melhor correspondência vem primeiro.

- Um ícone mostra o que é cada sugestão: **m** método, **f** função, **v** variável, **C** classe, **I** interface, **k** palavra-chave, **s** snippet, **p** propriedade etc.
- O painel ao lado da lista mostra a assinatura e a documentação do item selecionado; Ctrl+Espaço mostra ou oculta.
- **Tab** ou **Enter** insere a seleção; Esc fecha a lista. Os caracteres indicados pelo servidor de linguagem (como `.` ou `(`) também a inserem e são digitados depois.
- Sugestões que precisam de importação já adicionam a linha de importação (importação automática).
- O resto da sugestão selecionada aparece em cinza no editor (*Prévia da sugestão*); *Seleção de sugestão* pode escolher a usada mais recentemente.
- Dentro de uma string que parece um caminho (`"./"`, `"../src/"`), os arquivos e pastas daquele lugar são sugeridos.
- Sem servidor de linguagem, o RYTE sugere nomes dos arquivos abertos da mesma linguagem, adivinhando se cada um é função, classe, variável ou propriedade; depois de `.` os membros vêm primeiro.

Agora há servidores de linguagem para JavaScript e TypeScript (typescript-language-server), HTML, CSS / SCSS e JSON (vscode-langservers-extracted), Bash, YAML, PHP (Intelephense) e Dockerfile — que precisam do Node.js — além de Go (gopls, precisa do Go), Rust (rust-analyzer), Lua (lua-language-server), e Swift, Dart e Zig quando suas ferramentas estão instaladas. Como os outros, são procurados no PATH ou baixados no primeiro uso.

**Espiar definição** (Alt+F12) mostra a definição numa caixa abaixo da linha sem sair do arquivo; Enter abre e Esc fecha a caixa. **Formatar seleção** (Ctrl+K Ctrl+F) e **Organizar importações** (Shift+Alt+O) usam o servidor de linguagem.

## Sugestões embutidas

Enquanto você digita, o RYTE mostra o que provavelmente vem a seguir como **texto fantasma cinza** depois do cursor:

- **Tab** aceita, **Ctrl+Direita** aceita a próxima palavra e **Esc** oculta.
- **Alt+]** e **Alt+[** alternam entre sugestões quando há várias (mostrado como 1/3); **Alt+\\** pede uma sugestão na hora.
- Digitar os mesmos caracteres mantém o resto da sugestão.

As sugestões vêm do próprio código, sem internet: uma linha que repete um padrão próximo com os nomes trocados (com `user.age = 4;` acima, digitar `user.email =` sugere ` 4;`), blocos inteiros que se repetem e um pequeno modelo aprendido com os arquivos abertos. Servidores de linguagem que oferecem conclusões embutidas também são consultados.

**Sugestões por IA (opcional)**: *IA: Escolher modelo de sugestões embutidas…* (também no menu ⋯ do chat de IA) escolhe o provedor e o modelo das sugestões da IA, separados do chat: qualquer provedor do chat de IA (Anthropic, OpenAI, Google AI Studio, OpenRouter, NVIDIA NIM, xAI, Ollama ou um que você adicionou), com a lista de modelos carregada do provedor. Um modelo pequeno e rápido funciona melhor. O código ao redor do cursor é enviado a esse provedor; o Ollama roda no seu computador, e modelos de código com fill-in-the-middle recebem também o código após o cursor. As sugestões da IA aparecem após uma breve pausa e vêm primeiro.

**Ligar ou desligar o preenchimento automático**: *Configurações › Editor: sugestões › Preenchimento automático* (ou *Alternar preenchimento automático* na paleta de comandos, ou as caixas do mesmo diálogo) desliga de uma vez a lista de sugestões ao digitar, o texto fantasma e a conclusão com Tab; Ctrl+Espaço e Alt+\\ continuam funcionando sob demanda.

## Mecanismo de autocompletar offline

Sem servidor de linguagem — e junto com um — o mecanismo de autocompletar do RYTE analisa o código: os escopos ao redor do cursor, os tipos declarados e inferidos, os membros de classes e contêineres padrão e as declarações de todos os arquivos da pasta (indexadas em segundo plano e guardadas em cache entre sessões). Funciona offline, sem IA nem GPU, e foi feito para notebooks comuns.

- **Lista de sugestões**: primeiro as variáveis, parâmetros e membros visíveis, no topo os nomes cujo tipo combina (`int total = |` prefere variáveis int), declarações do projeto, palavras-chave. Depois de `.`, `->` ou `::`, só membros.
- **Texto fantasma** (Tab aceita): a próxima linha de uma sequência (`to.x = from.x;` `to.y = from.y;` → `to.z = from.z;`), uma linha escrita como uma anterior com os nomes trocados, linhas do projeto que começam igual e código gerado: laços sobre coleções (`for` → `for (const auto &item : items) {`), verificações após valores que podem ser nulos e erros do Go (`if err != nil { return 0, err }`), `switch` sobre todos os valores de um enum, o valor do `return`, blocos `try`, getters, setters, construtores, a próxima atribuição de campo em um construtor e corpos de métodos C++ declarados no cabeçalho mas ainda não definidos (digite `Classe::`).
- **Tab** depois de uma palavra a completa com o melhor nome do mecanismo quando não há servidor de linguagem.
- **Hover**: sem servidor de linguagem, parar o mouse sobre um nome mostra sua declaração, o tipo inferido e o comentário de documentação; os problemas naquele ponto aparecem no topo.
- Ele aprende quais sugestões você aceita e descarta (guardado só neste computador, nunca texto que pareça uma chave ou senha). *Autocompletar: Apagar sugestões aprendidas*, *Autocompletar: Mostrar estado do mecanismo* (perfil, índice, latência), *Autocompletar: Reconstruir índice do projeto*.
- **Configurações › Editor: Mecanismo de autocompletar**: ligar ou desligar a lista, o texto fantasma, a geração de código, a previsão de linhas, o código do projeto e o aprendizado; confiança mínima do texto fantasma; arquivos fora do índice; perfil de desempenho (Automático escolhe Eco, Balanced ou Full conforme a memória e desce um nível quando fica lento).

Linguagens: C, C++, Objective-C, Java, C#, Kotlin, Swift, Dart, PHP, JavaScript, TypeScript, Python e Rust são analisadas com tipos; Go, Lua e Ruby só com declarações; as demais linguagens usam autocompletar por palavras.

## Linguagens e snippets

O destaque cobre mais de 350 linguagens. Mude a linguagem do arquivo com Ctrl+K M ou clicando na linguagem da barra de status. Snippets aparecem na lista de sugestões e expandem com Tab.

Depois de inserir um snippet, **Tab** e **Shift+Tab** alternam entre seus espaços reservados (`$1`, `$2` … `$0`) e **Esc** sai; um espaço reservado usado várias vezes muda em todos os lugares ao mesmo tempo, e as opções `${1|a,b|}` abrem uma lista. Os snippets podem usar variáveis como `$TM_FILENAME`, `$TM_SELECTED_TEXT`, `$CLIPBOARD`, `$CURRENT_YEAR` e `$UUID`.

**Conclusão com Tab**: sem lista de sugestões aberta, Tab depois de uma palavra insere a melhor correspondência — um prefixo de snippet exato ou, senão, uma sugestão do servidor de linguagem, uma palavra próxima no arquivo ou uma palavra-chave (*Editor › Conclusão com Tab*: melhor correspondência / só snippets / desativado).

**Seus próprios snippets**: coloque arquivos de snippets do VS Code na pasta `snippets` ao lado de `settings.json` — `<linguagem>.json` ou `*.code-snippets` com um `"scope": "cpp,python"` opcional — ou na pasta `.vscode` do projeto. As alterações são aplicadas em poucos segundos. *Arquivo › Configurar snippets do usuário* abre ou cria esses arquivos: um por linguagem, um arquivo `.code-snippets` global ou um para o projeto.

O RYTE traz cerca de 470 snippets para umas 40 linguagens: C, C++, C#, Java, Kotlin, Python, JavaScript, TypeScript, React (JSX / TSX), Go, Rust, Swift, Dart, Lua, Ruby, PHP, shell, PowerShell, HTML, CSS, SCSS, SQL, Markdown, Dockerfile, CMake, YAML, Vue e outras. Prefixos comuns: `for`, `forr`, `while`, `if`, `ifelse`, `switch`, `try`, `fn` / `def` / `func`, `class`, `main`, `import`, `log` / `print`, `test`. Digite o prefixo, pressione Tab e depois use Tab para passar pelos espaços reservados.

# Executar e compilar

- **F5** inicia a depuração (ou continua quando pausado). **Ctrl+F5** executa sem depurar. **Ctrl+Shift+B** compila o projeto.
- O RYTE detecta o sistema de build da pasta: CMake (com Ninja quando disponível), Gradle (Groovy e Kotlin DSL), Maven, .NET e Python. A visão **Projeto** mostra as ferramentas detectadas e as tarefas do Gradle.
- **Executar arquivo atual** compila e executa um único arquivo: C, C++, C#, Java, Kotlin, Python, JavaScript, Go, Rust e outros.
- A saída aparece no terminal. Tipo e pasta de build, argumentos do CMake/Gradle, o padrão C++ e flags do compilador estão em Configurações › Execução e compilação.

- **Tarefas**: Terminal › Executar tarefa… executa uma tarefa de `.vscode/tasks.json` (formato do VS Code: `command`, `args`, `options.cwd`, `env`, ajustes por sistema operacional, variáveis como `${workspaceFolder}` e `dependsOn`). A tarefa de build padrão roda com Ctrl+Shift+B e a de teste padrão com *Executar tarefa de teste*. *Configurar tarefas…* cria o arquivo. O `problemMatcher` de uma tarefa (`$gcc`, `$msCompile`, `$tsc`, `$eslint-stylish`, `$rustc`, `$python`, `$javac`, `$kotlinc`, `$go`, `$cmake` ou suas próprias expressões `pattern`, com várias linhas usando `loop`) transforma a saída em problemas: eles aparecem no painel Problemas, como sublinhados no editor e como nomes de arquivos em vermelho ou amarelo. Sem correspondente, a saída de Executar, builds e tarefas ainda é verificada em busca de erros comuns de compiladores (*Problemas › Problemas na saída*).
- **Erros explicados**: cada erro encontrado na saída de Executar, builds e tarefas ganha, no painel Problemas (e na dica do sublinhado), linhas de **Pacote** (o alvo CMake do seu projeto, o pacote Cargo / npm / Python / Go, ou a biblioteca: site-packages, node_modules, módulo Qt, Homebrew, registro do Cargo, o SDK), **Onde** ocorreu e **Correção**. Um erro gerado dentro de uma biblioteca é sublinhado na linha do seu código que levou a ele (seu último quadro de traceback ou de pilha, o `#include` ou o uso do template). Um pacote Python / npm / Rust / Go / Java, cabeçalho Qt ou pacote CMake ausente diz o que instalar ou adicionar (`pip install`, `npm install`, `cargo add`, `go get`, `find_package` / `target_link_libraries`). Símbolos indefinidos na vinculação são sublinhados na linha `add_executable` / `add_library` do alvo no CMakeLists.txt. Rastros de pilha do Node.js também são lidos.

# Depuração

1. Clique na margem esquerda de uma linha, ou pressione F9, para criar um **ponto de interrupção**. Clique com o botão direito para adicionar uma condição.
2. Pressione **F5**. O RYTE compila se necessário e inicia o depurador da linguagem: lldb-dap ou GDB para C/C++, debugpy para Python, netcoredbg para C#, java-debug para Java e kotlin-debug-adapter para Kotlin. Depuradores ausentes são baixados quando possível.
3. Quando a execução para, a linha é destacada. Use a barra flutuante ou as teclas: Continuar F5, Pausar F6, Passar por cima F10, Intervir F11, Sair Shift+F11, Reiniciar Ctrl+Shift+F5, Parar Shift+F5.
4. A visão **Executar e Depurar** (Ctrl+Shift+D) mostra a pilha de chamadas, variáveis e expressões observadas. Passe o mouse sobre uma variável para ver o valor. O **Console de Depuração** (Ctrl+Shift+Y) avalia expressões durante a pausa.

# Python

- **Python: selecionar interpretador** (ou clique na versão do Python na barra de status) lista os ambientes virtuais da pasta (`.venv`, `venv`, `env`…), ambientes conda, versões do pyenv, instalações do inicializador `py` e o Python do PATH. A escolha é lembrada por pasta.
- O interpretador escolhido é usado em tudo: executar, depurar, o servidor de linguagem (basedpyright) e o terminal, onde seu ambiente fica primeiro no PATH para que `python` e `pip` o usem.
- **Python: criar ambiente** cria `.venv`, instala `requirements.txt` se existir e o seleciona.
- **Python: iniciar REPL** abre o Python interativo no terminal.
- **Shift+Enter** em um arquivo Python executa a seleção no REPL. Sem seleção, envia a linha atual — ou o bloco inteiro quando a linha termina com `:` — e passa para a próxima.
- Rigor de tipos, escopo de diagnóstico, caminhos extras e dicas embutidas estão em Configurações › Servidores de linguagem.

# Terminal

O terminal (Ctrl+`) é um terminal real: um pseudoconsole (ConPTY) no Windows e um pseudoterminal no macOS executando seu shell — PowerShell no Windows e seu shell de login (zsh) no macOS por padrão, ou qualquer shell definido em *Terminal › Shell*. Programas em tela cheia (vim, htop, less), cores, mouse, entrada por IME e caracteres largos funcionam como em um terminal normal. Selecione para copiar (Ctrl+Shift+C / ⌘C), cole com Ctrl+Shift+V / ⌘V e use Ctrl/⌘+clique em um caminho (`src/main.cpp:12:5`) ou endereço web para abri-lo. Com a integração com o shell (zsh, bash, PowerShell), o RYTE acompanha a pasta atual e sabe quando os comandos terminam. *Terminal › Tipo de terminal* volta ao executor de comandos simples.

Abra vários terminais com **Ctrl+Shift+`** (Novo terminal) e divida um com **Ctrl+Shift+5**. A lista à direita alterna entre terminais; clique com o botão direito para renomear ou encerrar. Executar, builds e tarefas nunca digitam no seu shell: cada um roda em um terminal próprio, mostra o código de saída ao terminar, e esse terminal é reutilizado pela próxima execução (pressione uma tecla nele para abrir um shell).

# Controle do código-fonte (Git)

A visão Controle do código-fonte (Ctrl+Shift+G) mostra alterações preparadas e alterações:

- Clique em um arquivo para ver o diff. Botão direito para preparar, remover do stage ou descartar.
- Digite uma mensagem e pressione Ctrl+Enter ou **Commit**. Sem nada preparado, *Commit de tudo* prepara tudo antes (commit inteligente).
- O menu de branches troca ou cria branches. Pull, Push e Fetch ficam no topo; remotos podem ser adicionados ou alterados.
- Clone um repositório com Arquivo › Clonar repositório Git…
- Linhas alteradas são marcadas na margem: adicionadas, modificadas e excluídas.

Fetch automático, pull com rebase, aviso de tamanho da mensagem e mais em Configurações › Git.

- **Blame**: a linha do cursor mostra quem a alterou por último, quando e a mensagem do commit (*Git › Anotações de Blame*, alternado com *Git: Alternar anotações de Blame*).
- **Stash**: menu Git › Stash, Stash (incluir não rastreados), Pop do último stash, e Aplicar / Pop / Descartar stash… para escolher um. *Git: Fazer checkout para…* muda para um branch ou cria um novo.
- **Conflitos de mesclagem**: os blocos em conflito são destacados com *Aceitar alteração atual | Aceitar alteração de entrada | Aceitar ambas as alterações | Comparar alterações* acima. O menu Git também aceita todo um lado e vai para o próximo conflito ou o anterior.
- Clique em um arquivo alterado para abri-lo no editor de diferenças.
- Clique no branch (por exemplo `main*`) na barra de status para ver os arquivos alterados com as linhas adicionadas e removidas; clique em um para abrir as diferenças.

# Pesquisa

Pesquisar (Ctrl+Shift+F) procura em todos os arquivos da pasta. Ative maiúsculas e expressões regulares e limite a arquivos como `*.cpp, *.h`. Os resultados são agrupados por arquivo; clique para abrir naquela linha. Pastas excluídas, máximo de resultados e tamanho máximo estão em Configurações › Pesquisar.

Clique na seta à esquerda da caixa de pesquisa (ou pressione Ctrl+Shift+H) para **substituir nos arquivos**. Expressões regulares podem usar grupos `$1`. Substitua um resultado, um arquivo inteiro ou tudo; arquivos abertos são alterados no editor (um único desfazer) e o texto não salvo também é pesquisado. *Coincidir palavra inteira* e o campo *arquivos a excluir* restringem a pesquisa.

**Editor de pesquisa**: *Abrir no editor* (o botão ao lado do título PESQUISAR) ou *Exibir › Novo editor de pesquisa* (Ctrl+Shift+J) mostra os resultados em uma aba com linhas de contexto ao redor de cada ocorrência. Altere ali a consulta, os arquivos a incluir e o contexto e pressione Enter para pesquisar de novo; clique duplo, Enter ou F12 em uma linha a abre. Salve a aba como arquivo `.code-search` para guardar a pesquisa e executá-la depois. Clique com o botão direito em uma pasta do explorador › *Localizar na pasta…* limita a pesquisa a essa pasta (padrões como `./src/**` funcionam em qualquer lugar).

# Visualizador de imagens

- A **roda do mouse** aproxima em direção ao mouse, suavemente. **Clique** aumenta, **Alt+clique** diminui.
- **Espaço + arrastar** (ou arrastar com o botão do meio, ou arrastar normalmente) move a imagem.
- Com zoom alto os pixels ficam nítidos e aparece uma grade de pixels para inspecioná-los um a um. A barra inferior mostra o tamanho, o zoom e a posição e a cor do pixel sob o mouse.
- Teclas: + e − zoom, 0 ajusta à janela, 1 tamanho real, setas movem.
- Botão direito: Copiar imagem, Copiar cor, zoom, Copiar caminho, Salvar uma cópia como… e Revelar no Explorador de Arquivos.
- Imagens animadas GIF, WebP e APNG são reproduzidas. Espaço (um toque, sem arrastar) ou K pausa, vírgula e ponto avançam um quadro, e o botão no canto inferior esquerdo reproduz e pausa. *Configurações › Visualizador de imagens › Reproduzir animações*.

# Visualizador de PDF

Arquivos PDF abrem no visualizador de PDF do RYTE.

- A barra tem miniaturas das páginas, página anterior/próxima, um campo de número de página (um número ou um rótulo impresso como `iv`), zoom (Ajustar à largura, Ajustar à página ou porcentagem) e busca no documento.
- Ctrl+roda ou Ctrl+= / Ctrl+- fazem zoom, Ctrl+0 ajusta à largura. Ctrl+F localiza; Enter e Shift+Enter vão ao próximo e ao anterior.
- Documentos protegidos por senha pedem a senha.
- Clique direito: Copiar texto da página, zoom, **Páginas escuras** (inverte as páginas com um tema escuro) e as ações de arquivo.
- Zoom inicial, miniaturas, páginas escuras e espaço entre páginas ficam em Configurações › Visualizador de PDF.

# Visualizador de fontes

Ao abrir uma fonte você vê a família, o estilo e os detalhes, e quatro abas:

- **Testador de texto**: digite diretamente com a fonte. Escolha o texto de exemplo e o tamanho.
- **Cascata**: o exemplo em vários tamanhos.
- **Glifos**: todos os caracteres. Filtre por caracteres ou por um ponto de código como `U+AC00`; clique em um glifo para ver detalhes e copiá-lo.
- **Informações**: nomes, versão, licença e outros metadados.

Botão direito: Copiar caractere, Copiar nome da família, Copiar visualização como imagem e as ações de arquivo.

# Áudio e vídeo

Arquivos de áudio e vídeo tocam dentro do RYTE.

- Espaço (ou K) reproduz e pausa, Esquerda/Direita avançam e voltam, Cima/Baixo mudam o volume, M silencia, L repete, Home volta ao início.
- A barra tem reproduzir/pausar, barra de progresso (clique em qualquer ponto para pular), tempo, repetir, velocidade (0,25× a 2×), silenciar e volume.
- Vídeo: clique na imagem para reproduzir ou pausar, clique duplo ou F para tela cheia, Esc para sair. Botão direito para copiar ou salvar o quadro atual.
- O áudio mostra a capa, título, artista, álbum, duração e taxa de bits quando o arquivo os contém.
- Reprodução automática, repetir, volume inicial e salto estão em Configurações › Áudio e vídeo.

# Visualização de Markdown

Com um arquivo Markdown aberto, Ctrl+Shift+V abre uma visualização ao vivo ao lado. Fonte, tamanho e margens em Configurações › Markdown. Cole uma captura de tela ou solte arquivos de imagem em um arquivo Markdown para salvá-los em uma pasta `assets/` ao lado e inserir links `![](assets/…)` (*Markdown › Pasta de imagens*).

# Visualização de HTML

Com um arquivo HTML aberto, Ctrl+Shift+V (ou *Abrir visualização* no menu de contexto do explorador) mostra a página renderizada pelo Chromium ao lado do código.

- **Ao vivo**: a visualização recarrega quando o arquivo HTML ou o CSS, JavaScript e imagens vinculados mudam. Desative para pausar o vínculo; Recarregar (Ctrl+R) atualiza manualmente.
- Edições não salvas aparecem enquanto você digita (*Configurações › Visualização de HTML › Atualizar enquanto digita*).
- **JS** liga ou desliga o JavaScript. Mensagens de `console.log` aparecem no painel Saída.
- **Ferramentas do desenvolvedor** (F12) abre o DevTools do Chromium ao lado da página: elementos, estilos, console, rede.
- Pela barra, abra a página no navegador do RYTE ou no navegador do sistema.

# Navegador web

O globo na barra de atividades (ou *Navegador web* na Paleta de Comandos) abre uma guia de navegador no estilo do RYTE. Digite palavras para pesquisar no Google ou um endereço para abri-lo.

- Voltar/Avançar (Alt+Left/Right), Recarregar (Ctrl+R), Início, barra de endereço (Ctrl+L), localizar na página (Ctrl+F), DevTools (F12).
- A página usa o mecanismo web do sistema (Microsoft Edge WebView2 no Windows, WebKit do Safari no macOS), então sites como o Google funcionam como em um navegador comum. No Windows, o DevTools abre em uma janela própria.
- Selecione texto no editor e clique com o botão direito › **Pesquisar na web**, ou use *Pesquisar na web…* (Ctrl+K Ctrl+W).
- As páginas usam a fonte, as barras de rolagem e o modo escuro do RYTE. Mecanismo de busca, página inicial, zoom, JavaScript e estilo ficam em Configurações › Navegador web.

# Abrir arquivos pelo Explorador de Arquivos

No Windows, *Arquivo › Associações de arquivos…* permite que o RYTE abra tipos como .py, .js e .ts pelo Explorador de Arquivos, como o VS Code. Escolha os tipos, adicione se quiser **Abrir com o RYTE** ao menu de contexto e aplique. O RYTE é adicionado a *Abrir com*; na primeira vez, o Windows pergunta qual aplicativo usar. **Remover tudo** desfaz tudo. Só a sua conta de usuário é alterada.

Arquivos abertos assim vão para a janela do RYTE que já está aberta (*Configurações › Janela › Abrir arquivos na janela em execução*).

# Fontes

A interface usa a fonte Pretendard incluída. No editor de código e no terminal, caracteres coreanos (hangul) usam a fonte D2Coding incluída e o texto latino mantém a fonte do editor. Altere em *Configurações › Editor › Fonte para hangul*.

# Theme Studio

O Theme Studio (ícone de paleta na barra de atividades, ou Ctrl+K Ctrl+T) edita cada parte da aparência do RYTE com prévia ao vivo:

- Todas as cores da interface, do editor e do destaque de sintaxe.
- Raio dos cantos, bordas, espaço entre painéis, opacidade da janela e dos painéis.
- Uma imagem de fundo com opacidade e posicionamento.
- Tamanho dos ícones e qualquer ícone trocado por seu próprio SVG ou PNG.
- Fontes e velocidade das animações.
- **Cores de sintaxe por linguagem**: dê a uma linguagem cores próprias de palavras-chave, strings, comentários…; as demais mantêm as gerais.
- **Pacote de idioma** (*Editar textos…* ou *Preferências: Editar pacote de idioma…*): mude qualquer texto da interface do RYTE no seu idioma. Sua redação fica em um arquivo próprio, então atualizações nunca a sobrescrevem; exporte ou importe para compartilhar.

Salve um tema para mantê-lo, ou importe e exporte como JSON para compartilhar. Tema de cores… (Ctrl+K Ctrl+Shift+T) troca de tema rapidamente. Ao clicar em uma amostra de cor, abre o seletor de cores do RYTE: arraste no quadrado para saturação e brilho, use as faixas para matiz e opacidade, digite um valor hexadecimal ou RGBA, escolha entre as cores do tema ou recentes, ou pegue uma cor de qualquer lugar da tela com o conta-gotas.

# Configurações

Configurações (Ctrl+,) lista todas as opções por categoria. Digite na caixa de pesquisa para achar uma por nome, chave ou descrição; digite `@modified` para ver só o que você mudou. Cada configuração alterada tem um ponto e um botão para redefinir.

- **Escopo de linguagem**: escolha uma linguagem no topo para mudar configurações só para ela (por exemplo, outro tamanho de tabulação para Python).
- **settings.json**: todas as configurações ficam em um arquivo JSON editável (*Abrir settings.json*); as mudanças valem assim que o arquivo é salvo.
- A roda do mouse rola a página em vez de mudar campos numéricos, controles deslizantes e listas (*Roda altera valores* reativa).
- **Idioma da interface**: English, 한국어, 日本語, 简体中文, 繁體中文, Español, Français, Deutsch, Русский e Português (Brasil). O RYTE reinicia para aplicar.

A lista completa de configurações com descrições e valores padrão está no final desta ajuda.

**Configurações do workspace**: como no VS Code, uma pasta pode ter seu próprio `.vscode/settings.json` (e um arquivo `.code-workspace` o bloco `"settings"`). Esses valores substituem suas configurações de usuário naquela pasta, inclusive blocos de linguagem `"[python]": { … }`. *Arquivo › Abrir configurações do workspace (JSON)* cria o arquivo.

# Instalar e atualizar

- **Windows**: execute `RYTE-Setup-<versão>-x64.exe`. O RYTE é instalado para o seu usuário sem permissão de administrador (em `%LOCALAPPDATA%\Programs\RYTE`); em Opções você escolhe a pasta, os atalhos do menu Iniciar e da área de trabalho, abrir arquivos de código pelo Explorador e adicionar o RYTE ao PATH. Executar um instalador mais novo atualiza o RYTE e mantém as configurações. Desinstale em *Configurações › Aplicativos* ou com *Uninstall RYTE.exe*; as configurações só são apagadas se você marcar a caixa. `--silent` instala sem perguntas.
- **macOS**: abra `RYTE-macOS-universal.dmg` e arraste o RYTE para Aplicativos.

# Arquivos e pastas no disco

- Configurações: `settings.json` na pasta de dados do RYTE (*Abrir configurações (JSON)* o abre).
- Servidores de linguagem e depuradores baixados: a pasta `servers` ao lado.
- Seus temas: a pasta `themes` ao lado.

# Solução de problemas

- **Sem sugestões nem erros**: verifique o servidor de linguagem na barra de status. Se mostrar *não instalado* ou *falha na instalação*, verifique a conexão ou indique o executável em Configurações › Servidores de linguagem e use *Reiniciar servidor de linguagem*. Java precisa de um JDK.
- **Python não encontrado**: instale o Python ou escolha-o com *Python: selecionar interpretador*.
- **Executar não faz nada**: abra uma pasta com um arquivo de build ou use *Executar arquivo atual* para arquivos avulsos. Leia as mensagens do compilador no terminal.
- **Um arquivo abriu como texto ilegível**: feche e reabra; arquivos binários mostram um aviso. Use **Abrir mesmo assim** só para arquivos de texto com codificação incomum.
- **Tudo parece pequeno ou grande demais**: mude *Tamanho da fonte da interface* em Configurações › Aparência ou o zoom em Configurações › Janela.

# Extensões

Extensões adicionam ao RYTE comandos, atalhos, menus, configurações, temas de cores, snippets, linguagens, servidores de linguagem, visualizações da barra lateral, itens da barra de status e páginas web. Elas usam o mesmo formato e os mesmos nomes de API das extensões do VS Code. **O RYTE não vem com nenhuma extensão**: a visualização Extensões (Ctrl+Shift+X) fica vazia até você adicionar as suas.

- **Instalar**: na visualização Extensões ou no menu *Extensões*, *Instalar de arquivo* (.rytex ou .vsix), *Instalar de pasta* ou *Instalar de link de download* (um .rytex que você publicou, por exemplo no GitHub). Por script: `RYTE --install-extension arquivo.rytex`, `--uninstall-extension publisher.name`, `--list-extensions`.
- **Gerenciar**: a engrenagem ao lado de uma extensão a ativa ou desativa, recarrega, desinstala ou abre suas configurações. Clique em uma extensão para ver a página dela: README, o que ela contribui, registro de alterações e o log.
- **Crie a sua**: *Extensões › Nova extensão…* cria uma extensão pronta para rodar a partir de um modelo (comando, tema de cores, snippets, suporte a linguagem, painel webview, visualização em árvore, recursos de linguagem, servidor de linguagem). Ela é carregada da própria pasta e recarrega sempre que você salva; erros aparecem como notificações e em *Saída › Host de extensões*. `types/ryte.d.ts` sugere toda a API enquanto você digita.
- **Compartilhar**: *Extensões › Empacotar extensão…* cria um arquivo `.rytex` que outras pessoas instalam com *Instalar de arquivo*.
- **Código**: extensões rodam em um processo separado (`ryte-exthost`), então uma extensão com defeito não trava o RYTE. `require('ryte')` (ou `require('vscode')`) dá a API; JavaScript moderno funciona, módulos do Node.js além de `path`, `os` e `events`, não.
- **Editores do Studio**: com `ryte.studio`, uma extensão pode ler como JSON o documento, a planilha, os slides, a cena 3D, o desenho, o som, o vídeo ou a imagem abertos e alterá-los com operações (cada alteração é um passo de desfazer), adicionar funções de planilha escritas em JavaScript (`registerSheetFunction`), adicionar ferramentas que aparecem em *Studio: executar ferramenta de extensão…* (`registerProcessor`), acompanhar alterações (`onDidChange`), criar e abrir arquivos, trocar de Studio e adicionar regras de folha de estilo ou um título à janela do RYTE. Tudo o que ela adicionou some quando a extensão para. Veja `docs/EXTENSION-STUDIO-API.md`.
- **Permissões**: antes de uma extensão se conectar à internet, executar um programa ou mexer em arquivos fora do workspace, o RYTE pergunta. Configurações › Extensões desliga a execução de extensões ou muda isso. *Configurações › Extensões › Acesso total para extensões* deixa todas as extensões fazerem tudo isso sem perguntar — só para extensões de total confiança.

## Fluxos avançados

- **Nós de jogo**: em **Grafo de lógica**, adicione eventos, condições e ações. Arraste saídas entre nós; verdadeiro/falso cria ramos. Duplo clique edita, arrastar ao vazio desconecta. Salvo na cena e executado no editor e nas exportações HTML/desktop.
- **Gravação nativa**: **Nativo: Gravar programa…** usa rr no Linux. Replay abre a pasta; voltar envia `reverse-stepi`. Exportar/Importar usa arquivos `.trace` nativos, diferentes dos rastros JSON Python. Requer rr, CPU e kernel compatíveis.
- **Nativo: Trocar função a quente…** recompila C/C++/Rust ao salvar e substitui uma função exportada via LLDB. Informe PID, símbolo (`imagem!símbolo` para biblioteca) e opções. Chamadas ativas, entradas curtas e layouts incompatíveis são rejeitados. Migração POD exige `.ryte/hot-reload-state.json` e handles registrados sem aliases desconhecidos; campos ponteiros não são adivinhados. C# usa `dotnet watch`. **Nativo: Parar recarga a quente** para a vigilância. Permissões de depuração do sistema são necessárias.
- **Gráfico: Traçar seleção** mostra `vec3(r*cos(x),r*sin(x),h*x)`, `ray(0,0,0,dx,dy,dz)` e componentes `bezier(u,a,b,c,d)`. Coeficientes viram controles; arraste para girar 3D. `x`: −10…10, `u`: 0…1, ângulos em radianos. `length3`, `dot3`, `raySphere`, `rayPlane` calculam vetores/interseções.
- **GPU: Capturar perfil de código…** requer NVIDIA Nsight Compute, interface Python e linhas do kernel. Escolha programa, argumentos e módulo SDK. As medições viram mapa de calor nos arquivos abertos; CSV aceita File/Line/Metric/Unit/Value. Amostras/ciclos mantêm unidades, sem nanossegundos inventados. Captura CUDA, não todas as APIs gráficas.
- **AST do compilador** no Code Map usa Clang/`compile_commands.json`. Destaca chamadores transitivos e leitores de dados; tracejados indicam dependências. Limites estáticos e truncamento são informados.
- Anfitrião **Colaborar: Compartilhar editor ou depurador…**, convidado **Colaborar: Abrir visualização compartilhada**. Controle de ponteiro/roda e depurador exige aprovação separada. Parar compartilhamento revoga acesso. Até 10 fps, sem promessa de latência zero.
- **Ambiente de testes SQL** executa SQLite selecionado ao editar, somente leitura, Python 3, até 1.000 linhas/cinco segundos. Abrir banco escolhe o arquivo. No API Workbench cole o esquema em Body e **Simular JSON Schema** inicia um endpoint local de exemplo com método/caminho escolhidos. Restrições complexas precisam de exemplos/padrões.
- **Espaço de trabalho: Executar comando em cada pasta…** abre um terminal por pasta; **Espaço de trabalho: Parar terminais do grupo** para só esse grupo. **Terminal: Comandos favoritos…** salva sequências, uma linha por comando, parando na falha. **Arquivos: Alterados recentemente…** lista alterações; Sessions salva conjuntos de abas. Símbolos combinam servidores de linguagem prontos e pastas.
- **Atualizar e testar** revisa o comando, salva manifestos/locks e executa testes detectados após sucesso. Sem testes, compatibilidade não verificada. **Verificar antes de salvar** revisa opcionalmente erros, sobras e segredos mascarados. **Alterar porta do projeto…** altera variáveis PORT de `.env`; reinicie o servidor.

Detalhes e limites: `docs/ADVANCED-TOOLS.md`, `docs/GAME-ENGINE.md`, `docs/COLLABORATION.md`.

Também é possível sair pelo menu Lab superior. **Sair da sessão** na janela WebRTC ou na confirmação de hospedagem encerra a conexão e revoga o controle da visualização compartilhada. Após conectar, **Fechar** fecha apenas a janela.

- **Sair da sessão** — macOS: **⌘⌥⇧E** · Windows/Linux: **Ctrl+Alt+Shift+E**

## Complementos da atualização

- **Scanner de memória:** Int64 preserva todo o intervalo inteiro de 64 bits com sinal ao digitar e editar. Valores little-endian exigem um adaptador de depuração pausado com leitura/escrita de memória. Cada região tem até 1 MiB; bytes finais ilegíveis são excluídos. Redefinir, mudar o tipo ou encerrar a depuração remove valores congelados; continuar pausa as escritas. As solicitações são enviadas em lotes limitados.
- **Shader:** `.ryshader` abre o editor Dev e aparece nos recursos do projeto. Delete remove nós e conexões; arrastar uma entrada ao espaço vazio desconecta. Desfazer/Refazer restaura alterações, movimentos e conexões. Grafos inválidos limpam a exportação de código; arquivos corrompidos não são sobrescritos. A prévia exige um contexto OpenGL compatível. Edição e exportação GLSL funcionam sem prévia GPU.
- **Debate de IA (CLI):** Na sessão, abra **Collaborate: AI Debate…**. Escolha Claude Code, Codex CLI ou Gemini CLI e um modelo; o padrão usa a configuração da CLI. **Conectar conta** abre o login oficial no terminal e reutiliza contas já conectadas. O anfitrião inicia com um tema; convidados escolhem sua CLI e aprovam com **Participar com minha IA**. Cada computador gera respostas reais localmente. Credenciais não são trocadas e nenhuma chave API é pedida aqui. Limites e custos seguem a CLI e seu provedor. Compartilhar o arquivo é opcional, desativado inicialmente, até 6000 caracteres. Tema, contexto e respostas chegam aos participantes e provedores CLI. As solicitações usam pasta temporária vazia e modo de planejamento/somente leitura, mantendo a configuração CLI existente. Parar, recusar, fechar ou desconectar encerra também o processo CLI; a edição compartilhada continua. De 2 a 6 pessoas (WebRTC: duas), até 12 turnos; aprovação de 2 minutos, turno de 5 minutos. Exige streaming não interativo e acesso ao modelo. Detalhes: `docs/COLLABORATION.md`.

A busca de CLIs reutiliza os resultados por um curto período. Após instalar, use Conectar conta ou Verificar conexão para atualizar imediatamente. As saídas são agrupadas para manter a interface ágil; a saída final é incluída antes de concluir.

## Colaboração Unity (macOS e Windows)

Use a mesma versão do Unity e feche-o na sincronização inicial. O anfitrião abre o projeto e inicia a sessão; ambos abrem **Collaborate: Unity Project…**. O anfitrião conecta o projeto; convidados escolhem uma pasta vazia ou cópia existente, conectam e sincronizam. Assets, Packages, ProjectSettings e .meta são compartilhados; Library/Temp ficam locais. C# permite coedição. Cenas/prefabs/imagens: reservar, editar/salvar e publicar seleção. Em conflitos escolha a cópia do anfitrião ou a local. Reservas protegem a publicação, não o Inspector do Unity. Recuperação: `.ryte-unity/recovery`. Fechar mantém a sincronização; Parar ou Sair a encerra. Limites: 10.000 arquivos, 64 MiB cada, 2 GiB total. Não inclui edição simultânea de objetos. Detalhes: `docs/UNITY-COLLABORATION.md`.


## Configurações de colaboração

Os comandos para hospedar e entrar abrem a mesma janela. Em Conexão, escolha Código geral, Unity ou Unreal Engine, Hospedar/Entrar, TCP/WebRTC, nome e pasta. Convidados TCP também informam endereço e código. Após a aprovação, Sincronização conecta o perfil; convidados clicam em Sincronizar para baixar. Unity preserva .meta; Unreal compartilha .uproject, Config, Content, Source, Plugins, Build e Shaders sem caches gerados. Use versões ou associações de motor iguais e reserve cenas, mapas e recursos binários antes de publicar. Em Debate AI, escolha sua CLI autenticada e modelo; cada pessoa aceita participar com sua própria AI. Fechar cancela a participação AI local, mas mantém uma sessão conectada. Sair da sessão encerra a conexão. Um par real Mac/Windows com Unreal Editor não foi validado.
