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
 * The z-buffer's dicer gives every vertex a parametric surface closes or
 * collapses onto one position, bit for bit. Each case dices one primitive
 * through GMANRasterPrimitiveFactory, once under the identity and once under
 * a rotation, a non-uniform scale and a translation, and walks the vertex
 * chain, vertex (i, j) at index 17 * i + j. A full sweep's closing column
 * equals its first, a collapsed row holds one point, and a surface that does
 * not close or collapse an edge keeps it apart. A welded vertex keeps its own
 * normal, and every face holds a unit normal that, on a collapsed edge, points
 * the way a face normal points on the rest of the surface.
 */

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "gmanattributes.h"
#include "gmandictionary.h"
#include "gmanface.h"
#include "gmanmatrix4.h"
#include "gmanobject.h"
#include "gmanoptions.h"
#include "gmanowned.h"
#include "gmanparameterlist.h"
#include "gmanpoint.h"
#include "gmanprimitive.h"
#include "gmanprimitives.h"
#include "gmanrasterprimitivefactory.h"
#include "gmanvector.h"
#include "gmanvertex.h"
#include "maketransform.h"
#include "ri.h"

namespace {

constexpr auto kSegments = gman::kParametricDiceCount;
constexpr auto kSide = kSegments + 1;
constexpr auto kHalf = kSegments / 2;
constexpr double kUnitTolerance = 1e-4;
constexpr double kApart = 0.5;
constexpr double kSeparated = 1e-2;
constexpr double kInward = -0.9;
constexpr RtFloat kMajorRadius = 2.0;
constexpr RtFloat kMinorRadius = 0.5;
constexpr auto kFullTurn = 2.0 * std::numbers::pi;
constexpr RtInt kBSplineStep = 1;
constexpr RtInt kBezierMeshDim = 6;
constexpr RtInt kRingMeshDim = 4;

struct Diced {
  gman::Owned<GMANPrimitive> primitive;
  std::vector<GMANVertex*> vertices;
  std::vector<GMANFace*> faces;

  GMANVertex const& at(int i, int j) const { return *vertices[kSide * i + j]; }
  GMANFace const& face(int i, int j) const { return *faces[kSegments * i + j]; }
};

struct Placement {
  std::string name;
  GMANMatrix4 matrix;
};

std::vector<Placement> placements() {
  const auto identity = GMANMatrix4();
  const auto transformed = gman::scale<RtFloat>(1.0, 2.0, 0.5) * gman::rot<RtFloat>(30.0, 1.0, 1.0, 0.0) *
                           gman::trans<RtFloat>(0.3, -0.2, 1.5);
  return {{"identity", identity}, {"transformed", transformed}};
}

Diced collect(gman::Owned<GMANPrimitive> primitive) {
  Diced diced;
  auto* object = dynamic_cast<GMANObject*>(primitive.get());
  if (object == nullptr) {
    return diced;
  }
  for (auto* vertex = object->getVert(); vertex != nullptr; vertex = vertex->getNext()) {
    diced.vertices.push_back(vertex);
  }
  for (auto* face = object->getBody()->getSurface()->getFace(); face != nullptr; face = face->getNext()) {
    diced.faces.push_back(face);
  }
  diced.primitive = std::move(primitive);
  return diced;
}

using Maker = std::function<gman::Owned<GMANPrimitive>(GMANRasterPrimitiveFactory&, GMANOptions const&,
                                                       GMANAttributes const&, GMANTransform const&)>;

Diced dice(Maker const& make, GMANMatrix4 const& matrix, GMANAttributes const& attr = GMANAttributes()) {
  GMANRasterPrimitiveFactory factory;
  const GMANOptions options;
  return collect(make(factory, options, attr, makeTransform(matrix)));
}

struct Surface {
  std::string name;
  Maker make;
  GMANAttributes attr;
};

Maker sphere(RtFloat zmin, RtFloat zmax, RtFloat thetamax) {
  return [=](auto& factory, auto const& options, auto const& attr, auto const& transform) {
    return factory.getRSSphere(1.0, zmin, zmax, thetamax, GMANParameterList(), options, attr, transform);
  };
}

Maker cone(RtFloat thetamax) {
  return [=](auto& factory, auto const& options, auto const& attr, auto const& transform) {
    return factory.getRSCone(1.0, 1.0, thetamax, GMANParameterList(), options, attr, transform);
  };
}

Maker cylinder(RtFloat thetamax) {
  return [=](auto& factory, auto const& options, auto const& attr, auto const& transform) {
    return factory.getRSCylinder(1.0, 0.0, 1.0, thetamax, GMANParameterList(), options, attr, transform);
  };
}

Maker disk(RtFloat thetamax) {
  return [=](auto& factory, auto const& options, auto const& attr, auto const& transform) {
    return factory.getRSDisk(0.0, 1.0, thetamax, GMANParameterList(), options, attr, transform);
  };
}

Maker paraboloid(RtFloat zmin, RtFloat thetamax) {
  return [=](auto& factory, auto const& options, auto const& attr, auto const& transform) {
    return factory.getRSParaboloid(1.0, zmin, 1.0, thetamax, GMANParameterList(), options, attr, transform);
  };
}

Maker hyperboloid(RtFloat tipX, RtFloat tipY, RtFloat thetamax) {
  return [=](auto& factory, auto const& options, auto const& attr, auto const& transform) {
    RtPoint start = {1.0, 0.0, 0.0};
    RtPoint tip = {tipX, tipY, 1.0};
    return factory.getRSHyperboloid(start, tip, thetamax, GMANParameterList(), options, attr, transform);
  };
}

Maker torus(RtFloat thetamax) {
  return [=](auto& factory, auto const& options, auto const& attr, auto const& transform) {
    return factory.getRSTorus(2.0, 0.5, 0.0, 360.0, thetamax, GMANParameterList(), options, attr, transform);
  };
}

std::vector<RtFloat> ringNet(RtInt nu, RtInt nv) {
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

Maker patchMesh(RtToken type, RtInt nu, RtInt nv, bool uPeriodic, bool vPeriodic) {
  return [=](auto& factory, auto const& options, auto const& attr, auto const& transform) {
    auto net = ringNet(nu, nv);
    GMANDictionary dictionary;
    RtToken tokens[1] = {RI_P};
    RtPointer parms[1] = {net.data()};
    auto pl = GMANParameterList(dictionary, 1, tokens, parms, nu * nv, nu * nv, 1);
    return factory.getRSPatchMesh(type, nu, uPeriodic ? RI_PERIODIC : RI_NONPERIODIC, nv,
                                  vPeriodic ? RI_PERIODIC : RI_NONPERIODIC, pl, options, attr, transform);
  };
}

GMANAttributes bSplineBasis() {
  GMANAttributes attr;
  attr.setUVBasis(RiBSplineBasis, kBSplineStep, RiBSplineBasis, kBSplineStep);
  return attr;
}

GMANAttributes bezierBasis() {
  GMANAttributes attr;
  attr.setUVBasis(RiBezierBasis, 3, RiBezierBasis, 3);
  return attr;
}

double length(GMANVector vector) { return vector.magnitude(); }

double distance(GMANPoint const& a, GMANPoint const& b) { return length(GMANVector(a, b)); }

void checkClosingColumn(std::string const& label, Diced const& diced) {
  auto equal = diced.vertices.size() == kSide * kSide;
  for (auto j = 0; equal && j <= kSegments; ++j) {
    equal = diced.at(kSegments, j).getLocation() == diced.at(0, j).getLocation();
  }
  check(equal, label + ": the closing column equals the first, vertex by vertex");
}

void checkClosingRow(std::string const& label, Diced const& diced) {
  auto equal = diced.vertices.size() == kSide * kSide;
  for (auto i = 0; equal && i <= kSegments; ++i) {
    equal = diced.at(i, kSegments).getLocation() == diced.at(i, 0).getLocation();
  }
  check(equal, label + ": the closing row equals the first, vertex by vertex");
}

void checkCollapsedRow(std::string const& label, Diced const& diced, int row) {
  auto equal = diced.vertices.size() == kSide * kSide;
  for (auto i = 0; equal && i <= kSegments; ++i) {
    equal = diced.at(i, row).getLocation() == diced.at(0, row).getLocation();
  }
  check(equal, label + ": row " + std::to_string(row) + " holds one position");
}

double rowSpread(Diced const& diced, int row) {
  auto spread = 0.0;
  for (auto i = 1; i <= kSegments; ++i) {
    spread = std::max(spread, distance(diced.at(i, row).getLocation(), diced.at(0, row).getLocation()));
  }
  return spread;
}

GMANVector transformedOutward(GMANMatrix4 const& matrix, double axisSign) {
  const auto x = gman::transformDirection(matrix, GMANVector(1.0, 0.0, 0.0));
  const auto y = gman::transformDirection(matrix, GMANVector(0.0, 1.0, 0.0));
  const auto outward = gman::transformDirection(matrix, GMANVector(0.0, 0.0, axisSign));
  auto normal = x.cross(y);
  normal.normalize();
  if (normal.dot(outward) < 0.0) {
    return -normal;
  }
  return normal;
}

bool finiteUnit(GMANVector const& normal) {
  return std::isfinite(normal.getX()) && std::isfinite(normal.getY()) && std::isfinite(normal.getZ()) &&
         std::fabs(length(normal) - 1.0) < kUnitTolerance;
}

void checkClosings(Placement const& placement) {
  const auto at = [&placement](std::string const& name) { return name + " (" + placement.name + ")"; };
  const auto& matrix = placement.matrix;

  checkClosingColumn(at("Sphere 1 -1 1 360"), dice(sphere(-1.0, 1.0, 360.0), matrix));
  checkClosingColumn(at("Cone 1 1 360"), dice(cone(360.0), matrix));
  checkClosingColumn(at("Cylinder 1 0 1 360"), dice(cylinder(360.0), matrix));
  checkClosingColumn(at("Hyperboloid (1,0,0) (1,0,1) 360"), dice(hyperboloid(1.0, 0.0, 360.0), matrix));
  checkClosingColumn(at("Hyperboloid (1,0,0) (0,0,1) 360"), dice(hyperboloid(0.0, 0.0, 360.0), matrix));
  checkClosingColumn(at("Paraboloid 1 0 1 360"), dice(paraboloid(0.0, 360.0), matrix));
  checkClosingColumn(at("Paraboloid 1 -1 1 360"), dice(paraboloid(-1.0, 360.0), matrix));
  checkClosingColumn(at("Disk 0 1 360"), dice(disk(360.0), matrix));

  const auto torusDiced = dice(torus(360.0), matrix);
  checkClosingColumn(at("Torus 2 0.5 0 360 360"), torusDiced);
  checkClosingRow(at("Torus 2 0.5 0 360 360"), torusDiced);

  const auto bilinear = dice(patchMesh(RI_BILINEAR, kRingMeshDim, kRingMeshDim, true, true), matrix);
  checkClosingColumn(at("PatchMesh bilinear periodic in u and v"), bilinear);
  checkClosingRow(at("PatchMesh bilinear periodic in u and v"), bilinear);

  const auto bezier = dice(patchMesh(RI_BICUBIC, kBezierMeshDim, kBezierMeshDim, true, true), matrix, bezierBasis());
  checkClosingColumn(at("PatchMesh bicubic bezier periodic in u and v"), bezier);
  checkClosingRow(at("PatchMesh bicubic bezier periodic in u and v"), bezier);

  const auto bSpline = dice(patchMesh(RI_BICUBIC, kRingMeshDim, kRingMeshDim, true, true), matrix, bSplineBasis());
  checkClosingColumn(at("PatchMesh bicubic b-spline periodic in u and v"), bSpline);
  checkClosingRow(at("PatchMesh bicubic b-spline periodic in u and v"), bSpline);
}

void checkCollapses(Placement const& placement) {
  const auto at = [&placement](std::string const& name) { return name + " (" + placement.name + ")"; };
  const auto& matrix = placement.matrix;

  const auto fullSphere = dice(sphere(-1.0, 1.0, 360.0), matrix);
  checkCollapsedRow(at("Sphere 1 -1 1 360"), fullSphere, 0);
  checkCollapsedRow(at("Sphere 1 -1 1 360"), fullSphere, kSegments);
  checkCollapsedRow(at("Cone 1 1 360"), dice(cone(360.0), matrix), kSegments);
  checkCollapsedRow(at("Disk 0 1 360"), dice(disk(360.0), matrix), 0);
  checkCollapsedRow(at("Paraboloid 1 0 1 360"), dice(paraboloid(0.0, 360.0), matrix), 0);
  checkCollapsedRow(at("Paraboloid 1 -1 1 360"), dice(paraboloid(-1.0, 360.0), matrix), 0);
  checkCollapsedRow(at("Hyperboloid (1,0,0) (0,0,1) 360"), dice(hyperboloid(0.0, 0.0, 360.0), matrix), kSegments);
}

void checkNothingWelds(Placement const& placement) {
  const auto at = [&placement](std::string const& name) { return name + " (" + placement.name + ")"; };
  const auto& matrix = placement.matrix;

  const auto partial = dice(sphere(-1.0, 1.0, 270.0), matrix);
  check(distance(partial.at(kSegments, kHalf).getLocation(), partial.at(0, kHalf).getLocation()) > kApart,
        at("Sphere 1 -1 1 270") + ": the closing column stays apart from the first at the equator");

  const auto band = dice(sphere(-0.5, 0.5, 360.0), matrix);
  check(rowSpread(band, 0) > kApart, at("Sphere 1 -0.5 0.5 360") + ": the v = 0 row stays spread");
  check(rowSpread(band, kSegments) > kApart, at("Sphere 1 -0.5 0.5 360") + ": the v = 1 row stays spread");

  const auto halfTorus = dice(torus(180.0), matrix);
  check(distance(halfTorus.at(kSegments, 0).getLocation(), halfTorus.at(0, 0).getLocation()) > kApart,
        at("Torus 2 0.5 0 360 180") + ": the closing column stays apart from the first");

  const auto uOnly =
      dice(patchMesh(RI_BICUBIC, kBezierMeshDim, kBezierMeshDim + 1, true, false), matrix, bezierBasis());
  checkClosingColumn(at("PatchMesh bicubic bezier periodic in u"), uOnly);
  check(distance(uOnly.at(0, kSegments).getLocation(), uOnly.at(0, 0).getLocation()) > kSeparated,
        at("PatchMesh bicubic bezier periodic in u") + ": the closing row stays apart from the first");
}

void checkVertexNormals(Placement const& placement) {
  const auto at = [&placement](std::string const& name) { return name + " (" + placement.name + ")"; };

  const auto apex = dice(cone(360.0), placement.matrix);
  const auto apexSeparation = length(apex.at(0, kSegments).getNormal() - apex.at(kHalf, kSegments).getNormal());
  check(apexSeparation > kApart, at("Cone 1 1 360") + ": apex vertices at u = 0 and u = 1/2 keep their own normals");

  const auto sphereDiced = dice(sphere(-1.0, 1.0, 360.0), placement.matrix);
  for (auto const& [row, axisSign] : {std::pair{0, -1.0}, std::pair{kSegments, 1.0}}) {
    const auto expected = transformedOutward(placement.matrix, axisSign);
    auto worst = 0.0;
    for (auto i = 0; i <= kSegments; ++i) {
      const auto normal = sphereDiced.at(i, row).getNormal();
      worst = std::max({worst, length(normal - expected), std::fabs(length(normal) - 1.0)});
    }
    check(worst < kUnitTolerance, at("Sphere 1 -1 1 360") + ": row " + std::to_string(row) +
                                      " vertex normals are unit and along the transformed axis, worst " +
                                      std::to_string(worst));
  }
}

void checkFaceNormals(std::string const& label, Diced const& diced, std::vector<int> const& fanRows) {
  auto unit = diced.faces.size() == kSegments * kSegments;
  for (auto const* face : diced.faces) {
    unit = unit && finiteUnit(face->getNormal());
  }
  check(unit, label + ": every face holds a finite normal of unit length");

  for (const auto row : fanRows) {
    const auto face = row == 0 ? 0 : kSegments - 1;
    const auto vertex = row;
    auto worst = -1.0;
    for (auto i = 0; i < kSegments; ++i) {
      worst = std::max<double>(worst, diced.face(i, face).getNormal().dot(diced.at(i, vertex).getNormal()));
    }
    check(worst < kInward, label + ": the fan on row " + std::to_string(row) +
                               " has normals opposing the collapsed vertex's, the largest dot is " +
                               std::to_string(worst));
  }
}

void checkFaces(Placement const& placement) {
  const auto at = [&placement](std::string const& name) { return name + " (" + placement.name + ")"; };

  checkFaceNormals(at("Sphere 1 -1 1 360"), dice(sphere(-1.0, 1.0, 360.0), placement.matrix), {0, kSegments});
  checkFaceNormals(at("Cone 1 1 360"), dice(cone(360.0), placement.matrix), {kSegments});
}

} // namespace

int main() {
  for (auto const& placement : placements()) {
    checkClosings(placement);
    checkCollapses(placement);
    checkNothingWelds(placement);
    checkVertexNormals(placement);
    checkFaces(placement);
  }
  return checkSummary("dicing welds what a surface closes and collapses");
}
