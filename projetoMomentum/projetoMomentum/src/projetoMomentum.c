#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include <allegro5/allegro.h>
#include <allegro5/allegro_image.h>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_font.h>
#include <allegro5/allegro_audio.h>
#include <allegro5/allegro_acodec.h>

// Telas do jogo (Máquina de estados - E6)
typedef enum TelaJogo {
    TELA_MENU = 0,
    TELA_RECORDES = 1,
    TELA_JOGO = 2,
    TELA_VITORIA_FINAL = 3,
    TELA_CONFIGURACOES = 4
} TelaJogo;

#define TOTAL_SLOTS 13 // posições da contralança (distância 1 a 13 a partir do mastro)

// Ponto da tela onde fica a base do mastro: a grua gira em volta dele
#define PIVO_GRUA_X 900.0f
#define PIVO_GRUA_Y 912.5f

// Ângulo em que a ponta da lança (ou da contralança) encosta no chão.
// Medido no sprite: lança com ~487 px de comprimento a ~520 px de altura -> atan(520/487) ≈ 47°
#define ANGULO_QUEDA 47.0f

// Posição da barrinha do topo do cabo dentro do quadro original do elevador (250 x 250)
#define ELEVADOR_TOPO_X 121.5f
#define ELEVADOR_TOPO_Y 11.0f
// A spritesheet do elevador foi recortada (só as colunas vazias): cada quadro tem 56 px de largura
// e começa 93 px depois do início do quadro original de 250 px. Isso economiza memória de vídeo.
#define ELEVADOR_QUADRO_LARGURA 56
#define ELEVADOR_RECORTE_X 93

// Estados de uma rodada (fase) dentro da TELA_JOGO
typedef enum EstadoFase {
    FASE_MONTANDO,          // jogador arrastando os pesos para a contralança
    FASE_VERIFICANDO,       // elevador subindo e grua tremendo conforme Sigma M
    FASE_EQUILIBRANDO,      // Sigma M = 0: carga subindo até o topo
    FASE_TOMBANDO,          // Sigma M != 0 ou tempo esgotado: grua caindo
    FASE_RESULTADO_VITORIA, // carga no topo, mostrando a vitória (avança sozinho)
    FASE_RESULTADO_DERROTA  // grua no chão, mostrando a derrota (espera o REFAZER)
} EstadoFase;

typedef struct Fases {
    int dificuldade;                      // de 1 a 3 (facil, medio, dificil)
    int valorCarga;                       // peso da carga na lança
    int distanciaCarga;                   // de 1 a 13 a partir do mastro
    int pesosInventario[5];               // valores dos blocos disponíveis nesta fase
    int qtdPesosInventario;               // quantos valores do vetor acima são usados
    float tempoLimite;                    // em segundos
} Fases;

typedef struct Pesos {
    ALLEGRO_BITMAP* sprite;
    float origemX;
    float origemY;
    float origemW;
    float origemH;
    float destinoX;
    float destinoY;
    float destinoW;
    float destinoH;
    float inventarioX; // Posição fixa X no chão
    float inventarioY; // Posição fixa Y no chão
    int carga;
    int slotAtual;     // -1 = está no inventário, senão é o índice do slot da contralança
    bool disponivel;   // true = este bloco faz parte do inventário da fase atual
} Pesos;

typedef struct Coordenadas {
    int pesoOcupante;
    float comecoX;
    float comecoY;
    float fimX;
    float fimY;
    bool ocupado;
} Coordenadas;

// Variáveis globais de estado e física
TelaJogo telaAtual = TELA_MENU;

float anguloGrua = 0.0f;            // ângulo da grua em graus
float anguloAlvo = 0.0f;            // ângulo para onde a grua tomba (esquerda negativo, direita positivo)
float velocidadeAngularGrua = 0.0f; // graus por frame
int equilibrio = 0;

// Estado atual da rodada (ver enum EstadoFase)
EstadoFase estadoFase = FASE_MONTANDO;
int quadroElevador = 0;          // quadro atual do spritesheet do elevador (0 a 14)
int contadorTicksElevador = 0;   // conta os ticks até trocar de quadro
int contadorTicksParado = 0;     // conta os ticks com a carga parada lá em cima
int contadorTicksAmeaca = 0;     // conta os ticks da montagem (usado no balanço da grua)
int ticksProximoRangido = 120;   // ticks até o próximo rangido da montagem

// Verificação depois do Confirmar (tremor ou equilíbrio)
#define TICKS_TREMOR 90               // 1,5 s tremendo antes de cair
float inclinacaoBase = 0.0f;          // inclinação "média" enquanto a grua treme
float amplitudeTremor = 0.0f;         // força máxima do tremor (em graus)
int direcaoQueda = 0;                 // +1 cai para a direita, -1 para a esquerda, 0 equilíbrio
int contadorTicksVerificacao = 0;     // ticks desde o Confirmar
bool jaBateuNoChao = false;            // true depois do 1º toque da grua no chão (para tocar a batida uma vez só)

double inicioFase = 0.0;         // momento em que a fase começou (al_get_time, em segundos)
double tempoRestante = 0.0;      // segundos que faltam para o tempo acabar
double tempoGasto = 0.0;         // Δt: do início da fase até o Confirmar (RN01)
bool cronometroAtivo = false;    // true enquanto o tempo está correndo
bool tempoEsgotado = false;      // true quando o tempo chegou a zero

double pontuacaoFase = 0.0;        // pontos ganhos na fase atual (RF09)
double pontuacaoTotal = 0.0;       // soma das fases concluídas na partida (RF09)
double ultimaPontuacaoFinal = 0.0; // guarda a pontuação ao fechar as 5 fases
double recorde = 0.0;              // maior pontuação total registrada em arquivo (RF11)
char caminhoRecorde[512] = "recorde.txt"; // trocado no main pela pasta de dados do usuário

// Guarda os últimos valores e a expressão completa para escrever na tela após confirmar (RF05)
double ultimoTorqueEsq = 0.0;
double ultimoTorqueDir = 0.0;
double ultimoSigmaM = 0.0;
char expressaoTorqueEsq[128] = "";

// Dados das 5 fases (projetadas para 13 posições)
Fases fases[5] = {
    { 1, 10, 4,{ 5, 10 },           2,  45.0f }, // M = 40
    { 1, 20, 6,{ 5, 10 },           2,  60.0f }, // M = 120
    { 2, 20, 8,{ 3, 5, 10 },        3,  75.0f }, // M = 160
    { 3, 30, 7,{2, 5, 10 },         3,  90.0f }, // M = 210
    { 3, 30, 8,{ 1, 2, 3, 5, 10},   5, 120.0f }  // M = 240
};

int faseAtual = 0; // índice da fase em jogo (0 = primeira fase)

// ==================== SONS ====================
// Efeitos curtos ficam inteiros na memória (ALLEGRO_SAMPLE, poucos KB cada).
// A música é tocada aos pedaços (ALLEGRO_AUDIO_STREAM) para não ocupar memória.
typedef struct Som {
    ALLEGRO_SAMPLE* sample;   // arquivo carregado (NULL se não existir: o jogo segue sem esse som)
    ALLEGRO_SAMPLE_ID id;     // "etiqueta" do som tocando, usada para parar
    bool tocando;
    bool repetir;             // true = toca em loop até mandar parar
    float volume;             // de 0.0 a 1.0
} Som;

Som somEquilibrando, somTremor, somQueda, somImpacto, somElevador, somVitoria, somDerrota;
Som somTique, somTaque;           // relógio do cronômetro
int ultimoMeioSegundoRelogio = -1; // último "meio segundo" em que o relógio tocou
bool vezDoTique = true;            // alterna tique e taque
Som somRangidos[3];               // 3 variações de rangido para a montagem (sorteadas)
// Música em 3 camadas com o mesmo tamanho e andamento, tocando juntas e sincronizadas.
// O jogo só muda o volume de cada uma: 0 = base (sempre), 1 = tensão, 2 = urgência.
#define TOTAL_CAMADAS 3
ALLEGRO_AUDIO_STREAM* camadasMusica[TOTAL_CAMADAS] = { NULL, NULL, NULL };
float volumeCamada[TOTAL_CAMADAS] = { 1.0f, 0.0f, 0.0f }; // muda aos poucos, sem pulos
float reforcoCamada[TOTAL_CAMADAS] = { 1.0f, 1.4f, 1.6f }; // camadas de ação ficam na frente (medido: não distorce)
float velocidadeMusica = 1.0f;                             // acelera um pouco quando o tempo está acabando
float volumeRodada = 1.0f;        // 1 = tocando; vai a 0 quando a rodada acaba (para pausar sem corte seco)
bool musicaPausada = false;
bool musicaMutada = false;
int nivelVolumeMusica = 5;        // de 0 a 10 (mostrado como 0% a 100%)
int nivelVolumeEfeitos = 10;      // de 0 a 10 (100% = volume original de cada efeito)

// Garante que um nível de volume fique entre 0 e 10
int limitar_nivel(int nivel) {
    if (nivel < 0) {
        return 0;
    }
    if (nivel > 10) {
        return 10;
    }
    return nivel;
}

// Volume final de um efeito: o volume dele multiplicado pelo ajuste da tela de configurações
float volume_do_efeito(Som* som) {
    return som->volume * (nivelVolumeEfeitos / 10.0f);
}

// Aplica em cada camada: volume escolhido na configuração x volume atual da camada
void aplicar_volume_musica() {
    float volumeGeral = nivelVolumeMusica * 0.10f; // 50% = 0.5
    if (musicaMutada) {
        volumeGeral = 0.0f;
    }
    for (int i = 0; i < TOTAL_CAMADAS; i++) {
        if (camadasMusica[i]) {
            al_set_audio_stream_gain(camadasMusica[i], volumeGeral * volumeCamada[i] * reforcoCamada[i] * volumeRodada);
        }
    }
}

// Mantém um valor entre 0 e 1
float limitar_0_1(float valor) {
    if (valor < 0.0f) {
        return 0.0f;
    }
    if (valor > 1.0f) {
        return 1.0f;
    }
    return valor;
}

// Liga ou pausa as 3 camadas juntas (ao voltar, começam do início para continuarem sincronizadas)
void tocar_ou_pausar_camadas(bool tocar) {
    for (int i = 0; i < TOTAL_CAMADAS; i++) {
        if (camadasMusica[i]) {
            if (tocar) {
                al_seek_audio_stream_secs(camadasMusica[i], 0.0);
            }
            al_set_audio_stream_playing(camadasMusica[i], tocar);
        }
    }
    musicaPausada = !tocar;
}

// Chamada a cada frame: a música fica mais tensa conforme o tempo da fase acaba
// e pausa quando a rodada termina (Confirmar ou tempo esgotado)
void atualizar_musica() {
    // 1) Pausa: durante as animações do resultado e na tela de resultado a música fica em silêncio
    bool rodadaAcabou = (telaAtual == TELA_JOGO && estadoFase != FASE_MONTANDO);
    if (rodadaAcabou) {
        volumeRodada += (0.0f - volumeRodada) * 0.15f;   // some em ~0,3 s
        if (!musicaPausada && volumeRodada < 0.01f) {
            volumeRodada = 0.0f;
            tocar_ou_pausar_camadas(false);
        }
    }
    else {
        if (musicaPausada) {
            tocar_ou_pausar_camadas(true);                // nova rodada: recomeça do início
        }
        volumeRodada += (1.0f - volumeRodada) * 0.05f;   // volta em ~1 s
    }

    // 2) Tensão: 0 = calma, 1 = tempo quase zerando
    float tensao = 0.0f;
    if (telaAtual == TELA_JOGO && cronometroAtivo) {
        float proporcao = (float)(tempoRestante / fases[faseAtual].tempoLimite); // 1 = início, 0 = acabou
        if (proporcao < 0.6f) {
            tensao = (0.6f - proporcao) / 0.5f;          // começa com 60% do tempo, chega a 1 com 10%
        }
    }

    float alvo[TOTAL_CAMADAS];
    alvo[1] = limitar_0_1(tensao * 2.0f);            // tensão: entra entre 60% e 35% do tempo
    alvo[2] = limitar_0_1((tensao - 0.5f) * 2.0f);   // urgência: entra entre 35% e 10% do tempo
    alvo[0] = 1.0f - 0.45f * alvo[2];                // base: abaixa quando a urgência entra (ação na frente)

    // Chega no alvo aos poucos (2% por frame), para não dar pulos de volume
    for (int i = 0; i < TOTAL_CAMADAS; i++) {
        volumeCamada[i] += (alvo[i] - volumeCamada[i]) * 0.02f;
    }
    float alvoVelocidade = 1.0f + 0.12f * alvo[2];   // até 12% mais rápida no fim
    velocidadeMusica += (alvoVelocidade - velocidadeMusica) * 0.02f;

    for (int i = 0; i < TOTAL_CAMADAS; i++) {
        if (camadasMusica[i]) {
            al_set_audio_stream_speed(camadasMusica[i], velocidadeMusica); // mesma velocidade: continuam juntas
        }
    }
    aplicar_volume_musica();
}

// passo: -1 abaixa, +1 aumenta (10% por vez)
void mudar_volume_musica(int passo) {
    nivelVolumeMusica = limitar_nivel(nivelVolumeMusica + passo);
    aplicar_volume_musica();
}

void carregar_som(Som* som, const char* caminho, float volume, bool repetir) {
    som->sample = al_load_sample(caminho);
    som->tocando = false;
    som->repetir = repetir;
    som->volume = volume;
    if (!som->sample) {
        printf("Aviso: som nao encontrado (%s), o jogo segue sem ele.\n", caminho);
    }
}

void tocar_som_uma_vez(Som* som) {
    if (som->sample) {
        al_play_sample(som->sample, volume_do_efeito(som), 0.0f, 1.0f, ALLEGRO_PLAYMODE_ONCE, NULL);
    }
}

// Tique-taque do cronômetro: nos últimos 10 s toca a cada segundo;
// nos últimos 5 s toca a cada meio segundo e mais alto
void tocar_relogio(double tempo) {
    if (tempo > 10.0 || tempo <= 0.0) {
        return;
    }
    int meioSegundo = (int)(tempo * 2.0); // conta o tempo em "meios segundos"
    if (meioSegundo == ultimoMeioSegundoRelogio) {
        return;                           // ainda no mesmo meio segundo: já tocou
    }
    ultimoMeioSegundoRelogio = meioSegundo;

    bool segundoInteiro = (meioSegundo % 2 == 0);
    bool finalApertado = (tempo <= 5.0);
    if (!segundoInteiro && !finalApertado) {
        return;                           // antes dos 5 s finais, só nos segundos inteiros
    }

    Som* som = vezDoTique ? &somTique : &somTaque;
    vezDoTique = !vezDoTique;
    if (som->sample) {
        float volume = volume_do_efeito(som) * (finalApertado ? 1.0f : 0.8f);
        al_play_sample(som->sample, volume, 0.0f, 1.0f, ALLEGRO_PLAYMODE_ONCE, NULL);
    }
}

// Liga o som quando a animação começa e desliga quando ela termina
void liga_desliga_som(Som* som, bool deveTocar) {
    if (!som->sample) {
        return;
    }
    if (deveTocar && !som->tocando) {
        ALLEGRO_PLAYMODE modo = som->repetir ? ALLEGRO_PLAYMODE_LOOP : ALLEGRO_PLAYMODE_ONCE;
        if (al_play_sample(som->sample, volume_do_efeito(som), 0.0f, 1.0f, modo, &som->id)) {
            som->tocando = true;
        }
    }
    else if (!deveTocar && som->tocando) {
        al_stop_sample(&som->id);
        som->tocando = false;
    }
}

// Toca uma das 3 variações de rangido, com volume e velocidade sorteados (nunca soa igual)
void tocar_rangido_aleatorio() {
    Som* rangido = &somRangidos[rand() % 3];
    if (!rangido->sample) {
        return;
    }
    float variacaoVolume = 0.6f + (rand() % 41) / 100.0f;      // de 60% a 100%
    float variacaoVelocidade = 0.9f + (rand() % 21) / 100.0f;  // de 0,9x a 1,1x (mais grave ou mais agudo)
    if (al_play_sample(rangido->sample, volume_do_efeito(rangido) * variacaoVolume, 0.0f,
        variacaoVelocidade, ALLEGRO_PLAYMODE_ONCE, &rangido->id)) {
        rangido->tocando = true;
    }
}

// Chamada a cada frame: cada som de animação toca enquanto a sua animação estiver acontecendo
void atualizar_sons() {
    bool emJogo = (telaAtual == TELA_JOGO);
    bool elevadorSubindo = (estadoFase == FASE_VERIFICANDO || estadoFase == FASE_EQUILIBRANDO) && quadroElevador < 14;

    // Rangidos da montagem são curtos; se a montagem acabar no meio de um, ele para
    if (!(emJogo && estadoFase == FASE_MONTANDO)) {
        for (int k = 0; k < 3; k++) {
            liga_desliga_som(&somRangidos[k], false);
        }
    }
    liga_desliga_som(&somEquilibrando, emJogo && estadoFase == FASE_VERIFICANDO && direcaoQueda == 0);
    liga_desliga_som(&somTremor,       emJogo && estadoFase == FASE_VERIFICANDO && direcaoQueda != 0);
    liga_desliga_som(&somQueda,        emJogo && estadoFase == FASE_TOMBANDO && !jaBateuNoChao); // para quando bate no chão
    liga_desliga_som(&somElevador,     emJogo && elevadorSubindo);
}

// Função auxiliar para verificar clique do mouse dentro de um retângulo
bool ponto_no_retangulo(float px, float py, float x1, float y1, float x2, float y2) {
    return (px >= x1 && px <= x2 && py >= y1 && py <= y2);
}

// Gira o ponto (x, y) em volta da base da grua.
// O resultado volta pelos ponteiros xGirado e yGirado.
void girar_ponto(float x, float y, float anguloGraus, float* xGirado, float* yGirado) {
    float rad = anguloGraus * ALLEGRO_PI / 180.0f;
    float dx = x - PIVO_GRUA_X; // distância até a base
    float dy = y - PIVO_GRUA_Y;

    *xGirado = PIVO_GRUA_X + dx * cosf(rad) - dy * sinf(rad);
    *yGirado = PIVO_GRUA_Y + dx * sinf(rad) + dy * cosf(rad);
}

// Desenha um pedaço de sprite preso na grua (mesmos parâmetros do al_draw_scaled_bitmap).
// Calcula para onde o centro do objeto vai quando a grua gira e desenha
// o objeto inclinado no mesmo ângulo da grua.
void desenhar_preso_na_grua(ALLEGRO_BITMAP* sprite, float origemX, float origemY, float origemW, float origemH,
    float x, float y, float w, float h, float anguloGraus) {
    float centroX = x + w / 2.0f;
    float centroY = y + h / 2.0f;
    float novoX, novoY;
    girar_ponto(centroX, centroY, anguloGraus, &novoX, &novoY);

    al_draw_tinted_scaled_rotated_bitmap_region(sprite, origemX, origemY, origemW, origemH,
        al_map_rgb(255, 255, 255),          // sem mudar a cor
        origemW / 2.0f, origemH / 2.0f,     // gira em volta do centro do sprite
        novoX, novoY,                       // nova posição do centro na tela
        w / origemW, h / origemH,           // escala
        anguloGraus * ALLEGRO_PI / 180.0f, 0);
}

// Desenha texto escalado usando a fonte nativa do Allegro sem precisar de arquivo .ttf externo
void desenhar_texto_escalado(ALLEGRO_FONT* fonte, ALLEGRO_COLOR cor, float x, float y, float escala, int flags, const char* texto) {
    ALLEGRO_TRANSFORM transform;
    al_identity_transform(&transform);
    al_scale_transform(&transform, escala, escala);
    al_use_transform(&transform);

    al_draw_text(fonte, cor, x / escala, y / escala, flags, texto);

    al_identity_transform(&transform);
    al_use_transform(&transform);
}

// Desenha um botão retangular com borda branca e texto centralizado
void desenhar_botao(ALLEGRO_FONT* fonte, float x1, float y1, float x2, float y2,
    ALLEGRO_COLOR cor, float escala, const char* texto) {
    al_draw_filled_rectangle(x1, y1, x2, y2, cor);
    al_draw_rectangle(x1, y1, x2, y2, al_map_rgb(255, 255, 255), 3);
    float alturaTexto = 8 * escala; // a fonte nativa tem 8 px de altura
    desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), (x1 + x2) / 2, (y1 + y2) / 2 - alturaTexto / 2,
        escala, ALLEGRO_ALIGN_CENTRE, texto);
}

// Uma linha de volume: nome à esquerda e [-] 50% [+] à direita
void desenhar_linha_volume(ALLEGRO_FONT* fonte, float y, const char* nome, int nivel) {
    ALLEGRO_COLOR vinho = al_map_rgb(114, 47, 55);
    desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 460, y + 22, 2.6f, ALLEGRO_ALIGN_LEFT, nome);

    char txtNivel[16];
    snprintf(txtNivel, sizeof(txtNivel), "%d%%", nivel * 10);
    desenhar_botao(fonte, 1060, y, 1140, y + 70, vinho, 3.5f, "-");
    desenhar_botao(fonte, 1150, y, 1350, y + 70, al_map_rgb(15, 20, 28), 3.0f, txtNivel);
    desenhar_botao(fonte, 1360, y, 1440, y + 70, vinho, 3.5f, "+");
}

// Tela de configurações de áudio (aberta pelo botão CONFIGURACOES do menu)
void desenhar_tela_configuracoes(ALLEGRO_FONT* fonte, ALLEGRO_BITMAP* cenario) {
    if (cenario) {
        al_draw_scaled_bitmap(cenario, 0, 0, 320, 180, 0, 0, 1920, 1080, 0); // pixel art ampliada 6x
    }
    al_draw_filled_rectangle(400, 180, 1520, 820, al_map_rgba(15, 20, 28, 235));
    al_draw_rectangle(400, 180, 1520, 820, al_map_rgb(255, 255, 255), 4);

    desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 220, 4.0f, ALLEGRO_ALIGN_CENTRE, "CONFIGURACOES DE AUDIO");

    // Linha 1: música ligada ou desligada
    desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 460, 322, 2.6f, ALLEGRO_ALIGN_LEFT, "MUSICA DE FUNDO");
    if (musicaMutada) {
        desenhar_botao(fonte, 1060, 300, 1440, 370, al_map_rgb(90, 90, 90), 2.8f, "DESLIGADA");
    }
    else {
        desenhar_botao(fonte, 1060, 300, 1440, 370, al_map_rgb(45, 160, 70), 2.8f, "LIGADA");
    }

    // Linhas 2 e 3: volumes
    desenhar_linha_volume(fonte, 410, "VOLUME DA MUSICA", nivelVolumeMusica);
    desenhar_linha_volume(fonte, 520, "VOLUME DOS EFEITOS", nivelVolumeEfeitos);

    desenhar_texto_escalado(fonte, al_map_rgb(180, 210, 240), 960, 620, 1.6f, ALLEGRO_ALIGN_CENTRE,
        "Atalhos durante o jogo: [M] liga/desliga a musica  |  [-] e [+] volume da musica");

    desenhar_botao(fonte, 760, 680, 1160, 760, al_map_rgb(114, 47, 55), 3.0f, "VOLTAR AO MENU");
}

void clicar_tela_configuracoes(float mx, float my) {
    if (ponto_no_retangulo(mx, my, 1060, 300, 1440, 370)) {        // liga/desliga música
        musicaMutada = !musicaMutada;
        aplicar_volume_musica();
    }
    else if (ponto_no_retangulo(mx, my, 1060, 410, 1140, 480)) {   // música -
        mudar_volume_musica(-1);
    }
    else if (ponto_no_retangulo(mx, my, 1360, 410, 1440, 480)) {   // música +
        mudar_volume_musica(1);
    }
    else if (ponto_no_retangulo(mx, my, 1060, 520, 1140, 590)) {   // efeitos -
        nivelVolumeEfeitos = limitar_nivel(nivelVolumeEfeitos - 1);
        tocar_som_uma_vez(&somImpacto); // exemplo para ouvir o novo volume
    }
    else if (ponto_no_retangulo(mx, my, 1360, 520, 1440, 590)) {   // efeitos +
        nivelVolumeEfeitos = limitar_nivel(nivelVolumeEfeitos + 1);
        tocar_som_uma_vez(&somImpacto);
    }
    else if (ponto_no_retangulo(mx, my, 760, 680, 1160, 760)) {    // voltar
        telaAtual = TELA_MENU;
    }
}

// Lê o recorde salvo em arquivo de texto (RF11)
double carregar_recorde(const char* caminhoArquivo) {
    FILE* arquivo = fopen(caminhoArquivo, "r");
    if (!arquivo) {
        return 0.0;
    }
    double valorLido = 0.0;
    if (fscanf(arquivo, "%lf", &valorLido) != 1) {
        valorLido = 0.0;
    }
    fclose(arquivo);
    return valorLido;
}

// Salva o novo recorde em arquivo de texto (RF11)
void salvar_recorde(const char* caminhoArquivo, double novoRecorde) {
    FILE* arquivo = fopen(caminhoArquivo, "w");
    if (!arquivo) {
        printf("Aviso: nao foi possivel salvar o recorde em %s\n", caminhoArquivo);
        return;
    }
    fprintf(arquivo, "%.2f\n", novoRecorde);
    fclose(arquivo);
}

int buscar_indice_carga(Pesos cargas[], int totalCargas, int valor) {
    for (int i = 0; i < totalCargas; i++) {
        if (cargas[i].carga == valor) {
            return i;
        }
    }
    return -1;
}

bool peso_esta_na_fase(Fases* fase, int valorPeso) {
    for (int i = 0; i < fase->qtdPesosInventario; i++) {
        if (fase->pesosInventario[i] == valorPeso) {
            return true;
        }
    }
    return false;
}

bool validar_fases(Pesos cargas[], int totalCargas) {
    bool tudoCerto = true;

    for (int i = 0; i < 5; i++) {
        if (fases[i].distanciaCarga < 1 || fases[i].distanciaCarga > 13) {
            printf("Fase %d: distancia da carga (%d) fora de 1 a 13.\n", i + 1, fases[i].distanciaCarga);
            tudoCerto = false;
        }
        if (buscar_indice_carga(cargas, totalCargas, fases[i].valorCarga) == -1) {
            printf("Fase %d: nao existe sprite para a carga %d.\n", i + 1, fases[i].valorCarga);
            tudoCerto = false;
        }
        if (fases[i].qtdPesosInventario < 1 || fases[i].qtdPesosInventario > 5) {
            printf("Fase %d: quantidade de pesos no inventario invalida (%d).\n", i + 1, fases[i].qtdPesosInventario);
            tudoCerto = false;
        }
    }

    return tudoCerto;
}

int calcular_torque(Coordenadas slots[], int totalSlots, int pesoCarga, int distanciaCarga) {
    double torqueContraLanca = 0.0;
    double torqueLanca = 0.0;

    expressaoTorqueEsq[0] = '\0';
    bool primeiroTermo = true;

    // Percorre os slots da contralança, soma o torque e monta a expressão (ex: 10x6 + 5x4 = 80)
    for (int i = 0; i < totalSlots; i++) {
        if (slots[i].ocupado) {
            int distancia = totalSlots - i; // Posição física de 1 a 13 a partir do mastro
            torqueContraLanca += (double)slots[i].pesoOcupante * distancia;

            char termo[32];
            if (!primeiroTermo) {
                strncat(expressaoTorqueEsq, " + ", sizeof(expressaoTorqueEsq) - strlen(expressaoTorqueEsq) - 1);
            }
            snprintf(termo, sizeof(termo), "%dx%d", slots[i].pesoOcupante, distancia);
            strncat(expressaoTorqueEsq, termo, sizeof(expressaoTorqueEsq) - strlen(expressaoTorqueEsq) - 1);
            primeiroTermo = false;
        }
    }

    if (primeiroTermo) {
        snprintf(expressaoTorqueEsq, sizeof(expressaoTorqueEsq), "0 (nenhum bloco)");
    }
    else {
        char resultadoFinal[32];
        snprintf(resultadoFinal, sizeof(resultadoFinal), " = %.0f", torqueContraLanca);
        strncat(expressaoTorqueEsq, resultadoFinal, sizeof(expressaoTorqueEsq) - strlen(expressaoTorqueEsq) - 1);
    }

    // Calcula o torque fixo da carga na lança
    torqueLanca = (double)pesoCarga * distanciaCarga;

    // Armazena para exibição na tela (HUD pós-confirmação)
    ultimoTorqueEsq = torqueContraLanca;
    ultimoTorqueDir = torqueLanca;
    ultimoSigmaM = torqueContraLanca - torqueLanca;

    printf("\n--- CALCULO DE TORQUE ---\n");
    printf("Torque Contralanca (Esquerda): %s\n", expressaoTorqueEsq);
    printf("Torque Lanca (Direita)      : %dx%d = %.2f\n", pesoCarga, distanciaCarga, torqueLanca);
    printf("Diferenca (Sigma M)         : %.2f\n", ultimoSigmaM);

    // Avalia o veredito mecânico (RN05)
    if (torqueContraLanca == torqueLanca) {
        printf("Resultado: EQUILIBRIO PERFEITO!\n");
        return 0;
    }
    else if (torqueContraLanca > torqueLanca) {
        printf("Resultado: TOMBA PARA A ESQUERDA!\n");
        return 1;
    }
    else {
        printf("Resultado: TOMBA PARA A DIREITA!\n");
        return -1;
    }
}

void carregar_fase(int indice, Pesos pesos[], int totalPesos, Coordenadas slots[], int totalSlots) {
    faseAtual = indice;

    anguloGrua = 0.0f;
    anguloAlvo = 0.0f;
    velocidadeAngularGrua = 0.0f;
    equilibrio = 0;

    estadoFase = FASE_MONTANDO;
    quadroElevador = 0;
    contadorTicksElevador = 0;
    contadorTicksParado = 0;
    contadorTicksAmeaca = 0;
    ticksProximoRangido = 90 + rand() % 120; // primeiro rangido entre 1,5 e 3,5 s
    ultimoMeioSegundoRelogio = -1;

    inicioFase = al_get_time();
    tempoRestante = fases[faseAtual].tempoLimite;
    tempoGasto = 0.0;
    pontuacaoFase = 0.0;
    cronometroAtivo = true;
    tempoEsgotado = false;

    ultimoTorqueEsq = 0.0;
    ultimoTorqueDir = (double)fases[faseAtual].valorCarga * fases[faseAtual].distanciaCarga;
    ultimoSigmaM = 0.0;
    expressaoTorqueEsq[0] = '\0';

    for (int i = 0; i < totalSlots; i++) {
        slots[i].ocupado = false;
        slots[i].pesoOcupante = 0;
    }

    int posicaoNoInventario = 0;

    for (int i = 0; i < totalPesos; i++) {
        pesos[i].disponivel = peso_esta_na_fase(&fases[faseAtual], pesos[i].carga);

        pesos[i].inventarioX = 100.0f + (posicaoNoInventario * 110.0f);
        pesos[i].inventarioY = 900.0f;
        if (pesos[i].disponivel) {
            posicaoNoInventario++;
        }

        pesos[i].destinoX = pesos[i].inventarioX;
        pesos[i].destinoY = pesos[i].inventarioY;
        pesos[i].slotAtual = -1;
    }

    printf("\n=== FASE %d === Carga %d na distancia %d (M = %d) | Tempo: %.0f s\n",
        faseAtual + 1,
        fases[faseAtual].valorCarga,
        fases[faseAtual].distanciaCarga,
        fases[faseAtual].valorCarga * fases[faseAtual].distanciaCarga,
        fases[faseAtual].tempoLimite);
}

// Começa a verificação depois do Confirmar (ou do tempo esgotado):
// o elevador começa a subir e a grua treme ou se equilibra.
// direcao: +1 = vai cair para a direita, -1 = para a esquerda, 0 = está em equilíbrio
void iniciar_verificacao(int direcao) {
    direcaoQueda = direcao;

    // Quanto maior o erro (Sigma M) em relação ao torque da lança, mais forte o tremor
    float erro = fabsf((float)ultimoSigmaM) / (float)ultimoTorqueDir; // 0.1 = errou 10%
    if (erro > 1.0f) {
        erro = 1.0f;
    }
    amplitudeTremor = 1.0f + 2.0f * erro; // de 1 grau (erro pequeno) até 3 graus (erro grande)

    inclinacaoBase = anguloGrua; // começa da inclinação da ameaça
    velocidadeAngularGrua = 0.0f;
    contadorTicksVerificacao = 0;
    jaBateuNoChao = false;

    quadroElevador = 0;
    contadorTicksElevador = 0;
    contadorTicksParado = 0;

    estadoFase = FASE_VERIFICANDO;
}

// Ação unificada do botão Confirmar / Refazer (chamada pelo Mouse ou pela tecla Espaço)
void acionar_confirmar_ou_reset(Pesos peso[], Coordenadas slotsContraLanca[], int* indice_arrastado) {
    if (estadoFase == FASE_MONTANDO && *indice_arrastado == -1 && cronometroAtivo) {
        // Para o cronômetro e guarda o Δt (RN01)
        cronometroAtivo = false;
        tempoGasto = al_get_time() - inicioFase;

        equilibrio = calcular_torque(slotsContraLanca, TOTAL_SLOTS,
            fases[faseAtual].valorCarga, fases[faseAtual].distanciaCarga);

        // equilibrio: 1 = contralança mais pesada (cai para a esquerda, direção -1)
        //            -1 = lança mais pesada (cai para a direita, direção +1)
        //             0 = equilíbrio (direção 0)
        iniciar_verificacao(-equilibrio);

        if (equilibrio == 0) {
            // Equilíbrio perfeito: calcula pontuação (RF09, RN02, RN03)
            double dtCalculo = (tempoGasto < 1.0) ? 1.0 : tempoGasto;
            pontuacaoFase = 1000.0 * (1.0 / dtCalculo);
            pontuacaoTotal += pontuacaoFase;

            if (pontuacaoTotal > recorde) {
                recorde = pontuacaoTotal;
                salvar_recorde(caminhoRecorde, recorde);
            }
        }
    }
    else if (estadoFase == FASE_RESULTADO_DERROTA) {
        // REFAZER: só depois que a animação da queda terminou (RN04)
        *indice_arrastado = -1;
        carregar_fase(faseAtual, peso, 5, slotsContraLanca, TOTAL_SLOTS);
    }
}

int main() {
    // Nome usado pelo Allegro para criar a pasta de dados do jogo (em AppData)
    al_set_org_name("ProjetoMomentum");
    al_set_app_name("EquilibrioTorqueChallenge");

    if (!al_init()) {
        printf("Falha ao inicializar o Allegro.\n");
        return -1;
    }

    // O recorde fica na pasta de dados do usuário, porque a pasta onde o jogo é
    // instalado (Arquivos de Programas) não permite gravar arquivos
    ALLEGRO_PATH* pastaDados = al_get_standard_path(ALLEGRO_USER_DATA_PATH);
    if (pastaDados) {
        al_make_directory(al_path_cstr(pastaDados, ALLEGRO_NATIVE_PATH_SEP));
        al_set_path_filename(pastaDados, "recorde.txt");
        snprintf(caminhoRecorde, sizeof(caminhoRecorde), "%s", al_path_cstr(pastaDados, ALLEGRO_NATIVE_PATH_SEP));
        al_destroy_path(pastaDados);
    }

    if (!al_init_primitives_addon()) {
        printf("Falha ao inicializar elementos primitivos.\n");
        return -1;
    }

    if (!al_init_image_addon()) {
        printf("Falha ao inicializar as imagens.\n");
        return -1;
    }

    al_init_font_addon();

    if (!al_install_mouse()) {
        printf("Falha ao inicializar o mouse.\n");
        return -1;
    }

    if (!al_install_keyboard()) {
        printf("Falha ao inicializar o teclado.\n");
        return -1;
    }

    ALLEGRO_TIMER* timer = al_create_timer(1.0 / 60.0);
    if (!timer) {
        printf("Falha ao criar o temporizador.\n");
        return -1;
    }

    bool estaTelaCheia = false;
    al_set_new_display_flags(ALLEGRO_WINDOWED);

    ALLEGRO_DISPLAY* display = al_create_display(1920, 1080);
    if (!display) {
        printf("Falha ao criar a janela.\n");
        al_destroy_timer(timer);
        return -1;
    }

    // O jogo já abre em tela cheia (o F11 alterna entre tela cheia e janela)
    al_toggle_display_flag(display, ALLEGRO_FULLSCREEN_WINDOW, true);
    estaTelaCheia = true;

    al_set_window_title(display, "Equilíbrio: Torque Challenge");

    // Ícone na janela e na barra de tarefas (o ícone do .exe vem do recursos.rc)
    ALLEGRO_BITMAP* icone = al_load_bitmap("assets/icone.png");
    if (icone != NULL) {
        al_set_display_icon(display, icone);
    }

    ALLEGRO_FONT* fonte = al_create_builtin_font();
    if (!fonte) {
        printf("Falha ao criar a fonte nativa.\n");
        al_destroy_display(display);
        al_destroy_timer(timer);
        return -1;
    }

    Coordenadas slotsContraLanca[13];
    slotsContraLanca[0].comecoX = 465; slotsContraLanca[0].fimX = 490;
    slotsContraLanca[1].comecoX = 495; slotsContraLanca[1].fimX = 520;
    slotsContraLanca[2].comecoX = 525; slotsContraLanca[2].fimX = 550;
    slotsContraLanca[3].comecoX = 555; slotsContraLanca[3].fimX = 580;
    slotsContraLanca[4].comecoX = 585; slotsContraLanca[4].fimX = 610;
    slotsContraLanca[5].comecoX = 615; slotsContraLanca[5].fimX = 640;
    slotsContraLanca[6].comecoX = 645; slotsContraLanca[6].fimX = 670;
    slotsContraLanca[7].comecoX = 675; slotsContraLanca[7].fimX = 700;
    slotsContraLanca[8].comecoX = 705; slotsContraLanca[8].fimX = 730;
    slotsContraLanca[9].comecoX = 735; slotsContraLanca[9].fimX = 760;
    slotsContraLanca[10].comecoX = 765; slotsContraLanca[10].fimX = 790;
    slotsContraLanca[11].comecoX = 795; slotsContraLanca[11].fimX = 820;
    slotsContraLanca[12].comecoX = 825; slotsContraLanca[12].fimX = 850;

    for (int i = 0; i < 13; i++) {
        slotsContraLanca[i].comecoY = 352.5f;
        slotsContraLanca[i].fimY = 398.5f;
        slotsContraLanca[i].ocupado = false;
        slotsContraLanca[i].pesoOcupante = 0;
    }

    Coordenadas slotsLanca[13];
    slotsLanca[0].comecoX = 692;
    slotsLanca[1].comecoX = 722;
    slotsLanca[2].comecoX = 752;
    slotsLanca[3].comecoX = 782;
    slotsLanca[4].comecoX = 812;
    slotsLanca[5].comecoX = 842;
    slotsLanca[6].comecoX = 872;
    slotsLanca[7].comecoX = 902;
    slotsLanca[8].comecoX = 932;
    slotsLanca[9].comecoX = 962;
    slotsLanca[10].comecoX = 992;
    slotsLanca[11].comecoX = 1022;
    slotsLanca[12].comecoX = 1052;

    for (int i = 0; i < 13; i++) {
        slotsLanca[i].comecoY = 371;
    }

    Coordenadas slotsCarga[13];
    slotsCarga[0].comecoX = 952;
    slotsCarga[1].comecoX = 982;
    slotsCarga[2].comecoX = 1012;
    slotsCarga[3].comecoX = 1042;
    slotsCarga[4].comecoX = 1072;
    slotsCarga[5].comecoX = 1102;
    slotsCarga[6].comecoX = 1132;
    slotsCarga[7].comecoX = 1162;
    slotsCarga[8].comecoX = 1192;
    slotsCarga[9].comecoX = 1222;
    slotsCarga[10].comecoX = 1252;
    slotsCarga[11].comecoX = 1282;
    slotsCarga[12].comecoX = 1312;

    for (int i = 0; i < 13; i++) {
        slotsCarga[i].comecoY = 868;
    }

    ALLEGRO_BITMAP* cenario = al_load_bitmap("assets/cenario/cenario_temp.png");
    ALLEGRO_BITMAP* cenariomenu = al_load_bitmap("assets/cenario/cenario_menu.png");
    ALLEGRO_BITMAP* grua = al_load_bitmap("assets/sprites/grua_sem_elevador.png");
    ALLEGRO_BITMAP* elevador = al_load_bitmap("assets/sprites/elevador_grua_spritesheet.png");

    Pesos peso[5];
    peso[0].sprite = al_load_bitmap("assets/sprites/peso_grua_1.png");  peso[0].carga = 1;
    peso[1].sprite = al_load_bitmap("assets/sprites/peso_grua_2.png");  peso[1].carga = 2;
    peso[2].sprite = al_load_bitmap("assets/sprites/peso_grua_3.png");  peso[2].carga = 3;
    peso[3].sprite = al_load_bitmap("assets/sprites/peso_grua_5.png");  peso[3].carga = 5;
    peso[4].sprite = al_load_bitmap("assets/sprites/peso_grua_10.png"); peso[4].carga = 10;

    for (int i = 0; i < 5; i++) {
        peso[i].origemX = 0;
        peso[i].origemY = 0;
        peso[i].origemW = 32;
        peso[i].origemH = 32;
        peso[i].destinoW = 80;
        peso[i].destinoH = 80;
    }

    Pesos carga[4];
    carga[0].sprite = al_load_bitmap("assets/sprites/carga5.png");  carga[0].carga = 5;
    carga[1].sprite = al_load_bitmap("assets/sprites/carga10.png"); carga[1].carga = 10;
    carga[2].sprite = al_load_bitmap("assets/sprites/carga20.png"); carga[2].carga = 20;
    carga[3].sprite = al_load_bitmap("assets/sprites/carga30.png"); carga[3].carga = 30;

    for (int i = 0; i < 4; i++) {
        carga[i].origemX = 0;
        carga[i].origemY = 0;
        carga[i].origemW = 32;
        carga[i].origemH = 32;
        carga[i].destinoW = 80;
        carga[i].destinoH = 80;
    }

    if (!validar_fases(carga, 4)) {
        printf("Dados das fases invalidos.\n");
        al_destroy_font(fonte);
        al_destroy_display(display);
        al_destroy_timer(timer);
        return -1;
    }

    recorde = carregar_recorde(caminhoRecorde);

    ALLEGRO_EVENT_QUEUE* fila_eventos = al_create_event_queue();
    if (!fila_eventos) {
        al_destroy_font(fonte);
        al_destroy_display(display);
        al_destroy_timer(timer);
        return -1;
    }

    al_register_event_source(fila_eventos, al_get_display_event_source(display));
    al_register_event_source(fila_eventos, al_get_timer_event_source(timer));
    al_register_event_source(fila_eventos, al_get_keyboard_event_source());
    al_register_event_source(fila_eventos, al_get_mouse_event_source());

    bool rodando = true;
    bool redesenhar = true;
    int indice_arrastado = -1;

    srand((unsigned int)time(NULL)); // sorteio diferente a cada vez que o jogo abre (tremor)

    // Áudio: efeitos curtos na memória e música tocada aos pedaços (stream)
    if (al_install_audio() && al_init_acodec_addon() && al_reserve_samples(16)) {
        carregar_som(&somRangidos[0],  "assets/sons/rangido1.wav",     0.20f, false);
        carregar_som(&somRangidos[1],  "assets/sons/rangido2.wav",     0.20f, false);
        carregar_som(&somRangidos[2],  "assets/sons/rangido3.wav",     0.20f, false);
        carregar_som(&somEquilibrando, "assets/sons/equilibrando.wav", 0.25f, false); // rangido que some junto com o balanço
        carregar_som(&somTremor,       "assets/sons/tremor.wav",       0.70f, false); // 1,5 s, o mesmo tempo do tremor
        carregar_som(&somQueda,        "assets/sons/queda.wav",        0.80f, false);
        carregar_som(&somImpacto,      "assets/sons/impacto.wav",      1.00f, false);
        carregar_som(&somElevador,     "assets/sons/elevador.wav",     0.22f, false); // 2 s, o tempo da subida
        carregar_som(&somVitoria,      "assets/sons/vitoria.wav",      0.70f, false);
        carregar_som(&somDerrota,      "assets/sons/derrota.wav",      0.70f, false);
        carregar_som(&somTique,        "assets/sons/tique.wav",        0.90f, false);
        carregar_som(&somTaque,        "assets/sons/taque.wav",        0.90f, false);

        // Música: as 3 camadas são carregadas pausadas e liberadas juntas, para começarem no mesmo instante
        const char* arquivosCamadas[TOTAL_CAMADAS] = {
            "assets/sons/musica_base.wav", "assets/sons/musica_tensao.wav", "assets/sons/musica_urgencia.wav" };
        for (int i = 0; i < TOTAL_CAMADAS; i++) {
            camadasMusica[i] = al_load_audio_stream(arquivosCamadas[i], 4, 2048); // 4 pedaços pequenos na memória
            if (camadasMusica[i]) {
                al_set_audio_stream_playmode(camadasMusica[i], ALLEGRO_PLAYMODE_LOOP);
                al_set_audio_stream_playing(camadasMusica[i], false);
                al_attach_audio_stream_to_mixer(camadasMusica[i], al_get_default_mixer());
            }
            else {
                printf("Aviso: camada de musica nao encontrada (%s).\n", arquivosCamadas[i]);
            }
        }
        aplicar_volume_musica();
        for (int i = 0; i < TOTAL_CAMADAS; i++) {
            if (camadasMusica[i]) {
                al_set_audio_stream_playing(camadasMusica[i], true);
            }
        }
    }
    else {
        printf("Aviso: nao foi possivel iniciar o audio, o jogo segue sem som.\n");
    }

    al_start_timer(timer);

    while (rodando) {
        ALLEGRO_EVENT evento;
        al_wait_for_event(fila_eventos, &evento);

        if (evento.type == ALLEGRO_EVENT_DISPLAY_CLOSE) {
            rodando = false;
        }
        else if (evento.type == ALLEGRO_EVENT_KEY_DOWN) {
            if (estaTelaCheia && evento.keyboard.keycode == ALLEGRO_KEY_F11) {
                al_toggle_display_flag(display, ALLEGRO_FULLSCREEN_WINDOW, false);
                al_toggle_display_flag(display, ALLEGRO_WINDOWED, true);
                estaTelaCheia = false;
            }
            else if (!estaTelaCheia && evento.keyboard.keycode == ALLEGRO_KEY_F11) {
                al_toggle_display_flag(display, ALLEGRO_FULLSCREEN_WINDOW, true);
                al_toggle_display_flag(display, ALLEGRO_WINDOWED, false);
                estaTelaCheia = true;
            }
            // Música: M liga/desliga, - e + mudam o volume
            if (evento.keyboard.keycode == ALLEGRO_KEY_M) {
                musicaMutada = !musicaMutada;
                aplicar_volume_musica();
            }
            if (evento.keyboard.keycode == ALLEGRO_KEY_MINUS || evento.keyboard.keycode == ALLEGRO_KEY_PAD_MINUS) {
                mudar_volume_musica(-1);
            }
            if (evento.keyboard.keycode == ALLEGRO_KEY_EQUALS || evento.keyboard.keycode == ALLEGRO_KEY_PAD_PLUS) {
                mudar_volume_musica(1);
            }


            // ESC volta para o menu principal
            if (evento.keyboard.keycode == ALLEGRO_KEY_ESCAPE) {
                if (telaAtual != TELA_MENU) {
                    indice_arrastado = -1;
                    cronometroAtivo = false;
                    telaAtual = TELA_MENU;
                }
            }

            // Atalhos exclusivos durante o jogo
            if (telaAtual == TELA_JOGO) {
                if (evento.keyboard.keycode == ALLEGRO_KEY_R) {
                    pontuacaoTotal = 0.0;
                    indice_arrastado = -1;
                    carregar_fase(0, peso, 5, slotsContraLanca, TOTAL_SLOTS);
                }

                if (evento.keyboard.keycode == ALLEGRO_KEY_N) {
                    int proximaFase = (faseAtual + 1) % 5;
                    carregar_fase(proximaFase, peso, 5, slotsContraLanca, TOTAL_SLOTS);
                    indice_arrastado = -1;
                }

                if (evento.keyboard.keycode == ALLEGRO_KEY_SPACE) {
                    acionar_confirmar_ou_reset(peso, slotsContraLanca, &indice_arrastado);
                }
            }
        }
        else if (evento.type == ALLEGRO_EVENT_TIMER) {
            if (telaAtual == TELA_JOGO) {
                // Montagem: a contralança ainda está vazia, então a grua "ameaça"
                // tombar para o lado da lança (direita), balançando entre 1 e 2 graus
                if (estadoFase == FASE_MONTANDO) {
                    contadorTicksAmeaca++;
                    // De tempos em tempos, um rangido curto e discreto (sorteado)
                    ticksProximoRangido--;
                    if (ticksProximoRangido <= 0) {
                        tocar_rangido_aleatorio();
                        ticksProximoRangido = 150 + rand() % 180; // próximo entre 2,5 e 5,5 s
                    }
                    anguloGrua = 1.5f + 0.5f * sinf(contadorTicksAmeaca * 0.05f);
                }
                // Verificação com Sigma M = 0: uma "mola" puxa a grua de volta para 0 grau
                else if (estadoFase == FASE_VERIFICANDO && direcaoQueda == 0) {
                    contadorTicksVerificacao++;
                    velocidadeAngularGrua += -anguloGrua * 0.02f; // força que puxa a grua para 0 grau
                    velocidadeAngularGrua *= 0.96f;               // atrito: cada balanço é menor
                    anguloGrua += velocidadeAngularGrua;

                    if (fabsf(anguloGrua) < 0.05f && fabsf(velocidadeAngularGrua) < 0.01f) {
                        anguloGrua = 0.0f; // parou: equilibrada!
                        anguloAlvo = 0.0f;
                        velocidadeAngularGrua = 0.0f;
                        estadoFase = FASE_EQUILIBRANDO;
                    }
                }
                // Verificação com Sigma M != 0: treme cada vez mais forte e vai cedendo para o lado pesado
                else if (estadoFase == FASE_VERIFICANDO) {
                    contadorTicksVerificacao++;
                    inclinacaoBase += direcaoQueda * 0.03f; // vai cedendo aos poucos

                    float progresso = contadorTicksVerificacao / (float)TICKS_TREMOR; // vai de 0 até 1
                    float sorteio = (rand() % 201 - 100) / 100.0f;                    // número entre -1 e 1
                    anguloGrua = inclinacaoBase + sorteio * amplitudeTremor * progresso;

                    if (contadorTicksVerificacao >= TICKS_TREMOR) {
                        anguloGrua = inclinacaoBase;
                        anguloAlvo = direcaoQueda * ANGULO_QUEDA;
                        velocidadeAngularGrua = 0.0f;
                        estadoFase = FASE_TOMBANDO; // começa a queda
                    }
                }
                // Queda: quanto mais inclinada, mais rápido a grua cai
                else if (estadoFase == FASE_TOMBANDO) {
                    velocidadeAngularGrua += direcaoQueda * (0.02f + 0.004f * fabsf(anguloGrua));
                    anguloGrua += velocidadeAngularGrua;

                    if (fabsf(anguloGrua) >= ANGULO_QUEDA) { // bateu no chão
                        if (!jaBateuNoChao) {          // a batida forte só toca no 1º toque (o quique fica coberto por ela)
                            tocar_som_uma_vez(&somImpacto);
                            jaBateuNoChao = true;
                        }
                        anguloGrua = direcaoQueda * ANGULO_QUEDA;
                        velocidadeAngularGrua = -velocidadeAngularGrua * 0.3f; // quica com 30% da velocidade

                        if (fabsf(velocidadeAngularGrua) < 0.3f) { // quique fraco demais: para de vez
                            velocidadeAngularGrua = 0.0f;
                        }
                    }
                }

                // Cronômetro regressivo
                if (cronometroAtivo) {
                    tempoRestante = fases[faseAtual].tempoLimite - (al_get_time() - inicioFase);

                    // Relógio: tique-taque nos últimos 10 s (a cada meio segundo nos últimos 5 s)
                    tocar_relogio(tempoRestante);

                    if (tempoRestante <= 0.0) {
                        tempoRestante = 0.0;
                        cronometroAtivo = false;
                        tempoEsgotado = true;

                        if (indice_arrastado != -1) {
                            peso[indice_arrastado].destinoX = peso[indice_arrastado].inventarioX;
                            peso[indice_arrastado].destinoY = peso[indice_arrastado].inventarioY;
                            indice_arrastado = -1;
                        }

                        equilibrio = calcular_torque(slotsContraLanca, TOTAL_SLOTS,
                            fases[faseAtual].valorCarga, fases[faseAtual].distanciaCarga);

                        // Tempo esgotado: a grua sempre cai (para a direita se estiver em equilíbrio)
                        if (equilibrio == 1) {
                            iniciar_verificacao(-1);
                        }
                        else {
                            iniciar_verificacao(1);
                        }
                    }
                }

                // A grua parou no chão: a animação acabou, mostra a derrota e espera o REFAZER
                if (estadoFase == FASE_TOMBANDO && anguloGrua == anguloAlvo && velocidadeAngularGrua == 0.0f) {
                    estadoFase = FASE_RESULTADO_DERROTA;
                    tocar_som_uma_vez(&somDerrota);
                }

                // Elevador recolhe o cabo (já começa a subir durante a verificação)
                if (estadoFase == FASE_VERIFICANDO || estadoFase == FASE_EQUILIBRANDO) {
                    if (quadroElevador < 14) {
                        contadorTicksElevador++;
                        if (contadorTicksElevador >= 8) {
                            quadroElevador++;
                            contadorTicksElevador = 0;
                        }
                    }
                    else if (estadoFase == FASE_EQUILIBRANDO) {
                        // A carga chegou ao topo: a animação acabou, mostra a vitória
                        estadoFase = FASE_RESULTADO_VITORIA;
                        tocar_som_uma_vez(&somVitoria);
                        contadorTicksParado = 0;
                    }
                }

                // Mostra a vitória por 2,5 s (150 ticks) e avança de fase ou vai para a tela de vitória final
                if (estadoFase == FASE_RESULTADO_VITORIA) {
                    contadorTicksParado++;
                }
                if (estadoFase == FASE_RESULTADO_VITORIA && contadorTicksParado >= 150) {
                    int proximaFase = faseAtual + 1;
                    if (proximaFase >= 5) {
                        ultimaPontuacaoFinal = pontuacaoTotal;
                        pontuacaoTotal = 0.0;
                        indice_arrastado = -1;
                        telaAtual = TELA_VITORIA_FINAL;
                    }
                    else {
                        carregar_fase(proximaFase, peso, 5, slotsContraLanca, TOTAL_SLOTS);
                        indice_arrastado = -1;
                    }
                }
            }

            atualizar_sons();
            atualizar_musica();
            redesenhar = true;
        }
        else if (evento.type == ALLEGRO_EVENT_MOUSE_BUTTON_DOWN) {
            float mx = (float)evento.mouse.x;
            float my = (float)evento.mouse.y;

            if (telaAtual == TELA_MENU) {
                // Botão JOGAR (760, 420 a 1160, 500)
                if (ponto_no_retangulo(mx, my, 760, 420, 1160, 500)) {
                    pontuacaoTotal = 0.0;
                    indice_arrastado = -1;
                    carregar_fase(0, peso, 5, slotsContraLanca, TOTAL_SLOTS);
                    telaAtual = TELA_JOGO;
                }
                // Botão RECORDES (760, 530 a 1160, 610)
                else if (ponto_no_retangulo(mx, my, 760, 530, 1160, 610)) {
                    recorde = carregar_recorde(caminhoRecorde);
                    telaAtual = TELA_RECORDES;
                }
                // Botão CONFIGURACOES (760, 640 a 1160, 720)
                else if (ponto_no_retangulo(mx, my, 760, 640, 1160, 720)) {
                    telaAtual = TELA_CONFIGURACOES;
                }
                // Botão SAIR (760, 750 a 1160, 830)
                else if (ponto_no_retangulo(mx, my, 760, 750, 1160, 830)) {
                    rodando = false;
                }
            }
            else if (telaAtual == TELA_CONFIGURACOES) {
                clicar_tela_configuracoes(mx, my);
            }
            else if (telaAtual == TELA_RECORDES) {
                // Botão VOLTAR AO MENU (760, 650 a 1160, 730)
                if (ponto_no_retangulo(mx, my, 760, 650, 1160, 730)) {
                    telaAtual = TELA_MENU;
                }
            }
            else if (telaAtual == TELA_VITORIA_FINAL) {
                // Botão JOGAR NOVAMENTE (760, 540 a 1160, 620)
                if (ponto_no_retangulo(mx, my, 760, 540, 1160, 620)) {
                    pontuacaoTotal = 0.0;
                    carregar_fase(0, peso, 5, slotsContraLanca, TOTAL_SLOTS);
                    telaAtual = TELA_JOGO;
                }
                // Botão MENU INICIAL (760, 650 a 1160, 730)
                else if (ponto_no_retangulo(mx, my, 760, 650, 1160, 730)) {
                    telaAtual = TELA_MENU;
                }
            }
            else if (telaAtual == TELA_JOGO) {
                // Botão MENU no canto superior esquerdo (30, 30 a 210, 85)
                if (ponto_no_retangulo(mx, my, 30, 30, 210, 85)) {
                    indice_arrastado = -1;
                    cronometroAtivo = false;
                    telaAtual = TELA_MENU;
                }
                // Botão CONFIRMAR / REFAZER (1520, 890 a 1870, 970)
                else if (ponto_no_retangulo(mx, my, 1520, 890, 1870, 970)) {
                    acionar_confirmar_ou_reset(peso, slotsContraLanca, &indice_arrastado);
                }
                // Captura de blocos no inventário ou na contralança
                else if (indice_arrastado == -1 && estadoFase == FASE_MONTANDO && cronometroAtivo) {
                    // Pesos encaixados estão inclinados junto com a grua: para testar o clique
                    // neles, "desgira" o mouse (gira com o ângulo negativo)
                    float mxReto, myReto;
                    girar_ponto(mx, my, -anguloGrua, &mxReto, &myReto);

                    for (int i = 0; i < 5; i++) {
                        if (!peso[i].disponivel) {
                            continue;
                        }

                        float testeX = mx;
                        float testeY = my;
                        if (peso[i].slotAtual != -1) {
                            testeX = mxReto;
                            testeY = myReto;
                        }

                        if (ponto_no_retangulo(testeX, testeY,
                            peso[i].destinoX, peso[i].destinoY,
                            peso[i].destinoX + peso[i].destinoW, peso[i].destinoY + peso[i].destinoH)) {

                            indice_arrastado = i;

                            if (peso[i].slotAtual != -1) {
                                slotsContraLanca[peso[i].slotAtual].ocupado = false;
                                slotsContraLanca[peso[i].slotAtual].pesoOcupante = 0;
                                peso[i].slotAtual = -1;

                                // O peso sai da grua e passa a seguir o mouse (sem inclinação)
                                peso[i].destinoX = mx - (peso[i].destinoW / 2);
                                peso[i].destinoY = my - (peso[i].destinoH / 2);
                            }
                            break;
                        }
                    }
                }
            }
        }
        else if (evento.type == ALLEGRO_EVENT_MOUSE_AXES) {
            if (telaAtual == TELA_JOGO && indice_arrastado != -1) {
                peso[indice_arrastado].destinoX = evento.mouse.x - (peso[indice_arrastado].destinoW / 2);
                peso[indice_arrastado].destinoY = evento.mouse.y - (peso[indice_arrastado].destinoH / 2);
            }
        }
        else if (evento.type == ALLEGRO_EVENT_MOUSE_BUTTON_UP) {
            if (telaAtual == TELA_JOGO && indice_arrastado != -1) {
                bool foiPosicionado = false;

                // Os slots estão inclinados junto com a grua: "desgira" o mouse antes de testar
                float mxReto, myReto;
                girar_ponto((float)evento.mouse.x, (float)evento.mouse.y, -anguloGrua, &mxReto, &myReto);

                for (int i = 0; i < TOTAL_SLOTS; i++) {
                    if (ponto_no_retangulo(mxReto, myReto,
                        slotsContraLanca[i].comecoX, slotsContraLanca[i].comecoY,
                        slotsContraLanca[i].fimX, slotsContraLanca[i].fimY) &&
                        !slotsContraLanca[i].ocupado)
                    {
                        peso[indice_arrastado].destinoX = slotsContraLanca[i].comecoX - 25;
                        peso[indice_arrastado].destinoY = slotsContraLanca[i].comecoY - 10;
                        peso[indice_arrastado].slotAtual = i;
                        slotsContraLanca[i].ocupado = true;
                        slotsContraLanca[i].pesoOcupante = peso[indice_arrastado].carga;
                        foiPosicionado = true;
                        break;
                    }
                }

                if (!foiPosicionado) {
                    peso[indice_arrastado].destinoX = peso[indice_arrastado].inventarioX;
                    peso[indice_arrastado].destinoY = peso[indice_arrastado].inventarioY;
                }

                indice_arrastado = -1;
            }
        }

        // ==================== RENDERIZAÇÃO ====================
        if (redesenhar && al_is_event_queue_empty(fila_eventos)) {
            al_clear_to_color(al_map_rgb(20, 24, 30));

            if (telaAtual == TELA_MENU) {
                if (cenariomenu) {
                    al_draw_scaled_bitmap(cenariomenu, 0, 0, 320, 180, 0, 0, 1920, 1080, 0); // pixel art ampliada 6x
                }

                desenhar_texto_escalado(fonte, al_map_rgb(240, 190, 40), 960, 210, 4.5f, ALLEGRO_ALIGN_CENTRE, "EQUILIBRIO: TORQUE CHALLENGE");
                desenhar_texto_escalado(fonte, al_map_rgb(220, 220, 220), 960, 290, 2.5f, ALLEGRO_ALIGN_CENTRE, "Equilibre a grua da obra calculando o Momento de uma Forca");

                // Botão JOGAR
                al_draw_filled_rectangle(760, 420, 1160, 500, al_map_rgb(114, 47, 55));
                al_draw_rectangle(760, 420, 1160, 500, al_map_rgb(255, 255, 255), 3);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 448, 3.0f, ALLEGRO_ALIGN_CENTRE, "JOGAR");

                // Botão RECORDES
                al_draw_filled_rectangle(760, 530, 1160, 610, al_map_rgb(114, 47, 55));
                al_draw_rectangle(760, 530, 1160, 610, al_map_rgb(255, 255, 255), 3);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 558, 3.0f, ALLEGRO_ALIGN_CENTRE, "RECORDES");

                // Botão CONFIGURACOES
                al_draw_filled_rectangle(760, 640, 1160, 720, al_map_rgb(114, 47, 55));
                al_draw_rectangle(760, 640, 1160, 720, al_map_rgb(255, 255, 255), 3);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 668, 3.0f, ALLEGRO_ALIGN_CENTRE, "CONFIGURACOES");

                // Botão SAIR
                al_draw_filled_rectangle(760, 750, 1160, 830, al_map_rgb(114, 47, 55));
                al_draw_rectangle(760, 750, 1160, 830, al_map_rgb(255, 255, 255), 3);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 778, 3.0f, ALLEGRO_ALIGN_CENTRE, "SAIR");

                desenhar_texto_escalado(fonte, al_map_rgb(70, 90, 120), 960, 885, 2.0f, ALLEGRO_ALIGN_CENTRE, "Use o MOUSE para jogar  |  [F11] Tela Cheia");
            }
            else if (telaAtual == TELA_CONFIGURACOES) {
                desenhar_tela_configuracoes(fonte, cenario);
            }
            else if (telaAtual == TELA_RECORDES) {
                if (cenario) {
                    al_draw_scaled_bitmap(cenario, 0, 0, 320, 180, 0, 0, 1920, 1080, 0); // pixel art ampliada 6x
                }
                al_draw_filled_rectangle(400, 180, 1520, 820, al_map_rgba(15, 20, 28, 235));
                al_draw_rectangle(400, 180, 1520, 820, al_map_rgb(255, 255, 255), 4);

                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 240, 4.0f, ALLEGRO_ALIGN_CENTRE, "RECORDE DA OBRA");

                char textoRecorde[128];
                snprintf(textoRecorde, sizeof(textoRecorde), "MAIOR PONTUACAO TOTAL: %.2f pts", recorde);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 380, 3.5f, ALLEGRO_ALIGN_CENTRE, textoRecorde);

                desenhar_texto_escalado(fonte, al_map_rgb(180, 210, 240), 960, 480, 2.5f, ALLEGRO_ALIGN_CENTRE, "Regra de Pontuacao: Pontos = 1000 x (1 / Tempo Gasto)");
                desenhar_texto_escalado(fonte, al_map_rgb(180, 210, 240), 960, 530, 2.2f, ALLEGRO_ALIGN_CENTRE, "Quanto mais rapido equilibrar as 5 fases, maior a nota!");

                al_draw_filled_rectangle(760, 650, 1160, 730, al_map_rgb(114, 47, 55));
                al_draw_rectangle(760, 650, 1160, 730, al_map_rgb(255, 255, 255), 3);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 678, 3.0f, ALLEGRO_ALIGN_CENTRE, "VOLTAR AO MENU");
            }
            else if (telaAtual == TELA_VITORIA_FINAL) {
                if (cenario) {
                    al_draw_scaled_bitmap(cenario, 0, 0, 320, 180, 0, 0, 1920, 1080, 0); // pixel art ampliada 6x
                }
                al_draw_filled_rectangle(400, 180, 1520, 820, al_map_rgba(15, 25, 20, 235));
                al_draw_rectangle(400, 180, 1520, 820, al_map_rgb(60, 200, 90), 4);

                desenhar_texto_escalado(fonte, al_map_rgb(80, 230, 110), 960, 240, 4.0f, ALLEGRO_ALIGN_CENTRE, "OBRA CONCLUIDA COM SUCESSO!");
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 320, 2.5f, ALLEGRO_ALIGN_CENTRE, "Voce equilibrou todas as 5 fases do desafio de torque!");

                char bufFinal[128], bufRec[128];
                snprintf(bufFinal, sizeof(bufFinal), "Sua Pontuacao Final: %.2f pts", ultimaPontuacaoFinal);
                snprintf(bufRec, sizeof(bufRec), "Recorde Registrado : %.2f pts", recorde);
                desenhar_texto_escalado(fonte, al_map_rgb(80, 230, 110), 960, 400, 3.2f, ALLEGRO_ALIGN_CENTRE, bufFinal);
                desenhar_texto_escalado(fonte, al_map_rgb(200, 220, 255), 960, 460, 2.8f, ALLEGRO_ALIGN_CENTRE, bufRec);

                al_draw_filled_rectangle(760, 540, 1160, 620, al_map_rgb(45, 160, 70));
                al_draw_rectangle(760, 540, 1160, 620, al_map_rgb(255, 255, 255), 3);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 568, 2.6f, ALLEGRO_ALIGN_CENTRE, "JOGAR NOVAMENTE");

                al_draw_filled_rectangle(760, 650, 1160, 730, al_map_rgb(70, 90, 120));
                al_draw_rectangle(760, 650, 1160, 730, al_map_rgb(255, 255, 255), 3);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 678, 2.8f, ALLEGRO_ALIGN_CENTRE, "MENU INICIAL");
            }
            else if (telaAtual == TELA_JOGO) {
                al_draw_scaled_bitmap(cenario, 0, 0, 320, 180, 0, 0, 1920, 1080, 0); // pixel art ampliada 6x
                // ---------- Grua e tudo o que está preso nela (gira em volta da base) ----------
                al_draw_scaled_rotated_bitmap(grua, 260, 345, PIVO_GRUA_X, PIVO_GRUA_Y, 2.5f, 2.5f, anguloGrua * ALLEGRO_PI / 180.0f, 0);

                int indiceSlotCarga = fases[faseAtual].distanciaCarga - 1;
                int indiceSpriteCarga = buscar_indice_carga(carga, 4, fases[faseAtual].valorCarga);

                float subidaCarga = quadroElevador * 12.5f;

                // Elevador e carga ficam pendurados no cabo, então continuam sempre na vertical.
                // Só o ponto onde o cabo prende na lança gira junto com a grua.
                float elevadorX = slotsLanca[indiceSlotCarga].comecoX;
                float elevadorY = slotsLanca[indiceSlotCarga].comecoY;
                float cargaX = slotsCarga[indiceSlotCarga].comecoX;
                float cargaY = slotsCarga[indiceSlotCarga].comecoY - subidaCarga;

                // Ponto onde a barrinha do topo do cabo encaixa na lança
                // (no sprite de 250 px: x = 121,5 e y = 11; ampliado 2,5 vezes na tela)
                float caboX = elevadorX + ELEVADOR_TOPO_X * 2.5f;
                float caboY = elevadorY + ELEVADOR_TOPO_Y * 2.5f;
                float caboGiradoX, caboGiradoY;
                girar_ponto(caboX, caboY, anguloGrua, &caboGiradoX, &caboGiradoY);

                float deslocX = caboGiradoX - caboX; // quanto o ponto do cabo andou
                float deslocY = caboGiradoY - caboY;
                elevadorX += deslocX;
                elevadorY += deslocY;
                cargaX += deslocX;
                cargaY += deslocY;

                // A carga não pode afundar no chão. Se a lança desceu demais, a carga
                // fica apoiada no chão e o cabo fica mais curto: cortamos o topo do
                // sprite do elevador para a corda nunca passar por cima da lança.
                float yChao = slotsCarga[indiceSlotCarga].comecoY;
                float corteTopo = 0.0f; // quantos pixels (na tela) cortar do topo do elevador
                if (cargaY > yChao) {
                    corteTopo = cargaY - yChao;
                    cargaY = yChao;
                }

                // Primeira linha do sprite que aparece: a barrinha do topo (linha 11),
                // mais o pedaço de cabo que "sobrou" porque a carga apoiou no chão
                float linhaInicial = ELEVADOR_TOPO_Y + corteTopo / 2.5f; // o sprite está ampliado 2,5 vezes
                if (linhaInicial < 250.0f) {
                    al_draw_scaled_bitmap(elevador,
                        quadroElevador * ELEVADOR_QUADRO_LARGURA, linhaInicial, ELEVADOR_QUADRO_LARGURA, 250 - linhaInicial, // pedaço do quadro sem o topo
                        elevadorX + ELEVADOR_RECORTE_X * 2.5f, caboGiradoY,                              // sempre começa na lança
                        ELEVADOR_QUADRO_LARGURA * 2.5f, (250 - linhaInicial) * 2.5f, 0);
                }
                al_draw_scaled_bitmap(carga[indiceSpriteCarga].sprite, 0, 0, 250, 250, cargaX, cargaY, 625, 625, 0);

                // Pesos já encaixados na contralança
                for (int i = 0; i < 5; i++) {
                    if (peso[i].disponivel && peso[i].slotAtual != -1) {
                        desenhar_preso_na_grua(peso[i].sprite, peso[i].origemX, peso[i].origemY,
                            peso[i].origemW, peso[i].origemH,
                            peso[i].destinoX, peso[i].destinoY,
                            peso[i].destinoW, peso[i].destinoH, anguloGrua);
                    }
                }

                // Contorno e número de cada slot: os 4 cantos giram junto com a grua
                for (int i = 0; i < TOTAL_SLOTS; i++) {
                    float x1, y1, x2, y2, x3, y3, x4, y4;
                    girar_ponto(slotsContraLanca[i].comecoX, slotsContraLanca[i].comecoY, anguloGrua, &x1, &y1); // canto sup. esquerdo
                    girar_ponto(slotsContraLanca[i].fimX,    slotsContraLanca[i].comecoY, anguloGrua, &x2, &y2); // canto sup. direito
                    girar_ponto(slotsContraLanca[i].fimX,    slotsContraLanca[i].fimY,    anguloGrua, &x3, &y3); // canto inf. direito
                    girar_ponto(slotsContraLanca[i].comecoX, slotsContraLanca[i].fimY,    anguloGrua, &x4, &y4); // canto inf. esquerdo

                    ALLEGRO_COLOR corSlot = al_map_rgb(30, 30, 30);
                    al_draw_line(x1, y1, x2, y2, corSlot, 2);
                    al_draw_line(x2, y2, x3, y3, corSlot, 2);
                    al_draw_line(x3, y3, x4, y4, corSlot, 2);
                    al_draw_line(x4, y4, x1, y1, corSlot, 2);

                    int distSlot = TOTAL_SLOTS - i;
                    char txtDist[8];
                    snprintf(txtDist, sizeof(txtDist), "%d", distSlot);
                    float centroSlotX = (slotsContraLanca[i].comecoX + slotsContraLanca[i].fimX) / 2.0f;
                    float numeroX, numeroY;
                    girar_ponto(centroSlotX, slotsContraLanca[i].comecoY - 20, anguloGrua, &numeroX, &numeroY);
                    desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), numeroX, numeroY, 1.8f, ALLEGRO_ALIGN_CENTRE, txtDist);
                }

                // ---------- Pesos fora da grua (no inventário ou sendo arrastados): não giram ----------
                for (int i = 0; i < 5; i++) {
                    if (peso[i].disponivel && peso[i].slotAtual == -1) {
                        al_draw_scaled_bitmap(peso[i].sprite, peso[i].origemX, peso[i].origemY,
                            peso[i].origemW, peso[i].origemH,
                            peso[i].destinoX, peso[i].destinoY,
                            peso[i].destinoW, peso[i].destinoH, 0);
                    }
                }

                // ==================== HUD ====================
                al_draw_filled_rectangle(40, 30, 230, 85, al_map_rgba(114, 47, 55, 220));
                al_draw_rectangle(40, 30, 230, 85, al_map_rgb(255, 255, 255), 3);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 137, 48, 2.2f, ALLEGRO_ALIGN_CENTRE, "MENU [ESC]");

                char infoFase[128], infoCarga[128];

                al_draw_filled_rectangle(40, 105, 230, 145, al_map_rgba(15, 20, 28, 215));
                snprintf(infoFase, sizeof(infoFase), "FASE %d / 5", faseAtual + 1);

                al_draw_filled_rectangle(1500, 600, 1850, 850, al_map_rgb(114, 47, 55));
                al_draw_rectangle(1500, 600, 1850, 850, al_map_rgb(255, 255, 255), 3);

                al_draw_filled_rectangle(40, 155, 1230, 215, al_map_rgba(15, 20, 28, 215));
                snprintf(infoCarga, sizeof(infoCarga), "CARGA NA LANCA (Direita): Forca F = %d  |  Distancia d = %d", fases[faseAtual].valorCarga, fases[faseAtual].distanciaCarga);

                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 50, 118, 2.0f, ALLEGRO_ALIGN_LEFT, infoFase);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 50, 160, 2.2f, ALLEGRO_ALIGN_LEFT, infoCarga);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 1510, 610, 2.2f, ALLEGRO_ALIGN_LEFT, "FORMULA: M = F x d");
                desenhar_texto_escalado(fonte, al_map_rgb(180, 220, 250), 1510, 635, 1.1f, ALLEGRO_ALIGN_LEFT, "Equilibrio: Torque Esq = Torque Dir");
                desenhar_texto_escalado(fonte, al_map_rgb(180, 220, 250), 1510, 655, 1.1f, ALLEGRO_ALIGN_LEFT, "Equilibrio: Sigma M = 0");
                desenhar_texto_escalado(fonte, al_map_rgb(180, 220, 250), 50, 195, 2.0f, ALLEGRO_ALIGN_LEFT, "Arraste os contrapesos para as posicoes 1 a 13 da contralanca e confirme!");

                float proporcaoTempo = (float)(tempoRestante / fases[faseAtual].tempoLimite);
                ALLEGRO_COLOR corBarra = al_map_rgb(60, 180, 75);
                if (proporcaoTempo < 0.5f) corBarra = al_map_rgb(240, 190, 40);
                if (proporcaoTempo < 0.25f) corBarra = al_map_rgb(220, 50, 40);

                al_draw_filled_rectangle(760, 35, 1160, 75, al_map_rgb(40, 40, 40));
                al_draw_filled_rectangle(760, 35, 760 + 400 * proporcaoTempo, 75, corBarra);
                al_draw_rectangle(760, 35, 1160, 75, al_map_rgb(0, 0, 0), 2);

                char txtTempo[64];
                snprintf(txtTempo, sizeof(txtTempo), "TEMPO: %.1f s", tempoRestante);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 960, 46, 2.3f, ALLEGRO_ALIGN_CENTRE, txtTempo);

                al_draw_filled_rectangle(1380, 30, 1890, 115, al_map_rgba(15, 20, 28, 215));
                al_draw_rectangle(1380, 30, 1890, 115, al_map_rgb(100, 180, 255), 2);

                char txtPontos[128], txtRecHUD[128];
                snprintf(txtPontos, sizeof(txtPontos), "PONTOS: %.1f", pontuacaoTotal);
                snprintf(txtRecHUD, sizeof(txtRecHUD), "RECORDE: %.1f", recorde);
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 1405, 45, 2.3f, ALLEGRO_ALIGN_LEFT, txtPontos);
                desenhar_texto_escalado(fonte, al_map_rgb(240, 190, 40), 1405, 80, 2.2f, ALLEGRO_ALIGN_LEFT, txtRecHUD);

                // ==================== PAINEL DE RESULTADO (SÓ DEPOIS QUE A ANIMAÇÃO TERMINA) ====================
                if (estadoFase == FASE_RESULTADO_VITORIA || estadoFase == FASE_RESULTADO_DERROTA) {
                    al_draw_filled_rectangle(410, 305, 1510, 535, al_map_rgba(15, 20, 28, 240));
                    ALLEGRO_COLOR corBorda = (estadoFase == FASE_RESULTADO_VITORIA) ? al_map_rgb(60, 210, 90) : al_map_rgb(230, 60, 50);
                    al_draw_rectangle(410, 305, 1510, 535, corBorda, 3);

                    char lin1[128], lin2[128], lin3[128], lin4[128];
                    snprintf(lin1, sizeof(lin1), "CALCULO DETALHADO DO TORQUE (M = F x d):");
                    snprintf(lin2, sizeof(lin2), "Contralanca (Esq): %s", expressaoTorqueEsq);
                    snprintf(lin3, sizeof(lin3), "Lanca (Dir)      : %dx%d = %.0f", fases[faseAtual].valorCarga, fases[faseAtual].distanciaCarga, ultimoTorqueDir);

                    if (estadoFase == FASE_RESULTADO_VITORIA) {
                        snprintf(lin4, sizeof(lin4), "Sigma M = %.0f - %.0f = 0  ->  EQUILIBRIO! (+%.1f pts)", ultimoTorqueEsq, ultimoTorqueDir, pontuacaoFase);
                    }
                    else if (tempoEsgotado) {
                        snprintf(lin4, sizeof(lin4), "TEMPO ESGOTADO! Sigma M = %.0f -> GRUA TOMBOU!", ultimoSigmaM);
                    }
                    else {
                        snprintf(lin4, sizeof(lin4), "Sigma M = %.0f - %.0f = %.0f  ->  DESEQUILIBRIO (GRUA TOMBOU!)", ultimoTorqueEsq, ultimoTorqueDir, ultimoSigmaM);
                    }

                    desenhar_texto_escalado(fonte, al_map_rgb(220, 220, 220), 960, 342, 2.3f, ALLEGRO_ALIGN_CENTRE, lin1);
                    desenhar_texto_escalado(fonte, al_map_rgb(220, 220, 220), 960, 382, 2.2f, ALLEGRO_ALIGN_CENTRE, lin2);
                    desenhar_texto_escalado(fonte, al_map_rgb(220, 220, 220), 960, 418, 2.2f, ALLEGRO_ALIGN_CENTRE, lin3);
                    desenhar_texto_escalado(fonte, corBorda, 960, 465, 2.3f, ALLEGRO_ALIGN_CENTRE, lin4);
                }

                // ==================== BOTÃO CONFIRMAR / REFAZER ====================
                if (estadoFase == FASE_MONTANDO) {
                    al_draw_filled_rectangle(1500, 890, 1850, 970, al_map_rgb(45, 160, 70));
                    al_draw_rectangle(1500, 890, 1850, 970, al_map_rgb(255, 255, 255), 3);
                    desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 1675, 920, 2.2f, ALLEGRO_ALIGN_CENTRE, "CONFIRMAR [ESPACO]");
                }
                else if (estadoFase == FASE_RESULTADO_DERROTA) {
                    al_draw_filled_rectangle(1500, 890, 1850, 970, al_map_rgb(210, 65, 50));
                    al_draw_rectangle(1500, 890, 1850, 970, al_map_rgb(255, 255, 255), 3);
                    desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 1680, 920, 2.2f, ALLEGRO_ALIGN_CENTRE, "REFAZER [ESPACO]");
                }

                // ==================== ATALHOS DA MÚSICA (ao lado da caixa da FASE, mesmo estilo) ====================
                char txtMusica[96];
                snprintf(txtMusica, sizeof(txtMusica), "MUSICA [M]: %s  |  VOLUME [-][+]: %d%%",
                    musicaMutada ? "OFF" : "ON", nivelVolumeMusica * 10);
                al_draw_filled_rectangle(240, 105, 870, 145, al_map_rgba(15, 20, 28, 215));
                desenhar_texto_escalado(fonte, al_map_rgb(255, 255, 255), 250, 118, 2.0f, ALLEGRO_ALIGN_LEFT, txtMusica);
            }

            al_flip_display();
            redesenhar = false;
        }
    }

    // Limpeza de memória (RNF02)
    if (icone) {
        al_destroy_bitmap(icone);
    }
    al_destroy_bitmap(cenario);
    al_destroy_bitmap(grua);
    al_destroy_bitmap(elevador);
    for (int i = 0; i < 5; i++) {
        al_destroy_bitmap(peso[i].sprite);
    }
    for (int i = 0; i < 4; i++) {
        al_destroy_bitmap(carga[i].sprite);
    }

    // Sons (RNF02)
    al_stop_samples();
    Som* todosSons[12] = { &somTique, &somTaque, &somRangidos[0], &somRangidos[1], &somRangidos[2], &somEquilibrando, &somTremor, &somQueda, &somImpacto, &somElevador, &somVitoria, &somDerrota };
    for (int i = 0; i < 12; i++) {
        if (todosSons[i]->sample) {
            al_destroy_sample(todosSons[i]->sample);
        }
    }
    for (int i = 0; i < TOTAL_CAMADAS; i++) {
        if (camadasMusica[i]) {
            al_destroy_audio_stream(camadasMusica[i]);
        }
    }

    al_destroy_font(fonte);
    al_destroy_event_queue(fila_eventos);
    al_destroy_display(display);
    al_destroy_timer(timer);

    return 0;
}