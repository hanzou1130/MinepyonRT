#include <assert.h>
#include <stdint.h>

static volatile uint32_t testCmp;
static volatile uint16_t testEic;
static volatile uint8_t testTe;
static volatile uint8_t testTs;
static volatile uint8_t testTt;
static volatile uint8_t testCtl;
static uint8_t stopTimeout;
static uint8_t startTimeout;

static volatile uint8_t *TestReg8(uint32_t address)
{
    switch (address)
    {
        case 0xFFD70010UL:
            testTe = (testTt == 0U || stopTimeout != 0U ||
                      (testTs != 0U && startTimeout == 0U)) ? 1U : 0U;
            return &testTe;
        case 0xFFD70014UL: return &testTs;
        case 0xFFD70018UL: return &testTt;
        case 0xFFD70020UL: return &testCtl;
        default: assert(0); return &testTe;
    }
}

static volatile uint16_t *TestReg16(uint32_t address)
{
    assert(address == 0xFFFFB0A8UL);
    return &testEic;
}

static volatile uint32_t *TestReg32(uint32_t address)
{
    assert(address == 0xFFD70000UL);
    return &testCmp;
}

#define OSTM_REG8(address) (*TestReg8(address))
#define OSTM_REG16(address) (*TestReg16(address))
#define OSTM_REG32(address) (*TestReg32(address))
#include "../src/MCAL/OSTM.c"

static void ResetRegisters(void)
{
    testCmp = 0U;
    testEic = 0x1081U;
    testTe = 1U;
    testTs = 0U;
    testTt = 0U;
    testCtl = 0xFFU;
    stopTimeout = 0U;
    startTimeout = 0U;
}

int main(void)
{
    ResetRegisters();
    assert(OSTM0_Start(59999UL) == OSTM_RESULT_OK);
    assert(testTt == 1U && testTs == 1U);
    assert(testCtl == 0U && testCmp == 59999UL);
    assert(testEic == 0x0041U);
    testEic = 0x10C1U;
    OSTM0_ClearInterrupt();
    assert(testEic == 0x00C1U);

    ResetRegisters();
    stopTimeout = 1U;
    assert(OSTM0_Start(123U) == OSTM_RESULT_TIMEOUT);
    assert(testTt == 1U && testTs == 0U);
    assert(testCmp == 0U && testEic == 0x1081U);

    ResetRegisters();
    startTimeout = 1U;
    assert(OSTM0_Start(123U) == OSTM_RESULT_TIMEOUT);
    assert(testTt == 1U && testTs == 1U);
    assert(testCmp == 123U && testEic == 0x00C1U);
    return 0;
}
