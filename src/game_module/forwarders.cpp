// Module builds: src/game's direct tail calls into generated code go through the module's table.
#include "halogen_grind.h"

namespace
{
void forward(uint32_t address, uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    halogen::grind::generatedFunction(address)(rdram, ctx, runtime);
}
} // namespace

void blockFree__FPv_0x1447d8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    forward(0x1447d8u, rdram, ctx, runtime);
}

void subfontPrintu__FiiPUsi_0x173408(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    forward(0x173408u, rdram, ctx, runtime);
}

void remove__10MGWorldmapP12MegatileInstii_0x2640a0(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
{
    forward(0x2640a0u, rdram, ctx, runtime);
}
