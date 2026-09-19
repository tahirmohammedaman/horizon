#include <cstdio>

#include "horizon/attacks.h"
#include "horizon/bitboard.h"
using namespace horizon;
int main() {
    bitboards::init();
    for (auto [name, m] : {std::pair{"Rook", RookMagics}, std::pair{"Bishop", BishopMagics}}) {
        printf("constexpr Bitboard %sMagicNumbers[SQUARE_NB] = {\n", name);
        for (int s = 0; s < 64; ++s)
            printf("    0x%016llXULL,\n", (unsigned long long)m[s].magic);
        printf("};\n\n");
    }
}
