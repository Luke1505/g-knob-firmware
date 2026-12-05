#include <assert.h>
#include <stdio.h>
#include "origin.h"

int main(void)
{
    assert(host_is_self("192.168.1.5", "192.168.1.5"));
    assert(host_is_self("192.168.1.5:80", "192.168.1.5"));
    assert(!host_is_self("evil.example", "192.168.1.5"));   // fremder Name, z. B. DNS-Rebinding
    assert(!host_is_self("192.168.1.50", "192.168.1.5"));
    assert(!host_is_self("192.168.1.5.evil", "192.168.1.5"));
    assert(!host_is_self("192.168.1.5:8080", "192.168.1.5"));
    assert(!host_is_self("", ""));                          // ohne IP nie
    puts("OK");
    return 0;
}
