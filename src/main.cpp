#include "app.hpp"
#include "self_test.hpp"
#include <cstring>

int main(int argc, char **argv)
{
    if (argc == 2 && std::strcmp(argv[1], "--hil-self-test") == 0) return run_self_test();
    return cm0_app_run(argc, argv, cm0_app_get_descriptor());
}
