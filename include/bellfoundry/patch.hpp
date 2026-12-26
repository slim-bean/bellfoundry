#pragma once

#include "instrument.hpp"

namespace bellfoundry {

struct Patch {
    Design design;
    Strike strike;
    Space space = Space::Dry;
    Family family = Family::All;
};

constexpr Patch presets[] = {
    {},
    {{Profile::Carillon, Alloy::Bronze, 329.627557, 1, .72, 1924},
     {Mallet::Steel, 1.9, .92, 0}, Space::Tower},
    {{Profile::Temple, Alloy::Bronze, 110, 1, 1.15, 1532, 48},
     {Mallet::Wood, 2.8, .79, 0}, Space::Dry},
};

} // namespace bellfoundry
