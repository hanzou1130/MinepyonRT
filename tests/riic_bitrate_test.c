#include <assert.h>
#include <stdint.h>

#include "../src/MCAL/RIIC.c"

int main(void)
{
    uint32_t cks;
    uint32_t br;

    RIIC0_CalculateBitRate(555556UL, &cks, &br);
    assert(cks == 1UL && br == 15UL);
    assert((RIIC_INTERNAL_CLOCK_HZ >> cks) == 20000000UL);
    assert(2UL * (br + 3UL) == 36UL);

    RIIC0_CalculateBitRate(100000UL, &cks, &br);
    assert(cks == 3UL && br == 22UL);

    RIIC0_CalculateBitRate(1000000UL, &cks, &br);
    assert(cks == 0UL && br == 16UL);

    RIIC0_CalculateBitRate(555000UL, &cks, &br);
    assert(cks == 1UL && br == 16UL);
    return 0;
}
