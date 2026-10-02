# Primeiros passos

O RYTE é um editor de código nativo. Tudo já vem integrado: não há extensões para instalar.

- **Abrir uma pasta**: Arquivo › Abrir pasta… (Ctrl+K Ctrl+O), arraste uma pasta para a janela ou escolha uma em *Recentes* na página de boas-vindas. A pasta vira o workspace: explorador, pesquisa, Git, servidores de linguagem, ferramentas de build e terminal trabalham dentro dela.
- **Abrir um arquivo**: clique no explorador, use a abertura rápida (Ctrl+P), Arquivo › Abrir arquivo… (Ctrl+O) ou arraste-o para a janela.
- **Encontrar qualquer comando**: a paleta de comandos (Ctrl+Shift+P) lista todos os comandos com seus atalhos. Digite algumas letras para filtrar.
- **Mudar qualquer coisa**: Configurações (Ctrl+,) tem todas as opções; o Theme Studio muda a aparência do RYTE.
- O RYTE lembra a pasta, os arquivos, o layout e o tamanho da janela e os restaura na próxima vez (*Configurações › Workbench › Restaurar sessão*).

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

# Workbench e layout

A janela é formada por painéis arredondados:

- **Barra de atividades** (à esquerda): Explorador, Pesquisa, Controle do código-fonte, Projeto, Executar e Depurar, e embaixo o Theme Studio e as Configurações. Clique de novo no ícone ativo para ocultar a barra lateral.
- **Barra lateral principal**: mostra a visão escolhida na barra de atividades.
- **Área de edição**: abas dos arquivos abertos. Divida com Ctrl+\ para ver arquivos lado a lado; cada divisão é um *grupo de editores*.
- **Barra lateral secundária**: a estrutura do arquivo atual.
- **Painel**: Terminal, Saída, Problemas, Referências e Console de Depuração.
- **Barra de status**: branch do Git, problemas, posição do cursor, recuo, codificação, linguagem, interpretador Python, estado do servidor de linguagem e tema. Clique em um item para agir sobre ele.

## Botões de layout

Os quatro botões no canto superior direito alternam a barra lateral principal (Ctrl+B), o painel (Ctrl+J) e a barra lateral secundária (Ctrl+Alt+B). O primeiro abre **Personalizar layout**: mostrar ou ocultar cada parte, barra lateral à esquerda ou direita, painel embaixo, à esquerda ou à direita, Modo Zen (Ctrl+K Z) e tela cheia (F11).

## Abas

Arraste abas para reordená-las. Clique com o botão direito para Fechar, Fechar outros, Dividir à direita, Copiar caminho e Revelar no explorador. Um ponto (●) indica alterações não salvas. Ctrl+Tab e Ctrl+Shift+Tab trocam de aba; Ctrl+W fecha.

Ctrl+K Ctrl+W fecha todos os editores e Ctrl+K U fecha os salvos. **Ctrl+Shift+T** reabre o último editor fechado. **Ctrl+R** (Abrir recente) lista pastas e arquivos recentes; Arquivo › Nova janela (Ctrl+Shift+N) abre outra janela.

## Paleta de comandos e abertura rápida

- **Ctrl+P** — encontra um arquivo pelo nome. Digite `:` e um número para ir a uma linha.
- **Ctrl+Shift+P** — executa qualquer comando.
- **Ctrl+Shift+O** — vai para um símbolo (função, classe…) do arquivo atual.
- **Ctrl+G** — vai para uma linha.

A caixa de pesquisa no topo da janela (*central de comandos*) também abre a abertura rápida.

# Explorador

- Clique em uma pasta para abri-la — a seta gira para baixo — e clique de novo para fechá-la.
- Um clique abre o arquivo (ou dois cliques, ver *Explorador › Abrir com um clique*).
- Botão direito: Novo arquivo, Nova pasta, Renomear, Mover para a lixeira, Copiar caminho, Copiar caminho relativo, Revelar no Explorador de Arquivos/Finder e Abrir no terminal.
- Arraste arquivos e pastas para movê-los (com uma confirmação que pode ser desativada).
- Os nomes são coloridos pelo status no Git: modificado, adicionado, não rastreado, excluído.
- Arquivos ocultos, nomes excluídos (*Arquivos › Excluir*, curingas permitidos), ordem, ícones, recuo e espaçamento estão em Configurações › Explorador.

- **EDITORES ABERTOS** (acima da pasta) lista os arquivos abertos por grupo de editores; ● marca os não salvos e × os fecha.
- **LINHA DO TEMPO** (abaixo da pasta) mostra o histórico local e os commits do Git do arquivo ativo. Clique em uma entrada para compará-la com o arquivo atual; clique com o botão direito para restaurá-la.
- Clique com o botão direito em um arquivo › **Selecionar para comparar** e depois em outro › **Comparar com '…'** para abri-los no editor de diferenças.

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

- Clique na codificação da barra de status para **Reabrir com codificação** ou **Salvar com codificação**: UTF-8, UTF-8 com BOM, UTF-16, Windows 1252, ISO 8859-1/15, EUC-KR, Shift JIS, GBK, Big5 e outras. Com *Adivinhar codificação* ativado, arquivos que não são UTF-8 válido abrem com a codificação do sistema.
- Clique em LF/CRLF para mudar o fim de linha e no recuo para alternar entre tabulações e espaços, mudar o tamanho ou detectá-lo de novo.
- Arquivos **.editorconfig** são seguidos: `indent_style`, `indent_size`, `tab_width`, `end_of_line`, `charset`, `trim_trailing_whitespace` e `insert_final_newline` (*Arquivos › EditorConfig*).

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

## Linguagens e snippets

O destaque cobre mais de 350 linguagens. Mude a linguagem do arquivo com Ctrl+K M ou clicando na linguagem da barra de status. Snippets aparecem na lista de sugestões e expandem com Tab.

# Executar e compilar

- **F5** inicia a depuração (ou continua quando pausado). **Ctrl+F5** executa sem depurar. **Ctrl+Shift+B** compila o projeto.
- O RYTE detecta o sistema de build da pasta: CMake (com Ninja quando disponível), Gradle (Groovy e Kotlin DSL), Maven, .NET e Python. A visão **Projeto** mostra as ferramentas detectadas e as tarefas do Gradle.
- **Executar arquivo atual** compila e executa um único arquivo: C, C++, C#, Java, Kotlin, Python, JavaScript, Go, Rust e outros.
- A saída aparece no terminal. Tipo e pasta de build, argumentos do CMake/Gradle, o padrão C++ e flags do compilador estão em Configurações › Execução e compilação.

- **Tarefas**: Terminal › Executar tarefa… executa uma tarefa de `.vscode/tasks.json` (formato do VS Code: `command`, `args`, `options.cwd`, `env`, ajustes por sistema operacional, variáveis como `${workspaceFolder}` e `dependsOn`). A tarefa de build padrão roda com Ctrl+Shift+B e a de teste padrão com *Executar tarefa de teste*. *Configurar tarefas…* cria o arquivo.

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

O painel do terminal (Ctrl+`) executa comandos no seu shell: cmd.exe no Windows por padrão, ou PowerShell, Git Bash ou o que estiver em *Terminal › Shell*. Cima e Baixo recuperam comandos anteriores, Ctrl+C para o comando e `cd` troca de pasta. Programas que leem entrada (`input()` do Python, o REPL) recebem o que você digita. Cores, barras de progresso e saída UTF-8 aparecem corretamente. Fonte, histórico, variáveis de ambiente e mais em Configurações › Terminal.

Abra vários terminais com **Ctrl+Shift+`** (Novo terminal) e divida um com **Ctrl+Shift+5**. A lista à direita alterna entre terminais; clique com o botão direito para renomear ou encerrar. Quando o terminal ativo está ocupado, Executar e Build usam outro terminal.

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

# Pesquisa

Pesquisar (Ctrl+Shift+F) procura em todos os arquivos da pasta. Ative maiúsculas e expressões regulares e limite a arquivos como `*.cpp, *.h`. Os resultados são agrupados por arquivo; clique para abrir naquela linha. Pastas excluídas, máximo de resultados e tamanho máximo estão em Configurações › Pesquisar.

Clique na seta à esquerda da caixa de pesquisa (ou pressione Ctrl+Shift+H) para **substituir nos arquivos**. Expressões regulares podem usar grupos `$1`. Substitua um resultado, um arquivo inteiro ou tudo; arquivos abertos são alterados no editor (um único desfazer) e o texto não salvo também é pesquisado. *Coincidir palavra inteira* e o campo *arquivos a excluir* restringem a pesquisa.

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

Com um arquivo Markdown aberto, Ctrl+Shift+V abre uma visualização ao vivo ao lado. Fonte, tamanho e margens em Configurações › Markdown.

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

Salve um tema para mantê-lo, ou importe e exporte como JSON para compartilhar. Tema de cores… (Ctrl+K Ctrl+Shift+T) troca de tema rapidamente. Ao clicar em uma amostra de cor, abre o seletor de cores do RYTE: arraste no quadrado para saturação e brilho, use as faixas para matiz e opacidade, digite um valor hexadecimal ou RGBA, escolha entre as cores do tema ou recentes, ou pegue uma cor de qualquer lugar da tela com o conta-gotas.

# Configurações

Configurações (Ctrl+,) lista todas as opções por categoria. Digite na caixa de pesquisa para achar uma por nome, chave ou descrição; digite `@modified` para ver só o que você mudou. Cada configuração alterada tem um ponto e um botão para redefinir.

- **Escopo de linguagem**: escolha uma linguagem no topo para mudar configurações só para ela (por exemplo, outro tamanho de tabulação para Python).
- **settings.json**: todas as configurações ficam em um arquivo JSON editável (*Abrir settings.json*); as mudanças valem assim que o arquivo é salvo.
- A roda do mouse rola a página em vez de mudar campos numéricos, controles deslizantes e listas (*Roda altera valores* reativa).
- **Idioma da interface**: English, 한국어, 日本語, 简体中文, 繁體中文, Español, Français, Deutsch, Русский e Português (Brasil). O RYTE reinicia para aplicar.

A lista completa de configurações com descrições e valores padrão está no final desta ajuda.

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
