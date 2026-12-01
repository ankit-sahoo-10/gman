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

#pragma once

#include <string>
#include <vector>

#include "gman/export.h"
#include "gmanbasis.h"
#include "gmanparameterlist.h"
#include "gmanpoint.h"
#include "gmanprimitive.h"
#include "gmanvector.h"
#include "ri.h"

namespace gman {

// Segments along each of u and v of the grid every patch and quadric is
// diced into.
inline constexpr RtInt kParametricDiceCount = 16;

// Whether n control points along one axis of a bicubic PatchMesh divide into
// whole sub-patches for step, wrapped (periodic) or not.
GMAN_EXPORT bool validBicubicMeshDim(RtInt n, bool periodic, RtInt step);

// Whether n control points along one axis of a bilinear PatchMesh form at
// least one sub-patch.
GMAN_EXPORT bool validBilinearMeshDim(RtInt n);

// The edges of a parametric surface's unit square that its parameterization
// closes onto each other or collapses to a point. Each member is true only
// when the claim holds for every parameter along the edge; a surface that
// answers false may still meet itself by chance of its data.
struct ParametricEdges {
  // P(1, v) is P(0, v) for every v: a full sweep around an axis, or a
  // periodic mesh axis whose basis ends each sub-patch where the next starts.
  bool uClosed = false;
  // P(u, 1) is P(u, 0) for every u.
  bool vClosed = false;
  // P(u, 0) is one point for every u.
  bool vMinCollapsed = false;
  // P(u, 1) is one point for every u.
  bool vMaxCollapsed = false;
};

} // namespace gman

class GMAN_EXPORT GMANParametric : public virtual GMANPrimitive {
public:
  virtual GMANPoint getLocation(double u, double v) const = 0;
  virtual GMANVector getNormal(double u, double v) const = 0;

  // The edges this surface closes and collapses, answered from its
  // parameters alone for the formula getLocation evaluates.
  virtual gman::ParametricEdges edges() const = 0;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN__PRIMDATSTORAGE.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMANPrimDatStorage : public virtual GMANPrimitive {
protected:
  GMANParameterList pl;

public:
  GMANPrimDatStorage(GMANParameterList p) : pl(p) {};
  ~GMANPrimDatStorage() {};
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_BLOBBY.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMANBlobby : public GMANPrimDatStorage {
private:
  int* counter;
  RtVoid copy(GMANBlobby const& b);
  RtVoid destroy();

protected:
  RtInt nleaf;
  RtInt ncode;
  RtInt* code;
  RtInt nfloat;
  RtFloat* floats;
  RtInt nstrings;
  std::string* strings;

public:
  GMANBlobby(RtInt nlf, RtInt ncd, RtInt cd[], RtInt nf, RtFloat f[], RtInt ns, RtString s[], GMANParameterList p);
  GMANBlobby(GMANBlobby const& b);
  ~GMANBlobby();
  GMANBlobby const& operator=(GMANBlobby const& b);
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_CONE.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANCone : public GMANPrimDatStorage, public GMANParametric {
protected:
  RtFloat height;
  RtFloat radius;
  RtFloat thetamax;

public:
  GMANCone(RtFloat h, RtFloat rad, RtFloat theta, GMANParameterList p)
      : GMANPrimDatStorage(p), height(h), radius(rad), thetamax(theta) {}
  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_CURVES.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMANCurves : public GMANPrimDatStorage {
private:
  RtVoid copy(GMANCurves const& c);

protected:
  RtToken type;
  RtInt ncurves;
  RtInt* nvertices;
  RtToken wrap;

public:
  GMANCurves(RtToken type, RtInt ncurves, RtInt* nvertices, RtToken wrap, GMANParameterList p);
  GMANCurves(GMANCurves const& c);
  GMANCurves const& operator=(GMANCurves const& c);
  ~GMANCurves();
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_CYLINDER.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANCylinder : public GMANPrimDatStorage, public GMANParametric {
protected:
  RtFloat radius;
  RtFloat zmin;
  RtFloat zmax;
  RtFloat thetamax;

public:
  GMANCylinder(RtFloat rad, RtFloat zmn, RtFloat zmx, RtFloat theta, GMANParameterList p)
      : GMANPrimDatStorage(p), radius(rad), zmin(zmn), zmax(zmx), thetamax(theta) {}
  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_DISK.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANDisk : public GMANPrimDatStorage, public GMANParametric {
protected:
  RtFloat height;
  RtFloat radius;
  RtFloat thetamax;

public:
  GMANDisk(RtFloat h, RtFloat rad, RtFloat theta, GMANParameterList p)
      : GMANPrimDatStorage(p), height(h), radius(rad), thetamax(theta) {}
  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;

  RtFloat getHeight() const { return height; }
  RtFloat getRadius() const { return radius; }
  RtFloat getThetaMax() const { return thetamax; }

  // The sector's area: half the usual disk-sector formula, radius^2 times
  // the swept angle, holding for a full disk or any thetamax partial one.
  RtFloat area() const;

  // A point uniform by area on the thetamax sector, in object space, and
  // its outward normal -- always (0, 0, -1), the disk's own constant one.
  // r = radius * sqrt(u1) draws uniform by area; theta = u2 * thetaMax
  // draws uniform in angle.
  GMANPoint samplePoint(double u1, double u2, GMANVector& normal) const;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_GENERALPOLYGON.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMANGeneralPolygon : public GMANPrimDatStorage {
private:
  RtVoid copy(GMANGeneralPolygon const& gp);

protected:
  RtInt nloop;
  RtInt* nvert;

public:
  GMANGeneralPolygon(RtInt, RtInt[], GMANParameterList p);
  GMANGeneralPolygon(GMANGeneralPolygon const&);
  GMANGeneralPolygon const& operator=(GMANGeneralPolygon const&);
  ~GMANGeneralPolygon();
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_HYPERBOLOID.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANHyperboloid : public GMANPrimDatStorage, public GMANParametric {
protected:
  GMANPoint point1;
  GMANPoint point2;
  RtFloat thetamax;

public:
  GMANHyperboloid(RtPoint p1, RtPoint p2, RtFloat theta, GMANParameterList p)
      : GMANPrimDatStorage(p), point1(p1), point2(p2), thetamax(theta) {}
  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_NUPATCH.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANNuPatch : public GMANPrimDatStorage, public GMANParametric {
protected:
  RtInt nu;
  RtInt uorder;
  std::vector<RtFloat> uknot;
  RtFloat umin;
  RtFloat umax;
  RtInt nv;
  RtInt vorder;
  std::vector<RtFloat> vknot;
  RtFloat vmin;
  RtFloat vmax;
  bool rational;

  // nu*nv control points, u-fastest/v-major (GMANPatchMesh::point's own
  // layout). Four floats per point (homogeneous "Pw") when rational,
  // three (cartesian "P") otherwise.
  std::vector<RtFloat> cpts;

  // The surface point and its first partials in knot-space u, v, at the
  // unit-square (u,v) mapped onto [umin,umax] x [vmin,vmax]. Shared by
  // getLocation and getNormal so the two agree.
  void evaluate(double u, double v, GMANPoint& S, GMANVector& Su, GMANVector& Sv) const;

public:
  GMANNuPatch(RtInt nu, RtInt uorder, RtFloat uknot[], RtFloat umin, RtFloat umax, RtInt nv, RtInt vorder,
              RtFloat vknot[], RtFloat vmin, RtFloat vmax, RtFloat* p, bool rational, GMANParameterList pl);

  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_PARABOLOID.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANParaboloid : public GMANPrimDatStorage, public GMANParametric {
protected:
  RtFloat rmax;
  RtFloat zmin;
  RtFloat zmax;
  RtFloat thetamax;

public:
  GMANParaboloid(RtFloat rmx, RtFloat zmn, RtFloat zmx, RtFloat theta, GMANParameterList p)
      : GMANPrimDatStorage(p), rmax(rmx), zmin(zmn), zmax(zmx), thetamax(theta) {}
  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_PATCH.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANPatch : public GMANPrimDatStorage, public GMANParametric {
protected:
  RtToken pt;
  bool bicubic;
  GMANPoint corner[4];

  // GMANBasis::bicubic reads one float past a 16-point, 3-float-per-point
  // array (stride-12-by-row indexing built through a 4-float-per-point
  // constructor); 49 rather than 48 absorbs that read without changing
  // gmanbasis.cpp.
  RtFloat cpts[49];
  GMANBasis basis;

public:
  // Bilinear: four control points, RiSpec order P(0,0) P(1,0) P(0,1) P(1,1).
  GMANPatch(RtToken pat, RtFloat* p, GMANParameterList pl);
  // Bicubic: sixteen control points, u-fastest/v-major, blended with b.
  GMANPatch(RtToken pat, RtFloat* p, GMANBasis const& b, GMANParameterList pl);

  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_PATCHMESH.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANPatchMesh : public GMANPrimDatStorage, public GMANParametric {
protected:
  RtToken pt;
  RtInt nu;
  bool uPeriodic;
  RtInt nv;
  bool vPeriodic;
  bool bicubic;
  GMANBasis basis;

  // nu*nv control points, u-fastest/v-major, sized at construction --
  // unlike GMANPatch's single fixed-size patch, a mesh's point count is
  // not known until then.
  std::vector<RtFloat> cpts;

  // Point (i,j) of the nu-by-nv grid, i in [0,nu), j in [0,nv) -- matches
  // GMANBasis::offset's layout (pntSize*(i+nu*j)).
  GMANPoint point(RtInt i, RtInt j) const;

  // The bilinear sub-patch containing (u,v): its four corners and the
  // local parameter within it. Shared by getLocation and getNormal so
  // the two agree about which sub-patch a point falls in.
  void bilinearPatch(double u, double v, GMANPoint& p00, GMANPoint& p10, GMANPoint& p01, GMANPoint& p11, RtFloat& newU,
                     RtFloat& newV) const;

public:
  // Bilinear: nu*nv control points, no basis.
  GMANPatchMesh(RtToken pat, RtFloat* p, RtInt u, RtToken uw, RtInt v, RtToken vw, GMANParameterList pl);
  // Bicubic: nu*nv control points, blended with b.
  GMANPatchMesh(RtToken pat, RtFloat* p, RtInt u, RtToken uw, RtInt v, RtToken vw, GMANBasis const& b,
                GMANParameterList pl);

  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_POINTS.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMANPoints : public GMANPrimDatStorage {
protected:
  RtInt npoints;

public:
  GMANPoints(RtInt npts, GMANParameterList p) : GMANPrimDatStorage(p), npoints(npts) {}
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_POINTSGENERALPOLYGONS.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMANPointsGeneralPolygons : public GMANPrimDatStorage {
private:
  RtVoid copy(GMANPointsGeneralPolygons const& pgp);
  RtVoid destroy();

protected:
  RtInt npolys;
  RtInt* nloops;
  RtInt* nvertices;
  RtInt* vertices;

public:
  GMANPointsGeneralPolygons(RtInt, RtInt[], RtInt[], RtInt[], GMANParameterList p);
  GMANPointsGeneralPolygons(GMANPointsGeneralPolygons const&);
  GMANPointsGeneralPolygons const& operator=(GMANPointsGeneralPolygons const&);
  ~GMANPointsGeneralPolygons();
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_POINTSPOLYGONS.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMANPointsPolygons : public GMANPrimDatStorage {
private:
  RtVoid copy(GMANPointsPolygons const& pp);
  RtVoid destroy();

protected:
  RtInt npolys;
  RtInt* nvertices;
  RtInt* vertices;

public:
  GMANPointsPolygons(RtInt, RtInt[], RtInt[], GMANParameterList p);
  GMANPointsPolygons(GMANPointsPolygons const&);
  GMANPointsPolygons const& operator=(GMANPointsPolygons const&);
  ~GMANPointsPolygons();
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_POLYGON.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMANPolygon : public GMANPrimDatStorage {
protected:
  RtInt nvert;

public:
  GMANPolygon(RtInt n, GMANParameterList p) : GMANPrimDatStorage(p), nvert(n) {}
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_SPHERE.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANSphere : public GMANPrimDatStorage, public GMANParametric {
protected:
  RtFloat radius;
  RtFloat zmin;
  RtFloat zmax;
  RtFloat thetamax;

public:
  GMANSphere(RtFloat rad, RtFloat zmn, RtFloat zmx, RtFloat theta, GMANParameterList p)
      : GMANPrimDatStorage(p), radius(rad), zmin(zmn), zmax(zmx), thetamax(theta) {}
  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;

  RtFloat getRadius() const { return radius; }
  RtFloat getZMin() const { return zmin; }
  RtFloat getZMax() const { return zmax; }
  RtFloat getThetaMax() const { return thetamax; }

  // The zone's area, Archimedes' theorem: it depends only on height, so
  // this closed form holds for a full sphere or any zmin/zmax/thetamax
  // partial one alike.
  RtFloat area() const;

  // A point uniform by area on the zmin/zmax/thetamax zone, in object
  // space, and its outward normal. Uniform in z is uniform by area on a
  // sphere for any thetamax, so z and theta draw directly from u1/u2 with
  // no rejection.
  GMANPoint samplePoint(double u1, double u2, GMANVector& normal) const;
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_SUBDIVISIONMESH.HH
///////////////////////////////////////////////////////////////////////////////////////////////
// Owns its int and float argument arrays through std::vector: copy,
// assignment and destruction are all compiler-generated.
class GMANSubdivisionTag {
private:
  RtToken tag;
  std::vector<RtInt> intargs;
  std::vector<RtFloat> floatargs;

  GMANSubdivisionTag(RtToken t, RtInt isize, RtInt fsize, RtInt* iargs, RtFloat* fargs);

  friend class GMANSubdivisionMesh;

public:
  RtToken name() const { return tag; }
  std::vector<RtInt> const& intArgs() const { return intargs; }
  std::vector<RtFloat> const& floatArgs() const { return floatargs; }
};

class GMANSubdivisionMesh : public GMANPrimDatStorage {
private:
  RtInt* counter;
  RtVoid copy(GMANSubdivisionMesh const& sbd);
  RtVoid destroy();

protected:
  RtToken scheme;

  RtInt nfaces;
  RtInt* nvertices;
  RtInt* vertices;

  RtInt ntags;
  GMANSubdivisionTag** tags;

public:
  GMANSubdivisionMesh(RtToken schm, RtInt nf, RtInt nverts[], RtInt verts[], RtInt ntgs, RtToken tgs[], RtInt numargs[],
                      RtInt iargs[], RtFloat fltargs[], GMANParameterList p);
  GMANSubdivisionMesh(GMANSubdivisionMesh const& sbd);
  GMANSubdivisionMesh const& operator=(GMANSubdivisionMesh const& sbd);
  ~GMANSubdivisionMesh();
};

///////////////////////////////////////////////////////////////////////////////////////////////
////  GMAN_TORUS.HH
///////////////////////////////////////////////////////////////////////////////////////////////
class GMAN_EXPORT GMANTorus : public GMANPrimDatStorage, public GMANParametric {
protected:
  RtFloat majorradius;
  RtFloat minorradius;
  RtFloat phimin;
  RtFloat phimax;
  RtFloat thetamax;

public:
  GMANTorus(RtFloat mjrrad, RtFloat mnrrad, RtFloat phimn, RtFloat phimx, RtFloat theta, GMANParameterList p)
      : GMANPrimDatStorage(p), majorradius(mjrrad), minorradius(mnrrad), phimin(phimn), phimax(phimx), thetamax(theta) {
  }
  GMANPoint getLocation(double u, double v) const;
  GMANVector getNormal(double u, double v) const;
  gman::ParametricEdges edges() const;
};
