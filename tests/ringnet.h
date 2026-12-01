/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Copyright (c) 2026 John Cairns <john@2ad.com>
 */
/*
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA
 */

/*
 * The control net of a torus, for a test that needs a PatchMesh that closes
 * geometrically when periodic in both axes: nu points around a ring of radius 2
 * for each of nv positions around a tube of radius 0.5, u-fastest.
 */

#pragma once

#include <cmath>
#include <numbers>
#include <vector>

#include "ri.h"

inline constexpr RtFloat kMajorRadius = 2.0;
inline constexpr RtFloat kMinorRadius = 0.5;
inline constexpr auto kFullTurn = 2.0 * std::numbers::pi;

inline std::vector<RtFloat> ringNet(RtInt nu, RtInt nv) {
  auto net = std::vector<RtFloat>();
  for (auto j = 0; j < nv; ++j) {
    const auto phi = kFullTurn * j / nv;
    for (auto i = 0; i < nu; ++i) {
      const auto theta = kFullTurn * i / nu;
      const auto radius = kMajorRadius + kMinorRadius * std::cos(phi);
      net.push_back(static_cast<RtFloat>(radius * std::cos(theta)));
      net.push_back(static_cast<RtFloat>(radius * std::sin(theta)));
      net.push_back(static_cast<RtFloat>(kMinorRadius * std::sin(phi)));
    }
  }
  return net;
}
