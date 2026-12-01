/* SPDX-License-Identifier: LGPL-2.1-or-later */

/* This is part of GMAN, a RenderMan-compatible renderer.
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
 * GMANParametric::edges() names the edges of the unit square a surface closes
 * onto each other or collapses to a point. Each case builds one primitive,
 * compares its declaration with the expected one field by field, and checks the
 * geometry both ways at the 17 grid values of the unit square: a declared edge's
 * evaluated points coincide within 1e-5, an undeclared one separates by more
 * than 1e-2. A wrong declaration in either direction fails one of the two.
 */

#include <algorithm>
#include <string>
#include <vector>

#include "check.h"
#include "gmanbasis.h"
#include "gmanmatrix4.h"
#include "gmanparameterlist.h"
#include "gmanpoint.h"
#include "gmanprimitives.h"
#include "gmanvector.h"
#include "ri.h"
#include "ringnet.h"

namespace {

constexpr auto kGridSegments = gman::kParametricDiceCount;
constexpr double kCoincident = 1e-5;
constexpr double kSeparated = 1e-2;
constexpr RtInt kBezierStep = 3;
constexpr RtInt kBSplineStep = 1;
constexpr RtInt kCatmullRomStep = 1;
constexpr RtInt kHermiteStep = 2;
constexpr RtInt kPowerStep = 4;
constexpr RtInt kSingleSubPatchDim = 4;
constexpr RtFloat kPerturbedWeight = 0.5;
constexpr RtInt kBezierPeriodicMeshDim = 6;
constexpr RtInt kBezierOpenMeshDim = 7;
constexpr RtInt kBSplineMeshDim = 4;
constexpr RtInt kBilinearMeshDim = 4;

double gridValue(int index) { return index / static_cast<double>(kGridSegments); }

double distance(GMANPoint const& a, GMANPoint const& b) { return GMANVector(a, b).magnitude(); }

double closingColumnGap(GMANParametric const& surface) {
  auto gap = 0.0;
  for (auto j = 0; j <= kGridSegments; ++j) {
    gap = std::max(gap, distance(surface.getLocation(1.0, gridValue(j)), surface.getLocation(0.0, gridValue(j))));
  }
  return gap;
}

double closingRowGap(GMANParametric const& surface) {
  auto gap = 0.0;
  for (auto i = 0; i <= kGridSegments; ++i) {
    gap = std::max(gap, distance(surface.getLocation(gridValue(i), 1.0), surface.getLocation(gridValue(i), 0.0)));
  }
  return gap;
}

double rowSpread(GMANParametric const& surface, double v) {
  auto spread = 0.0;
  for (auto i = 1; i <= kGridSegments; ++i) {
    spread = std::max(spread, distance(surface.getLocation(gridValue(i), v), surface.getLocation(0.0, v)));
  }
  return spread;
}

void checkClaim(std::string const& label, std::string const& edge, bool declared, double gap) {
  if (declared) {
    check(gap < kCoincident,
          label + ": the declared " + edge + " coincides, its largest gap is " + std::to_string(gap));
    return;
  }
  check(gap > kSeparated, label + ": the undeclared " + edge + " separates, its largest gap is " + std::to_string(gap));
}

void checkEdges(std::string const& label, GMANParametric const& surface, gman::ParametricEdges const& expected) {
  const auto edges = surface.edges();
  check(edges.uClosed == expected.uClosed, label + ": uClosed is " + (expected.uClosed ? "declared" : "not declared"));
  check(edges.vClosed == expected.vClosed, label + ": vClosed is " + (expected.vClosed ? "declared" : "not declared"));
  check(edges.vMinCollapsed == expected.vMinCollapsed,
        label + ": vMinCollapsed is " + (expected.vMinCollapsed ? "declared" : "not declared"));
  check(edges.vMaxCollapsed == expected.vMaxCollapsed,
        label + ": vMaxCollapsed is " + (expected.vMaxCollapsed ? "declared" : "not declared"));

  checkClaim(label, "closing column", edges.uClosed, closingColumnGap(surface));
  checkClaim(label, "closing row", edges.vClosed, closingRowGap(surface));
  checkClaim(label, "v = 0 row", edges.vMinCollapsed, rowSpread(surface, 0.0));
  checkClaim(label, "v = 1 row", edges.vMaxCollapsed, rowSpread(surface, 1.0));
}

void testSphere() {
  const GMANParameterList pl;
  checkEdges("Sphere 1 -1 1 360", GMANSphere(1.0, -1.0, 1.0, 360.0, pl),
             {.uClosed = true, .vMinCollapsed = true, .vMaxCollapsed = true});
  checkEdges("Sphere 1 -1 1 270", GMANSphere(1.0, -1.0, 1.0, 270.0, pl),
             {.vMinCollapsed = true, .vMaxCollapsed = true});
  checkEdges("Sphere 1 -1 1 -360", GMANSphere(1.0, -1.0, 1.0, -360.0, pl),
             {.uClosed = true, .vMinCollapsed = true, .vMaxCollapsed = true});
  checkEdges("Sphere 1 -0.5 0.5 360", GMANSphere(1.0, -0.5, 0.5, 360.0, pl), {.uClosed = true});
  checkEdges("Sphere 1 -0.5 1 360", GMANSphere(1.0, -0.5, 1.0, 360.0, pl), {.uClosed = true, .vMaxCollapsed = true});
}

void testConeCylinderDisk() {
  const GMANParameterList pl;
  checkEdges("Cone 1 1 360", GMANCone(1.0, 1.0, 360.0, pl), {.uClosed = true, .vMaxCollapsed = true});
  checkEdges("Cone 1 1 90", GMANCone(1.0, 1.0, 90.0, pl), {.vMaxCollapsed = true});
  checkEdges("Cylinder 1 0 1 360", GMANCylinder(1.0, 0.0, 1.0, 360.0, pl), {.uClosed = true});
  checkEdges("Cylinder 1 0 1 90", GMANCylinder(1.0, 0.0, 1.0, 90.0, pl), {});
  checkEdges("Disk 0 1 360", GMANDisk(0.0, 1.0, 360.0, pl), {.uClosed = true, .vMinCollapsed = true});
  checkEdges("Disk 0 1 90", GMANDisk(0.0, 1.0, 90.0, pl), {.vMinCollapsed = true});
}

void testParaboloid() {
  const GMANParameterList pl;
  checkEdges("Paraboloid 1 0 1 360", GMANParaboloid(1.0, 0.0, 1.0, 360.0, pl),
             {.uClosed = true, .vMinCollapsed = true});
  checkEdges("Paraboloid 1 0 1 90", GMANParaboloid(1.0, 0.0, 1.0, 90.0, pl), {.vMinCollapsed = true});
  checkEdges("Paraboloid 1 0.5 1 360", GMANParaboloid(1.0, 0.5, 1.0, 360.0, pl), {.uClosed = true});
  checkEdges("Paraboloid 1 -1 1 360", GMANParaboloid(1.0, -1.0, 1.0, 360.0, pl),
             {.uClosed = true, .vMinCollapsed = true});
}

void testHyperboloid() {
  const GMANParameterList pl;
  RtPoint onCircle = {1.0, 0.0, 0.0};
  RtPoint abovePoint = {1.0, 0.0, 1.0};
  RtPoint onAxisTop = {0.0, 0.0, 1.0};
  RtPoint onAxisBottom = {0.0, 0.0, 0.0};
  RtPoint tiltedTop = {0.5, 0.5, 1.0};
  checkEdges("Hyperboloid (1,0,0) (1,0,1) 360", GMANHyperboloid(onCircle, abovePoint, 360.0, pl), {.uClosed = true});
  checkEdges("Hyperboloid (1,0,0) (0,0,1) 360", GMANHyperboloid(onCircle, onAxisTop, 360.0, pl),
             {.uClosed = true, .vMaxCollapsed = true});
  checkEdges("Hyperboloid (0,0,0) (1,0,1) 360", GMANHyperboloid(onAxisBottom, abovePoint, 360.0, pl),
             {.uClosed = true, .vMinCollapsed = true});
  checkEdges("Hyperboloid (1,0,0) (0.5,0.5,1) 90", GMANHyperboloid(onCircle, tiltedTop, 90.0, pl), {});
}

void testTorus() {
  const GMANParameterList pl;
  checkEdges("Torus 2 0.5 0 360 360", GMANTorus(2.0, 0.5, 0.0, 360.0, 360.0, pl), {.uClosed = true, .vClosed = true});
  checkEdges("Torus 2 0.5 0 360 180", GMANTorus(2.0, 0.5, 0.0, 360.0, 180.0, pl), {.vClosed = true});
  checkEdges("Torus 2 0.5 0 180 360", GMANTorus(2.0, 0.5, 0.0, 180.0, 360.0, pl), {.uClosed = true});
  checkEdges("Torus 2 0.5 -180 180 360", GMANTorus(2.0, 0.5, -180.0, 180.0, 360.0, pl),
             {.uClosed = true, .vClosed = true});
}

RtInt bezierMeshDim(bool periodic) { return periodic ? kBezierPeriodicMeshDim : kBezierOpenMeshDim; }

std::string wrapName(bool periodic) { return periodic ? "periodic" : "nonperiodic"; }

RtToken wrapToken(bool periodic) { return periodic ? RI_PERIODIC : RI_NONPERIODIC; }

void testPatchMeshes() {
  const GMANParameterList pl;
  const GMANBasis bezier;
  const GMANBasis bSpline(GMANMatrix4(RiBSplineBasis), kBSplineStep, GMANMatrix4(RiBSplineBasis), kBSplineStep);

  for (const auto uPeriodic : {false, true}) {
    for (const auto vPeriodic : {false, true}) {
      const auto wraps = "u " + wrapName(uPeriodic) + " v " + wrapName(vPeriodic);
      const gman::ParametricEdges expected{.uClosed = uPeriodic, .vClosed = vPeriodic};

      auto bilinearNet = ringNet(kBilinearMeshDim, kBilinearMeshDim);
      check(gman::validBilinearMeshDim(kBilinearMeshDim), "bilinear mesh dimension is valid");
      checkEdges("PatchMesh bilinear " + wraps,
                 GMANPatchMesh(RI_BILINEAR, bilinearNet.data(), kBilinearMeshDim, wrapToken(uPeriodic),
                               kBilinearMeshDim, wrapToken(vPeriodic), pl),
                 expected);

      const auto bezierU = bezierMeshDim(uPeriodic);
      const auto bezierV = bezierMeshDim(vPeriodic);
      check(gman::validBicubicMeshDim(bezierU, uPeriodic, kBezierStep) &&
                gman::validBicubicMeshDim(bezierV, vPeriodic, kBezierStep),
            "bezier mesh dimensions are valid " + wraps);
      auto bezierNet = ringNet(bezierU, bezierV);
      checkEdges("PatchMesh bicubic bezier " + wraps,
                 GMANPatchMesh(RI_BICUBIC, bezierNet.data(), bezierU, wrapToken(uPeriodic), bezierV,
                               wrapToken(vPeriodic), bezier, pl),
                 expected);

      check(gman::validBicubicMeshDim(kBSplineMeshDim, uPeriodic, kBSplineStep) &&
                gman::validBicubicMeshDim(kBSplineMeshDim, vPeriodic, kBSplineStep),
            "b-spline mesh dimensions are valid " + wraps);
      auto bSplineNet = ringNet(kBSplineMeshDim, kBSplineMeshDim);
      checkEdges("PatchMesh bicubic b-spline " + wraps,
                 GMANPatchMesh(RI_BICUBIC, bSplineNet.data(), kBSplineMeshDim, wrapToken(uPeriodic), kBSplineMeshDim,
                               wrapToken(vPeriodic), bSpline, pl),
                 expected);
    }
  }
}

GMANBasis basisOf(RtBasis const& matrix, RtInt step) {
  return GMANBasis(GMANMatrix4(matrix), step, GMANMatrix4(matrix), step);
}

void checkBicubicMesh(std::string const& label, GMANBasis const& basis, RtInt nu, bool uPeriodic, RtInt nv,
                      bool vPeriodic, gman::ParametricEdges const& expected) {
  check(gman::validBicubicMeshDim(nu, uPeriodic, basis.getUStep()) &&
            gman::validBicubicMeshDim(nv, vPeriodic, basis.getVStep()),
        label + ": mesh dimensions are valid");
  auto net = ringNet(nu, nv);
  checkEdges(label,
             GMANPatchMesh(RI_BICUBIC, net.data(), nu, wrapToken(uPeriodic), nv, wrapToken(vPeriodic), basis,
                           GMANParameterList()),
             expected);
}

void testPatchMeshBases() {
  RtBasis bezierCopy;
  RtBasis perturbed;
  for (auto row = 0; row < 4; ++row) {
    for (auto column = 0; column < 4; ++column) {
      bezierCopy[row][column] = RiBezierBasis[row][column];
      perturbed[row][column] = RiBezierBasis[row][column];
    }
  }
  perturbed[3][0] = kPerturbedWeight;

  const auto ring = kSingleSubPatchDim;
  checkBicubicMesh("PatchMesh bicubic catmull-rom periodic in u", basisOf(RiCatmullRomBasis, kCatmullRomStep), ring,
                   true, ring, false, {.uClosed = true});
  checkBicubicMesh("PatchMesh bicubic hermite periodic in u", basisOf(RiHermiteBasis, kHermiteStep), ring, true, ring,
                   false, {.uClosed = true});
  checkBicubicMesh("PatchMesh bicubic power periodic in u", basisOf(RiPowerBasis, kPowerStep), ring, true, ring, false,
                   {});
  checkBicubicMesh("PatchMesh bicubic power periodic in v", basisOf(RiPowerBasis, kPowerStep), ring, false, ring, true,
                   {});
  checkBicubicMesh("PatchMesh bicubic bezier at step 1 periodic in u", basisOf(RiBezierBasis, kBSplineStep), ring, true,
                   ring, false, {});
  checkBicubicMesh("PatchMesh bicubic custom bezier matrix periodic in u", basisOf(bezierCopy, kBezierStep),
                   kBezierPeriodicMeshDim, true, ring, false, {.uClosed = true});
  checkBicubicMesh("PatchMesh bicubic perturbed bezier matrix periodic in u", basisOf(perturbed, kBezierStep),
                   kBezierPeriodicMeshDim, true, ring, false, {});

  const GMANBasis bezierThenPower(GMANMatrix4(RiBezierBasis), kBezierStep, GMANMatrix4(RiPowerBasis), kPowerStep);
  checkBicubicMesh("PatchMesh bicubic bezier in u and power in v, periodic in both", bezierThenPower,
                   kBezierPeriodicMeshDim, true, ring, true, {.uClosed = true});
}

void testPatchesAndNuPatch() {
  const GMANParameterList pl;
  RtFloat corners[12] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0};
  checkEdges("Patch bilinear", GMANPatch(RI_BILINEAR, corners, pl), {});

  auto grid = std::vector<RtFloat>();
  for (auto j = 0; j < 4; ++j) {
    for (auto i = 0; i < 4; ++i) {
      grid.insert(grid.end(), {static_cast<RtFloat>(i), static_cast<RtFloat>(j), 0.0});
    }
  }
  checkEdges("Patch bicubic", GMANPatch(RI_BICUBIC, grid.data(), GMANBasis(), pl), {});

  RtFloat knots[4] = {0, 0, 1, 1};
  RtFloat points[12] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0};
  checkEdges("NuPatch", GMANNuPatch(2, 2, knots, 0.0, 1.0, 2, 2, knots, 0.0, 1.0, points, false, pl), {});
}

} // namespace

int main() {
  testSphere();
  testConeCylinderDisk();
  testParaboloid();
  testHyperboloid();
  testTorus();
  testPatchMeshes();
  testPatchMeshBases();
  testPatchesAndNuPatch();
  return checkSummary("parametric surfaces declare the edges they close and collapse");
}
