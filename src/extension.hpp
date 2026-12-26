#pragma once

#include "bellfoundry/bell.hpp"
#include "profiles.hpp"

#include <cmath>
#include <iterator>

namespace bellfoundry::profiles {

// A reduced, dispersive shell, not a mesh solution. For angular order n
// and axial index m, k² = n² + (π R m / H)². Interpolate between flexural
// (quadratic) and shear-limited (linear) dispersion. Match the scale to the
// final rim partial of the hand-voiced template.
struct Extension {
    Partial partial;
    Family family;
    double zone = 0, width = 0;
};

inline Extension higher(unsigned index, bool tall) noexcept {
    const double axial = tall ? 1.34 : 1.78;
    const double shear = tall ? .009 : .0025;
    const auto& anchor = tall ? temple[std::size(temple)-1] : western[std::size(western)-1];
    const double ref = anchor.order * anchor.order;
    auto bend = [&](double k2) {
        return anchor.ratio * (k2 / ref) * std::sqrt((1 + shear*ref) / (1 + shear*k2));
    };

    // One repeatable slice through the lattice per 32 doublets. We sample
    // all four branches early instead of filling the bank with one at a time.
    const unsigned band = index / 32, slot = index % 32;
    unsigned n;
    double m, ratio, gain, sustain, zone = 0, width = 0;
    Family family;
    if (slot == 0) {
        family = Family::Rim;
        n = anchor.order + 1 + band;
        m = anchor.vertical + .038 * (1 + band);
        ratio = bend(n*n);
        gain = .31;
        sustain = .82;
    } else if (slot <= 4) {
        family = Family::Axial;
        n = 2 + 4*(band%2) + slot-1;
        m = 4.35 + band/2;
        ratio = bend(n*n + axial*axial*m*m);
        gain = .095;
        sustain = 1.85;
    } else if (slot <= 8) {
        // Local flexure of the lip, sound bow, shoulder and crown. Smaller
        // effective radii raise the frequencies; narrower zones concentrate
        // the excitation closer to the strike point.
        constexpr double centers[] = {.975, .872, .52, .28};
        constexpr double widths[] = {.054, .093, .12, .085};
        constexpr double stiffness[] = {.90, 1.14, 1.46, 1.82};
        const unsigned z = slot-5;
        family = Family::Local;
        n = 4 + band;
        m = 0;
        zone = centers[z];
        width = widths[z];
        ratio = stiffness[z] * bend(n*n + 48.);
        gain = .145;
        sustain = .33;
    } else {
        family = Family::Shell;
        n = 10 + band;
        m = slot - 8.35;
        ratio = bend(n*n + axial*axial*m*m);
        gain = .080;
        sustain = .97;
    }
    // High orders have smaller radiating patches and more loss per second.
    const double life = .032 + sustain / (1 + std::pow(ratio/14., 1.65));
    return {{ratio, gain/std::sqrt(1 + ratio/48.), life, n, m}, family, zone, width};
}

} // namespace bellfoundry::profiles
