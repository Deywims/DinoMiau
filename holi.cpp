// =====================================================================
//  DINO ASCII - Juego estilo "dinosaurio de Chrome" para la consola
//  Lenguaje : C++17
//  Entorno  : Windows 10 + MSYS2 UCRT64 (g++)
//  Controles: ESPACIO = saltar | R = reiniciar | Q = salir
// =====================================================================

#define NOMINMAX          // evita que <windows.h> defina min() y max()
#include <conio.h>        // _kbhit() y _getch(): teclado en tiempo real
#include <windows.h>      // Sleep(), cursor de la consola

#include <algorithm>      // min, remove_if
#include <chrono>         // medir el tiempo de cada cuadro
#include <cmath>          // floor, lround
#include <cstdio>         // snprintf
#include <cstdlib>        // rand, srand, system
#include <ctime>          // time
#include <iostream>
#include <string>
#include <vector>

using namespace std;

// ---------------------------------------------------------------------
// CONSTANTES DEL JUEGO
// ---------------------------------------------------------------------
// Tamaño de la pantalla (en caracteres)
const int ANCHO = 70;
const int ALTO = 16;

// Fila donde se dibuja la línea del suelo. Los pies del dinosaurio
// quedan justo encima (fila FILA_SUELO - 1).
const int FILA_SUELO = 13;

// Posición horizontal fija del dinosaurio y su tamaño
const int DINO_X = 6;
const int DINO_ALTO = 5;

// Zona "real" del dinosaurio para las colisiones (un poco más pequeña
// que el dibujo, así el juego es más justo)
const int HITBOX_IZQ = 2;
const int HITBOX_DER = 8;

// Tiempo de cada cuadro en milisegundos (33 ms ~ 30 cuadros por segundo)
const int MS_POR_CUADRO = 33;

// Física del salto (en filas por cuadro)
// Con estos valores el salto dura ~26 cuadros y alcanza ~6,7 filas.
const float VELOCIDAD_SALTO = 1.00f;
const float GRAVEDAD = 0.08f;

// Velocidad de los obstáculos (en columnas por cuadro)
const float VELOCIDAD_INICIAL = 0.70f;
const float VELOCIDAD_MAXIMA = 1.70f;
const float AUMENTO_VELOCIDAD = 0.0015f;   // por cada punto ganado

// ---------------------------------------------------------------------
// DIBUJOS ASCII (las barras invertidas se escriben dobles: "\\")
// Los espacios son "transparentes": no borran lo que hay detrás.
// ---------------------------------------------------------------------
const vector<string> DINO_PATAS_A = {
    "      ___ ",
    " _   / o_)",
    "| \\_/  /  ",
    " \\____/   ",
    "  /|  |\\  "
};

const vector<string> DINO_PATAS_B = {
    "      ___ ",
    " _   / o_)",
    "| \\_/  /  ",
    " \\____/   ",
    "  |\\  /|  "
};

const vector<string> CACTUS_PEQUENO = {
    "  |  ",
    "|_|_|",
    "  |  "
};

const vector<string> CACTUS_ALTO = {
    "  |  ",
    "| | |",
    "|_|_|",
    "  |  "
};

const vector<string> CACTUS_DOBLE = {
    "  |   |  ",
    "|_|___|_|",
    "  |   |  "
};

// Puntos mínimos para que aparezca el cactus doble (es el más ancho,
// así que al principio, con poca velocidad, sería imposible de saltar).
const int PUNTOS_PARA_CACTUS_DOBLE = 100;

// ---------------------------------------------------------------------
// ESTRUCTURAS DE DATOS
// ---------------------------------------------------------------------
struct Obstaculo {
    float x;                    // columna de la esquina izquierda (decimal)
    int ancho;
    int alto;
    vector<string> dibujo;
};

struct Juego {
    // Dinosaurio
    float alturaDino = 0.0f;    // 0 = en el suelo, mayor = más arriba
    float velocidadY = 0.0f;    // velocidad vertical (positiva = sube)
    bool enSuelo = true;
    int cuadroAnimacion = 0;    // alterna las patas (0 o 1)

    // Mundo
    vector<Obstaculo> obstaculos;
    float velocidad = VELOCIDAD_INICIAL;
    float distancia = 0.0f;
    float desplazamientoSuelo = 0.0f;
    int separacionProxima = 40; // espacio libre antes del siguiente obstáculo

    // Puntuación y estado
    int puntos = 0;
    int record = 0;
    int cuadrosTotales = 0;
    bool gameOver = false;
    bool salir = false;
};

// ---------------------------------------------------------------------
// UTILIDADES DE CONSOLA
// ---------------------------------------------------------------------
void ocultarCursor() {
    HANDLE consola = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_CURSOR_INFO info;
    GetConsoleCursorInfo(consola, &info);
    info.bVisible = FALSE;
    SetConsoleCursorInfo(consola, &info);
}

void mostrarCursor() {
    HANDLE consola = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_CURSOR_INFO info;
    GetConsoleCursorInfo(consola, &info);
    info.bVisible = TRUE;
    SetConsoleCursorInfo(consola, &info);
}

// Lleva el cursor a la esquina superior izquierda SIN borrar la pantalla.
// Escribir encima del cuadro anterior evita el parpadeo de "cls".
void moverCursorAlInicio() {
    COORD origen = {0, 0};
    SetConsoleCursorPosition(GetStdHandle(STD_OUTPUT_HANDLE), origen);
}

string formatearNumero(int n) {
    char buffer[16];
    snprintf(buffer, sizeof(buffer), "%06d", n);
    return string(buffer);
}

// Centra un texto dentro de un ancho dado
string centrar(const string& texto, int ancho) {
    int total = ancho - (int)texto.size();
    if (total <= 0) return texto.substr(0, ancho);
    int izquierda = total / 2;
    return string(izquierda, ' ') + texto + string(total - izquierda, ' ');
}

// ---------------------------------------------------------------------
// DIBUJO SOBRE EL "LIENZO" (vector de strings)
// ---------------------------------------------------------------------
// Copia un sprite al lienzo en la posición (x, y), recortando lo que
// se salga de la pantalla. Los espacios no se copian (transparentes).
void dibujarSprite(vector<string>& lienzo, const vector<string>& sprite, int x, int y) {
    for (size_t f = 0; f < sprite.size(); ++f) {
        int fila = y + (int)f;
        if (fila < 0 || fila >= ALTO) continue;
        for (size_t c = 0; c < sprite[f].size(); ++c) {
            int columna = x + (int)c;
            if (columna < 0 || columna >= ANCHO) continue;
            if (sprite[f][c] != ' ') lienzo[fila][columna] = sprite[f][c];
        }
    }
}

// Escribe un texto (con espacios incluidos) en el lienzo
void escribirTexto(vector<string>& lienzo, int fila, int columna, const string& texto) {
    if (fila < 0 || fila >= ALTO) return;
    for (size_t i = 0; i < texto.size(); ++i) {
        int col = columna + (int)i;
        if (col >= 0 && col < ANCHO) lienzo[fila][col] = texto[i];
    }
}

// Construye en memoria la imagen completa de un cuadro
vector<string> construirPantalla(const Juego& juego) {
    vector<string> lienzo(ALTO, string(ANCHO, ' '));

    // 1) Marcador
    escribirTexto(lienzo, 0, 2, "PUNTOS: " + formatearNumero(juego.puntos) +
                                "   RECORD: " + formatearNumero(juego.record));

    // 2) Suelo: línea continua y una fila de "textura" que se desplaza
    for (int c = 0; c < ANCHO; ++c) lienzo[FILA_SUELO][c] = '_';

    const string textura = "  .     ,   '      .   ";
    int desplazamiento = (int)juego.desplazamientoSuelo;
    for (int c = 0; c < ANCHO; ++c) {
        lienzo[FILA_SUELO + 1][c] = textura[(c + desplazamiento) % textura.size()];
    }

    // 3) Ayuda de controles
    escribirTexto(lienzo, ALTO - 1, 2, "ESPACIO: saltar    Q: salir");

    // 4) Obstáculos (su fila superior = suelo - alto)
    for (const Obstaculo& obs : juego.obstaculos) {
        dibujarSprite(lienzo, obs.dibujo, (int)floor(obs.x), FILA_SUELO - obs.alto);
    }

    // 5) Dinosaurio (alterna las patas si está corriendo)
    int alturaEntera = (int)lround(juego.alturaDino);
    int filaSuperiorDino = FILA_SUELO - DINO_ALTO - alturaEntera;
    const vector<string>& dibujoDino =
        (juego.enSuelo && juego.cuadroAnimacion == 1) ? DINO_PATAS_B : DINO_PATAS_A;
    dibujarSprite(lienzo, dibujoDino, DINO_X, filaSuperiorDino);

    return lienzo;
}

// Envía el lienzo a la consola con UNA sola escritura (menos parpadeo)
void imprimirPantalla(const vector<string>& lienzo) {
    string salida;
    salida.reserve((ANCHO + 1) * ALTO);
    for (size_t i = 0; i < lienzo.size(); ++i) {
        salida += lienzo[i];
        if (i + 1 < lienzo.size()) salida += '\n';
    }
    moverCursorAlInicio();
    cout << salida << flush;
}

void dibujarEscenario(const Juego& juego) {
    imprimirPantalla(construirPantalla(juego));
}

// ---------------------------------------------------------------------
// MENÚ
// ---------------------------------------------------------------------
// Devuelve true si el jugador quiere jugar, false si quiere salir
bool mostrarMenu() {
    system("cls");
    cout << "\n";
    cout << "   ==============================\n";
    cout << "        D I N O   A S C I I\n";
    cout << "   ==============================\n\n";
    for (const string& linea : DINO_PATAS_A) cout << "        " << linea << "\n";
    cout << "   ______________________________\n\n";
    cout << "   Salta los cactus y consigue\n";
    cout << "   la mayor puntuacion posible.\n\n";
    cout << "   ESPACIO .... saltar\n";
    cout << "   R .......... reiniciar (tras perder)\n";
    cout << "   Q .......... salir\n\n";
    cout << "   Pulsa ESPACIO o ENTER para empezar\n";
    cout << "   (o Q para salir)\n";

    while (true) {
        int tecla = _getch();
        if (tecla == ' ' || tecla == '\r') return true;
        if (tecla == 'q' || tecla == 'Q') return false;
    }
}

// ---------------------------------------------------------------------
// INICIALIZAR / ENTRADA
// ---------------------------------------------------------------------
void inicializarJuego(Juego& juego) {
    int recordGuardado = juego.record;   // el récord sobrevive a los reinicios
    juego = Juego();                     // todos los valores vuelven al inicio
    juego.record = recordGuardado;
}

// Lee TODAS las teclas pendientes sin detener el juego
void leerEntrada(Juego& juego) {
    while (_kbhit()) {
        int tecla = _getch();

        // Las teclas especiales (flechas, F1...) envían 2 códigos: se descartan
        if (tecla == 0 || tecla == 224) {
            _getch();
            continue;
        }

        if (tecla == ' ') {
            // Solo se puede saltar desde el suelo: evita los saltos infinitos
            if (juego.enSuelo) {
                juego.enSuelo = false;
                juego.velocidadY = VELOCIDAD_SALTO;
            }
        } else if (tecla == 'q' || tecla == 'Q') {
            juego.salir = true;
        }
    }
}

// ---------------------------------------------------------------------
// OBSTÁCULOS Y COLISIONES
// ---------------------------------------------------------------------
void crearObstaculo(Juego& juego) {
    Obstaculo nuevo;
    nuevo.x = (float)ANCHO;               // aparece justo fuera, a la derecha

    int tipo = rand() % 3;
    if (tipo == 2 && juego.puntos < PUNTOS_PARA_CACTUS_DOBLE) {
        tipo = rand() % 2;                // todavía no: solo cactus simples
    }
    if (tipo == 0) {
        nuevo.dibujo = CACTUS_PEQUENO;
    } else if (tipo == 1) {
        nuevo.dibujo = CACTUS_ALTO;
    } else {
        nuevo.dibujo = CACTUS_DOBLE;
    }
    nuevo.alto = (int)nuevo.dibujo.size();
    nuevo.ancho = (int)nuevo.dibujo[0].size();
    juego.obstaculos.push_back(nuevo);

    // Espacio hasta el próximo: lo que recorre un salto completo (~26
    // cuadros) más un margen aleatorio. Así SIEMPRE hay tiempo de reaccionar.
    juego.separacionProxima = (int)(26.0f * juego.velocidad) + 14 + rand() % 20;
}

bool detectarColisiones(const Juego& juego) {
    int dinoIzquierda = DINO_X + HITBOX_IZQ;
    int dinoDerecha = DINO_X + HITBOX_DER;
    int alturaEntera = (int)lround(juego.alturaDino);

    for (const Obstaculo& obs : juego.obstaculos) {
        int xEntera = (int)floor(obs.x);
        int obsIzquierda = xEntera + 1;                 // 1 columna de margen
        int obsDerecha = xEntera + obs.ancho - 2;

        // Solapamiento horizontal (cajas que se cruzan en X)
        bool chocaEnX = dinoIzquierda <= obsDerecha && dinoDerecha >= obsIzquierda;
        // Solapamiento vertical: los pies del dino están por debajo de la
        // parte superior del obstáculo
        bool chocaEnY = alturaEntera < obs.alto;

        if (chocaEnX && chocaEnY) return true;
    }
    return false;
}

// ---------------------------------------------------------------------
// ACTUALIZACIÓN (se ejecuta una vez por cuadro)
// ---------------------------------------------------------------------
void actualizarJuego(Juego& juego) {
    juego.cuadrosTotales++;

    // 1) Gravedad y salto
    if (!juego.enSuelo) {
        juego.alturaDino += juego.velocidadY;
        juego.velocidadY -= GRAVEDAD;
        if (juego.alturaDino <= 0.0f) {      // aterrizó
            juego.alturaDino = 0.0f;
            juego.velocidadY = 0.0f;
            juego.enSuelo = true;
        }
    }

    // 2) Animación de las patas (cada 4 cuadros, solo en el suelo)
    if (juego.enSuelo && juego.cuadrosTotales % 4 == 0) {
        juego.cuadroAnimacion = 1 - juego.cuadroAnimacion;
    }

    // 3) Puntuación y dificultad
    juego.distancia += juego.velocidad;
    juego.puntos = (int)(juego.distancia / 2.0f);
    juego.velocidad = min(VELOCIDAD_MAXIMA,
                          VELOCIDAD_INICIAL + juego.puntos * AUMENTO_VELOCIDAD);
    juego.desplazamientoSuelo += juego.velocidad;

    // 4) Mover obstáculos hacia la izquierda y borrar los que salieron
    for (Obstaculo& obs : juego.obstaculos) obs.x -= juego.velocidad;

    juego.obstaculos.erase(
        remove_if(juego.obstaculos.begin(), juego.obstaculos.end(),
                  [](const Obstaculo& o) { return o.x + o.ancho < 0; }),
        juego.obstaculos.end());

    // 5) ¿Toca crear un obstáculo nuevo?
    bool hayEspacio;
    if (juego.obstaculos.empty()) {
        hayEspacio = juego.cuadrosTotales > 25;   // pequeña pausa al inicio
    } else {
        const Obstaculo& ultimo = juego.obstaculos.back();
        hayEspacio = (ultimo.x + ultimo.ancho) < (ANCHO - juego.separacionProxima);
    }
    if (hayEspacio) crearObstaculo(juego);

    // 6) Colisiones
    if (detectarColisiones(juego)) {
        juego.gameOver = true;
        if (juego.puntos > juego.record) juego.record = juego.puntos;
    }
}

// ---------------------------------------------------------------------
// GAME OVER
// ---------------------------------------------------------------------
// Devuelve true si el jugador quiere reiniciar, false si quiere salir
bool mostrarGameOver(const Juego& juego) {
    vector<string> lienzo = construirPantalla(juego);

    // Cuadro centrado sobre la imagen final
    const int anchoCaja = 32;
    int columna = (ANCHO - anchoCaja - 2) / 2;
    int fila = 3;
    string borde = "+" + string(anchoCaja, '-') + "+";
    escribirTexto(lienzo, fila, columna, borde);
    escribirTexto(lienzo, fila + 1, columna, "|" + centrar("*** GAME OVER ***", anchoCaja) + "|");
    escribirTexto(lienzo, fila + 2, columna, "|" + centrar("Puntos: " + formatearNumero(juego.puntos), anchoCaja) + "|");
    escribirTexto(lienzo, fila + 3, columna, "|" + centrar("Record: " + formatearNumero(juego.record), anchoCaja) + "|");
    escribirTexto(lienzo, fila + 4, columna, "|" + centrar("R = reiniciar    Q = salir", anchoCaja) + "|");
    escribirTexto(lienzo, fila + 5, columna, borde);
    imprimirPantalla(lienzo);

    // Vacía las teclas pulsadas durante la partida (p. ej. un ESPACIO tardío)
    while (_kbhit()) _getch();

    while (true) {
        int tecla = _getch();
        if (tecla == 'r' || tecla == 'R') return true;
        if (tecla == 'q' || tecla == 'Q') return false;
    }
}

// ---------------------------------------------------------------------
// CONTROL DEL TIEMPO
// ---------------------------------------------------------------------
// Duerme lo que falte para completar MS_POR_CUADRO. Sleep() libera la CPU,
// así el juego no consume el 100 % del procesador.
void esperarSiguienteCuadro(chrono::steady_clock::time_point inicioCuadro) {
    auto transcurrido = chrono::duration_cast<chrono::milliseconds>(
                            chrono::steady_clock::now() - inicioCuadro).count();
    if (transcurrido < MS_POR_CUADRO) {
        Sleep((DWORD)(MS_POR_CUADRO - transcurrido));
    }
}

// ---------------------------------------------------------------------
// PROGRAMA PRINCIPAL
// ---------------------------------------------------------------------
int main() {
    srand((unsigned)time(nullptr));   // semilla para los números aleatorios
    ocultarCursor();

    if (!mostrarMenu()) {
        mostrarCursor();
        return 0;
    }

    Juego juego;
    bool jugarOtraVez = true;

    while (jugarOtraVez) {
        inicializarJuego(juego);
        system("cls");

        // ===== BUCLE PRINCIPAL: entrada -> actualizar -> dibujar -> esperar =====
        while (!juego.gameOver && !juego.salir) {
            auto inicioCuadro = chrono::steady_clock::now();

            leerEntrada(juego);
            actualizarJuego(juego);
            dibujarEscenario(juego);

            esperarSiguienteCuadro(inicioCuadro);
        }

        if (juego.salir) break;                 // el jugador pulsó Q
        jugarOtraVez = mostrarGameOver(juego);  // R = true, Q = false
    }

    system("cls");
    mostrarCursor();
    cout << "Gracias por jugar. Record: " << juego.record << "\n";
    return 0;
}