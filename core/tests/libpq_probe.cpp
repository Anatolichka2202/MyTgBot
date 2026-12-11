#include <libpq-fe.h>
#include <iostream>

int main() {
    const int version = PQlibVersion();
    const bool thread_safe = PQisthreadsafe() != 0;
    std::cout << "libpq=" << version << " thread_safe=" << thread_safe << '\n';
    return version >= 160000 && thread_safe ? 0 : 1;
}
