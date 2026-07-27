#include "../include/mutator.h"


int randomRange(int n)
{
    if (n <= 0)
    {
        throw std::invalid_argument("n must be positive integer");
    }
    static std::random_device rd;
    static std::mt19937 gen(rd());
    std::uniform_int_distribution<> dist(0, n - 1);
    return dist(gen);
}
