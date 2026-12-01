/* SPDX-License-Identifier: LGPL-2.1-or-later */

/*---------------------------------------------------------
  Copyright (C) Lionel Joseph Lacour 2000, 2001
  December 2000  First release
  ---------------------------------------------------------
  Primitives datas storage.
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

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>
#include <numbers>
#include <vector>

#include <math.h>

#include "gmanbasis.h"
#include "gmanerror.h"
#include "gmanmath.h"
#include "gmanmatrix4.h"
#include "gmanparameterlist.h"
#include "gmanpoint.h"
#include "gmanprimitives.h"
#include "gmanvector.h"
#include "ri.h"

namespace {

constexpr RtFloat kFullSweepDegrees = 360.0;
constexpr RtInt kProbeMeshDim = 4;
constexpr std::size_t kProbeCoordinates = 3 * kProbeMeshDim * kProbeMeshDim;
constexpr std::array<RtFloat, 5> kProbeParameters = {0.0, 0.25, 0.5, 0.75, 1.0};

bool sweepsFully(RtFloat degrees) { return std::fabs(degrees) == kFullSweepDegrees; }

bool onAxis(GMANPoint const& p) { return p.getX() == 0.0 && p.getY() == 0.0; }

double clampedSine(RtFloat z, RtFloat radius) { return GMANClamp<double>(z / radius, -1.0, 1.0); }

struct StandardBasis {
  RtBasis const* matrix;
  RtInt step;
  bool joinsSubPatches;
};

// The five RISpec bases at their standard steps. Under each but the power basis
// the end of every sub-patch is the start of the next for the same control
// points; the power basis ends a sub-patch at the sum of its coefficients and
// starts the next at its constant term.
std::array<StandardBasis, 5> standardBases() {
  return {{{&RiBezierBasis, RI_BEZIERSTEP, true},
           {&RiBSplineBasis, RI_BSPLINESTEP, true},
           {&RiCatmullRomBasis, RI_CATMULLROMSTEP, true},
           {&RiHermiteBasis, RI_HERMITESTEP, true},
           {&RiPowerBasis, RI_POWERSTEP, false}}};
}

// Whether two bases give one point, bit for bit, over a grid of parameters on one
// sub-patch of a fixed control net.
bool evaluateAlike(GMANBasis const& a, GMANBasis const& b) {
  auto net = std::array<RtFloat, kProbeCoordinates>();
  for (auto k = std::size_t{0}; k < net.size(); k++) {
    net[k] = static_cast<RtFloat>(k + 1);
  }
  for (const auto u : kProbeParameters) {
    for (const auto v : kProbeParameters) {
      const auto pa = a.bicubicMesh(u, v, kProbeMeshDim, false, kProbeMeshDim, false, net.data());
      const auto pb = b.bicubicMesh(u, v, kProbeMeshDim, false, kProbeMeshDim, false, net.data());
      if (!(pa == pb)) {
        return false;
      }
    }
  }
  return true;
}

struct JoinedAxes {
  bool u = false;
  bool v = false;
};

// Which axes of a bicubic basis join each sub-patch to the next. GMANBasis keeps
// its matrices private, and the B-spline's, rounded to RtFloat, end a sub-patch
// a rounding from where the next starts, so a basis is recognised as a pair of
// standard ones by evaluating alike. A matrix or a step that is no standard
// pair's joins nothing.
JoinedAxes joinedAxes(GMANBasis const& basis) {
  const auto bases = standardBases();
  for (auto const& u : bases) {
    if (u.step != basis.getUStep()) {
      continue;
    }
    for (auto const& v : bases) {
      if (v.step != basis.getVStep()) {
        continue;
      }
      const auto standard = GMANBasis(GMANMatrix4(*u.matrix), u.step, GMANMatrix4(*v.matrix), v.step);
      if (evaluateAlike(basis, standard)) {
        return {u.joinsSubPatches, v.joinsSubPatches};
      }
    }
  }
  return {};
}

// Every quadric here differentiates its own getLocation and returns
// normalize(dP/du x dP/dv) -- the convention that makes the outward
// direction agree across primitives (verified sphere, cylinder and torus
// against their textbook closed forms).

void requireNonNegative(char const* name, RtInt count) {
  if (count < 0) {
    throw GMANError(RIE_RANGE, RIE_ERROR, std::format("Blobby: {} {} is negative", name, count).c_str());
  }
}

// GMANBasis::offset closes a periodic axis's wraparound with a single
// subtraction (`if (i>=nu) i-=nu`), which only lands the raw index back
// in [0,n) when that raw index stayed below 2n. A sub-patch's last
// control point sits at astart+3, and astart tops out at the final
// sub-patch's start, n-step (nbupatch-1 == n/step-1 sub-patches in), so
// the worst-case raw index offset() ever computes is n-step+3. Requiring
// that below 2n gives n > 3-step, i.e. n >= 4-step; n >= step is still
// needed so the axis has room for at least one sub-patch. Combined, the
// periodic axis's true lower bound is n >= max(step, 4-step) -- for
// step>=4 (e.g. RI_POWERSTEP) 4-step<=0, so n>=step alone already covers
// it; the max only bites at step==1 (b-spline, catmull-rom), where 4-step
// exceeds step.
bool validPeriodicBicubicMeshDim(RtInt n, RtInt step) {
  if (step < 1) {
    return false;
  }
  const auto minN = step > (4 - step) ? step : (4 - step);
  return n >= minN && n % step == 0;
}

} // namespace

namespace gman {

// A bicubic axis's control points divide into nbupatch sub-patches of
// `step` points each; GMANBasis::bicubicMesh computes that count as
// nu/uStep (periodic) or 1+(nu-4)/uStep (nonperiodic), both truncating
// integer division. Reject anything that formula would truncate: n%step
// (periodic) or (n-4)%step (nonperiodic) must be exactly zero, matching
// RISpec's own alignment rule for a PatchMesh's nu/nv, or a misaligned n
// would silently drop trailing control points and render a smaller mesh
// than the RIB asked for. n>=4 (nonperiodic) rules out the remaining case
// truncation hides there: a dimension too small for even one sub-patch,
// which the same integer division can otherwise round up to nbupatch>=1
// and read past the n points that actually exist. The periodic axis needs
// a second, tighter bound below -- see validPeriodicBicubicMeshDim.
bool validBicubicMeshDim(RtInt n, bool periodic, RtInt step) {
  if (periodic) {
    return validPeriodicBicubicMeshDim(n, step);
  }
  if (step < 1) {
    return false;
  }
  return n >= 4 && (n - 4) % step == 0;
}

// A bilinear sub-patch is one 2x2 block of corners; either axis needs at
// least two distinct control points to form one, wrapped or not.
bool validBilinearMeshDim(RtInt n) { return n >= 2; }

} // namespace gman

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_BLOBBY.CPP
///////////////////////////////////////////////////////////////////////////////////////////////

RtVoid GMANBlobby::copy(GMANBlobby const& b) {
  counter = b.counter;
  *counter += 1;
  nleaf = b.nleaf;
  code = b.code;
  nfloat = b.nfloat;
  floats = b.floats;
  nstrings = b.nstrings;
  strings = b.strings;
}
RtVoid GMANBlobby::destroy() {
  if ((*counter -= 1) == 0) {
    delete counter;
    delete[] code;
    delete[] floats;
    delete[] strings;
  }
}
GMANBlobby::GMANBlobby(RtInt nlf, RtInt ncd, RtInt cd[], RtInt nf, RtFloat f[], RtInt ns, RtString s[],
                       GMANParameterList p)
    : GMANPrimDatStorage(p) {
  requireNonNegative("nleaf", nlf);
  requireNonNegative("ncode", ncd);
  requireNonNegative("nfloat", nf);
  requireNonNegative("nstrings", ns);

  counter = new int;
  *counter = 1;

  nleaf = nlf;
  ncode = ncd;
  code = new RtInt[ncd];
  for (auto i = 0; i < ncd; i++)
    code[i] = cd[i];
  nfloat = nf;
  floats = new RtFloat[nf];
  for (auto i = 0; i < nf; i++)
    floats[i] = f[i];
  nstrings = ns;
  strings = new std::string[ns];
  for (auto i = 0; i < ns; i++)
    strings[i] = std::string(s[i]);
}
GMANBlobby::GMANBlobby(GMANBlobby const& b) : GMANPrimDatStorage(b) { copy(b); }
GMANBlobby::~GMANBlobby() { destroy(); }
GMANBlobby const& GMANBlobby::operator=(GMANBlobby const& b) {
  if (this != &b) {
    destroy();
    GMANPrimDatStorage* a1 = this;
    GMANPrimDatStorage const* a2 = &b;
    *a1 = *a2;
    copy(b);
  }
  return (*this);
}

///////////////////////////////////////////////////////////////////////////////
////  GMAN_CONE.CPP
///////////////////////////////////////////////////////////////////////////////
GMANPoint GMANCone::getLocation(double u, double v) const {
  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;

  const auto r = (1.0 - v) * radius;
  const auto x = r * cos(theta);
  const auto y = r * sin(theta);
  const auto z = v * height;

  return GMANPoint(x, y, z);
}

GMANVector GMANCone::getNormal(double u, double /*v*/) const {
  // Closed form from the cone's implicit surface x^2+y^2 = g(z)^2, with
  // g(z) = radius*(1 - z/height): gradient (2x, 2y, 2*g(z)*radius/height)
  // simplifies, after dividing out g(z), to (cos theta, sin theta,
  // radius/height) -- independent of the radial coordinate, so unlike the
  // parametric cross product dP/du x dP/dv it stays well-defined at the
  // apex (r=0), where du no longer moves the surface.
  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;

  auto n = GMANVector(cos(theta), sin(theta), radius / height);
  n.normalize();
  return n;
}

gman::ParametricEdges GMANCone::edges() const { return {.uClosed = sweepsFully(thetamax), .vMaxCollapsed = true}; }

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_CURVES.CPP
///////////////////////////////////////////////////////////////////////////////////////////////
RtVoid GMANCurves::copy(GMANCurves const& c) {
  type = c.type;
  ncurves = c.ncurves;
  nvertices = new RtInt[ncurves];
  for (auto i = 0; i < ncurves; i++)
    nvertices[i] = c.nvertices[i];
  wrap = c.wrap;
}

GMANCurves::GMANCurves(RtToken ty, RtInt nc, RtInt* nv, RtToken wr, GMANParameterList p) : GMANPrimDatStorage(p) {
  type = ty;
  ncurves = nc;
  nvertices = new RtInt[ncurves];
  for (auto i = 0; i < nc; i++)
    nvertices[i] = nv[i];
  wrap = wr;
}

GMANCurves::GMANCurves(GMANCurves const& c) : GMANPrimDatStorage(c) { copy(c); }

GMANCurves const& GMANCurves::operator=(GMANCurves const& c) {
  if (this != &c) {
    delete[] nvertices;
    GMANPrimDatStorage* a1 = this;
    GMANPrimDatStorage const* a2 = &c;
    *a1 = *a2;
    copy(c);
  }
  return (*this);
}

GMANCurves::~GMANCurves() { delete[] nvertices; }

///////////////////////////////////////////////////////////////////////////////
////  GMAN_CYLINDER.CPP
///////////////////////////////////////////////////////////////////////////////
GMANPoint GMANCylinder::getLocation(double u, double v) const {
  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;

  const auto x = radius * cos(theta);
  const auto y = radius * sin(theta);
  const auto z = zmin + (zmax - zmin) * v;

  return GMANPoint(x, y, z);
}

GMANVector GMANCylinder::getNormal(double u, double /*v*/) const {
  // A cylinder wall's outward normal is radial from the axis and does not
  // depend on z, so it is the same at every v: (cos theta, sin theta, 0).
  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;

  auto n = GMANVector(cos(theta), sin(theta), 0.0);
  n.normalize();
  return n;
}

gman::ParametricEdges GMANCylinder::edges() const { return {.uClosed = sweepsFully(thetamax)}; }

///////////////////////////////////////////////////////////////////////////////
////  GMAN_DISK.CPP
///////////////////////////////////////////////////////////////////////////////
GMANPoint GMANDisk::getLocation(double u, double v) const {
  // A flat plate at z=height: u sweeps the angle, v sweeps the radius out
  // from the center (v=0) to the rim (v=1), matching the theta convention
  // every other quadric here uses.
  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;
  const auto r = v * radius;
  const auto x = r * cos(theta);
  const auto y = r * sin(theta);

  return GMANPoint(x, y, height);
}

GMANVector GMANDisk::getNormal(double /*u*/, double /*v*/) const {
  // dP/du x dP/dv for this parameterization is (0, 0, -r*radius*dtheta/du);
  // the disk's normal is that direction's sign, constant everywhere since
  // the surface is flat.
  const auto n = GMANVector(0.0, 0.0, -1.0);
  return n;
}

gman::ParametricEdges GMANDisk::edges() const { return {.uClosed = sweepsFully(thetamax), .vMinCollapsed = true}; }

RtFloat GMANDisk::area() const {
  const auto clampedThetaMax = GMANMin(GMANMax((double)thetamax, 0.0), 360.0);
  const auto thetaMaxRadians = clampedThetaMax / 360.0 * 2.0 * std::numbers::pi;
  return (RtFloat)(0.5 * (double)radius * (double)radius * thetaMaxRadians);
}

GMANPoint GMANDisk::samplePoint(double u1, double u2, GMANVector& normal) const {
  const auto clampedThetaMax = GMANMin(GMANMax((double)thetamax, 0.0), 360.0);
  const auto thetaMaxRadians = clampedThetaMax / 360.0 * 2.0 * std::numbers::pi;
  const auto r = (double)radius * sqrt(u1);
  const auto theta = u2 * thetaMaxRadians;
  normal = GMANVector(0.0, 0.0, -1.0);
  return GMANPoint((RtFloat)(r * cos(theta)), (RtFloat)(r * sin(theta)), height);
}

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_GENERALPOLYGON.CPP
///////////////////////////////////////////////////////////////////////////////////////////////
RtVoid GMANGeneralPolygon::copy(GMANGeneralPolygon const& gp) {
  nloop = gp.nloop;
  nvert = new RtInt[nloop];
  for (auto i = 0; i < nloop; i++)
    nvert[i] = gp.nvert[i];
}

GMANGeneralPolygon::GMANGeneralPolygon(RtInt nl, RtInt nv[], GMANParameterList p) : GMANPrimDatStorage(p) {
  nloop = nl;
  nvert = new RtInt[nl];
  for (auto i = 0; i < nl; i++)
    nvert[i] = nv[i];
}

GMANGeneralPolygon::GMANGeneralPolygon(GMANGeneralPolygon const& gp) : GMANPrimDatStorage(gp) { copy(gp); }

GMANGeneralPolygon const& GMANGeneralPolygon::operator=(GMANGeneralPolygon const& gp) {
  if (this != &gp) {
    delete[] nvert;
    GMANPrimDatStorage* a1 = this;
    GMANPrimDatStorage const* a2 = &gp;
    *a1 = *a2;
    copy(gp);
  }
  return (*this);
}

GMANGeneralPolygon::~GMANGeneralPolygon() { delete[] nvert; }

///////////////////////////////////////////////////////////////////////////////
////  GMAN_HYPERBOLOID.CPP
///////////////////////////////////////////////////////////////////////////////
// A hyperboloid is the surface swept by rotating the segment point1..point2
// around the z axis. The segment's own point at parameter v need not lie in
// the x=0 half-plane, so the sweep adds theta to that point's own azimuth
// phi(v), not to a fixed 0: P(u,v) = ( r(v)*cos(phi(v)+theta),
// r(v)*sin(phi(v)+theta), z(v) ), r(v)=dist to axis, phi(v)=atan2(y,x).
GMANPoint GMANHyperboloid::getLocation(double u, double v) const {
  const auto xv = point1.getX() + v * (point2.getX() - point1.getX());
  const auto yv = point1.getY() + v * (point2.getY() - point1.getY());
  const auto zv = point1.getZ() + v * (point2.getZ() - point1.getZ());

  const auto r = sqrt(xv * xv + yv * yv);
  const auto phi = atan2(yv, xv);
  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;

  return GMANPoint(r * cos(phi + theta), r * sin(phi + theta), zv);
}

GMANVector GMANHyperboloid::getNormal(double u, double v) const {
  // dP/du x dP/dv is r * kt * (cos(phi+theta)*dz, sin(phi+theta)*dz,
  // -(cos(phi)*dx + sin(phi)*dy)), kt being the sweep in radians. Dividing
  // out r keeps the normal defined where the segment ends on the axis; kt's
  // sign keeps the orientation of the cross product.
  const auto dx = point2.getX() - point1.getX();
  const auto dy = point2.getY() - point1.getY();
  const auto dz = point2.getZ() - point1.getZ();

  const auto xv = point1.getX() + v * dx;
  const auto yv = point1.getY() + v * dy;

  // On the axis phi is undefined; the surface lies along d from point1's
  // end and along -d from point2's end.
  auto phi = std::atan2(yv, xv);
  if (xv == 0.0 && yv == 0.0)
    phi = std::atan2(dy, dx) + (v > 0.5 ? std::numbers::pi : 0.0);

  const auto kt = thetamax / 360.0 * 2.0 * std::numbers::pi;
  const auto angle = phi + u * kt;
  const auto orientation = kt < 0.0 ? -1.0 : 1.0;

  auto n = GMANVector(orientation * std::cos(angle) * dz, orientation * std::sin(angle) * dz,
                      -orientation * (std::cos(phi) * dx + std::sin(phi) * dy));
  n.normalize();
  return n;
}

gman::ParametricEdges GMANHyperboloid::edges() const {
  return {.uClosed = sweepsFully(thetamax), .vMinCollapsed = onAxis(point1), .vMaxCollapsed = onAxis(point2)};
}

namespace {

// Cox-de Boor basis functions and their first derivative, Piegl and
// Tiller, The NURBS Book, algorithms A2.1 (FindSpan) and A2.3
// (DersBasisFuns, here always called for one derivative). Spans are
// half-open, [U[i], U[i+1)), except the last, which closes on the right
// so u == U[n+1] still resolves to span n rather than falling off the
// knot vector.
int findSpan(int n, int p, double u, std::vector<RtFloat> const& U) {
  if (u >= U[n + 1]) {
    return n;
  }
  auto low = p;
  auto high = n + 1;
  auto mid = (low + high) / 2;
  while (u < U[mid] || u >= U[mid + 1]) {
    if (u < U[mid]) {
      high = mid;
    } else {
      low = mid;
    }
    mid = (low + high) / 2;
  }
  return mid;
}

// ders[0][0..p] are the p+1 nonzero basis functions at u over span; ders[1]
// their first derivative. nDeriv is always 1 here; carried as a parameter
// because A2.3 is written for the general case and specializing it by hand
// risks a transcription bug the book's own indices do not have.
void dersBasisFuns(int span, double u, int p, int nDeriv, std::vector<RtFloat> const& U,
                   std::vector<std::vector<double>>& ders) {
  auto ndu = std::vector<std::vector<double>>(p + 1, std::vector<double>(p + 1));
  auto left = std::vector<double>(p + 1);
  auto right = std::vector<double>(p + 1);
  ndu[0][0] = 1.0;
  for (auto j = 1; j <= p; j++) {
    left[j] = u - U[span + 1 - j];
    right[j] = U[span + j] - u;
    auto saved = 0.0;
    for (auto r = 0; r < j; r++) {
      ndu[j][r] = right[r + 1] + left[j - r];
      const auto temp = ndu[r][j - 1] / ndu[j][r];
      ndu[r][j] = saved + right[r + 1] * temp;
      saved = left[j - r] * temp;
    }
    ndu[j][j] = saved;
  }

  ders.assign(nDeriv + 1, std::vector<double>(p + 1, 0.0));
  for (auto j = 0; j <= p; j++) {
    ders[0][j] = ndu[j][p];
  }

  auto a = std::vector<std::vector<double>>(2, std::vector<double>(p + 1));
  for (auto r = 0; r <= p; r++) {
    auto s1 = 0;
    auto s2 = 1;
    a[0][0] = 1.0;
    for (auto k = 1; k <= nDeriv; k++) {
      auto d = 0.0;
      const auto rk = r - k;
      const auto pk = p - k;
      if (r >= k) {
        a[s2][0] = a[s1][0] / ndu[pk + 1][rk];
        d = a[s2][0] * ndu[rk][pk];
      }
      const auto j1 = (rk >= -1) ? 1 : -rk;
      const auto j2 = (r - 1 <= pk) ? k - 1 : p - r;
      for (auto j = j1; j <= j2; j++) {
        a[s2][j] = (a[s1][j] - a[s1][j - 1]) / ndu[pk + 1][rk + j];
        d += a[s2][j] * ndu[rk + j][pk];
      }
      if (r <= pk) {
        a[s2][k] = -a[s1][k - 1] / ndu[pk + 1][r];
        d += a[s2][k] * ndu[r][pk];
      }
      ders[k][r] = d;
      const auto tmp = s1;
      s1 = s2;
      s2 = tmp;
    }
  }

  auto factor = (double)p;
  for (auto k = 1; k <= nDeriv; k++) {
    for (auto j = 0; j <= p; j++) {
      ders[k][j] *= factor;
    }
    factor *= (p - k);
  }
}

} // namespace

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_NUPATCH.CPP
///////////////////////////////////////////////////////////////////////////////////////////////
GMANNuPatch::GMANNuPatch(RtInt nu, RtInt uorder, RtFloat uknot[], RtFloat umin, RtFloat umax, RtInt nv, RtInt vorder,
                         RtFloat vknot[], RtFloat vmin, RtFloat vmax, RtFloat* p, bool rational, GMANParameterList pl)
    : GMANPrimDatStorage(pl), nu(nu), uorder(uorder), uknot(uknot, uknot + nu + uorder), umin(umin), umax(umax), nv(nv),
      vorder(vorder), vknot(vknot, vknot + nv + vorder), vmin(vmin), vmax(vmax), rational(rational),
      cpts(p, p + (std::size_t)nu * nv * (rational ? 4 : 3)) {}

void GMANNuPatch::evaluate(double u, double v, GMANPoint& S, GMANVector& Su, GMANVector& Sv) const {
  const auto uu = umin + u * (umax - umin);
  const auto vv = vmin + v * (vmax - vmin);

  const auto spanU = findSpan(nu - 1, uorder - 1, uu, uknot);
  const auto spanV = findSpan(nv - 1, vorder - 1, vv, vknot);

  std::vector<std::vector<double>> Nu, Nv;
  dersBasisFuns(spanU, uu, uorder - 1, 1, uknot, Nu);
  dersBasisFuns(spanV, vv, vorder - 1, 1, vknot, Nv);

  const auto pntSize = rational ? 4 : 3;
  double A[4] = {0.0, 0.0, 0.0, 0.0};
  double Au[4] = {0.0, 0.0, 0.0, 0.0};
  double Av[4] = {0.0, 0.0, 0.0, 0.0};

  for (auto b = 0; b < vorder; b++) {
    const auto j = spanV - vorder + 1 + b;
    for (auto a = 0; a < uorder; a++) {
      const auto i = spanU - uorder + 1 + a;
      auto const* cp = &cpts[(std::size_t)pntSize * (i + nu * j)];
      const auto basis = Nu[0][a] * Nv[0][b];
      const auto basisU = Nu[1][a] * Nv[0][b];
      const auto basisV = Nu[0][a] * Nv[1][b];
      for (auto c = 0; c < pntSize; c++) {
        A[c] += basis * cp[c];
        Au[c] += basisU * cp[c];
        Av[c] += basisV * cp[c];
      }
    }
  }

  if (rational) {
    // Homogeneous "Pw": S = A/w; the quotient rule gives S_u = (A_u -
    // w_u*S)/w. RiNuPatchV rejects every non-positive "Pw" weight before
    // this evaluator ever runs, so w > 0 always -- no defensive guard here.
    const auto w = A[3];
    S = GMANPoint((RtFloat)(A[0] / w), (RtFloat)(A[1] / w), (RtFloat)(A[2] / w));
    Su = GMANVector((RtFloat)((Au[0] - Au[3] * S.getX()) / w), (RtFloat)((Au[1] - Au[3] * S.getY()) / w),
                    (RtFloat)((Au[2] - Au[3] * S.getZ()) / w));
    Sv = GMANVector((RtFloat)((Av[0] - Av[3] * S.getX()) / w), (RtFloat)((Av[1] - Av[3] * S.getY()) / w),
                    (RtFloat)((Av[2] - Av[3] * S.getZ()) / w));
  } else {
    S = GMANPoint((RtFloat)A[0], (RtFloat)A[1], (RtFloat)A[2]);
    Su = GMANVector((RtFloat)Au[0], (RtFloat)Au[1], (RtFloat)Au[2]);
    Sv = GMANVector((RtFloat)Av[0], (RtFloat)Av[1], (RtFloat)Av[2]);
  }
}

GMANPoint GMANNuPatch::getLocation(double u, double v) const {
  GMANPoint S;
  GMANVector Su, Sv;
  evaluate(u, v, S, Su, Sv);
  return S;
}

GMANVector GMANNuPatch::getNormal(double u, double v) const {
  GMANPoint S;
  GMANVector Su, Sv;
  evaluate(u, v, S, Su, Sv);

  auto n = Su.cross(Sv);
  n.normalize();
  return n;
}

gman::ParametricEdges GMANNuPatch::edges() const { return {}; }

///////////////////////////////////////////////////////////////////////////////
////  GMAN_PARABOLOID.CPP
///////////////////////////////////////////////////////////////////////////////
GMANPoint GMANParaboloid::getLocation(double u, double v) const {
  const auto theta = (RtFloat)(u * (thetamax / 360.0) * 2.0 * std::numbers::pi);
  const auto z = zmin + (zmax - zmin) * v;
  const auto ratio = z / zmax;
  if (ratio < 0.0)
    return GMANPoint(0.0, 0.0, (RtFloat)z);

  const auto factor = (RtFloat)(rmax * sqrt(ratio));
  const auto x = (RtFloat)(factor * cos(theta));
  const auto y = (RtFloat)(factor * sin(theta));

  return GMANPoint(x, y, (RtFloat)z);
}

GMANVector GMANParaboloid::getNormal(double u, double v) const {
  // The surface is r = rmax * sqrt(z / zmax), so dP/du x dP/dv is parallel to
  // (cos theta, sin theta, -dr/dz) with dr/dz = r / (2 z). Scaling that by
  // 1 / hypot(1, dr/dz) keeps the vector finite as z -> 0, where dr/dz
  // diverges and the limit is the axis; at z * zmax <= 0 no surface point
  // has a slope, and the axis direction stands in.
  const auto z = zmin + (zmax - zmin) * v;
  if (z * zmax <= 0.0)
    return GMANVector(0.0, 0.0, -1.0);

  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;
  const auto slope = rmax * sqrt(z / zmax) / (2.0 * z);
  const auto scale = 1.0 / std::hypot(1.0, slope);
  return GMANVector((RtFloat)(cos(theta) * scale), (RtFloat)(sin(theta) * scale), (RtFloat)(-slope * scale));
}

gman::ParametricEdges GMANParaboloid::edges() const {
  return {.uClosed = sweepsFully(thetamax), .vMinCollapsed = zmin == 0.0 || (double)zmin / zmax < 0.0};
}

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_PATCH.CPP
///////////////////////////////////////////////////////////////////////////////////////////////
GMANPatch::GMANPatch(RtToken pat, RtFloat* p, GMANParameterList pl) : GMANPrimDatStorage(pl), pt(pat), bicubic(false) {
  for (auto i = 0; i < 4; i++) {
    corner[i] = GMANPoint(p[3 * i], p[3 * i + 1], p[3 * i + 2]);
  }
}

GMANPatch::GMANPatch(RtToken pat, RtFloat* p, GMANBasis const& b, GMANParameterList pl)
    : GMANPrimDatStorage(pl), pt(pat), bicubic(true), basis(b) {
  for (auto i = 0; i < 48; i++) {
    cpts[i] = p[i];
  }
  cpts[48] = 0.0;
}

GMANPoint GMANPatch::getLocation(double u, double v) const {
  if (bicubic) {
    return basis.bicubic((RtFloat)u, (RtFloat)v, cpts);
  }

  const auto uu = (RtFloat)u;
  const auto vv = (RtFloat)v;
  const auto w00 = (1 - uu) * (1 - vv);
  const auto w10 = uu * (1 - vv);
  const auto w01 = (1 - uu) * vv;
  const auto w11 = uu * vv;

  return GMANPoint(w00 * corner[0].getX() + w10 * corner[1].getX() + w01 * corner[2].getX() + w11 * corner[3].getX(),
                   w00 * corner[0].getY() + w10 * corner[1].getY() + w01 * corner[2].getY() + w11 * corner[3].getY(),
                   w00 * corner[0].getZ() + w10 * corner[1].getZ() + w01 * corner[2].getZ() + w11 * corner[3].getZ());
}

GMANVector GMANPatch::getNormal(double u, double v) const {
  if (bicubic) {
    // GMANBasis::bicubic has no derivative of its own; central-difference
    // it instead. The evaluator is a cubic polynomial in u and v, defined
    // for any real argument, so sampling h past 0 or 1 needs no clamp.
    constexpr RtFloat h = (RtFloat)1.0e-4;
    const auto pu0 = basis.bicubic((RtFloat)(u - h), (RtFloat)v, cpts);
    const auto pu1 = basis.bicubic((RtFloat)(u + h), (RtFloat)v, cpts);
    const auto pv0 = basis.bicubic((RtFloat)u, (RtFloat)(v - h), cpts);
    const auto pv1 = basis.bicubic((RtFloat)u, (RtFloat)(v + h), cpts);
    auto dU = GMANVector(pu0, pu1);
    auto dV = GMANVector(pv0, pv1);

    // dU and dV carry a (2h) factor from the finite difference; crossing
    // them raw scales the result by (2h)^2 = 4e-8. Normalizing the
    // tangents first cancels the step-size factor before the cross
    // product. It does not fix the fixed step itself: at large
    // coordinate magnitudes, 2h times the true derivative can be smaller
    // than one ulp of the coordinate, so both finite-difference samples
    // come back bit-identical and a tangent underflows to exactly zero
    // regardless of normalization -- most of what survives this fix is
    // that (a step-size limit, not fixed here), not genuine surface
    // degeneracy. Either way, GMANVector::normalize on a zero-magnitude
    // vector returns it unchanged rather than dividing by zero, so the
    // normal stays finite.
    dU.normalize();
    dV.normalize();
    auto n = dU.cross(dV);
    n.normalize();
    return n;
  }

  const auto uu = (RtFloat)u;
  const auto vv = (RtFloat)v;

  const auto eu0 = GMANVector(corner[0], corner[1]); // P(1,0) - P(0,0)
  const auto eu1 = GMANVector(corner[2], corner[3]); // P(1,1) - P(0,1)
  const auto dU = eu0 * (1 - vv) + eu1 * vv;

  const auto ev0 = GMANVector(corner[0], corner[2]); // P(0,1) - P(0,0)
  const auto ev1 = GMANVector(corner[1], corner[3]); // P(1,1) - P(1,0)
  const auto dV = ev0 * (1 - uu) + ev1 * uu;

  auto n = dU.cross(dV);
  n.normalize();
  return n;
}

gman::ParametricEdges GMANPatch::edges() const { return {}; }

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_PATCHMESH.CPP
///////////////////////////////////////////////////////////////////////////////////////////////
GMANPatchMesh::GMANPatchMesh(RtToken pat, RtFloat* p, RtInt u, RtToken uw, RtInt v, RtToken vw, GMANParameterList pl)
    : GMANPrimDatStorage(pl), pt(pat), nu(u), uPeriodic(strcmp(uw, RI_PERIODIC) == 0), nv(v),
      vPeriodic(strcmp(vw, RI_PERIODIC) == 0), bicubic(false), cpts(p, p + (std::size_t)u * v * 3) {}

GMANPatchMesh::GMANPatchMesh(RtToken pat, RtFloat* p, RtInt u, RtToken uw, RtInt v, RtToken vw, GMANBasis const& b,
                             GMANParameterList pl)
    : GMANPrimDatStorage(pl), pt(pat), nu(u), uPeriodic(strcmp(uw, RI_PERIODIC) == 0), nv(v),
      vPeriodic(strcmp(vw, RI_PERIODIC) == 0), bicubic(true), basis(b), cpts(p, p + (std::size_t)u * v * 3) {}

GMANPoint GMANPatchMesh::point(RtInt i, RtInt j) const {
  auto const* p = &cpts[3 * (i + nu * j)];
  return GMANPoint(p[0], p[1], p[2]);
}

// Same sub-patch selection as GMANBasis::bicubicMesh (see its own comment):
// clamp the raw sub-patch index into the valid range and let newU/newV
// carry the overshoot, so u==1.0 lands on the trailing edge of the last
// sub-patch rather than the leading edge of one that does not exist.
void GMANPatchMesh::bilinearPatch(double u, double v, GMANPoint& p00, GMANPoint& p10, GMANPoint& p01, GMANPoint& p11,
                                  RtFloat& newU, RtFloat& newV) const {
  const auto nbupatch = uPeriodic ? nu : nu - 1;
  const auto nbvpatch = vPeriodic ? nv : nv - 1;

  auto patchUStart = (RtInt)floor(u * nbupatch);
  if (patchUStart < 0) {
    patchUStart = 0;
  } else if (patchUStart >= nbupatch) {
    patchUStart = nbupatch - 1;
  }
  auto patchVStart = (RtInt)floor(v * nbvpatch);
  if (patchVStart < 0) {
    patchVStart = 0;
  } else if (patchVStart >= nbvpatch) {
    patchVStart = nbvpatch - 1;
  }

  newU = (RtFloat)(u * nbupatch - patchUStart);
  newV = (RtFloat)(v * nbvpatch - patchVStart);

  const auto u1 = (patchUStart + 1 >= nu) ? patchUStart + 1 - nu : patchUStart + 1;
  const auto v1 = (patchVStart + 1 >= nv) ? patchVStart + 1 - nv : patchVStart + 1;

  p00 = point(patchUStart, patchVStart);
  p10 = point(u1, patchVStart);
  p01 = point(patchUStart, v1);
  p11 = point(u1, v1);
}

GMANPoint GMANPatchMesh::getLocation(double u, double v) const {
  if (bicubic) {
    return basis.bicubicMesh((RtFloat)u, (RtFloat)v, nu, uPeriodic, nv, vPeriodic, cpts.data());
  }

  GMANPoint p00, p10, p01, p11;
  RtFloat newU, newV;
  bilinearPatch(u, v, p00, p10, p01, p11, newU, newV);

  const auto w00 = (1 - newU) * (1 - newV);
  const auto w10 = newU * (1 - newV);
  const auto w01 = (1 - newU) * newV;
  const auto w11 = newU * newV;

  return GMANPoint(w00 * p00.getX() + w10 * p10.getX() + w01 * p01.getX() + w11 * p11.getX(),
                   w00 * p00.getY() + w10 * p10.getY() + w01 * p01.getY() + w11 * p11.getY(),
                   w00 * p00.getZ() + w10 * p10.getZ() + w01 * p01.getZ() + w11 * p11.getZ());
}

GMANVector GMANPatchMesh::getNormal(double u, double v) const {
  if (bicubic) {
    // Mirrors GMANPatch::getNormal's bicubic branch: normalize each
    // central-differenced tangent before crossing, cancelling the (2h)
    // step-size factor. Its own comment records why the fixed step still
    // underflows at large coordinate magnitudes -- unfixed here for the
    // same reason.
    constexpr RtFloat h = (RtFloat)1.0e-4;
    auto const* pts = cpts.data();
    const auto pu0 = basis.bicubicMesh((RtFloat)(u - h), (RtFloat)v, nu, uPeriodic, nv, vPeriodic, pts);
    const auto pu1 = basis.bicubicMesh((RtFloat)(u + h), (RtFloat)v, nu, uPeriodic, nv, vPeriodic, pts);
    const auto pv0 = basis.bicubicMesh((RtFloat)u, (RtFloat)(v - h), nu, uPeriodic, nv, vPeriodic, pts);
    const auto pv1 = basis.bicubicMesh((RtFloat)u, (RtFloat)(v + h), nu, uPeriodic, nv, vPeriodic, pts);
    auto dU = GMANVector(pu0, pu1);
    auto dV = GMANVector(pv0, pv1);
    dU.normalize();
    dV.normalize();
    auto n = dU.cross(dV);
    n.normalize();
    return n;
  }

  GMANPoint p00, p10, p01, p11;
  RtFloat newU, newV;
  bilinearPatch(u, v, p00, p10, p01, p11, newU, newV);

  const auto eu0 = GMANVector(p00, p10);
  const auto eu1 = GMANVector(p01, p11);
  const auto dU = eu0 * (1 - newV) + eu1 * newV;

  const auto ev0 = GMANVector(p00, p01);
  const auto ev1 = GMANVector(p10, p11);
  const auto dV = ev0 * (1 - newU) + ev1 * newU;

  auto n = dU.cross(dV);
  n.normalize();
  return n;
}

gman::ParametricEdges GMANPatchMesh::edges() const {
  if (!bicubic) {
    return {.uClosed = uPeriodic, .vClosed = vPeriodic};
  }
  const auto joined = joinedAxes(basis);
  return {.uClosed = uPeriodic && joined.u && gman::validBicubicMeshDim(nu, true, basis.getUStep()),
          .vClosed = vPeriodic && joined.v && gman::validBicubicMeshDim(nv, true, basis.getVStep())};
}

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_POINTSGENERALPOLYGONS.CPP
///////////////////////////////////////////////////////////////////////////////////////////////
RtVoid GMANPointsGeneralPolygons::copy(GMANPointsGeneralPolygons const& pgp) {
  auto j = 0;
  npolys = pgp.npolys;
  nloops = new RtInt[npolys];
  for (auto i = 0; i < npolys; i++) {
    nloops[i] = pgp.nloops[i];
    j += nloops[i];
  }
  auto k = 0;
  nvertices = new RtInt[j];
  for (auto i = 0; i < j; i++) {
    nvertices[i] = pgp.nvertices[i];
    k += nvertices[i];
  }
  vertices = new RtInt[k];
  for (auto i = 0; i < k; i++) {
    vertices[i] = pgp.vertices[i];
  }
}

RtVoid GMANPointsGeneralPolygons::destroy() {
  delete[] nloops;
  delete[] nvertices;
  delete[] vertices;
}

GMANPointsGeneralPolygons::GMANPointsGeneralPolygons(RtInt np, RtInt nl[], RtInt nv[], RtInt v[], GMANParameterList p)
    : GMANPrimDatStorage(p) {
  auto j = 0;
  npolys = np;
  nloops = new RtInt[npolys];
  for (auto i = 0; i < npolys; i++) {
    nloops[i] = nl[i];
    j += nloops[i];
  }
  auto k = 0;
  nvertices = new RtInt[j];
  for (auto i = 0; i < j; i++) {
    nvertices[i] = nv[i];
    k += nvertices[i];
  }
  vertices = new RtInt[k];
  for (auto i = 0; i < k; i++) {
    vertices[i] = v[i];
  }
}

GMANPointsGeneralPolygons::GMANPointsGeneralPolygons(GMANPointsGeneralPolygons const& pgp) : GMANPrimDatStorage(pgp) {
  auto j = 0;
  npolys = pgp.npolys;
  nloops = new RtInt[npolys];
  for (auto i = 0; i < npolys; i++) {
    nloops[i] = pgp.nloops[i];
    j += nloops[i];
  }
  auto k = 0;
  nvertices = new RtInt[j];
  for (auto i = 0; i < j; i++) {
    nvertices[i] = pgp.nvertices[i];
    k += nvertices[i];
  }
  vertices = new RtInt[k];
  for (auto i = 0; i < k; i++) {
    vertices[i] = pgp.vertices[i];
  }
}

GMANPointsGeneralPolygons const& GMANPointsGeneralPolygons::operator=(GMANPointsGeneralPolygons const& pgp) {
  if (this != &pgp) {
    destroy();
    GMANPrimDatStorage* a1 = this;
    GMANPrimDatStorage const* a2 = &pgp;
    *a1 = *a2;
    copy(pgp);
  }
  return (*this);
}

GMANPointsGeneralPolygons::~GMANPointsGeneralPolygons() { destroy(); }

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_POINTSPOLYGONS.CPP
///////////////////////////////////////////////////////////////////////////////////////////////
RtVoid GMANPointsPolygons::copy(GMANPointsPolygons const& pp) {
  auto j = 0;
  npolys = pp.npolys;
  nvertices = new RtInt[npolys];
  for (auto i = 0; i < npolys; i++) {
    nvertices[i] = pp.nvertices[i];
    j += nvertices[i];
  }
  vertices = new RtInt[j];
  for (auto i = 0; i < j; i++)
    vertices[i] = pp.vertices[i];
}
RtVoid GMANPointsPolygons::destroy() {
  delete[] nvertices;
  delete[] vertices;
}

GMANPointsPolygons::GMANPointsPolygons(RtInt np, RtInt nv[], RtInt v[], GMANParameterList p) : GMANPrimDatStorage(p) {
  auto j = 0;
  npolys = np;
  nvertices = new RtInt[npolys];
  for (auto i = 0; i < npolys; i++) {
    nvertices[i] = nv[i];
    j += nvertices[i];
  }
  vertices = new RtInt[j];
  for (auto i = 0; i < j; i++)
    vertices[i] = v[i];
}

GMANPointsPolygons::GMANPointsPolygons(GMANPointsPolygons const& pp) : GMANPrimDatStorage(pp) { copy(pp); }

GMANPointsPolygons const& GMANPointsPolygons::operator=(GMANPointsPolygons const& pp) {
  if (this != &pp) {
    destroy();
    GMANPrimDatStorage* a1 = this;
    GMANPrimDatStorage const* a2 = &pp;
    *a1 = *a2;
    copy(pp);
  }
  return (*this);
}

GMANPointsPolygons::~GMANPointsPolygons() { destroy(); }

///////////////////////////////////////////////////////////////////////////////
////  GMAN_SPHERE.CPP
///////////////////////////////////////////////////////////////////////////////
GMANPoint GMANSphere::getLocation(double u, double v) const {
  // zmin/zmax bound the sphere's latitude range: v=0 is the zmin cap,
  // v=1 the zmax cap. A full sphere (zmin=-radius, zmax=radius) recovers
  // the two poles; RiSphere 1 -0.5 1 360 (a partial sphere) is why this
  // can't just be "phi = v*2*pi" -- that always swept a full latitude
  // circle regardless of zmin/zmax.
  const auto phimin = (RtFloat)asin(clampedSine(zmin, radius));
  const auto phimax = (RtFloat)asin(clampedSine(zmax, radius));

  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;
  const auto phi = phimin + v * (phimax - phimin);

  const auto cosPhi = cos(phi);
  const auto x = radius * cosPhi * cos(theta);
  const auto y = radius * cosPhi * sin(theta);
  const auto z = radius * sin(phi);

  return GMANPoint(x, y, z);
}

GMANVector GMANSphere::getNormal(double u, double v) const {
  // A sphere is centered at its local origin, so the outward normal is
  // simply the radial direction: normalize(P).
  const auto p = getLocation(u, v);
  auto n = GMANVector(p.getX(), p.getY(), p.getZ());
  n.normalize();
  return n;
}

gman::ParametricEdges GMANSphere::edges() const {
  return {.uClosed = sweepsFully(thetamax),
          .vMinCollapsed = std::fabs(clampedSine(zmin, radius)) == 1.0,
          .vMaxCollapsed = std::fabs(clampedSine(zmax, radius)) == 1.0};
}

RtFloat GMANSphere::area() const {
  const auto clampedThetaMax = GMANMin(GMANMax((double)thetamax, 0.0), 360.0);
  const auto thetaMaxRadians = clampedThetaMax / 360.0 * 2.0 * std::numbers::pi;
  return (RtFloat)((double)radius * ((double)zmax - (double)zmin) * thetaMaxRadians);
}

GMANPoint GMANSphere::samplePoint(double u1, double u2, GMANVector& normal) const {
  const auto clampedThetaMax = GMANMin(GMANMax((double)thetamax, 0.0), 360.0);
  const auto thetaMaxRadians = clampedThetaMax / 360.0 * 2.0 * std::numbers::pi;
  const auto z = (double)zmin + u1 * ((double)zmax - (double)zmin);
  const auto theta = u2 * thetaMaxRadians;
  const auto r = sqrt(GMANMax(0.0, (double)radius * (double)radius - z * z));

  const auto point = GMANPoint((RtFloat)(r * cos(theta)), (RtFloat)(r * sin(theta)), (RtFloat)z);
  normal = GMANVector(point.getX(), point.getY(), point.getZ());
  normal.normalize();
  return point;
}

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_SUBDIVISIONMESH.CPP
///////////////////////////////////////////////////////////////////////////////////////////////
GMANSubdivisionTag::GMANSubdivisionTag(RtToken t, RtInt isize, RtInt fsize, RtInt* iargs, RtFloat* fargs)
    : tag(t), intargs(iargs, iargs + isize), floatargs(fargs, fargs + fsize) {}

GMANSubdivisionMesh::GMANSubdivisionMesh(RtToken schm, RtInt nf, RtInt nverts[], RtInt verts[], RtInt ntgs,
                                         RtToken tgs[], RtInt numargs[], RtInt iargs[], RtFloat fargs[],
                                         GMANParameterList p)
    : GMANPrimDatStorage(p) {
  counter = new RtInt;
  *counter = 1;

  scheme = schm;
  nfaces = nf;
  nvertices = new RtInt[nfaces];
  auto j = 0;
  for (auto i = 0; i < nfaces; i++) {
    nvertices[i] = nverts[i];
    j += nverts[i];
  }
  vertices = new RtInt[j];
  for (auto i = 0; i < j; i++)
    vertices[i] = verts[i];

  ntags = ntgs;
  tags = new GMANSubdivisionTag*[ntags];
  j = 0;
  auto k = 0;
  for (auto i = 0; i < ntags; i++) {
    tags[i] = new GMANSubdivisionTag(tgs[i], numargs[i * 2], numargs[i * 2 + 1], &iargs[j], &fargs[k]);
    j += numargs[i * 2];
    k += numargs[i * 2 + 1];
  }
}

GMANSubdivisionMesh::GMANSubdivisionMesh(GMANSubdivisionMesh const& sbd) : GMANPrimDatStorage(sbd) { copy(sbd); }

GMANSubdivisionMesh const& GMANSubdivisionMesh::operator=(GMANSubdivisionMesh const& sbd) {
  if (this != &sbd) {
    destroy();
    GMANPrimDatStorage* a1 = this;
    GMANPrimDatStorage const* a2 = &sbd;
    *a1 = *a2;
    copy(sbd);
  }
  return (*this);
}

GMANSubdivisionMesh::~GMANSubdivisionMesh() { destroy(); }

RtVoid GMANSubdivisionMesh::copy(GMANSubdivisionMesh const& sbd) {
  counter = sbd.counter;
  *counter += 1;
  scheme = sbd.scheme;
  nfaces = sbd.nfaces;
  nvertices = sbd.nvertices;
  vertices = sbd.vertices;
  ntags = sbd.ntags;
  tags = sbd.tags;
}

RtVoid GMANSubdivisionMesh::destroy() {
  if (!(*counter -= 1)) {
    delete counter;
    delete[] nvertices;
    delete[] vertices;
    for (auto i = 0; i < ntags; i++)
      delete tags[i];
    delete[] tags;
  }
}

///////////////////////////////////////////////////////////////////////////////
////  GMAN_TORUS.CPP
///////////////////////////////////////////////////////////////////////////////
GMANPoint GMANTorus::getLocation(double u, double v) const {
  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;
  const auto phi = (phimin + (phimax - phimin) * v) / 360.0 * 2.0 * std::numbers::pi;

  const auto factor = majorradius + minorradius * cos(phi);
  const auto x = factor * cos(theta);
  const auto y = factor * sin(theta);
  const auto z = minorradius * sin(phi);

  return GMANPoint(x, y, z);
}

GMANVector GMANTorus::getNormal(double u, double v) const {
  // The tube cross-section is itself a circle, so the outward normal only
  // depends on phi (position around the tube) and theta (position around
  // the major radius) -- not on majorradius/minorradius's magnitudes.
  const auto theta = u * (thetamax / 360.0) * 2.0 * std::numbers::pi;
  const auto phi = (phimin + (phimax - phimin) * v) / 360.0 * 2.0 * std::numbers::pi;
  const auto cosPhi = cos(phi);

  auto n = GMANVector(cosPhi * cos(theta), cosPhi * sin(theta), sin(phi));
  n.normalize();
  return n;
}

gman::ParametricEdges GMANTorus::edges() const {
  return {.uClosed = sweepsFully(thetamax), .vClosed = sweepsFully(phimax - phimin)};
}
