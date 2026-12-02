#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Генерирует textures.png — атлас тайлов Barnocraft (18 тайлов по 16x16, итог 288x16).

Запуск из корня проекта:
    python3 make_textures.py

Только стандартная библиотека (PNG пишется вручную через zlib).
Результат детерминирован: тот же сид -> те же пиксели.
"""

import math
import os
import struct
import sys
import zlib

TILE_SIZE = 16
TILE_NAMES = [
    "GRASS_TOP", "GRASS_SIDE", "DIRT", "STONE", "BEDROCK", "WOOD_SIDE", "WOOD_TOP",
    "GLASS", "LEAVES", "COAL_ORE", "IRON_ORE", "WOOL", "PLANKS", "STONE_BRICKS",
    "TORCH", "LANTERN", "BOOKSHELF", "IRON_BLOCK",
]
(T_GRASS_TOP, T_GRASS_SIDE, T_DIRT, T_STONE, T_BEDROCK, T_WOOD_SIDE, T_WOOD_TOP,
 T_GLASS, T_LEAVES, T_COAL_ORE, T_IRON_ORE, T_WOOL, T_PLANKS, T_STONE_BRICKS,
 T_TORCH, T_LANTERN, T_BOOKSHELF, T_IRON_BLOCK) = range(len(TILE_NAMES))

MASK = 0xFFFFFFFF


def imul32(a, b):
    return (a * b) & MASK


class RNG:
    """mulberry32 — тот же ГПСЧ, что и в игре (src/rng.h)."""

    def __init__(self, seed):
        self.s = seed & MASK

    def next(self):
        s = self.s = (self.s + 0x6D2B79F5) & MASK
        t = s
        t = imul32(t ^ (t >> 15), t | 1)
        t ^= (t + imul32(t ^ (t >> 7), t | 61)) & MASK
        return ((t ^ (t >> 14)) & MASK) / 4294967296.0

    def floor_mul(self, n):
        return int(self.next() * n)


class Atlas:
    def __init__(self):
        self.w = TILE_SIZE * len(TILE_NAMES)
        self.h = TILE_SIZE
        self.px = [[0, 0, 0, 0] for _ in range(self.w * self.h)]

    def set(self, x, y, r, g, b, a=255):
        i = y * self.w + x
        self.px[i] = [r, g, b, a]

    def blend(self, x, y, r, g, b, a):
        i = y * self.w + x
        dst = self.px[i]
        da = dst[3] / 255.0
        out_a = a + da * (1 - a)
        if out_a <= 0:
            self.set(x, y, 0, 0, 0, 0)
            return
        out_r = (r * a + dst[0] * da * (1 - a)) / out_a
        out_g = (g * a + dst[1] * da * (1 - a)) / out_a
        out_b = (b * a + dst[2] * da * (1 - a)) / out_a
        self.set(x, y, iround(out_r), iround(out_g), iround(out_b), iround(out_a * 255))

    def clear_tile(self, ox):
        for y in range(TILE_SIZE):
            for x in range(TILE_SIZE):
                self.set(ox + x, y, 0, 0, 0, 0)


def iround(v):
    return int(math.floor(v + 0.5)) if v >= 0 else -int(math.floor(-v + 0.5))


def clamp255(v):
    return 0 if v < 0 else 255 if v > 255 else iround(v)


def noisy_fill(a, ox, rand, b0, b1, b2, variation):
    for y in range(TILE_SIZE):
        for x in range(TILE_SIZE):
            k = (rand.next() - 0.5) * variation
            a.set(ox + x, y, clamp255(b0 + k), clamp255(b1 + k), clamp255(b2 + k))


def paint_ore(a, ox, rand, c0, c1, c2):
    noisy_fill(a, ox, rand, 126, 126, 128, 30)
    for _ in range(14):
        x, y = rand.floor_mul(16), rand.floor_mul(16)
        wpx = 1 + rand.floor_mul(2)
        for k in range(wpx):
            a.blend(ox + x + k, y, 60, 60, 60, 0.45)
    for _ in range(7):
        cx, cy = 1 + rand.floor_mul(13), 1 + rand.floor_mul(13)
        r, g, b = (c0, c1, c2)[rand.floor_mul(3)]
        a.set(ox + cx, cy, r, g, b)
        a.set(ox + cx + 1, cy, r, g, b)
        a.set(ox + cx, cy + 1, r, g, b)
        a.set(ox + cx + 1, cy + 1, r, g, b)
        if rand.next() < 0.6:
            a.set(ox + cx + 2, cy + 1, r, g, b)
        if rand.next() < 0.6:
            a.set(ox + cx - 1, cy, r, g, b)


def paint_tile(a, t):
    ox = t * TILE_SIZE
    rand = RNG(1000 + t * 77)

    def blend_rand():
        # В C++ вызов a.blend(ox + rand.floorMul(16), rand.floorMul(16), ...)
        # GCC вычисляет аргументы справа налево: сначала y, потом x.
        y = rand.floor_mul(16)
        x = rand.floor_mul(16)
        return x, y

    if t == T_GRASS_TOP:
        noisy_fill(a, ox, rand, 92, 158, 58, 44)

    elif t == T_DIRT:
        noisy_fill(a, ox, rand, 134, 96, 67, 30)
        for _ in range(10):
            bx, by = blend_rand()
            a.blend(ox + bx, by, 70, 45, 30, 0.5)

    elif t == T_GRASS_SIDE:
        noisy_fill(a, ox, rand, 134, 96, 67, 30)
        for _ in range(10):
            bx, by = blend_rand()
            a.blend(ox + bx, by, 70, 45, 30, 0.5)
        for x in range(TILE_SIZE):
            depth = 3 + (1 if rand.next() < 0.45 else 0) + (1 if rand.next() < 0.2 else 0)
            for y in range(depth):
                k = (rand.next() - 0.5) * 40
                a.set(ox + x, y, clamp255(92 + k), clamp255(158 + k), clamp255(58 + k))

    elif t == T_STONE:
        noisy_fill(a, ox, rand, 126, 126, 128, 30)
        for _ in range(14):
            x, y = rand.floor_mul(16), rand.floor_mul(16)
            wpx = 1 + rand.floor_mul(2)
            for k in range(wpx):
                a.blend(ox + x + k, y, 60, 60, 60, 0.45)

    elif t == T_BEDROCK:
        noisy_fill(a, ox, rand, 58, 58, 60, 70)

    elif t == T_WOOD_SIDE:
        for x in range(TILE_SIZE):
            stripe = -14 if (x % 4 == 0 or x % 4 == 3) else 8
            for y in range(TILE_SIZE):
                k = stripe + (rand.next() - 0.5) * 18
                a.set(ox + x, y, clamp255(104 + k), clamp255(82 + k), clamp255(50 + k))

    elif t == T_WOOD_TOP:
        for y in range(TILE_SIZE):
            for x in range(TILE_SIZE):
                dx, dy = x - 7.5, y - 7.5
                d = max(abs(dx), abs(dy))
                ring = int(math.floor(d)) % 2
                edge = -35 if d > 6.5 else 0
                k = (-14 if ring else 8) + edge + (rand.next() - 0.5) * 10
                a.set(ox + x, y, clamp255(160 + k), clamp255(130 + k), clamp255(80 + k))

    elif t == T_GLASS:
        a.clear_tile(ox)
        for y in range(TILE_SIZE):
            for x in range(TILE_SIZE):
                a.blend(ox + x, y, 190, 225, 255, 0.18)
        for x in range(TILE_SIZE):
            a.blend(ox + x, 0, 210, 235, 255, 0.9)
            a.blend(ox + x, TILE_SIZE - 1, 210, 235, 255, 0.9)
        for y in range(TILE_SIZE):
            a.blend(ox, y, 210, 235, 255, 0.9)
            a.blend(ox + TILE_SIZE - 1, y, 210, 235, 255, 0.9)
        for i in range(4):
            a.blend(ox + 3 + i, 3 + i, 255, 255, 255, 0.7)
        for i in range(2):
            a.blend(ox + 3 + i, 8 + i, 255, 255, 255, 0.7)

    elif t == T_LEAVES:
        noisy_fill(a, ox, rand, 46, 118, 38, 70)
        for _ in range(18):
            x, y = rand.floor_mul(16), rand.floor_mul(16)
            a.blend(ox + x, y, 20, 60, 20, 0.6)
            if x + 1 < TILE_SIZE:
                a.blend(ox + x + 1, y, 20, 60, 20, 0.6)

    elif t == T_WOOL:
        noisy_fill(a, ox, rand, 236, 236, 231, 16)
        for y in range(TILE_SIZE):
            for x in range(TILE_SIZE):
                if (x + y * 2) % 5 == 0:
                    a.blend(ox + x, y, 160, 160, 150, 0.28)

    elif t == T_COAL_ORE:
        paint_ore(a, ox, rand, (28, 28, 30), (46, 46, 50), (20, 20, 22))

    elif t == T_IRON_ORE:
        paint_ore(a, ox, rand, (214, 172, 142), (196, 150, 120), (232, 196, 168))

    elif t == T_PLANKS:
        for y in range(TILE_SIZE):
            for x in range(TILE_SIZE):
                row = y >> 2
                k = (-8 if row % 2 else 8) + (rand.next() - 0.5) * 16
                if y % 4 == 3:
                    k -= 34
                if (x + (8 if row % 2 else 0)) % 16 == 0 and y % 4 != 3:
                    k -= 26
                a.set(ox + x, y, clamp255(178 + k), clamp255(140 + k), clamp255(84 + k))

    elif t == T_STONE_BRICKS:
        for y in range(TILE_SIZE):
            for x in range(TILE_SIZE):
                row = y >> 2
                mortar = (y % 4 == 3) or ((x + (4 if row % 2 else 0)) % 8 == 0)
                k = (rand.next() - 0.5) * 18
                if mortar:
                    a.set(ox + x, y, clamp255(88 + k / 2), clamp255(88 + k / 2), clamp255(92 + k / 2))
                else:
                    a.set(ox + x, y, clamp255(136 + k), clamp255(136 + k), clamp255(140 + k))

    elif t == T_TORCH:
        a.clear_tile(ox)
        for y in range(8, TILE_SIZE):
            for x in range(7, 9):
                k = (rand.next() - 0.5) * 24 + (8 if x == 7 else -8)
                a.set(ox + x, y, clamp255(130 + k), clamp255(92 + k), clamp255(50 + k))
        for x in range(6, 10):
            a.set(ox + x, 4, 255, 150, 30)
        a.set(ox + 7, 3, 255, 150, 30)
        a.set(ox + 8, 3, 255, 150, 30)
        for y in range(5, 8):
            a.set(ox + 7, y, 255, 214, 70)
            a.set(ox + 8, y, 255, 214, 70)
        a.set(ox + 7, 6, 255, 244, 170)
        a.set(ox + 8, 6, 255, 244, 170)

    elif t == T_LANTERN:
        for y in range(TILE_SIZE):
            for x in range(TILE_SIZE):
                edge = x == 0 or y == 0 or x == 15 or y == 15
                mid = x in (7, 8) or y in (7, 8)
                core = 4 <= x <= 11 and 4 <= y <= 11
                k = (rand.next() - 0.5) * 14
                if edge:
                    c = (118, 82, 34)
                elif mid:
                    c = (200, 144, 46)
                elif core:
                    c = (255, 246, 190)
                else:
                    c = (255, 222, 120)
                a.set(ox + x, y, clamp255(c[0] + k), clamp255(c[1] + k), clamp255(c[2] + k))

    elif t == T_BOOKSHELF:
        for y in range(TILE_SIZE):
            for x in range(TILE_SIZE):
                plank_row = y < 2 or y > 13 or y in (7, 8)
                k = (rand.next() - 0.5) * 14
                if plank_row:
                    a.set(ox + x, y, clamp255(178 + k), clamp255(140 + k), clamp255(84 + k))
                else:
                    shelf = 0 if y < 7 else 1
                    sel = ((x + shelf * 3) // 2) % 5
                    c = [(168, 64, 60), (74, 110, 170), (190, 150, 58), (88, 140, 76), (140, 84, 150)][sel]
                    if (x + shelf) % 2 == 0:
                        c = tuple(v * 3 // 4 for v in c)
                    a.set(ox + x, y, clamp255(c[0] + k), clamp255(c[1] + k), clamp255(c[2] + k))

    elif t == T_IRON_BLOCK:
        for y in range(TILE_SIZE):
            for x in range(TILE_SIZE):
                edge = x == 0 or y == 0 or x == 15 or y == 15
                rivet = x in (2, 13) and y in (2, 13)
                k = (rand.next() - 0.5) * 12
                c = (218, 222, 228)
                if edge:
                    c = (168, 172, 180)
                if rivet:
                    c = (148, 152, 160)
                a.set(ox + x, y, clamp255(c[0] + k), clamp255(c[1] + k), clamp255(c[2] + k))


def paint_atlas():
    a = Atlas()
    for t in range(len(TILE_NAMES)):
        paint_tile(a, t)
    return a


def write_png(path, w, h, rgba):
    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & MASK))

    stride = w * 4
    raw = b"".join(b"\x00" + bytes(rgba[y * stride:(y + 1) * stride]) for y in range(h))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def main():
    root = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(root, "textures.png")
    a = paint_atlas()
    flat = bytearray()
    for p in a.px:
        flat += bytes((p[0], p[1], p[2], p[3]))
    write_png(out, a.w, a.h, flat)
    print("OK: %s (%dx%d, %d тайлов)" % (out, a.w, a.h, len(TILE_NAMES)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
