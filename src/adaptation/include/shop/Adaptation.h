#pragma once
#include <shop/Contracts.h>

namespace shop {
class Adaptation {
public:
    static void Validate(const DemandParameters& parameters);
    static std::vector<DemandWeight> Weights(const AdaptationSnapshot& snapshot);
    static DemandDay Learn(const DemandDay& facts);
};
}
