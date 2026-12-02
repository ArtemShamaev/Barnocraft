# Barnocraft C++ (raylib)

Воксельная песочница в духе Minecraft — полный порт веб-версии (three.js) на C++17
с рендером на [raylib](https://www.raylib.com/). Весь код — в одном файле
`barnocraft.cpp` (~2600 строк), внешняя зависимость только raylib.

## Установка на Arch Linux

```bash
sudo pacman -S --needed base-devel raylib ttf-dejavu
```

## Сборка и запуск

```bash
g++ -O2 -std=c++17 barnocraft.cpp -o barnocraft $(pkg-config --cflags --libs raylib)
./barnocraft
```

или:

```bash
make            # или: cmake -B build && cmake --build build -j
./barnocraft
```

Если raylib не установлен системно, CMake сам скачает и соберёт raylib 5.5 (FetchContent).

> Игра ищет TTF-шрифт с кириллицей (DejaVu/Liberation/Noto/FreeSans). Если его нет —
> интерфейс будет на английском стандартным шрифтом.

## Управление

| Клавиша        | Действие                                        |
|----------------|-------------------------------------------------|
| ЛКМ            | копать блок / ударить овцу                      |
| ПКМ            | поставить блок                                  |
| WASD           | движение                                        |
| Shift          | бег                                             |
| Space          | прыжок                                          |
| 1–9 / колесо   | выбор слота хотбара                             |
| C (удерживать) | зум                                             |
| E              | инвентарь и крафт (клик по рецепту — разложить) |
| G              | творческий режим вкл/выкл                       |
| F5             | сохранить                                       |
| N              | новый мир (в меню)                              |
| Esc            | пауза, ещё раз — выход                          |

Сохранение пишется в текущий каталог: `barnocraft-save.txt` (автосейв каждые 20 с).
