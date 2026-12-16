#include <shop/Catalog.h>

namespace shop {
GameState Catalog::InitialState()
{
    GameState state;
    state.cash = 1000000;
    state.revision = 1;
    Product bread{"bread", "Хлеб", 2000, 3500, 0};
    Product milk{"milk", "Молоко", 4000, 6500, 0};
    Product water{"water", "Вода", 1500, 2500, 0};
    state.products.push_back(bread);
    state.products.push_back(milk);
    state.products.push_back(water);
    return state;
}
}
