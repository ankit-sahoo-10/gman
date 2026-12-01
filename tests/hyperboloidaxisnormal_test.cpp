/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Copyright (c) 2026 Ankit Sahoo <fkinggenie@gmail.com>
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
 * GMANHyperboloid::getNormal where the segment ends on the z axis.
 * Hyperboloid [1 0 0] [0 0 1] 360 sweeps the same surface as Cone 1 1 360,
 * so the two agree on the normal at every (u, v), the apex at v == 1
 * included, where the hyperboloid's dP/du vanishes.
 */

#include <cmath>
#include <string>

#include "check.h"
#include "gmanparameterlist.h"
#include "gmanprimitives.h"
#include "gmanvector.h"

namespace {

constexpr RtFloat kTolerance = 1e-5f;

bool isUnit(GMANVector const& n) { return std::fabs(n.dot(n) - 1.0f) <= kTolerance; }

bool sameDirection(GMANVector const& a, GMANVector const& b) {
  return std::fabs(a.getX() - b.getX()) <= kTolerance && std::fabs(a.getY() - b.getY()) <= kTolerance &&
         std::fabs(a.getZ() - b.getZ()) <= kTolerance;
}

std::string at(double u, double v) { return " at u=" + std::to_string(u) + " v=" + std::to_string(v); }

constexpr double kUs[] = {0.0, 0.125, 0.3, 0.5, 0.75, 0.9};
constexpr double kVs[] = {0.0, 0.25, 0.5, 0.75, 0.99, 1.0};

void testMatchesConeWithApexAtPoint2() {
  auto pl = GMANParameterList();
  RtPoint p1 = {1.0, 0.0, 0.0};
  RtPoint p2 = {0.0, 0.0, 1.0};
  auto hyperboloid = GMANHyperboloid(p1, p2, 360.0, pl);
  auto cone = GMANCone(1.0, 1.0, 360.0, pl);

  for (auto u : kUs) {
    for (auto v : kVs) {
      const auto n = hyperboloid.getNormal(u, v);
      check(isUnit(n), "apex at point2: unit normal" + at(u, v));
      check(sameDirection(n, cone.getNormal(u, v)), "apex at point2: matches the cone's normal" + at(u, v));
    }
  }
}

// The same cone traced from the apex: v runs the other way, so dP/dv and
// the normal flip, and the on-axis end is point1's.
void testMatchesConeWithApexAtPoint1() {
  auto pl = GMANParameterList();
  RtPoint p1 = {0.0, 0.0, 1.0};
  RtPoint p2 = {1.0, 0.0, 0.0};
  auto hyperboloid = GMANHyperboloid(p1, p2, 360.0, pl);
  auto cone = GMANCone(1.0, 1.0, 360.0, pl);

  for (auto u : kUs) {
    for (auto v : kVs) {
      const auto n = hyperboloid.getNormal(u, v);
      check(isUnit(n), "apex at point1: unit normal" + at(u, v));
      check(sameDirection(n, -cone.getNormal(u, 1.0 - v)),
            "apex at point1: matches the cone's normal, reversed" + at(u, v));
    }
  }
}

} // namespace

int main() {
  testMatchesConeWithApexAtPoint2();
  testMatchesConeWithApexAtPoint1();
  return checkSummary("hyperboloid axis normal tests passed");
}
