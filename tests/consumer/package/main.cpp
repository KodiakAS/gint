#include <gint/gint.h>

#include "../version_contract.h"

int main()
{
    const gint::UInt128 value = 42;
    return value / 2 == gint::UInt128(21) ? 0 : 1;
}
