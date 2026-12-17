#pragma once
#include <shop/Contracts.h>

namespace shop {
class Simulation {
public:
    static RandomState InitialRandom();
    static CustomerBatch Customers(const std::vector<Product>& products, const RandomState& random);
};
}
