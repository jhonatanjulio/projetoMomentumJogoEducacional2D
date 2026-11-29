# Equilíbrio: Torque Challenge

![Capa do jogo](docs/screenshots/capa.png)

Projeto Integrador 2D - Jogo educacional sobre **Momento de uma Força (torque)**, feito em **C** com a biblioteca **Allegro 5**.

## Grupo

**Projeto Momentum**

- Juan Juliano Gonçalves Machado
- Eduardo Gianisela Pricoli
- Jhonatan Julio Gonçalves Machado

## Descrição do jogo

Equilíbrio: Torque Challenge se passa em uma obra, onde o jogador controla o contrapeso de uma grua. Na lança da grua (lado direito) existe uma carga com peso e distância fixos, e o jogador precisa colocar blocos de contrapeso na contralança (lado esquerdo) para que a grua fique em equilíbrio.

O jogo é baseado no conceito de Momento de uma Força, calculado por **M = F x d** (força vezes distância até o ponto de apoio). A grua só fica em equilíbrio quando o momento da contralança é igual ao momento da lança, ou seja, quando a soma dos momentos é zero (**Sigma M = 0**).

- 5 fases, cada uma com uma carga, uma distância e um conjunto de blocos diferentes (pesos de 1, 2, 3, 5 e 10)
- Contralança com 13 posições, numeradas de 1 a 13 a partir do mastro
- Tempo limite em cada fase e pontuação pelo tempo gasto (pontos = 1000 x 1 / tempo gasto)
- Recorde da maior pontuação total salvo entre as partidas
- Animações da grua: ela ameaça tombar durante a montagem, se equilibra quando Sigma M = 0, ou treme e tomba para o lado mais pesado quando está errado
- Cálculo detalhado do torque no fim de cada tentativa
- Efeitos sonoros, música que fica mais tensa quando o tempo está acabando e tela de configurações de áudio

## Screenshots

| Montagem | Equilíbrio |
|---|---|
| ![Montagem dos contrapesos](docs/screenshots/screenshot_1_montagem.png) | ![Grua em equilíbrio](docs/screenshots/screenshot_2_vitoria.png) |

| Grua tremendo | Grua tombada |
|---|---|
| ![Grua tremendo](docs/screenshots/screenshot_3_tremor.png) | ![Grua tombada](docs/screenshots/screenshot_4_queda.png) |

## Como jogar

### Instalação

1. Executar o instalador `InstaladorEquilibrio.msi` e seguir o assistente de instalação.
2. Abrir o jogo pelo atalho criado na Área de Trabalho ou no Menu Iniciar.

### Objetivo

Deixar a grua em equilíbrio, fazendo o momento da contralança ficar igual ao momento da carga na lança (Sigma M = 0).

### Passo a passo

1. No menu, clicar em **JOGAR**.
2. Ver no topo da tela a força (F) e a distância (d) da carga na lança. O momento da lança é F x d.
3. Arrastar com o mouse os blocos de contrapeso do chão para as posições da contralança. Cada posição tem um número, que é a distância até o mastro. O momento de cada bloco é o peso dele vezes o número da posição.
4. Para tirar um bloco de uma posição, basta clicar nele e arrastar de novo.
5. Quando achar que a soma dos momentos dos blocos é igual ao momento da carga, clicar em **CONFIRMAR** (ou apertar Espaço).
6. Se estiver certo, a grua se equilibra, a carga sobe e o jogo passa para a próxima fase. Se estiver errado, a grua tomba e é só clicar em **REFAZER** (ou apertar Espaço) para tentar de novo.
7. Se o tempo acabar antes de confirmar, a grua tomba.
8. Ao passar pelas 5 fases aparece a pontuação final e o recorde.

### Controles

| Tecla / ação | Função |
|---|---|
| Mouse | Arrastar os blocos e clicar nos botões |
| Espaço | Confirmar a montagem / refazer a fase |
| ESC | Voltar ao menu |
| R | Recomeçar a partida desde a fase 1 |
| M | Ligar ou desligar a música |
| - e + | Diminuir ou aumentar o volume da música |
| F11 | Alternar entre tela cheia e janela |

No menu também tem a opção **CONFIGURACOES**, onde dá para ligar ou desligar a música e ajustar o volume da música e dos efeitos sonoros.

## Impacto no aprendizado

O problema que o jogo procura resolver é a dificuldade que muitos alunos têm para entender o conceito de Momento de uma Força e de equilíbrio de rotação. Normalmente esse conteúdo é ensinado só com fórmulas e exercícios no papel, e o aluno acaba decorando M = F x d sem perceber o que isso significa na prática, principalmente a ideia de que a distância até o ponto de apoio muda o efeito de uma força.

No jogo, o aluno precisa usar o conceito para conseguir avançar. Como a carga da lança é fixa e os blocos disponíveis mudam a cada fase, ele tem que pensar em combinações de peso e distância, por exemplo perceber que um bloco de 5 longe do mastro pode ter o mesmo efeito de um bloco de 10 mais perto. Assim ele aprende na prática que força e distância têm o mesmo peso no cálculo.

Outro ponto importante é o retorno visual imediato. Antes de confirmar, a grua fica inclinada para o lado da carga, mostrando que ela está desequilibrada. Depois da confirmação, a grua mostra o resultado do cálculo: se equilibra quando Sigma M = 0, ou tomba para o lado que tem o maior momento. Com isso o aluno não vê só que errou, mas também para qual lado errou, e entende se precisava de mais ou de menos momento na contralança. Em seguida o painel com o cálculo detalhado mostra a conta completa (por exemplo 10x13 + 5x6 = 160), ligando o que aconteceu na tela com a fórmula.

O tempo limite, a pontuação, o recorde e a música que fica mais tensa no fim do tempo deixam a atividade mais desafiadora e motivam o aluno a jogar de novo para melhorar o resultado. Como as fases vão ficando mais difíceis (cargas maiores, distâncias diferentes e mais opções de blocos), o aluno vai praticando o mesmo conceito em situações diferentes, o que ajuda a fixar o conteúdo.

Dessa forma o jogo transforma um conteúdo de Física que costuma ser abstrato em um desafio prático e visual, em que o aluno aprende fazendo, testando hipóteses e vendo a consequência de cada decisão.

## Como compilar o projeto

1. Abrir `projetoMomentum/projetoMomentum.sln` no Visual Studio.
2. Restaurar os pacotes NuGet (Allegro e AllegroDeps), se o Visual Studio não fizer isso sozinho.
3. Selecionar a configuração **Debug** ou **Release** e a plataforma **x64**.
4. Compilar e executar (F5). O jogo procura a pasta `assets` no diretório de trabalho, que já é a pasta do projeto `projetoMomentum/projetoMomentum`.

Para gerar o instalador é preciso a extensão **Microsoft Visual Studio Installer Projects**. Com ela instalada, basta compilar o projeto `InstaladorEquilibrio` em **Release | x64**, e o arquivo `InstaladorEquilibrio.msi` é gerado em `projetoMomentum/InstaladorEquilibrio/Release`.

## Estrutura do repositório

```
projetoMomentum/
├── projetoMomentum.sln               Solução do Visual Studio
├── projetoMomentum/
│   ├── src/projetoMomentum.c         Código do jogo
│   ├── assets/                       Imagens (cenario, sprites) e sons
│   ├── recursos.rc / icone.ico       Ícone do executável
│   └── projetoMomentum.vcxproj
└── InstaladorEquilibrio/             Projeto do instalador (.msi)
docs/screenshots/                     Imagens usadas neste README
```
