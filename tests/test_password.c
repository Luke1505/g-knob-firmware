#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "password.h"

int main(void)
{
    uint8_t rnd[AP_PASS_LEN];
    char out[AP_PASS_LEN + 1];
    assert(AP_PASS_LEN >= 12);
    assert(strlen(AP_PASS_ALPHABET) == 32); // 5 Bit je Zeichen ohne Verzerrung, zusammen >= 60 Bit
    assert(!strpbrk(AP_PASS_ALPHABET, "0o1l")); // keine Verwechslungen beim Abtippen
    for (int v = 0; v < 256; v++) {
        memset(rnd, v, sizeof rnd);
        ap_password_from_random(rnd, out);
        assert(strlen(out) == AP_PASS_LEN);
        assert(out[0] == AP_PASS_ALPHABET[v % 32]);
    }
    puts("OK");
    return 0;
}
