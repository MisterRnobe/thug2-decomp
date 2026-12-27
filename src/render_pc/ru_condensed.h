#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ru_ui {
// Narrow, square-cut strokes for the wheel's "small" font. Design units are
// pixels at cap height. Use area samples for the diagonals and smaller letters.
struct Condensed {
    static int width(int c)
    {
        switch (c) {
        case 3: return 6; // Г
        case 4: case 11: case 22: case 26: return 10;
        case 6: case 20: case 24: case 27: case 30: return 13;
        case 12: return 12; case 23: return 9; case 25: return 14;
        default: return 8;
        }
    }

    static bool ink(int c, double x, double y)
    {
        const auto bar = [=](double a, double b, double w, double h) {
            return x >= a && x < a + w && y >= b && y < b + h;
        };
        const auto stem = [&](double a) { return bar(a, 0, 3, 14); };
        const auto bowl = [&](double a, double b, double h) {
            return bar(a, b, 8, h) && !bar(a+3, b+1.6, 2, h-3.2) &&
                std::abs(x-a-4) + std::abs(y-b-h/2) < 3 + h/2;
        };
        const bool middle = bar(0, 6, 8, 1.8);
        const bool top = bar(0, 0, 8, 1.7);
        const bool bottom = bar(0, 12.3, 8, 1.7);
        const bool body = y >= 0 && y < 14;
        switch (c) {
        case 0: return body && (std::abs(x-4) < 2+y/7 && (std::abs(x-4) > y/7-0.6 || bar(0,9,8,2))); // а
        case 1: return stem(0) || top || bowl(0,6,8); // Б
        case 2: return stem(0) || bowl(0,0,7.8) || bowl(0,6,8); // в
        case 3: return stem(0) || bar(0,0,6,1.8); // Г
        case 4: return bar(1.5,0,7.5,1.7) || bar(6,0,3,14) || (body && std::abs(x-3.4+y/12)<1.5)
            || bar(0,12,10,2) || bar(0,14,2,2) || bar(8,14,2,2); // Д
        case 5: return stem(0) || top || middle || bottom; // Е
        case 6: return stem(5) || (body && std::abs(std::abs(x-6.5) - 2.45 - std::abs(y-7)*0.39) < 1.55); // Ж
        case 7: return (bowl(0,0,7.8) || bowl(0,6,8)) && !bar(0,3.8,4,2.4) && !bar(0,7.7,4,2.5); // З
        case 8: case 9: return stem(0) || stem(5) || (body && std::abs(x-6+y/3.5)<1.25)
            || (c == 9 && (bar(1,-3,2,2) || bar(5,-3,2,2) || bar(2,-2,4,1))); // И Й
        case 10: return stem(0) || (body && std::abs(x-3.5-std::abs(y-7)*0.44)<1.5); // к
        case 11: return bar(2,0,8,1.7) || stem(7) || (body && std::abs(x-4+y/6)<1.5) || bar(0,12,2,2); // Л
        case 12: return stem(0) || stem(9) || (body && std::abs(std::abs(x-6)-3.5+y/5)<1.35); // м
        case 13: return stem(0) || stem(5) || middle; // н
        case 14: return bowl(0,0,14); // О
        case 15: return stem(0) || stem(5) || top; // П
        case 16: return stem(0) || bowl(0,0,8); // Р
        case 17: return bowl(0,0,14) && !bar(4,4,4,6); // С
        case 18: return top || stem(2.5); // т
        case 19: return (body && std::abs(x-6.7+y/3.2)<1.5) || bar(0,12,3,2)
            || (y>=0 && y<9 && std::abs(x-1.2-y/3)<1.55); // У
        case 20: return stem(5) || (bar(0,1.8,13,10.4) && !bar(3,3.5,7,7) &&
            std::abs(x-6.5)+std::abs(y-7)<10.3); // Ф
        case 21: return body && std::abs(std::abs(x-4)-std::abs(y-7)/3)<1.65; // Х
        case 22: return stem(0) || stem(5) || bar(0,12,10,2) || bar(8,14,2,2); // Ц
        case 23: return stem(6) || bar(0,0,3,8) || bar(0,6.5,9,1.7); // Ч
        case 24: case 25: return stem(0) || stem(5) || stem(10) || bar(0,12,13,2)
            || (c==25 && bar(12,12,2,4)); // Ш Щ
        case 26: return bar(0,0,5,1.8) || stem(2) || bowl(2,6,8); // Ъ
        case 27: return stem(0) || bowl(0,6,8) || stem(10); // Ы
        case 28: return stem(0) || bowl(0,6,8); // Ь
        case 29: return bar(2,6,6,1.8) || (bowl(0,0,14) && !bar(0,4,4,6)); // Э
        case 30: return stem(0) || bar(3,6,3,1.8) || bowl(5,0,14); // Ю
        case 31: return stem(5) || bowl(0,0,8) || (y>=7 && y<14 && std::abs(x-4+(y-7)/3)<1.6); // Я
        default: return stem(0) || top || middle || bottom || bar(0,-3,3,2) || bar(5,-3,3,2); // Ё
        }
    }
};
}
